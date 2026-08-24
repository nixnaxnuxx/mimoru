#pragma once

#include "servo_controller.h"

// Mimoru motion tuning file.
// All values are logical degree offsets from each servo's calibrated centre.
// Joint values are logical offsets from each calibrated centre.
//   Knee positive: leg bends/lifts toward the body.
//   Foot positive: foot/tibia extends downward/outward.
//   Hip direction is assembly-dependent here: LEFT physical-forward is positive,
//   RIGHT physical-forward is negative. This is handled explicitly below.
//
// IMPORTANT:
// - Physical triplet order is RR, RL, FR, FL (see GPIO mapping below).
// - Forward order:  front-right -> rear-right -> front-left -> rear-left.
// - Backward order: rear-left -> front-left -> rear-right -> front-right.
// - Wave uses the FRONT-RIGHT leg: GPIO19 hip, GPIO21 knee, GPIO22 foot.
// - Right-side hip travel is mirrored relative to the already-correct left side.
// - Turn-left/right are remapped to the corrected physical leg positions.
// - After all four feet are re-positioned, a planted-foot body sweep creates
//   actual translation instead of only moving the body in place.
// - LOWER/RAISE use smaller, symmetric knee-foot changes to reduce body slant.
// - Start tests with Mimoru supported above the floor. Reduce amplitudes if a
//   joint binds, buzzes, or moves opposite the documented logical direction.

struct MotionFrame {
  LogicalPose pose;
  uint16_t moveMs;
  uint16_t holdMs;
};

#define POSE_VALUES(...) LogicalPose{{__VA_ARGS__}}

// ---------------------------------------------------------------------------
// Balanced static poses
// ---------------------------------------------------------------------------

constexpr LogicalPose POSE_STAND = POSE_VALUES(
    0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0);

// Lower all four corners together. The smaller amplitude is intentional:
// larger knee/foot offsets were more likely to exaggerate calibration mismatch.
constexpr LogicalPose POSE_LOWER = POSE_VALUES(
    0, 10, -6,   0, 10, -6,   0, 10, -6,   0, 10, -6);

// Raise all four corners together without changing hip fore/aft position.
constexpr LogicalPose POSE_RAISE = POSE_VALUES(
    0, -6, 6,   0, -6, 6,   0, -6, 6,   0, -6, 6);

// Deeper but still symmetric resting crouch.
constexpr LogicalPose POSE_REST = POSE_VALUES(
    0, 16, -10,   0, 16, -10,   0, 16, -10,   0, 16, -10);

// ---------------------------------------------------------------------------
// Expressive poses
// ---------------------------------------------------------------------------
// IMPORTANT PHYSICAL LEG ORDER IN LogicalPose / SERVO_CONFIGS:
//   triplet 1 = REAR-RIGHT  = GPIO 16,17,18
//   triplet 2 = REAR-LEFT   = GPIO 4,13,14
//   triplet 3 = FRONT-RIGHT = GPIO 19,21,22
//   triplet 4 = FRONT-LEFT  = GPIO 23,27,32
//
// The right-side hips are mechanically mirrored relative to the left side.
// For locomotion in this motion file:
//   LEFT  physical-forward  = positive hip angle
//   RIGHT physical-forward  = negative hip angle
// This preserves the already-correct left-side motion while correcting the
// right-side forward/backward direction.

// Curiosity: whole-body alternating hip twist, remapped to the actual legs.
constexpr LogicalPose POSE_CURIOUS_LEFT = POSE_VALUES(
    -2, 1, 0,    4, 1, 0,   -4, 1, 0,    6, 1, 0);  // RR, RL, FR, FL
constexpr LogicalPose POSE_CURIOUS_RIGHT = POSE_VALUES(
     4, 1, 0,   -2, 1, 0,    6, 1, 0,   -4, 1, 0);  // RR, RL, FR, FL

// FRONT-RIGHT WAVE = GPIO 19 / 21 / 22.
// GPIO21 (knee) and GPIO22 (foot) lift/fold the leg first.
// GPIO19 (hip) then swings backward/forward while 21 and 22 stay lifted.
constexpr LogicalPose POSE_WAVE_LIFT = POSE_VALUES(
     0, -2, 3,    0, -2, 3,    0, 22, -26,    0, -2, 3);
constexpr LogicalPose POSE_WAVE_OUT = POSE_VALUES(
     0, -2, 3,    0, -2, 3,  -22, 22, -26,    0, -2, 3);
constexpr LogicalPose POSE_WAVE_IN = POSE_VALUES(
     0, -2, 3,    0, -2, 3,   18, 22, -26,    0, -2, 3);

// Brazilian dance-inspired poses, remapped to the actual RR, RL, FR, FL order.
constexpr LogicalPose POSE_DANCE_BOUNCE_LOW = POSE_VALUES(
     0, 8, -5,    0, 8, -5,    0, 8, -5,    0, 8, -5);
constexpr LogicalPose POSE_DANCE_BOUNCE_HIGH = POSE_VALUES(
     0, -3, 3,    0, -3, 3,    0, -3, 3,    0, -3, 3);

constexpr LogicalPose POSE_DANCE_TWIST_LEFT = POSE_VALUES(
    -7, 1, 1,    7, 1, 1,   -9, 1, 1,    9, 1, 1);
constexpr LogicalPose POSE_DANCE_TWIST_RIGHT = POSE_VALUES(
     7, 1, 1,   -7, 1, 1,    9, 1, 1,   -9, 1, 1);

// Front-right accent is the THIRD triplet: GPIO 19,21,22.
constexpr LogicalPose POSE_DANCE_FR_LIFT = POSE_VALUES(
     0, -1, 2,    0, -1, 2,   -8, 17, -11,    0, -1, 2);
constexpr LogicalPose POSE_DANCE_FR_TAP = POSE_VALUES(
     0, -1, 2,    0, -1, 2,  -14, 5, -1,      0, -1, 2);

// Front-left accent is the FOURTH triplet: GPIO 23,27,32.
constexpr LogicalPose POSE_DANCE_FL_LIFT = POSE_VALUES(
     0, -1, 2,    0, -1, 2,    0, -1, 2,      8, 17, -11);
constexpr LogicalPose POSE_DANCE_FL_TAP = POSE_VALUES(
     0, -1, 2,    0, -1, 2,    0, -1, 2,     14, 5, -1);

// ---------------------------------------------------------------------------
// Forward crawl gait
// Actual leg order in the array: RR, RL, FR, FL.
// Sequence order remains: FRONT-RIGHT -> REAR-RIGHT -> FRONT-LEFT -> REAR-LEFT.
//
// Left side already moved correctly, so its hip travel is unchanged:
//   left forward step:  -10 -> +16
// Right side is mirrored so its forward travel is reversed:
//   right forward step: +10 -> -16
// ---------------------------------------------------------------------------

constexpr LogicalPose POSE_FWD_READY = POSE_VALUES(
     10, 2, 2,   -10, 2, 2,    10, 2, 2,   -10, 2, 2);  // RR, RL, FR, FL

// 1) FRONT-RIGHT forward (GPIO 19,21,22).
constexpr LogicalPose POSE_FWD_FR_LIFT = POSE_VALUES(
     10, 2, 2,   -10, 2, 2,    10, 18, -12,  -10, 2, 2);
constexpr LogicalPose POSE_FWD_FR_SWING = POSE_VALUES(
     10, 2, 2,   -10, 2, 2,   -16, 18, -12,  -10, 2, 2);
constexpr LogicalPose POSE_FWD_FR_PLANT = POSE_VALUES(
     10, 2, 2,   -10, 2, 2,   -16, 2, 2,     -10, 2, 2);

// 2) REAR-RIGHT forward (GPIO 16,17,18).
constexpr LogicalPose POSE_FWD_RR_LIFT = POSE_VALUES(
     10, 18, -12,  -10, 2, 2,   -16, 2, 2,    -10, 2, 2);
constexpr LogicalPose POSE_FWD_RR_SWING = POSE_VALUES(
    -16, 18, -12,  -10, 2, 2,   -16, 2, 2,    -10, 2, 2);
constexpr LogicalPose POSE_FWD_RR_PLANT = POSE_VALUES(
    -16, 2, 2,     -10, 2, 2,   -16, 2, 2,    -10, 2, 2);

// 3) FRONT-LEFT forward (GPIO 23,27,32).
constexpr LogicalPose POSE_FWD_FL_LIFT = POSE_VALUES(
    -16, 2, 2,     -10, 2, 2,   -16, 2, 2,    -10, 18, -12);
constexpr LogicalPose POSE_FWD_FL_SWING = POSE_VALUES(
    -16, 2, 2,     -10, 2, 2,   -16, 2, 2,     16, 18, -12);
constexpr LogicalPose POSE_FWD_FL_PLANT = POSE_VALUES(
    -16, 2, 2,     -10, 2, 2,   -16, 2, 2,     16, 2, 2);

// 4) REAR-LEFT forward (GPIO 4,13,14).
constexpr LogicalPose POSE_FWD_RL_LIFT = POSE_VALUES(
    -16, 2, 2,     -10, 18, -12, -16, 2, 2,     16, 2, 2);
constexpr LogicalPose POSE_FWD_RL_SWING = POSE_VALUES(
    -16, 2, 2,      16, 18, -12, -16, 2, 2,     16, 2, 2);
constexpr LogicalPose POSE_FWD_RL_PLANT = POSE_VALUES(
    -16, 2, 2,      16, 2, 2,    -16, 2, 2,     16, 2, 2);

// All four feet remain planted during the body sweep.
constexpr LogicalPose POSE_FWD_PUSH = POSE_VALUES(
     10, 2, 2,   -10, 2, 2,    10, 2, 2,   -10, 2, 2);

// ---------------------------------------------------------------------------
// Backward crawl gait
// Sequence order remains: REAR-LEFT -> FRONT-LEFT -> REAR-RIGHT -> FRONT-RIGHT.
//
// Left side backward travel remains:
//   +10 -> -16
// Right side is mirrored for physical backward travel:
//   -10 -> +16
// ---------------------------------------------------------------------------

constexpr LogicalPose POSE_BWD_READY = POSE_VALUES(
    -10, 2, 2,    10, 2, 2,   -10, 2, 2,    10, 2, 2);  // RR, RL, FR, FL

// 1) REAR-LEFT backward (GPIO 4,13,14).
constexpr LogicalPose POSE_BWD_RL_LIFT = POSE_VALUES(
    -10, 2, 2,    10, 18, -12,  -10, 2, 2,    10, 2, 2);
constexpr LogicalPose POSE_BWD_RL_SWING = POSE_VALUES(
    -10, 2, 2,   -16, 18, -12,  -10, 2, 2,    10, 2, 2);
constexpr LogicalPose POSE_BWD_RL_PLANT = POSE_VALUES(
    -10, 2, 2,   -16, 2, 2,     -10, 2, 2,    10, 2, 2);

// 2) FRONT-LEFT backward (GPIO 23,27,32).
constexpr LogicalPose POSE_BWD_FL_LIFT = POSE_VALUES(
    -10, 2, 2,   -16, 2, 2,     -10, 2, 2,    10, 18, -12);
constexpr LogicalPose POSE_BWD_FL_SWING = POSE_VALUES(
    -10, 2, 2,   -16, 2, 2,     -10, 2, 2,   -16, 18, -12);
constexpr LogicalPose POSE_BWD_FL_PLANT = POSE_VALUES(
    -10, 2, 2,   -16, 2, 2,     -10, 2, 2,   -16, 2, 2);

// 3) REAR-RIGHT backward (GPIO 16,17,18).
constexpr LogicalPose POSE_BWD_RR_LIFT = POSE_VALUES(
    -10, 18, -12,  -16, 2, 2,    -10, 2, 2,   -16, 2, 2);
constexpr LogicalPose POSE_BWD_RR_SWING = POSE_VALUES(
     16, 18, -12,  -16, 2, 2,    -10, 2, 2,   -16, 2, 2);
constexpr LogicalPose POSE_BWD_RR_PLANT = POSE_VALUES(
     16, 2, 2,     -16, 2, 2,    -10, 2, 2,   -16, 2, 2);

// 4) FRONT-RIGHT backward (GPIO 19,21,22).
constexpr LogicalPose POSE_BWD_FR_LIFT = POSE_VALUES(
     16, 2, 2,     -16, 2, 2,    -10, 18, -12, -16, 2, 2);
constexpr LogicalPose POSE_BWD_FR_SWING = POSE_VALUES(
     16, 2, 2,     -16, 2, 2,     16, 18, -12, -16, 2, 2);
constexpr LogicalPose POSE_BWD_FR_PLANT = POSE_VALUES(
     16, 2, 2,     -16, 2, 2,     16, 2, 2,    -16, 2, 2);

constexpr LogicalPose POSE_BWD_PULL = POSE_VALUES(
    -10, 2, 2,    10, 2, 2,   -10, 2, 2,    10, 2, 2);

// ---------------------------------------------------------------------------
// Turning gaits using the corrected physical leg mapping.
//
// TURN LEFT:
//   rear-left backward -> front-left backward -> front-right forward -> rear-right forward
//   All four target hip offsets are -14 after the four steps.
//
// TURN RIGHT:
//   rear-right backward -> front-right backward -> front-left forward -> rear-left forward
//   All four target hip offsets are +14 after the four steps.
// ---------------------------------------------------------------------------

constexpr LogicalPose POSE_TURN_READY = POSE_VALUES(
     0, 2, 2,    0, 2, 2,    0, 2, 2,    0, 2, 2);

// LEFT TURN ---------------------------------------------------------------
// 1) Rear-left backward = second triplet.
constexpr LogicalPose POSE_TL_RL_LIFT = POSE_VALUES(
     0, 2, 2,    0, 18, -12,   0, 2, 2,    0, 2, 2);
constexpr LogicalPose POSE_TL_RL_SWING = POSE_VALUES(
     0, 2, 2,  -14, 18, -12,   0, 2, 2,    0, 2, 2);
constexpr LogicalPose POSE_TL_RL_PLANT = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,      0, 2, 2,    0, 2, 2);

// 2) Front-left backward = fourth triplet.
constexpr LogicalPose POSE_TL_FL_LIFT = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,      0, 2, 2,    0, 18, -12);
constexpr LogicalPose POSE_TL_FL_SWING = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,      0, 2, 2,  -14, 18, -12);
constexpr LogicalPose POSE_TL_FL_PLANT = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,      0, 2, 2,  -14, 2, 2);

// 3) Front-right forward = third triplet; right-side forward uses negative hip.
constexpr LogicalPose POSE_TL_FR_LIFT = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,      0, 18, -12, -14, 2, 2);
constexpr LogicalPose POSE_TL_FR_SWING = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,    -14, 18, -12, -14, 2, 2);
constexpr LogicalPose POSE_TL_FR_PLANT = POSE_VALUES(
     0, 2, 2,  -14, 2, 2,    -14, 2, 2,    -14, 2, 2);

// 4) Rear-right forward = first triplet.
constexpr LogicalPose POSE_TL_RR_LIFT = POSE_VALUES(
     0, 18, -12, -14, 2, 2,  -14, 2, 2,    -14, 2, 2);
constexpr LogicalPose POSE_TL_RR_SWING = POSE_VALUES(
   -14, 18, -12, -14, 2, 2,  -14, 2, 2,    -14, 2, 2);
constexpr LogicalPose POSE_TL_RR_PLANT = POSE_VALUES(
   -14, 2, 2,    -14, 2, 2,  -14, 2, 2,    -14, 2, 2);

constexpr LogicalPose POSE_TL_ROTATE = POSE_VALUES(
     0, 2, 2,    0, 2, 2,    0, 2, 2,    0, 2, 2);

// RIGHT TURN --------------------------------------------------------------
// 1) Rear-right backward = first triplet; right-side backward uses positive hip.
constexpr LogicalPose POSE_TR_RR_LIFT = POSE_VALUES(
     0, 18, -12,   0, 2, 2,    0, 2, 2,    0, 2, 2);
constexpr LogicalPose POSE_TR_RR_SWING = POSE_VALUES(
    14, 18, -12,   0, 2, 2,    0, 2, 2,    0, 2, 2);
constexpr LogicalPose POSE_TR_RR_PLANT = POSE_VALUES(
    14, 2, 2,      0, 2, 2,    0, 2, 2,    0, 2, 2);

// 2) Front-right backward = third triplet.
constexpr LogicalPose POSE_TR_FR_LIFT = POSE_VALUES(
    14, 2, 2,      0, 2, 2,    0, 18, -12,  0, 2, 2);
constexpr LogicalPose POSE_TR_FR_SWING = POSE_VALUES(
    14, 2, 2,      0, 2, 2,   14, 18, -12,  0, 2, 2);
constexpr LogicalPose POSE_TR_FR_PLANT = POSE_VALUES(
    14, 2, 2,      0, 2, 2,   14, 2, 2,     0, 2, 2);

// 3) Front-left forward = fourth triplet; left-side forward uses positive hip.
constexpr LogicalPose POSE_TR_FL_LIFT = POSE_VALUES(
    14, 2, 2,      0, 2, 2,   14, 2, 2,     0, 18, -12);
constexpr LogicalPose POSE_TR_FL_SWING = POSE_VALUES(
    14, 2, 2,      0, 2, 2,   14, 2, 2,    14, 18, -12);
constexpr LogicalPose POSE_TR_FL_PLANT = POSE_VALUES(
    14, 2, 2,      0, 2, 2,   14, 2, 2,    14, 2, 2);

// 4) Rear-left forward = second triplet.
constexpr LogicalPose POSE_TR_RL_LIFT = POSE_VALUES(
    14, 2, 2,      0, 18, -12, 14, 2, 2,    14, 2, 2);
constexpr LogicalPose POSE_TR_RL_SWING = POSE_VALUES(
    14, 2, 2,     14, 18, -12, 14, 2, 2,    14, 2, 2);
constexpr LogicalPose POSE_TR_RL_PLANT = POSE_VALUES(
    14, 2, 2,     14, 2, 2,    14, 2, 2,    14, 2, 2);

constexpr LogicalPose POSE_TR_ROTATE = POSE_VALUES(
     0, 2, 2,    0, 2, 2,    0, 2, 2,    0, 2, 2);

// ---------------------------------------------------------------------------
// Motion sequences
// ---------------------------------------------------------------------------

constexpr MotionFrame SEQUENCE_WAVE[] = {
    {POSE_STAND, 350, 100},
    {POSE_WAVE_LIFT, 520, 140},
    {POSE_WAVE_OUT, 260, 90},
    {POSE_WAVE_IN, 260, 90},
    {POSE_WAVE_OUT, 260, 90},
    {POSE_WAVE_IN, 260, 90},
    {POSE_WAVE_LIFT, 320, 100},
    {POSE_STAND, 600, 120},
};

constexpr MotionFrame SEQUENCE_GREETING[] = {
    {POSE_STAND, 350, 80},
    {POSE_LOWER, 520, 180},
    {POSE_STAND, 450, 100},
    {POSE_WAVE_LIFT, 500, 120},
    {POSE_WAVE_OUT, 260, 80},
    {POSE_WAVE_IN, 260, 80},
    {POSE_WAVE_OUT, 260, 80},
    {POSE_STAND, 600, 120},
};

constexpr MotionFrame SEQUENCE_CURIOUS[] = {
    {POSE_STAND, 320, 80},
    {POSE_CURIOUS_LEFT, 520, 220},
    {POSE_CURIOUS_RIGHT, 700, 220},
    {POSE_CURIOUS_LEFT, 520, 180},
    {POSE_STAND, 520, 120},
};

constexpr MotionFrame SEQUENCE_DANCE[] = {
    // Intro: two compact bounce beats.
    {POSE_STAND, 260, 60},
    {POSE_DANCE_BOUNCE_LOW, 240, 55},
    {POSE_DANCE_BOUNCE_HIGH, 220, 45},
    {POSE_DANCE_BOUNCE_LOW, 220, 45},
    {POSE_STAND, 220, 55},

    // Side-to-side body rhythm.
    {POSE_DANCE_TWIST_LEFT, 260, 55},
    {POSE_DANCE_TWIST_RIGHT, 260, 55},
    {POSE_DANCE_TWIST_LEFT, 230, 45},
    {POSE_DANCE_TWIST_RIGHT, 230, 45},

    // Alternating front-foot accents: right then left.
    {POSE_STAND, 180, 40},
    {POSE_DANCE_FR_LIFT, 280, 55},
    {POSE_DANCE_FR_TAP, 230, 55},
    {POSE_STAND, 230, 55},
    {POSE_DANCE_FL_LIFT, 280, 55},
    {POSE_DANCE_FL_TAP, 230, 55},
    {POSE_STAND, 230, 55},

    // Finale: faster twist + bounce, then settle.
    {POSE_DANCE_TWIST_LEFT, 220, 40},
    {POSE_DANCE_TWIST_RIGHT, 220, 40},
    {POSE_DANCE_BOUNCE_LOW, 240, 50},
    {POSE_DANCE_BOUNCE_HIGH, 220, 50},
    {POSE_DANCE_TWIST_LEFT, 220, 40},
    {POSE_DANCE_TWIST_RIGHT, 220, 40},
    {POSE_STAND, 520, 120},
};

// Idle is intentionally subtle and does not change body height deeply.
constexpr MotionFrame SEQUENCE_IDLE[] = {
    {POSE_STAND, 900, 250},
    {POSE_CURIOUS_LEFT, 850, 280},
    {POSE_STAND, 850, 250},
    {POSE_CURIOUS_RIGHT, 850, 280},
    {POSE_STAND, 900, 300},
};

constexpr MotionFrame SEQUENCE_FORWARD[] = {
    {POSE_FWD_READY, 320, 60},
    {POSE_FWD_FR_LIFT, 220, 60},
    {POSE_FWD_FR_SWING, 220, 50},
    {POSE_FWD_FR_PLANT, 200, 70},
    {POSE_FWD_RR_LIFT, 220, 60},
    {POSE_FWD_RR_SWING, 220, 50},
    {POSE_FWD_RR_PLANT, 200, 70},
    {POSE_FWD_FL_LIFT, 220, 60},
    {POSE_FWD_FL_SWING, 220, 50},
    {POSE_FWD_FL_PLANT, 200, 70},
    {POSE_FWD_RL_LIFT, 220, 60},
    {POSE_FWD_RL_SWING, 220, 50},
    {POSE_FWD_RL_PLANT, 200, 70},
    {POSE_FWD_PUSH, 460, 80},
};

constexpr MotionFrame SEQUENCE_BACKWARD[] = {
    {POSE_BWD_READY, 320, 60},
    {POSE_BWD_RL_LIFT, 220, 60},
    {POSE_BWD_RL_SWING, 220, 50},
    {POSE_BWD_RL_PLANT, 200, 70},
    {POSE_BWD_FL_LIFT, 220, 60},
    {POSE_BWD_FL_SWING, 220, 50},
    {POSE_BWD_FL_PLANT, 200, 70},
    {POSE_BWD_RR_LIFT, 220, 60},
    {POSE_BWD_RR_SWING, 220, 50},
    {POSE_BWD_RR_PLANT, 200, 70},
    {POSE_BWD_FR_LIFT, 220, 60},
    {POSE_BWD_FR_SWING, 220, 50},
    {POSE_BWD_FR_PLANT, 200, 70},
    {POSE_BWD_PULL, 460, 80},
};

constexpr MotionFrame SEQUENCE_TURN_LEFT[] = {
    {POSE_TURN_READY, 280, 50},
    {POSE_TL_RL_LIFT, 200, 50},
    {POSE_TL_RL_SWING, 200, 50},
    {POSE_TL_RL_PLANT, 180, 60},
    {POSE_TL_FL_LIFT, 200, 50},
    {POSE_TL_FL_SWING, 200, 50},
    {POSE_TL_FL_PLANT, 180, 60},
    {POSE_TL_FR_LIFT, 200, 50},
    {POSE_TL_FR_SWING, 200, 50},
    {POSE_TL_FR_PLANT, 180, 60},
    {POSE_TL_RR_LIFT, 200, 50},
    {POSE_TL_RR_SWING, 200, 50},
    {POSE_TL_RR_PLANT, 180, 60},
    {POSE_TL_ROTATE, 420, 80},
};

constexpr MotionFrame SEQUENCE_TURN_RIGHT[] = {
    {POSE_TURN_READY, 280, 50},
    {POSE_TR_RR_LIFT, 200, 50},
    {POSE_TR_RR_SWING, 200, 50},
    {POSE_TR_RR_PLANT, 180, 60},
    {POSE_TR_FR_LIFT, 200, 50},
    {POSE_TR_FR_SWING, 200, 50},
    {POSE_TR_FR_PLANT, 180, 60},
    {POSE_TR_FL_LIFT, 200, 50},
    {POSE_TR_FL_SWING, 200, 50},
    {POSE_TR_FL_PLANT, 180, 60},
    {POSE_TR_RL_LIFT, 200, 50},
    {POSE_TR_RL_SWING, 200, 50},
    {POSE_TR_RL_PLANT, 180, 60},
    {POSE_TR_ROTATE, 420, 80},
};

#undef POSE_VALUES
