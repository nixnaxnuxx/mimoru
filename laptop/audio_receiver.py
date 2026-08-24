"""INMP441 UDP audio receiver and background Vosk command worker."""

from __future__ import annotations

import json
import queue
import socket
import threading
import time
from dataclasses import dataclass

import numpy as np
from vosk import KaldiRecognizer, Model, SetLogLevel

import config
from audio_protocol import AudioPacketError, parse_packet
from command_mapper import map_phrase_to_command


@dataclass(frozen=True)
class AudioStatus:
    connected: bool
    status_text: str
    packets_received: int
    packets_lost: int
    invalid_packets: int
    queue_drops: int
    rms: float
    peak: int
    last_packet_age_seconds: float


@dataclass(frozen=True)
class VoiceEvent:
    is_final: bool
    text: str
    command: str | None
    confidence: float
    accepted: bool
    reason: str


class VoiceWorker:
    def __init__(self) -> None:
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, name="MimoruVoice", daemon=True)
        self._events: queue.Queue[VoiceEvent] = queue.Queue()
        self._audio_queue: queue.Queue[bytes] = queue.Queue(maxsize=config.AUDIO_QUEUE_PACKETS)
        self._lock = threading.Lock()
        self._socket: socket.socket | None = None
        self._status_text = "Not started"
        self._last_packet = 0.0
        self._last_sequence: int | None = None
        self._packets_received = 0
        self._packets_lost = 0
        self._invalid_packets = 0
        self._queue_drops = 0
        self._rms = 0.0
        self._peak = 0
        self._last_command: str | None = None
        self._last_command_time = 0.0

    def start(self) -> None:
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        if self._socket:
            self._socket.close()
        self._thread.join(timeout=2.0)

    def get_event_nowait(self) -> VoiceEvent:
        return self._events.get_nowait()

    def status(self) -> AudioStatus:
        now = time.monotonic()
        with self._lock:
            age = float("inf") if not self._last_packet else now - self._last_packet
            return AudioStatus(
                connected=age <= config.AUDIO_DISCONNECTED_SECONDS,
                status_text=self._status_text,
                packets_received=self._packets_received,
                packets_lost=self._packets_lost,
                invalid_packets=self._invalid_packets,
                queue_drops=self._queue_drops,
                rms=self._rms,
                peak=self._peak,
                last_packet_age_seconds=age,
            )

    def _run(self) -> None:
        try:
            if not config.VOSK_MODEL_DIR.exists():
                raise FileNotFoundError(
                    f"Vosk model missing: {config.VOSK_MODEL_DIR}. Run download_models.py"
                )
            SetLogLevel(-1)
            model = Model(str(config.VOSK_MODEL_DIR))
            recognizer = KaldiRecognizer(
                model,
                config.AUDIO_SAMPLE_RATE,
                json.dumps(config.RECOGNITION_PHRASES),
            )
            recognizer.SetWords(True)
        except Exception as exc:
            with self._lock:
                self._status_text = f"Recognizer unavailable: {exc}"
            return

        receiver = threading.Thread(target=self._receive_loop, name="MimoruAudioUDP", daemon=True)
        receiver.start()
        with self._lock:
            self._status_text = f"Listening UDP :{config.AUDIO_PORT}"

        last_partial = ""
        while not self._stop.is_set():
            try:
                pcm = self._audio_queue.get(timeout=0.15)
            except queue.Empty:
                continue
            if recognizer.AcceptWaveform(pcm):
                data = json.loads(recognizer.Result())
                text = str(data.get("text", "")).strip()
                words = data.get("result", [])
                confidence = self._mean_confidence(words)
                command = map_phrase_to_command(text)
                accepted, reason = self._gate(command, confidence)
                self._events.put(VoiceEvent(True, text, command, confidence, accepted, reason))
                last_partial = ""
            else:
                data = json.loads(recognizer.PartialResult())
                partial = str(data.get("partial", "")).strip()
                if partial and partial != last_partial:
                    last_partial = partial
                    self._events.put(VoiceEvent(False, partial, None, 0.0, False, "partial"))

    def _receive_loop(self) -> None:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._socket = sock
        try:
            sock.bind((config.AUDIO_BIND_IP, config.AUDIO_PORT))
            sock.settimeout(config.AUDIO_SOCKET_TIMEOUT_SECONDS)
        except OSError as exc:
            with self._lock:
                self._status_text = f"UDP bind failed: {exc}"
            return

        while not self._stop.is_set():
            try:
                datagram, _address = sock.recvfrom(2048)
            except socket.timeout:
                continue
            except OSError:
                break
            try:
                packet = parse_packet(datagram)
                if packet.sample_rate != config.AUDIO_SAMPLE_RATE:
                    raise AudioPacketError("Unexpected sample rate")
            except AudioPacketError:
                with self._lock:
                    self._invalid_packets += 1
                continue

            samples = np.frombuffer(packet.pcm_s16le, dtype="<i2")
            if samples.size:
                values = samples.astype(np.float32)
                rms = float(np.sqrt(np.mean(values * values)))
                peak = int(np.max(np.abs(values)))
            else:
                rms, peak = 0.0, 0

            with self._lock:
                if self._last_sequence is not None:
                    expected = (self._last_sequence + 1) & 0xFFFFFFFF
                    if packet.sequence != expected:
                        gap = (packet.sequence - expected) & 0xFFFFFFFF
                        if gap < 100_000:
                            self._packets_lost += gap
                self._last_sequence = packet.sequence
                self._last_packet = time.monotonic()
                self._packets_received += 1
                self._rms = rms
                self._peak = peak
                self._status_text = "Streaming"

            try:
                self._audio_queue.put_nowait(packet.pcm_s16le)
            except queue.Full:
                try:
                    self._audio_queue.get_nowait()
                except queue.Empty:
                    pass
                try:
                    self._audio_queue.put_nowait(packet.pcm_s16le)
                except queue.Full:
                    pass
                with self._lock:
                    self._queue_drops += 1

    def _gate(self, command: str | None, confidence: float) -> tuple[bool, str]:
        if command is None:
            return False, "phrase not mapped"
        if command == "STOP":
            threshold = config.MIN_VOICE_STOP_CONFIDENCE
        else:
            threshold = config.VOICE_COMMAND_CONFIDENCE_OVERRIDES.get(
                command, config.MIN_VOICE_COMMAND_CONFIDENCE
            )
        if confidence < threshold:
            return False, f"confidence {confidence:.2f} < {threshold:.2f}"
        now = time.monotonic()
        if command == "STOP":
            self._last_command = command
            self._last_command_time = now
            return True, "voice stop"
        cooldown = (
            config.VOICE_REPEAT_COOLDOWN_SECONDS
            if command == self._last_command
            else config.VOICE_COMMAND_COOLDOWN_SECONDS
        )
        if now - self._last_command_time < cooldown:
            return False, "voice cooldown"
        self._last_command = command
        self._last_command_time = now
        return True, "accepted"

    @staticmethod
    def _mean_confidence(words: list[dict]) -> float:
        values = [float(item["conf"]) for item in words if "conf" in item]
        return sum(values) / len(values) if values else 0.0
