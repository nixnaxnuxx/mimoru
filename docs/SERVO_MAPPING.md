# Physical Servo Mapping

The assembled robot no longer matches the original semantic leg labels used during early development. The current codebase has been updated so its labels and motion comments match the physical robot.

![Servo mapping](images/servo_mapping.svg)

## Source-of-truth mapping

| Array triplet | Physical leg | Hip | Knee | Foot |
|---:|---|---:|---:|---:|
| 1 | Rear right | 16 | 17 | 18 |
| 2 | Rear left | 4 | 13 | 14 |
| 3 | Front right | 19 | 21 | 22 |
| 4 | Front left | 23 | 27 | 32 |

## Forward

Leg order:

```text
front-right → rear-right → front-left → rear-left
```

The left-side hip direction was already physically correct. The right side is mechanically mirrored, so right-side hip travel is reversed in `motion_config.h`.

## Backward

Leg order:

```text
rear-left → front-left → rear-right → front-right
```

Again, the left-side direction is preserved and right-side hip travel is mirrored.

## Wave

Front-right leg:

```text
GPIO 21 knee + GPIO 22 foot → lift/fold
GPIO 19 hip → swing backward ↔ forward
```

This keeps the leg raised while the hip motion reads visually as a wave.

## After remapping

Always test with Mimoru supported:

1. Stand
2. Front-right wave
3. One forward cycle
4. One backward cycle
5. Turn left
6. Turn right

Stop if a servo binds, buzzes, hits a hard stop, or pulls the chassis unexpectedly.
