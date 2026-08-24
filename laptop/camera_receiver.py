"""Low-latency ESP32-CAM MJPEG receiver with automatic reconnection."""

from __future__ import annotations

import threading
import time
from dataclasses import dataclass
from typing import Optional

import cv2
import numpy as np
import requests

import config


@dataclass(frozen=True)
class CameraSnapshot:
    frame: Optional[np.ndarray]
    connected: bool
    status_text: str
    received_at: float
    sequence: int
    stream_fps: float
    decode_failures: int
    reconnects: int


class MJPEGCamera:
    def __init__(self, stream_url: str = config.CAMERA_STREAM_URL) -> None:
        self.stream_url = stream_url
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._frame: Optional[np.ndarray] = None
        self._connected = False
        self._status = "Not started"
        self._received_at = 0.0
        self._sequence = 0
        self._fps = 0.0
        self._decode_failures = 0
        self._reconnects = 0

    def start(self) -> "MJPEGCamera":
        if self._thread and self._thread.is_alive():
            return self
        self._stop.clear()
        self._thread = threading.Thread(target=self._worker, name="MimoruCamera", daemon=True)
        self._thread.start()
        return self

    def stop(self) -> None:
        self._stop.set()
        if self._thread:
            self._thread.join(timeout=2.0)

    def snapshot(self, copy_frame: bool = True) -> CameraSnapshot:
        with self._lock:
            frame = self._frame.copy() if copy_frame and self._frame is not None else self._frame
            connected = self._connected
            status = self._status
            received_at = self._received_at
            if connected and received_at:
                age = time.perf_counter() - received_at
                if age > config.CAMERA_STALE_FRAME_SECONDS:
                    connected = False
                    status = f"Frame stale ({age:.1f}s)"
            return CameraSnapshot(
                frame, connected, status, received_at, self._sequence, self._fps,
                self._decode_failures, self._reconnects,
            )

    def _set_state(self, connected: bool, status: str) -> None:
        with self._lock:
            self._connected = connected
            self._status = status

    def _store(self, frame: np.ndarray, fps: float) -> None:
        with self._lock:
            self._frame = frame
            self._received_at = time.perf_counter()
            self._sequence += 1
            self._fps = fps
            self._connected = True
            self._status = "Streaming"

    def _worker(self) -> None:
        session = requests.Session()
        session.headers.update({"User-Agent": "Mimoru-Phase7/1.0"})
        while not self._stop.is_set():
            response: Optional[requests.Response] = None
            self._set_state(False, "Connecting...")
            try:
                response = session.get(
                    self.stream_url,
                    stream=True,
                    timeout=(
                        config.CAMERA_CONNECT_TIMEOUT_SECONDS,
                        config.CAMERA_READ_TIMEOUT_SECONDS,
                    ),
                )
                response.raise_for_status()
                if "multipart" not in response.headers.get("Content-Type", "").lower():
                    raise RuntimeError("Camera endpoint did not return an MJPEG stream.")
                with self._lock:
                    self._reconnects += 1
                self._read_stream(response)
            except (requests.RequestException, RuntimeError) as exc:
                self._set_state(False, f"Disconnected: {exc}")
            finally:
                if response is not None:
                    response.close()
            self._stop.wait(config.CAMERA_RECONNECT_DELAY_SECONDS)
        session.close()
        self._set_state(False, "Stopped")

    def _read_stream(self, response: requests.Response) -> None:
        buffer = bytearray()
        fps_start = time.perf_counter()
        fps_frames = 0
        measured_fps = 0.0
        for chunk in response.iter_content(chunk_size=4096):
            if self._stop.is_set():
                return
            if not chunk:
                continue
            buffer.extend(chunk)
            if len(buffer) > config.CAMERA_MAX_JPEG_BUFFER_BYTES:
                del buffer[:-config.CAMERA_MAX_JPEG_BUFFER_BYTES // 2]
            while True:
                start = buffer.find(b"\xff\xd8")
                if start < 0:
                    break
                end = buffer.find(b"\xff\xd9", start + 2)
                if end < 0:
                    if start > 0:
                        del buffer[:start]
                    break
                jpeg = bytes(buffer[start:end + 2])
                del buffer[:end + 2]
                frame = cv2.imdecode(np.frombuffer(jpeg, dtype=np.uint8), cv2.IMREAD_COLOR)
                if frame is None:
                    with self._lock:
                        self._decode_failures += 1
                    continue
                fps_frames += 1
                now = time.perf_counter()
                elapsed = now - fps_start
                if elapsed >= 0.75:
                    measured_fps = fps_frames / elapsed
                    fps_start = now
                    fps_frames = 0
                self._store(frame, measured_fps)
