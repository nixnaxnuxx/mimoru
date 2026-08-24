#include "servo_controller.h"

#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#else
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

ServoController::ServoController() : enabled_(false) {
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    state_[i] = {false,
                 SERVO_CONFIGS[i].centerPulseUs,
                 SERVO_CONFIGS[i].centerPulseUs,
                 SERVO_CONFIGS[i].centerPulseUs,
                 0,
                 0};
  }
}

void ServoController::beginSafe() {
  enabled_ = false;
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    pinMode(SERVO_CONFIGS[i].pin, INPUT);
    state_[i].attached = false;
    state_[i].startPulseUs = SERVO_CONFIGS[i].centerPulseUs;
    state_[i].currentPulseUs = SERVO_CONFIGS[i].centerPulseUs;
    state_[i].targetPulseUs = SERVO_CONFIGS[i].centerPulseUs;
    state_[i].moveStartMs = 0;
    state_[i].moveDurationMs = 0;
  }
}

bool ServoController::attachOutput(uint8_t index) {
  if (state_[index].attached) {
    return true;
  }

  const uint8_t pin = SERVO_CONFIGS[index].pin;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (!ledcAttach(pin, SERVO_PWM_FREQUENCY_HZ, SERVO_PWM_RESOLUTION_BITS)) {
    Serial.printf("ERROR: LEDC attach failed for %s on GPIO %u.\n",
                  SERVO_CONFIGS[index].name, pin);
    return false;
  }
#else
  const uint8_t channel = index;
  if (ledcSetup(channel, SERVO_PWM_FREQUENCY_HZ,
                SERVO_PWM_RESOLUTION_BITS) == 0) {
    Serial.printf("ERROR: LEDC setup failed for channel %u.\n", channel);
    return false;
  }
  ledcAttachPin(pin, channel);
#endif

  state_[index].attached = true;
  return true;
}

void ServoController::detachOutput(uint8_t index) {
  if (!state_[index].attached) {
    return;
  }

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcDetach(SERVO_CONFIGS[index].pin);
#else
  ledcDetachPin(SERVO_CONFIGS[index].pin);
#endif

  pinMode(SERVO_CONFIGS[index].pin, INPUT);
  state_[index].attached = false;
}

bool ServoController::enableAtPose(const LogicalPose& pose) {
  // Position the robot manually in a supported stance and keep servo power off
  // before issuing ENABLE. The first PWM pulse can still cause movement.
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    const uint16_t pulse = logicalDegreeToPulse(i, pose.degree[i]);
    state_[i].startPulseUs = pulse;
    state_[i].currentPulseUs = pulse;
    state_[i].targetPulseUs = pulse;
    state_[i].moveStartMs = millis();
    state_[i].moveDurationMs = 0;

    if (!attachOutput(i)) {
      disableAll();
      return false;
    }
    writePulse(i, pulse);
  }

  enabled_ = true;
  return true;
}

void ServoController::disableAll() {
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    detachOutput(i);
  }
  enabled_ = false;
}

bool ServoController::isEnabled() const {
  return enabled_;
}

uint16_t ServoController::clampPulse(uint8_t index, int32_t pulseUs) const {
  const ServoConfig& cfg = SERVO_CONFIGS[index];
  const int32_t safeMin = (HARD_MIN_PULSE_US > cfg.minPulseUs)
                              ? HARD_MIN_PULSE_US
                              : cfg.minPulseUs;
  const int32_t safeMax = (HARD_MAX_PULSE_US < cfg.maxPulseUs)
                              ? HARD_MAX_PULSE_US
                              : cfg.maxPulseUs;
  return static_cast<uint16_t>(constrain(pulseUs, safeMin, safeMax));
}

uint32_t ServoController::pulseUsToDuty(uint16_t pulseUs) const {
  const uint32_t maximumDuty = (1UL << SERVO_PWM_RESOLUTION_BITS) - 1UL;
  return static_cast<uint32_t>(
      (static_cast<uint64_t>(pulseUs) * maximumDuty) / SERVO_PWM_PERIOD_US);
}

void ServoController::writePulse(uint8_t index, uint16_t pulseUs) {
  if (!state_[index].attached) {
    return;
  }

  const uint32_t duty = pulseUsToDuty(pulseUs);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(SERVO_CONFIGS[index].pin, duty);
#else
  ledcWrite(index, duty);
#endif
}

uint16_t ServoController::logicalDegreeToPulse(uint8_t index,
                                               int8_t requestedDegree) const {
  const ServoConfig& cfg = SERVO_CONFIGS[index];
  int16_t degree = constrain(static_cast<int16_t>(requestedDegree),
                             static_cast<int16_t>(cfg.logicalMinDeg),
                             static_cast<int16_t>(cfg.logicalMaxDeg));

  if (cfg.reversed) {
    degree = -degree;
  }

  int32_t pulse = cfg.centerPulseUs;
  if (degree >= 0) {
    const int16_t positiveRange =
        (cfg.logicalMaxDeg > 1) ? cfg.logicalMaxDeg : 1;
    pulse = cfg.centerPulseUs +
            (static_cast<int32_t>(degree) *
             (cfg.maxPulseUs - cfg.centerPulseUs)) /
                positiveRange;
  } else {
    const int16_t negativeRange =
        (-cfg.logicalMinDeg > 1) ? -cfg.logicalMinDeg : 1;
    pulse = cfg.centerPulseUs -
            (static_cast<int32_t>(-degree) *
             (cfg.centerPulseUs - cfg.minPulseUs)) /
                negativeRange;
  }

  return clampPulse(index, pulse);
}

int8_t ServoController::pulseToLogicalDegree(uint8_t index,
                                              uint16_t pulseUs) const {
  const ServoConfig& cfg = SERVO_CONFIGS[index];
  int32_t degree = 0;

  if (pulseUs >= cfg.centerPulseUs) {
    const uint16_t positivePulseRange = cfg.maxPulseUs - cfg.centerPulseUs;
    const uint16_t pulseRange =
        (positivePulseRange > 1) ? positivePulseRange : 1;
    degree = (static_cast<int32_t>(pulseUs - cfg.centerPulseUs) *
              cfg.logicalMaxDeg) /
             pulseRange;
  } else {
    const uint16_t negativePulseRange = cfg.centerPulseUs - cfg.minPulseUs;
    const uint16_t pulseRange =
        (negativePulseRange > 1) ? negativePulseRange : 1;
    degree = -(static_cast<int32_t>(cfg.centerPulseUs - pulseUs) *
               (-cfg.logicalMinDeg)) /
             pulseRange;
  }

  if (cfg.reversed) {
    degree = -degree;
  }

  return static_cast<int8_t>(constrain(degree, -127L, 127L));
}

void ServoController::moveToPose(const LogicalPose& pose,
                                 uint16_t durationMs) {
  if (!enabled_) {
    Serial.println("ERROR: Servo outputs are disabled. Enter enable first.");
    return;
  }

  update();
  const uint32_t now = millis();
  const uint16_t safeDuration = (durationMs > 20) ? durationMs : 20;

  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    state_[i].startPulseUs = state_[i].currentPulseUs;
    state_[i].targetPulseUs = logicalDegreeToPulse(i, pose.degree[i]);
    state_[i].moveStartMs = now;
    state_[i].moveDurationMs = safeDuration;
  }
}

void ServoController::holdCurrentPosition() {
  update();
  const uint32_t now = millis();
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    state_[i].startPulseUs = state_[i].currentPulseUs;
    state_[i].targetPulseUs = state_[i].currentPulseUs;
    state_[i].moveStartMs = now;
    state_[i].moveDurationMs = 0;
    writePulse(i, state_[i].currentPulseUs);
  }
}

void ServoController::update() {
  if (!enabled_) {
    return;
  }

  const uint32_t now = millis();
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    ServoRuntime& servo = state_[i];

    if (servo.moveDurationMs == 0 ||
        servo.currentPulseUs == servo.targetPulseUs) {
      continue;
    }

    const uint32_t elapsed = now - servo.moveStartMs;
    if (elapsed >= servo.moveDurationMs) {
      servo.currentPulseUs = servo.targetPulseUs;
      servo.moveDurationMs = 0;
      writePulse(i, servo.currentPulseUs);
      continue;
    }

    // Smoothstep interpolation: 3t^2 - 2t^3, represented in 0..10000.
    const uint32_t t = (elapsed * 10000UL) / servo.moveDurationMs;
    const uint64_t t2 = static_cast<uint64_t>(t) * t;
    const uint64_t t3 = t2 * t;
    const int32_t smooth = static_cast<int32_t>(
        (3ULL * t2) / 10000ULL - (2ULL * t3) / 100000000ULL);

    const int32_t delta = static_cast<int32_t>(servo.targetPulseUs) -
                          static_cast<int32_t>(servo.startPulseUs);
    servo.currentPulseUs = clampPulse(
        i, static_cast<int32_t>(servo.startPulseUs) +
               (delta * smooth) / 10000L);
    writePulse(i, servo.currentPulseUs);
  }
}

bool ServoController::motionComplete() const {
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    if (state_[i].currentPulseUs != state_[i].targetPulseUs) {
      return false;
    }
  }
  return true;
}

int8_t ServoController::currentLogicalDegree(uint8_t index) const {
  if (index >= SERVO_COUNT) {
    return 0;
  }
  return pulseToLogicalDegree(index, state_[index].currentPulseUs);
}

uint16_t ServoController::currentPulseUs(uint8_t index) const {
  if (index >= SERVO_COUNT) {
    return 0;
  }
  return state_[index].currentPulseUs;
}

void ServoController::printStatus(Stream& output) const {
  output.printf("Servo outputs: %s\n", enabled_ ? "ENABLED" : "DISABLED");
  output.println("ID | joint                  | GPIO | logical | pulse_us");
  for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
    output.printf("%2u | %-22s | %4u | %7d | %8u\n", i,
                  SERVO_CONFIGS[i].name, SERVO_CONFIGS[i].pin,
                  currentLogicalDegree(i), state_[i].currentPulseUs);
  }
}
