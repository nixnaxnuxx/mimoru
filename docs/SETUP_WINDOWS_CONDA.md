# Windows + Conda Setup

Mimoru's laptop stack is intended to be easy to reproduce from **Anaconda Prompt**.

## 1. Create environment

```bat
conda create -n mimoru-phase7 python=3.11 -y
conda activate mimoru-phase7
```

## 2. Install Python requirements

From the repository root:

```bat
cd laptop
python -m pip install -r requirements.txt
```

The main dependencies are NumPy, OpenCV, MediaPipe, Requests, Pillow, and Vosk.

## 3. Download local models

```bat
python download_models.py
```

Expected model directory:

```text
laptop/models/
├── gesture_recognizer.task
├── pose_landmarker_lite.task
└── vosk-model-small-en-us-0.15/
```

`models/` is ignored by Git because the model files are large and can be downloaded reproducibly.

## 4. Configure IP addresses

Use:

```bat
ipconfig
```

Then edit `config.py` for the ESP32-CAM and robot IPs. Edit `../esp32_robot/audio_config.h` so the robot ESP32 sends audio to the same laptop IPv4 address.

## 5. Launch

```bat
python mimoru_dashboard.py
```

If Python reports `ModuleNotFoundError` for a Mimoru module such as `arbiter` or `audio_protocol`, confirm that you are running from the `laptop` folder and that all source files from this repository are present together.
