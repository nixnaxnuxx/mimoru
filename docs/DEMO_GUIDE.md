# Live Demo Guide

A compact 3–5 minute sequence for showing Mimoru reliably.

## Before the audience arrives

- Robot ESP32 connected to Wi-Fi
- ESP32-CAM stream visible
- Laptop dashboard running
- Vosk and MediaPipe models loaded
- External servo power stable
- Robot starts supported or in a safe stand
- Manual emergency stop/power disconnect accessible

## Suggested sequence

1. **Enable servos** and show the neutral stand.
2. Walk into the camera view → Mimoru performs its automatic greeting/wave.
3. Wave → Mimoru waves back.
4. Point left or right → Mimoru turns.
5. Say **“Mimoru forward.”** → Mimoru walks forward.
6. Say **“Mimoru stop.”** → immediate stop.
7. Say **“Mimoru backward.”** → Mimoru walks backward.
8. Say **“Mimoru dance.”** → short expressive routine.
9. Demonstrate the emergency stop / manual fallback.

## What to explain while demonstrating

```text
Human cue
→ sensing
→ MediaPipe / Vosk
→ priority arbitration
→ Wi-Fi / UDP
→ robot ESP32
→ 12 calibrated servos
→ body motion
```

Mimoru may use vision and voice as input, but its outward social communication is physical movement rather than speech or a screen.
