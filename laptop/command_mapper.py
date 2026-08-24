from __future__ import annotations

import re


def normalize_phrase(text: str) -> str:
    cleaned = re.sub(r"[^a-z0-9 ]+", " ", text.lower())
    return re.sub(r"\s+", " ", cleaned).strip()


def map_phrase_to_command(text: str) -> str | None:
    phrase = normalize_phrase(text)
    if not phrase:
        return None

    words = [word for word in phrase.split() if word != "mimoru"]
    command_phrase = " ".join(words)
    return {
        "": "CURIOUS",
        "hello": "GREETING",
        "greeting": "GREETING",
        "greet": "GREETING",
        "curious": "CURIOUS",
        "be curious": "CURIOUS",
        "curiosity": "CURIOUS",
        "forward": "FORWARD",
        "go forward": "FORWARD",
        "backward": "BACKWARD",
        "go backward": "BACKWARD",
        "left": "TURN_LEFT",
        "turn left": "TURN_LEFT",
        "right": "TURN_RIGHT",
        "turn right": "TURN_RIGHT",
        "stop": "STOP",
        "wave": "WAVE",
        "sit": "REST",
        "rest": "REST",
        "go rest": "REST",
        "rest now": "REST",
        "stand": "STAND",
        "dance": "DANCE",
    }.get(command_phrase)
