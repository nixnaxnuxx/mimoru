# Start Here — Mimoru Phase 7

This is the shortest path from a fresh checkout to the live Mimoru dashboard.

## A. Before powering the servos

Confirm the physical mapping:

| Leg | Hip | Knee | Foot |
|---|---:|---:|---:|
| Rear right | 16 | 17 | 18 |
| Rear left | 4 | 13 | 14 |
| Front right | 19 | 21 | 22 |
| Front left | 23 | 27 | 32 |

The current wave uses **front right**: GPIO 21 + 22 lift; GPIO 19 swings.

## B. Laptop — Anaconda Prompt

```bat
conda create -n mimoru-phase7 python=3.11 -y
conda activate mimoru-phase7
cd laptop
python -m pip install -r requirements.txt
python download_models.py
```

Edit `laptop/config.py` and set the current camera and robot IP addresses.

## C. Robot ESP32

1. Edit `esp32_robot/network_config.h` and enter your Wi-Fi SSID/password.
2. Run `ipconfig` on the laptop.
3. Put the laptop IPv4 address into `esp32_robot/audio_config.h`.
4. Open `esp32_robot/esp32_robot.ino` in Arduino IDE.
5. Select a classic ESP32 Dev Module and Arduino-ESP32 3.x.
6. Upload and open Serial Monitor at 115200.
7. Keep Mimoru supported while testing motions.

## D. ESP32-CAM

1. Edit Wi-Fi credentials near the top of `esp32_camera/esp32_camera.ino`.
2. Upload it to the ESP32-CAM.
3. Note the IP address from Serial Monitor.
4. Verify `http://<camera-ip>:81/stream` in a browser.

## E. Run dashboard

```bat
conda activate mimoru-phase7
cd laptop
python mimoru_dashboard.py
```

Test in this order:

```text
ENABLE SERVOS
→ STAND
→ WAVE
→ FORWARD
→ STOP
→ BACKWARD
→ STOP
→ TURN LEFT
→ TURN RIGHT
→ DISABLE SERVOS
```

If a leg moves opposite to the expected physical direction, stop immediately and tune the logical motion values rather than repeatedly forcing the joint.
