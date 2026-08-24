#pragma once

#include <Arduino.h>

// Mimoru Phase 2 assumes a classic ESP32-WROOM / ESP32 DevKit V1.
// It has 16 LEDC channels, enough for 12 direct servo PWM outputs.
// Servo positive wires MUST use a separate regulated high-current supply.
// The ESP32 ground and servo-supply ground MUST be connected together.

constexpr uint8_t SERVO_COUNT = 12;
constexpr uint16_t SERVO_PWM_FREQUENCY_HZ = 50;
constexpr uint8_t SERVO_PWM_RESOLUTION_BITS = 16;
constexpr uint32_t SERVO_PWM_PERIOD_US = 20000;

constexpr uint16_t HARD_MIN_PULSE_US = 800;
constexpr uint16_t HARD_MAX_PULSE_US = 2200;

// Joint indices are shared by all pose definitions.
enum JointIndex : uint8_t {
  REAR_RIGHT_HIP = 0,
  REAR_RIGHT_KNEE,
  REAR_RIGHT_FOOT,
  REAR_LEFT_HIP,
  REAR_LEFT_KNEE,
  REAR_LEFT_FOOT,
  FRONT_RIGHT_HIP,
  FRONT_RIGHT_KNEE,
  FRONT_RIGHT_FOOT,
  FRONT_LEFT_HIP,
  FRONT_LEFT_KNEE,
  FRONT_LEFT_FOOT
};

struct ServoConfig {
  const char* name;
  uint8_t pin;
  uint16_t minPulseUs;
  uint16_t centerPulseUs;
  uint16_t maxPulseUs;
  bool reversed;
  int8_t logicalMinDeg;
  int8_t logicalMaxDeg;
};

// IMPORTANT: Replace pulse limits, centres, and reversed flags with the values
// established in Phase 1. The values below are conservative starting values,
// not verified values for Mimoru's assembled mechanism.
//
// Logical degree offsets are converted through each servo's calibrated pulse range.
// Knee/foot signs are used consistently by motion_config.h. The current assembled
// robot has mirrored hip mechanics: LEFT physical-forward uses positive hip values,
// while RIGHT physical-forward uses negative hip values. motion_config.h handles
// that side-specific hip direction explicitly.
//
// Keep the verified reversed flags below unless you recalibrate the physical robot.
constexpr ServoConfig SERVO_CONFIGS[SERVO_COUNT] = {
    // REAR RIGHT — GPIO 16, 17, 18
    {"rear_right_hip",    16, 1000, 1500, 2000, true,  -35, 35},
    {"rear_right_knee",   17, 1000, 1700, 2000, true,  -35, 35},
    {"rear_right_foot",   18, 1000, 1500, 2000, false, -35, 35},

    // REAR LEFT — GPIO 4, 13, 14
    {"rear_left_hip",      4, 1000, 1500, 1850, true,  -35, 35},
    {"rear_left_knee",    13, 1000, 1250, 2000, true,  -35, 35},
    {"rear_left_foot",    14, 1000, 1500, 2000, false, -35, 35},

    // FRONT RIGHT — GPIO 19, 21, 22
    {"front_right_hip",   19, 1000, 1500, 1900, true,  -35, 35},
    {"front_right_knee",  21, 1000, 1500, 2000, false, -35, 35},
    {"front_right_foot",  22, 1000, 1500, 2000, true,  -35, 35},

    // FRONT LEFT — GPIO 23, 27, 32
    {"front_left_hip",    23, 1000, 1500, 2000, true,  -35, 35},
    {"front_left_knee",   27, 1000, 1500, 2000, true,  -35, 35},
    {"front_left_foot",   32, 1000, 1500, 2000, false, -35, 35},
};

// GPIO25, GPIO26 and GPIO33 are reserved for the INMP441 I2S interface.
