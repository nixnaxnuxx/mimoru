# Troubleshooting

## `ModuleNotFoundError: arbiter` or `audio_protocol`

Run the dashboard from the repository's `laptop` directory:

```bat
cd laptop
python mimoru_dashboard.py
```

Do not `pip install arbiter` or `pip install audio_protocol`; both are project source files included here.

## MediaPipe / Vosk model missing

```bat
cd laptop
python download_models.py
```

## Camera does not connect

1. Check ESP32-CAM Serial Monitor for its IP.
2. Open `http://<camera-ip>:81/stream` in a browser.
3. Update `ESP32_CAM_IP` in `laptop/config.py`.
4. Confirm laptop and camera are on the same Wi-Fi network.

## Robot status remains disconnected

1. Check robot ESP32 Serial Monitor for its IP.
2. Update `ROBOT_IP` in `laptop/config.py`.
3. Verify UDP port 50010 is unchanged on both sides.
4. Check local firewall rules if required.

## Microphone shows disconnected

1. Confirm INMP441 wiring: BCLK 26, WS 25, SD 33.
2. Check `esp32_robot/audio_config.h` contains the laptop's current IPv4 address.
3. Confirm audio destination port 50020 matches `laptop/config.py`.

## Forward/backward direction looks wrong

Use `docs/SERVO_MAPPING.md` as the source of truth. The current physical mapping is RR 16/17/18, RL 4/13/14, FR 19/21/22, FL 23/27/32. Do not revert to the older semantic labels.

## Wave uses the wrong leg

The correct wave leg is front right: GPIO 19/21/22. `motion_config.h` should lift the third triplet and swing its hip.

## Dashboard is cut off

The current `mimoru_dashboard.py` automatically scales for smaller displays and keeps ENABLE/DISABLE controls accessible. If Windows display scaling is unusually high, reduce system scaling temporarily or maximize the window.
