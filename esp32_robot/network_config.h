#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Wi-Fi settings
// ---------------------------------------------------------------------------
constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";

// UDP port on which the robot listens for commands and heartbeats.
constexpr uint16_t ROBOT_UDP_PORT = 50010;

// The laptop should transmit a heartbeat every 200 ms. If none is received
// within this timeout, Mimoru cancels the current motion and returns to stand.
constexpr uint32_t HEARTBEAT_TIMEOUT_MS = 1200;

// Robot state packets are sent to the active laptop at this interval.
constexpr uint32_t STATE_INTERVAL_MS = 500;

// Retry Wi-Fi without blocking the motion update loop.
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 5000;

// Disable Wi-Fi power saving during the short live demonstration to reduce
// command latency. Set false when battery runtime matters more than latency.
constexpr bool DISABLE_WIFI_SLEEP = true;

// When true, loss of heartbeat first cancels the current motion and then makes
// a controlled move to POSE_STAND. The physical power switch remains the final
// safety control for mechanical or electrical faults.
constexpr bool RETURN_TO_STAND_ON_LINK_LOSS = true;

// Packet format version used by both the ESP32 and Python client.
constexpr char PROTOCOL_MAGIC[] = "MIMORU";
constexpr uint8_t PROTOCOL_VERSION = 1;
constexpr size_t MAX_PACKET_BYTES = 192;
