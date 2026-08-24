"""Download MediaPipe and Vosk models required by the integrated dashboard."""

from __future__ import annotations

import shutil
import sys
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

import config

MEDIAPIPE_MODELS = {
    config.GESTURE_MODEL_PATH: (
        "https://storage.googleapis.com/mediapipe-models/gesture_recognizer/"
        "gesture_recognizer/float16/1/gesture_recognizer.task"
    ),
    config.POSE_MODEL_PATH: (
        "https://storage.googleapis.com/mediapipe-models/pose_landmarker/"
        "pose_landmarker_lite/float16/1/pose_landmarker_lite.task"
    ),
}
VOSK_NAME = "vosk-model-small-en-us-0.15"
VOSK_URL = f"https://alphacephei.com/vosk/models/{VOSK_NAME}.zip"


def download_file(destination: Path, url: str) -> None:
    if destination.exists() and destination.stat().st_size > 100_000:
        print(f"Already present: {destination.name}")
        return
    print(f"Downloading {destination.name}...")
    temporary = destination.with_suffix(destination.suffix + ".part")
    try:
        urllib.request.urlretrieve(url, temporary)
        temporary.replace(destination)
    except (urllib.error.URLError, OSError) as exc:
        temporary.unlink(missing_ok=True)
        raise RuntimeError(f"Could not download {destination.name}: {exc}") from exc


def download_vosk() -> None:
    if config.VOSK_MODEL_DIR.exists():
        print(f"Already present: {config.VOSK_MODEL_DIR.name}")
        return
    archive_path = config.MODELS_DIR / f"{VOSK_NAME}.zip"
    print(f"Downloading {VOSK_NAME}...")
    urllib.request.urlretrieve(VOSK_URL, archive_path)
    try:
        with zipfile.ZipFile(archive_path) as archive:
            bad = archive.testzip()
            if bad:
                raise zipfile.BadZipFile(f"Corrupt entry: {bad}")
            archive.extractall(config.MODELS_DIR)
    finally:
        archive_path.unlink(missing_ok=True)
    if not config.VOSK_MODEL_DIR.exists():
        raise RuntimeError("Vosk extraction finished but the model directory is missing.")


def main() -> int:
    config.MODELS_DIR.mkdir(parents=True, exist_ok=True)
    try:
        for destination, url in MEDIAPIPE_MODELS.items():
            download_file(destination, url)
        download_vosk()
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    print("All Mimoru Phase 7 models are ready.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
