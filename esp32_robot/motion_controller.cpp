#include "motion_controller.h"

namespace {
constexpr uint8_t countFrames(const MotionFrame* begin,
                              const MotionFrame* end) {
  return static_cast<uint8_t>(end - begin);
}
}

MotionController::MotionController(ServoController& servos)
    : servos_(servos),
      motion_(RobotMotion::MOTION_DISABLED),
      frames_(nullptr),
      frameCount_(0),
      frameIndex_(0),
      loopSequence_(false),
      returnToStand_(false),
      frameActive_(false),
      frameStartedMs_(0) {}

void MotionController::begin() {
  motion_ = RobotMotion::MOTION_DISABLED;
  frames_ = nullptr;
  frameCount_ = 0;
  frameIndex_ = 0;
  loopSequence_ = false;
  returnToStand_ = false;
  frameActive_ = false;
}

bool MotionController::enable() {
  if (servos_.isEnabled()) {
    return true;
  }

  if (!servos_.enableAtPose(POSE_STAND)) {
    motion_ = RobotMotion::MOTION_DISABLED;
    return false;
  }

  motion_ = RobotMotion::STAND;
  frameActive_ = false;
  return true;
}

void MotionController::disable() {
  frames_ = nullptr;
  frameCount_ = 0;
  frameIndex_ = 0;
  frameActive_ = false;
  servos_.disableAll();
  motion_ = RobotMotion::MOTION_DISABLED;
}

void MotionController::emergencyStop() {
  frames_ = nullptr;
  frameCount_ = 0;
  frameIndex_ = 0;
  frameActive_ = false;
  loopSequence_ = false;
  returnToStand_ = false;
  if (servos_.isEnabled()) {
    servos_.holdCurrentPosition();
    motion_ = RobotMotion::STOPPED;
  } else {
    motion_ = RobotMotion::MOTION_DISABLED;
  }
  Serial.println("EMERGENCY STOP: sequence cancelled; current pose held.");
}

void MotionController::startStaticPose(RobotMotion motion,
                                       const LogicalPose& pose,
                                       uint16_t moveMs) {
  frames_ = nullptr;
  frameCount_ = 0;
  frameIndex_ = 0;
  frameActive_ = false;
  loopSequence_ = false;
  returnToStand_ = false;
  motion_ = motion;
  servos_.moveToPose(pose, moveMs);
}

void MotionController::startSequence(RobotMotion motion,
                                     const MotionFrame* frames,
                                     uint8_t frameCount,
                                     bool loopSequence,
                                     bool returnToStand) {
  frames_ = frames;
  frameCount_ = frameCount;
  frameIndex_ = 0;
  loopSequence_ = loopSequence;
  returnToStand_ = returnToStand;
  frameActive_ = false;
  motion_ = motion;
  startCurrentFrame();
}

void MotionController::startCurrentFrame() {
  if (frames_ == nullptr || frameIndex_ >= frameCount_) {
    finishSequence();
    return;
  }

  const MotionFrame& frame = frames_[frameIndex_];
  servos_.moveToPose(frame.pose, frame.moveMs);
  frameStartedMs_ = millis();
  frameActive_ = true;
}

void MotionController::finishSequence() {
  if (loopSequence_ && frameCount_ > 0) {
    frameIndex_ = 0;
    startCurrentFrame();
    return;
  }

  frames_ = nullptr;
  frameCount_ = 0;
  frameIndex_ = 0;
  frameActive_ = false;

  if (returnToStand_) {
    startStaticPose(RobotMotion::STAND, POSE_STAND, 500);
  }
}

bool MotionController::command(RobotMotion motion) {
  if (motion == RobotMotion::MOTION_DISABLED) {
    disable();
    return true;
  }

  if (motion == RobotMotion::STOPPED) {
    emergencyStop();
    return true;
  }

  if (!servos_.isEnabled()) {
    Serial.println("ERROR: Enter enable before requesting movement.");
    return false;
  }

  switch (motion) {
    case RobotMotion::STAND:
      startStaticPose(motion, POSE_STAND, 650);
      return true;
    case RobotMotion::LOWER:
      startStaticPose(motion, POSE_LOWER, 650);
      return true;
    case RobotMotion::RAISE:
      startStaticPose(motion, POSE_RAISE, 650);
      return true;
    case RobotMotion::REST:
      startStaticPose(motion, POSE_REST, 850);
      return true;
    case RobotMotion::WAVE:
      startSequence(motion, SEQUENCE_WAVE,
                    sizeof(SEQUENCE_WAVE) / sizeof(SEQUENCE_WAVE[0]), false,
                    true);
      return true;
    case RobotMotion::GREETING:
      startSequence(motion, SEQUENCE_GREETING,
                    sizeof(SEQUENCE_GREETING) / sizeof(SEQUENCE_GREETING[0]),
                    false, true);
      return true;
    case RobotMotion::CURIOUS:
      startSequence(motion, SEQUENCE_CURIOUS,
                    sizeof(SEQUENCE_CURIOUS) / sizeof(SEQUENCE_CURIOUS[0]),
                    false, true);
      return true;
    case RobotMotion::DANCE:
      startSequence(motion, SEQUENCE_DANCE,
                    sizeof(SEQUENCE_DANCE) / sizeof(SEQUENCE_DANCE[0]), false,
                    true);
      return true;
    case RobotMotion::IDLE:
      startSequence(motion, SEQUENCE_IDLE,
                    sizeof(SEQUENCE_IDLE) / sizeof(SEQUENCE_IDLE[0]), true,
                    false);
      return true;
    case RobotMotion::FORWARD:
      startSequence(motion, SEQUENCE_FORWARD,
                    sizeof(SEQUENCE_FORWARD) / sizeof(SEQUENCE_FORWARD[0]),
                    true, false);
      return true;
    case RobotMotion::BACKWARD:
      startSequence(motion, SEQUENCE_BACKWARD,
                    sizeof(SEQUENCE_BACKWARD) / sizeof(SEQUENCE_BACKWARD[0]),
                    true, false);
      return true;
    case RobotMotion::TURN_LEFT:
      startSequence(motion, SEQUENCE_TURN_LEFT,
                    sizeof(SEQUENCE_TURN_LEFT) /
                        sizeof(SEQUENCE_TURN_LEFT[0]),
                    true, false);
      return true;
    case RobotMotion::TURN_RIGHT:
      startSequence(motion, SEQUENCE_TURN_RIGHT,
                    sizeof(SEQUENCE_TURN_RIGHT) /
                        sizeof(SEQUENCE_TURN_RIGHT[0]),
                    true, false);
      return true;
    case RobotMotion::MOTION_DISABLED:
    case RobotMotion::STOPPED:
      break;
  }

  return false;
}

void MotionController::update() {
  servos_.update();

  if (!frameActive_ || frames_ == nullptr || frameIndex_ >= frameCount_) {
    return;
  }

  const MotionFrame& frame = frames_[frameIndex_];
  const uint32_t elapsed = millis() - frameStartedMs_;
  const uint32_t requiredTime =
      static_cast<uint32_t>(frame.moveMs) + frame.holdMs;

  if (elapsed < requiredTime || !servos_.motionComplete()) {
    return;
  }

  ++frameIndex_;
  if (frameIndex_ >= frameCount_) {
    finishSequence();
  } else {
    startCurrentFrame();
  }
}

RobotMotion MotionController::currentMotion() const {
  return motion_;
}

bool MotionController::isLoopingMotion() const {
  return loopSequence_;
}

const char* MotionController::currentMotionName() const {
  switch (motion_) {
    case RobotMotion::MOTION_DISABLED: return "DISABLED";
    case RobotMotion::STOPPED: return "STOPPED";
    case RobotMotion::STAND: return "STAND";
    case RobotMotion::LOWER: return "LOWER";
    case RobotMotion::RAISE: return "RAISE";
    case RobotMotion::REST: return "REST";
    case RobotMotion::WAVE: return "WAVE";
    case RobotMotion::GREETING: return "GREETING";
    case RobotMotion::CURIOUS: return "CURIOUS";
    case RobotMotion::DANCE: return "DANCE";
    case RobotMotion::IDLE: return "IDLE";
    case RobotMotion::FORWARD: return "FORWARD";
    case RobotMotion::BACKWARD: return "BACKWARD";
    case RobotMotion::TURN_LEFT: return "TURN_LEFT";
    case RobotMotion::TURN_RIGHT: return "TURN_RIGHT";
  }
  return "UNKNOWN";
}

void MotionController::printStatus(Stream& output) const {
  output.printf("Robot motion: %s\n", currentMotionName());
  output.printf("Sequence: %s\n", frameActive_ ? "active" : "inactive");
  output.printf("Looping: %s\n", loopSequence_ ? "yes" : "no");
  if (frameActive_) {
    output.printf("Frame: %u of %u\n", frameIndex_ + 1, frameCount_);
  }
  servos_.printStatus(output);
}
