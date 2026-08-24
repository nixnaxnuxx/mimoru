#pragma once

#include <Arduino.h>
#include "servo_config.h"

struct LogicalPose {
  int8_t degree[SERVO_COUNT];
};

class ServoController {
 public:
  ServoController();

  void beginSafe();
  bool enableAtPose(const LogicalPose& pose);
  void disableAll();
  bool isEnabled() const;

  void moveToPose(const LogicalPose& pose, uint16_t durationMs);
  void holdCurrentPosition();
  void update();
  bool motionComplete() const;

  int8_t currentLogicalDegree(uint8_t index) const;
  uint16_t currentPulseUs(uint8_t index) const;
  void printStatus(Stream& output) const;

 private:
  struct ServoRuntime {
    bool attached;
    uint16_t startPulseUs;
    uint16_t currentPulseUs;
    uint16_t targetPulseUs;
    uint32_t moveStartMs;
    uint16_t moveDurationMs;
  };

  ServoRuntime state_[SERVO_COUNT];
  bool enabled_;

  bool attachOutput(uint8_t index);
  void detachOutput(uint8_t index);
  void writePulse(uint8_t index, uint16_t pulseUs);
  uint16_t logicalDegreeToPulse(uint8_t index, int8_t degree) const;
  int8_t pulseToLogicalDegree(uint8_t index, uint16_t pulseUs) const;
  uint16_t clampPulse(uint8_t index, int32_t pulseUs) const;
  uint32_t pulseUsToDuty(uint16_t pulseUs) const;
};
