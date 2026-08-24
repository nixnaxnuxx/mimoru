# Changelog

## 2026-08-24 — GitHub-ready Phase 7 snapshot

- Corrected physical leg mapping throughout repository documentation.
- Corrected `servo_config.h` semantic names to match the assembled robot:
  - rear right = 16/17/18
  - rear left = 4/13/14
  - front right = 19/21/22
  - front left = 23/27/32
- Restored/corrected forward and backward crawl behaviour with mirrored right-side hip travel.
- Front-right wave now lifts GPIO 21/22 and swings GPIO 19 backward/forward.
- Remapped turn, curious, and dance front-leg accents to the corrected physical mapping.
- Included responsive laptop dashboard, direct `greeting` / `curious` / `rest` voice support, local command arbitration, and missing project modules.
- Added MediaPipe/Vosk model downloader and reproducible Conda setup.
- Added clean README diagrams and live-demo documentation.
- Removed real Wi-Fi credentials from the public package.
