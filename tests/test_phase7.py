from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAPTOP = ROOT / "laptop"
sys.path.insert(0, str(LAPTOP))

from arbiter import CommandArbiter
from audio_protocol import AudioPacketError, build_packet_for_test, parse_packet
from command_mapper import map_phrase_to_command
from protocol import decode_packet, encode_command, encode_heartbeat


def test_command_mapping() -> None:
    assert map_phrase_to_command("Mimoru forward") == "FORWARD"
    assert map_phrase_to_command("Mimoru backward") == "BACKWARD"
    assert map_phrase_to_command("Mimoru greeting") == "GREETING"
    assert map_phrase_to_command("Mimoru curious") == "CURIOUS"
    assert map_phrase_to_command("Mimoru rest") == "REST"
    assert map_phrase_to_command("Mimoru stop") == "STOP"


def test_protocol() -> None:
    cmd = decode_packet(encode_command(42, "wave"))
    assert cmd is not None and cmd.packet_type == "CMD"
    assert cmd.sequence == 42 and cmd.fields == ("WAVE",)
    hb = decode_packet(encode_heartbeat(43))
    assert hb is not None and hb.packet_type == "HB"


def test_audio_packet() -> None:
    pcm = b"\x01\x00\xfe\xff"
    packet = parse_packet(build_packet_for_test(pcm, sequence=7))
    assert packet.sequence == 7 and packet.sample_count == 2
    try:
        parse_packet(b"bad")
    except AudioPacketError:
        pass
    else:
        raise AssertionError("Invalid audio packet was accepted")


def test_arbiter() -> None:
    sent: list[str] = []
    arbiter = CommandArbiter(sent.append)
    assert arbiter.submit("gesture", "WAVE", now=100.0).accepted
    assert arbiter.submit("voice", "FORWARD", now=101.1).accepted
    assert arbiter.submit("emergency", "STOP", now=101.2).accepted
    assert sent[-1] == "STOP"


def main() -> int:
    tests = [test_command_mapping, test_protocol, test_audio_packet, test_arbiter]
    for test in tests:
        test()
        print(f"PASS: {test.__name__}")
    print("All non-hardware Mimoru sanity tests passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
