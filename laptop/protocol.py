"""ASCII command protocol shared with the Phase 6 robot ESP32."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Optional

MAGIC = "MIMORU"
VERSION = "1"


@dataclass(frozen=True)
class Packet:
    packet_type: str
    sequence: int
    fields: tuple[str, ...]


def encode_heartbeat(sequence: int) -> bytes:
    return f"{MAGIC}|{VERSION}|HB|{sequence}|ALIVE".encode("ascii")


def encode_command(sequence: int, command: str) -> bytes:
    safe = command.strip().upper().replace("|", "")
    return f"{MAGIC}|{VERSION}|CMD|{sequence}|{safe}".encode("ascii")


def decode_packet(data: bytes) -> Optional[Packet]:
    try:
        text = data.decode("ascii").strip()
    except UnicodeDecodeError:
        return None
    parts = text.split("|")
    if len(parts) < 5 or parts[0] != MAGIC or parts[1] != VERSION:
        return None
    try:
        sequence = int(parts[3])
    except ValueError:
        return None
    return Packet(parts[2], sequence, tuple(parts[4:]))
