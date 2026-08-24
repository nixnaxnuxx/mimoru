#pragma once

#include <Arduino.h>
#include "motion_config.h"
#include "servo_controller.h"

enum class RobotMotion : uint8_t {
  MOTION_DISABLED,
  STOPPED,
  STAND,
  LOWER,
  RAISE,
  REST,
  WAVE,
  GREETING,
  CURIOUS,
  DANCE,
  IDLE,
  FORWARD,
  BACKWARD,
  TURN_LEFT,
  TURN_RIGHT
};

class MotionController {
 public:
  explicit MotionController(ServoController& servos);

  void begin();
  void update();
  bool enable();
  void disable();
  void emergencyStop();

  bool command(RobotMotion motion);
  RobotMotion currentMotion() const;
  bool isLoopingMotion() const;
  const char* currentMotionName() const;
  void printStatus(Stream& output) const;

 private:
  ServoController& servos_;
  RobotMotion motion_;
  const MotionFrame* frames_;
  uint8_t frameCount_;
  uint8_t frameIndex_;
  bool loopSequence_;
  bool returnToStand_;
  bool frameActive_;
  uint32_t frameStartedMs_;

  void startStaticPose(RobotMotion motion, const LogicalPose& pose,
                       uint16_t moveMs);
  void startSequence(RobotMotion motion, const MotionFrame* frames,
                     uint8_t frameCount, bool loopSequence,
                     bool returnToStand);
  void startCurrentFrame();
  void finishSequence();
};
