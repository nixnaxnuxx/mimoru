# Mimoru 🤖🌸

**A 3D-printed 12-DOF quadruped social companion that communicates social states through body motion rather than speech, screens, or facial expressions.**

<p align="center">
  <img src="docs/images/mimoru_robot.jpg" alt="Mimoru pink 3D-printed quadruped robot" width="720">
</p>

Mimoru perceives human gestures and short voice commands, selects a suitable behaviour using priority arbitration, and responds with expressive movements such as waving, lowering, swaying, approaching, retreating, turning, and dancing.

This repository contains the **Phase 7 integrated live-demonstration code** used for Mimoru's robot ESP32, ESP32-CAM, and Windows laptop control stack.

> **Core idea:** Mimoru can see and hear, but it communicates outward through its body.

---

## What is included

```text
mimoru/
├── esp32_robot/          # 12-servo motion + INMP441 audio + UDP safety
├── esp32_camera/         # ESP32-CAM HTTP/MJPEG video stream
├── laptop/               # MediaPipe + Vosk + dashboard + arbitration
├── docs/                 # setup, mapping, demo and troubleshooting guides
├── tests/                # non-hardware sanity tests
├── README.md
├── START_HERE.md
├── CHANGELOG.md
├── environment.yml
└── .gitignore
```

## System architecture

<p align="center">
  <img src="docs/images/architecture.svg" alt="Mimoru system architecture" width="1000">
</p>

- **Vision:** ESP32-CAM → HTTP/MJPEG → laptop → MediaPipe Gesture Recognizer + Pose Landmarker.
- **Audio:** INMP441 → robot ESP32 → 16 kHz PCM over UDP → laptop → Vosk offline speech recognition.
- **Behaviour selection:** priority-based command arbitration.
- **Robot control:** laptop → Wi-Fi/UDP → robot ESP32 → calibrated 12-servo pose/keyframe motion.
- **Safety:** emergency STOP, voice STOP, heartbeat supervision, communication-loss handling, and manual fallback.

## Current physical servo mapping

This mapping reflects the **current assembled robot** and is the source of truth for `servo_config.h` and `motion_config.h`.

<p align="center">
  <img src="docs/images/servo_mapping.svg" alt="Mimoru physical servo mapping" width="1000">
</p>

| Physical leg | Hip | Knee | Foot |
|---|---:|---:|---:|
| Rear right | GPIO 16 | GPIO 17 | GPIO 18 |
| Rear left | GPIO 4 | GPIO 13 | GPIO 14 |
| Front right | GPIO 19 | GPIO 21 | GPIO 22 |
| Front left | GPIO 23 | GPIO 27 | GPIO 32 |

### Latest motion correction

- **Forward:** the left side retains the previously correct direction; the right-side hip travel is mirrored so both right legs now move physically forward.
- **Backward:** the left side retains the previously correct direction; the right-side hip travel is mirrored so both right legs now move physically backward.
- **Wave:** the **front-right leg** lifts using GPIO **21 + 22**, then GPIO **19** swings backward ↔ forward while the leg stays raised.
- Turning, curious poses, and front-leg dance accents are remapped to the corrected physical leg positions.

## Interaction map

<p align="center">
  <img src="docs/images/interaction_map.svg" alt="Mimoru gesture and voice command map" width="1000">
</p>

### Gesture → command

| Detection | Command |
|---|---|
| Person first enters view | `WAVE` once, with cooldown |
| Waving | `WAVE` |
| Open palm | `GREETING` |
| Point left | `TURN_LEFT` |
| Point right | `TURN_RIGHT` |
| Both hands raised | `DANCE` |

### Voice vocabulary

Examples include:

`Mimoru forward` · `Mimoru backward` · `Mimoru left` · `Mimoru right` · `Mimoru stop` · `Mimoru wave` · `Mimoru greeting` · `Mimoru curious` · `Mimoru rest` · `Mimoru stand` · `Mimoru dance`

Voice recognition is **local/offline** using Vosk.

## Command priority

```text
Emergency STOP
    ↓
Voice STOP
    ↓
Manual dashboard / keyboard control
    ↓
Voice command
    ↓
Stable gesture command
    ↓
Automatic person-entry wave
    ↓
Idle behaviour
```

Higher-priority commands can interrupt lower-priority behaviour. The robot motion controller executes one motion sequence at a time.

---

# Quick start

For the shortest setup, see **[START_HERE.md](START_HERE.md)**.

## 1. Laptop environment — Windows + Anaconda Prompt

```bat
conda create -n mimoru-phase7 python=3.11 -y
conda activate mimoru-phase7
cd laptop
python -m pip install -r requirements.txt
python download_models.py
```

The model downloader installs:

- MediaPipe Gesture Recognizer model
- MediaPipe Pose Landmarker Lite model
- `vosk-model-small-en-us-0.15`

## 2. Configure laptop device addresses

Edit:

```text
laptop/config.py
```

Set the current ESP32-CAM and robot ESP32 addresses:

```python
ESP32_CAM_IP = "172.20.10.2"   # example only
ROBOT_IP = "172.20.10.4"       # example only
```

## 3. Configure robot Wi-Fi

Edit:

```text
esp32_robot/network_config.h
```

Replace:

```cpp
constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
```

**Wi-Fi credentials are intentionally not included in this public-repository package.**

Then edit `esp32_robot/audio_config.h` so `LAPTOP_IP_A/B/C/D` matches the laptop's IPv4 address shown by Windows `ipconfig`.

## 4. Upload robot ESP32 firmware

Open:

```text
esp32_robot/esp32_robot.ino
```

Recommended board configuration:

- Board: **ESP32 Dev Module / classic ESP32-WROOM DevKit**
- Arduino-ESP32 core: **3.x**
- Serial Monitor: **115200 baud**

Upload with Arduino IDE, then confirm startup messages before enabling the servos.

## 5. Upload ESP32-CAM firmware

Open:

```text
esp32_camera/esp32_camera.ino
```

Change the Wi-Fi placeholders near the top of the file, select the correct ESP32-CAM board, and upload.

The laptop expects the camera stream at:

```text
http://<ESP32-CAM-IP>:81/stream
```

## 6. Run Mimoru

From Anaconda Prompt:

```bat
conda activate mimoru-phase7
cd laptop
python mimoru_dashboard.py
```

### Manual fallback keys

| Key | Motion |
|---|---|
| `W` | Forward |
| `S` | Backward |
| `A` | Turn left |
| `D` | Turn right |
| `X` | Stop |
| `T` | Stand |
| `R` | Rest |
| `V` | Wave |
| `G` | Greeting |
| `U` | Curious |
| `C` | Dance |
| `I` | Idle |
| `Esc` / `Space` | Emergency stop |

> The servo outputs start disabled. Use **ENABLE SERVOS** only after Mimoru is supported safely and the power system has been checked.

---

## Optional non-hardware sanity test

From the repository root:

```bat
python tests\test_phase7.py
```

This checks command mapping, packet parsing, command protocol, and arbitration without requiring the robot hardware.

## Hardware summary

- 1 × classic ESP32 robot controller
- 1 × ESP32-CAM
- 1 × INMP441 digital I²S microphone
- 12 × servo motors, 3 per leg
- external regulated high-current servo supply
- battery-powered operation
- Windows laptop for perception, speech recognition, arbitration, and demo UI
- shared Wi-Fi network

### INMP441 wiring

| INMP441 | Robot ESP32 |
|---|---:|
| BCLK / SCK | GPIO 26 |
| WS / LRCLK | GPIO 25 |
| SD | GPIO 33 |
| L/R | GND for left channel |
| GND | GND |
| VDD | appropriate 3.3 V supply |

The ESP32 ground and servo-power ground must be common, while the servos use a separate appropriately rated supply.

## Motion vocabulary

| Motion | Intended social meaning |
|---|---|
| Wave | Greeting / acknowledgement |
| Lower | Calm greeting |
| Curious sway | Curiosity / attention |
| Step forward | Engagement / approach |
| Step backward | Giving space / retreat |
| Dance | Playfulness |
| Idle stillness | Calm waiting |

These are **intended social states**; consistent human interpretation is an HRI evaluation question rather than an assumed result.

## Safety notes

1. Test new motion values with the robot **supported above the floor**.
2. Do not power twelve servos from the ESP32 regulator.
3. Keep a physical power-disconnect / emergency shutdown available during testing.
4. Check for joint binding, servo buzzing, excessive heating, or mechanical collisions.
5. Verify `STAND`, `WAVE`, `FORWARD`, `BACKWARD`, `TURN_LEFT`, and `TURN_RIGHT` individually after any servo remapping.
6. Do not commit real Wi-Fi passwords, API keys, or other credentials to the repository.

## Documentation

- [Windows + Conda setup](docs/SETUP_WINDOWS_CONDA.md)
- [Physical servo mapping](docs/SERVO_MAPPING.md)
- [Live demo guide](docs/DEMO_GUIDE.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [Publishing to GitHub](PUBLISH_TO_GITHUB.md)

## Project context

Mimoru was developed as a 3D-printed non-humanoid quadruped social companion for embodied interaction and STEM engagement. The project explores how much social meaning can be communicated through timing, posture, gait, limb gestures, and stillness without relying on a face, display, or spoken output.

**IEEE RO-MAN 2026 Robot Design Competition · Kitakyushu, Japan**

## References

1. Lugaresi, C. et al. *MediaPipe: A Framework for Building Perception Pipelines.* arXiv:1906.08172, 2019.
2. Vosk Speech Recognition Toolkit — offline speech recognition framework and model documentation.

## Repository

Target repository: **https://github.com/nixnaxnuxx/mimoru**

## Author

**Fatin Amanina Azis**  
School of Digital Science · Universiti Brunei Darussalam

---

### Current repository status

This package is prepared as a clean public-repository snapshot. Hardware-specific motion still needs to be verified on the physical robot after the latest leg-mapping correction.
