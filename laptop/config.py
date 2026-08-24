"""Configuration for Mimoru Phase 7 integrated demonstration.

Change the three device addresses before running the dashboard. Keep all
networked devices on the same private Wi-Fi network.
"""

from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
MODELS_DIR = BASE_DIR / "models"
GESTURE_MODEL_PATH = MODELS_DIR / "gesture_recognizer.task"
POSE_MODEL_PATH = MODELS_DIR / "pose_landmarker_lite.task"
VOSK_MODEL_DIR = MODELS_DIR / "vosk-model-small-en-us-0.15"

# ---------------------------------------------------------------------------
# Device addresses
# ---------------------------------------------------------------------------
# Demo-network examples. Replace these with the addresses printed by each ESP32 Serial Monitor.
ESP32_CAM_IP = "172.20.10.2"
ROBOT_IP = "172.20.10.4"

ROBOT_PORT = 50_010
AUDIO_BIND_IP = "0.0.0.0"
AUDIO_PORT = 50_020
LOCAL_COMMAND_IP = "0.0.0.0"
LOCAL_COMMAND_PORT = 0

CAMERA_CONTROL_URL = f"http://{ESP32_CAM_IP}"
CAMERA_STREAM_URL = f"http://{ESP32_CAM_IP}:81/stream"
CAMERA_STATUS_URL = f"{CAMERA_CONTROL_URL}/status"
CAMERA_CONFIG_URL = f"{CAMERA_CONTROL_URL}/config"

# ---------------------------------------------------------------------------
# Camera and vision
# ---------------------------------------------------------------------------
CAMERA_CONNECT_TIMEOUT_SECONDS = 3.0
CAMERA_READ_TIMEOUT_SECONDS = 8.0
CAMERA_RECONNECT_DELAY_SECONDS = 1.0
CAMERA_MAX_JPEG_BUFFER_BYTES = 2_000_000
CAMERA_STALE_FRAME_SECONDS = 1.5
MIRROR_DISPLAY = True
VISION_TARGET_FPS = 10.0
POSE_EVERY_N_FRAMES = 2

MIN_HAND_DETECTION_CONFIDENCE = 0.55
MIN_HAND_PRESENCE_CONFIDENCE = 0.55
MIN_HAND_TRACKING_CONFIDENCE = 0.55
MIN_POSE_DETECTION_CONFIDENCE = 0.55
MIN_POSE_PRESENCE_CONFIDENCE = 0.55
MIN_POSE_TRACKING_CONFIDENCE = 0.55
MIN_OPEN_PALM_SCORE = 0.55
PERSON_VISIBILITY_THRESHOLD = 0.45
BOTH_HANDS_RAISED_MARGIN = 0.035
POINTING_MIN_HORIZONTAL_COMPONENT = 0.075
POINTING_HORIZONTAL_DOMINANCE = 1.15

GESTURE_STABILITY_WINDOW_FRAMES = 10
GESTURE_STABILITY_REQUIRED_FRAMES = 7
GESTURE_COOLDOWN_SECONDS = 2.0
WAVE_HISTORY_SECONDS = 1.0
WAVE_MIN_HORIZONTAL_RANGE = 0.11
WAVE_MIN_DIRECTION_CHANGES = 2
WAVE_MIN_SAMPLES = 8

# Set True if a visually left-pointing hand should command robot TURN_LEFT.
# Change to False if your camera placement makes the turn feel reversed.
CAMERA_LEFT_MEANS_ROBOT_LEFT = True

# ---------------------------------------------------------------------------
# Audio and speech recognition
# ---------------------------------------------------------------------------
AUDIO_SAMPLE_RATE = 16_000
AUDIO_QUEUE_PACKETS = 25
AUDIO_SOCKET_TIMEOUT_SECONDS = 0.5
AUDIO_DISCONNECTED_SECONDS = 1.5
MIN_VOICE_COMMAND_CONFIDENCE = 0.68
MIN_VOICE_STOP_CONFIDENCE = 0.50
# These three short/nonstandard demo words were being missed more often.
# Keep locomotion commands at the stricter default, but allow a slightly lower
# confidence for non-locomotion expressive commands.
VOICE_COMMAND_CONFIDENCE_OVERRIDES = {
    "REST": 0.55,
    "GREETING": 0.55,
    "CURIOUS": 0.55,
}
VOICE_COMMAND_COOLDOWN_SECONDS = 1.2
VOICE_REPEAT_COOLDOWN_SECONDS = 2.0

RECOGNITION_PHRASES = [
    "mimoru",
    "hello", "hello mimoru", "mimoru hello",
    "greeting", "mimoru greeting", "greet", "mimoru greet",
    "curious", "mimoru curious", "be curious", "mimoru be curious", "curiosity",
    "forward", "mimoru forward", "go forward",
    "backward", "mimoru backward", "go backward",
    "left", "mimoru left", "turn left",
    "right", "mimoru right", "turn right",
    "stop", "mimoru stop",
    "wave", "mimoru wave",
    "sit", "mimoru sit", "rest", "mimoru rest", "go rest", "rest now",
    "stand", "mimoru stand",
    "dance", "mimoru dance",
    "[unk]",
]

# ---------------------------------------------------------------------------
# Robot command transport
# ---------------------------------------------------------------------------
HEARTBEAT_INTERVAL_SECONDS = 0.20
ROBOT_CONNECTION_TIMEOUT_SECONDS = 1.50
COMMAND_ACK_TIMEOUT_SECONDS = 1.00

# ---------------------------------------------------------------------------
# Behaviour and arbitration
# ---------------------------------------------------------------------------
AUTO_GREETING_COOLDOWN_SECONDS = 20.0
PERSON_ABSENCE_RESET_SECONDS = 2.5
IDLE_AFTER_NO_PERSON_SECONDS = 8.0
IDLE_REPEAT_SECONDS = 20.0
GENERAL_DUPLICATE_COOLDOWN_SECONDS = 1.0

# Conservative estimated command durations. Lower-priority automatic commands
# are held until this interval ends. Higher-priority commands may interrupt.
COMMAND_DURATION_SECONDS = {
    "STOP": 0.0,
    "ENABLE": 0.0,
    "DISABLE": 0.0,
    "STAND": 1.2,
    "REST": 1.5,
    "FORWARD": 9999.0,
    "BACKWARD": 9999.0,
    "TURN_LEFT": 9999.0,
    "TURN_RIGHT": 9999.0,
    "WAVE": 3.0,
    "GREETING": 3.5,
    "CURIOUS": 2.5,
    "DANCE": 5.0,
    "IDLE": 9999.0,
}

GESTURE_TO_COMMAND = {
    "WAVING": "WAVE",
    "OPEN_PALM": "GREETING",
    "POINT_LEFT": "TURN_LEFT",
    "POINT_RIGHT": "TURN_RIGHT",
    "BOTH_HANDS_RAISED": "DANCE",
}

# ---------------------------------------------------------------------------
# Dashboard
# ---------------------------------------------------------------------------
WINDOW_TITLE = "Mimoru - Integrated Live Demonstration"
WINDOW_GEOMETRY = "1440x850"
VIDEO_WIDTH = 900
VIDEO_HEIGHT = 506
UI_REFRESH_MS = 33
EVENT_LOG_LINES = 120
