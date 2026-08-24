#pragma once

#include <Arduino.h>

// Laptop IPv4 address running mimoru_dashboard.py. Demo-network example shown below.
// Find your current address with Windows `ipconfig` and update these four octets.
constexpr uint8_t LAPTOP_IP_A = 172;
constexpr uint8_t LAPTOP_IP_B = 20;
constexpr uint8_t LAPTOP_IP_C = 10;
constexpr uint8_t LAPTOP_IP_D = 3;

constexpr uint16_t AUDIO_DESTINATION_PORT = 50020;
constexpr uint16_t AUDIO_LOCAL_PORT = 50021;

// INMP441 wiring. L/R is connected to GND, selecting the left channel.
constexpr int I2S_BCLK_PIN = 26;
constexpr int I2S_WS_PIN = 25;
constexpr int I2S_DATA_IN_PIN = 33;

constexpr uint32_t AUDIO_SAMPLE_RATE = 16000;
constexpr uint16_t AUDIO_PACKET_SAMPLES = 320;  // 20 ms
constexpr uint8_t AUDIO_PROTOCOL_VERSION = 1;
constexpr uint8_t I2S_TO_PCM_SHIFT_BITS = 14;
constexpr int16_t DIGITAL_GAIN = 2;
constexpr uint32_t AUDIO_STATUS_INTERVAL_MS = 2000;
