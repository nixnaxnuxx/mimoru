from __future__ import annotations

from dataclasses import dataclass
import struct

MAGIC = b"MIMA"
VERSION = 1
HEADER = struct.Struct("<4sBBHIIHH")
HEADER_SIZE = HEADER.size


class AudioPacketError(ValueError):
    pass


@dataclass(frozen=True)
class AudioPacket:
    sequence: int
    sender_millis: int
    sample_rate: int
    sample_count: int
    pcm_s16le: bytes
    flags: int = 0


def parse_packet(datagram: bytes) -> AudioPacket:
    if len(datagram) < HEADER_SIZE:
        raise AudioPacketError("Audio datagram is shorter than its header.")
    magic, version, flags, header_bytes, sequence, sender_ms, rate, count = HEADER.unpack_from(datagram)
    if magic != MAGIC or version != VERSION or header_bytes != HEADER_SIZE:
        raise AudioPacketError("Invalid Mimoru audio header.")
    expected = header_bytes + count * 2
    if rate <= 0 or count <= 0 or len(datagram) != expected:
        raise AudioPacketError("Invalid sample metadata or packet length.")
    return AudioPacket(sequence, sender_ms, rate, count, datagram[header_bytes:], flags)


def build_packet_for_test(pcm_s16le: bytes, sequence: int, sample_rate: int = 16_000) -> bytes:
    if len(pcm_s16le) % 2:
        raise ValueError("PCM must contain complete 16-bit samples.")
    count = len(pcm_s16le) // 2
    return HEADER.pack(MAGIC, VERSION, 0, HEADER_SIZE, sequence, 0, sample_rate, count) + pcm_s16le
