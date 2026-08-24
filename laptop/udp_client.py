"""Threaded UDP command transport with heartbeat and acknowledgements."""

from __future__ import annotations

import queue
import socket
import threading
import time
from dataclasses import dataclass
from typing import Optional

import config
from protocol import Packet, decode_packet, encode_command, encode_heartbeat


@dataclass(frozen=True)
class ClientEvent:
    kind: str
    timestamp: float
    packet: Optional[Packet] = None
    message: str = ""
    round_trip_ms: Optional[float] = None


class MimoruUdpClient:
    def __init__(self) -> None:
        self._socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self._socket.bind((config.LOCAL_COMMAND_IP, config.LOCAL_COMMAND_PORT))
        self._socket.settimeout(0.20)
        self._robot = (config.ROBOT_IP, config.ROBOT_PORT)
        self._events: queue.Queue[ClientEvent] = queue.Queue()
        self._stop = threading.Event()
        self._sequence_lock = threading.Lock()
        self._sequence = int(time.monotonic() * 1000) & 0x7FFFFFFF
        self._pending: dict[int, tuple[float, str]] = {}
        self._pending_lock = threading.Lock()
        self._last_receive = 0.0
        self._last_rtt: Optional[float] = None
        self._rx_thread = threading.Thread(target=self._receive_loop, daemon=True)
        self._hb_thread = threading.Thread(target=self._heartbeat_loop, daemon=True)

    @property
    def connected(self) -> bool:
        return self.last_receive_age <= config.ROBOT_CONNECTION_TIMEOUT_SECONDS

    @property
    def last_receive_age(self) -> float:
        return float("inf") if self._last_receive <= 0 else time.monotonic() - self._last_receive

    @property
    def last_rtt_ms(self) -> Optional[float]:
        return self._last_rtt

    @property
    def local_address(self) -> tuple[str, int]:
        host, port = self._socket.getsockname()
        return str(host), int(port)

    def start(self) -> None:
        self._rx_thread.start()
        self._hb_thread.start()
        self._events.put(ClientEvent("info", time.time(), message=f"Robot target {config.ROBOT_IP}:{config.ROBOT_PORT}"))

    def close(self) -> None:
        if self._stop.is_set():
            return
        try:
            self.emergency_stop()
        except OSError:
            pass
        self._stop.set()
        self._socket.close()

    def _next_sequence(self) -> int:
        with self._sequence_lock:
            self._sequence = (self._sequence + 1) & 0xFFFFFFFF
            return self._sequence

    def send_command(self, command: str) -> int:
        sequence = self._next_sequence()
        command = command.strip().upper()
        with self._pending_lock:
            self._pending[sequence] = (time.monotonic(), command)
        self._socket.sendto(encode_command(sequence, command), self._robot)
        self._events.put(ClientEvent("sent", time.time(), message=command))
        return sequence

    def emergency_stop(self) -> None:
        for _ in range(4):
            self.send_command("STOP")
            time.sleep(0.015)

    def get_event_nowait(self) -> ClientEvent:
        return self._events.get_nowait()

    def _heartbeat_loop(self) -> None:
        while not self._stop.is_set():
            try:
                self._socket.sendto(encode_heartbeat(self._next_sequence()), self._robot)
            except OSError as exc:
                if not self._stop.is_set():
                    self._events.put(ClientEvent("error", time.time(), message=str(exc)))
            self._stop.wait(config.HEARTBEAT_INTERVAL_SECONDS)

    def _receive_loop(self) -> None:
        while not self._stop.is_set():
            try:
                data, address = self._socket.recvfrom(512)
            except socket.timeout:
                self._expire_pending()
                continue
            except OSError:
                break
            if address[0] != config.ROBOT_IP:
                continue
            packet = decode_packet(data)
            if packet is None:
                self._events.put(ClientEvent("warning", time.time(), message="Malformed robot packet"))
                continue
            now = time.monotonic()
            self._last_receive = now
            rtt: Optional[float] = None
            if packet.packet_type == "ACK":
                with self._pending_lock:
                    pending = self._pending.pop(packet.sequence, None)
                if pending:
                    rtt = (now - pending[0]) * 1000.0
                    self._last_rtt = rtt
            self._events.put(ClientEvent(packet.packet_type.lower(), time.time(), packet=packet, round_trip_ms=rtt))
            self._expire_pending()

    def _expire_pending(self) -> None:
        now = time.monotonic()
        with self._pending_lock:
            expired = [
                (seq, cmd) for seq, (sent, cmd) in self._pending.items()
                if now - sent > config.COMMAND_ACK_TIMEOUT_SECONDS
            ]
            for seq, _ in expired:
                self._pending.pop(seq, None)
        for seq, cmd in expired:
            self._events.put(ClientEvent("ack_timeout", time.time(), message=f"No ACK for {cmd} ({seq})"))
