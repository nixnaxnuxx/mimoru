#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <ESP_I2S.h>

#include "audio_config.h"
#include "motion_controller.h"
#include "network_config.h"
#include "servo_controller.h"

ServoController servoController;
MotionController motionController(servoController);

WiFiUDP commandUdp;
WiFiUDP audioUdp;

I2SClass audioI2s;

IPAddress laptopAudioIp(
    LAPTOP_IP_A,
    LAPTOP_IP_B,
    LAPTOP_IP_C,
    LAPTOP_IP_D);

namespace {

constexpr uint32_t AUDIO_MAGIC =
    0x414D494D;  // Bytes on wire: MIMA

struct __attribute__((packed)) AudioPacketHeader {
  uint32_t magic;
  uint8_t version;
  uint8_t flags;
  uint16_t headerBytes;
  uint32_t sequence;
  uint32_t senderMillis;
  uint16_t sampleRate;
  uint16_t sampleCount;
};

static_assert(
    sizeof(AudioPacketHeader) == 20,
    "Unexpected audio header size");

int32_t rawAudioSamples[AUDIO_PACKET_SAMPLES];
int16_t pcmAudioSamples[AUDIO_PACKET_SAMPLES];

uint8_t audioPacketBuffer[
    sizeof(AudioPacketHeader) +
    sizeof(pcmAudioSamples)];

uint32_t audioPacketSequence = 0;
uint32_t audioPacketsSent = 0;
uint32_t audioReadErrors = 0;
uint32_t lastAudioStatusMs = 0;

int32_t lastAudioPeak = 0;

bool audioReady = false;

}  // namespace

bool udpReady = false;
bool controllerKnown = false;
bool heartbeatEstablished = false;
bool linkTimedOut = false;

IPAddress controllerIp;

uint16_t controllerPort = 0;

uint32_t lastHeartbeatMs = 0;
uint32_t lastStateMs = 0;
uint32_t lastWiFiAttemptMs = 0;
uint32_t lastCommandSequence = 0;
uint32_t stateSequence = 0;

bool hasCommandSequence = false;

char packetBuffer[MAX_PACKET_BYTES];


/* =========================================================
   AUDIO SAMPLE CONVERSION
   ========================================================= */

static int16_t convertAudioSample(int32_t raw) {
  int64_t scaled =
      static_cast<int64_t>(raw) >>
      I2S_TO_PCM_SHIFT_BITS;

  scaled *= DIGITAL_GAIN;

  if (scaled > INT16_MAX) {
    return INT16_MAX;
  }

  if (scaled < INT16_MIN) {
    return INT16_MIN;
  }

  return static_cast<int16_t>(scaled);
}


/* =========================================================
   START I2S MICROPHONE
   ========================================================= */

static bool startAudioI2S() {
  /*
    setPins(bclk, ws, dout, din, mclk)

    INMP441:
      BCLK/SCK -> I2S_BCLK_PIN
      WS/LRCL  -> I2S_WS_PIN
      SD       -> I2S_DATA_IN_PIN
  */

  audioI2s.setPins(
      I2S_BCLK_PIN,
      I2S_WS_PIN,
      -1,
      I2S_DATA_IN_PIN,
      -1);

  /*
    The installed ESP_I2S library accepts five arguments:

    begin(
      mode,
      sample rate,
      bit width,
      slot mode,
      slot mask
    )

    Do not add I2S_ROLE_MASTER here.
  */

  const bool ok = audioI2s.begin(
      I2S_MODE_STD,
      AUDIO_SAMPLE_RATE,
      I2S_DATA_BIT_WIDTH_32BIT,
      I2S_SLOT_MODE_MONO,
      I2S_STD_SLOT_LEFT);

  if (!ok) {
    Serial.println(
        "AUDIO ERROR: "
        "INMP441 I2S initialization failed.");

    return false;
  }

  Serial.printf(
      "AUDIO READY: INMP441 %lu Hz -> %s:%u\n",
      static_cast<unsigned long>(
          AUDIO_SAMPLE_RATE),
      laptopAudioIp.toString().c_str(),
      AUDIO_DESTINATION_PORT);

  return true;
}


/* =========================================================
   SEND AUDIO UDP PACKET
   ========================================================= */

static void sendAudioPacket(
    uint16_t sampleCount) {

  if (!audioReady ||
      WiFi.status() != WL_CONNECTED ||
      sampleCount == 0) {
    return;
  }

  AudioPacketHeader header{};

  header.magic = AUDIO_MAGIC;
  header.version = AUDIO_PROTOCOL_VERSION;
  header.flags = 0;
  header.headerBytes =
      sizeof(AudioPacketHeader);
  header.sequence =
      audioPacketSequence++;
  header.senderMillis = millis();
  header.sampleRate =
      AUDIO_SAMPLE_RATE;
  header.sampleCount =
      sampleCount;

  memcpy(
      audioPacketBuffer,
      &header,
      sizeof(header));

  memcpy(
      audioPacketBuffer + sizeof(header),
      pcmAudioSamples,
      sampleCount * sizeof(int16_t));

  audioUdp.beginPacket(
      laptopAudioIp,
      AUDIO_DESTINATION_PORT);

  audioUdp.write(
      audioPacketBuffer,
      sizeof(header) +
          sampleCount * sizeof(int16_t));

  if (audioUdp.endPacket() == 1) {
    ++audioPacketsSent;
  }
}


/* =========================================================
   READ AND STREAM AUDIO
   ========================================================= */

static void streamAudioStep() {
  if (!audioReady) {
    return;
  }

  const size_t bytesRead =
      audioI2s.readBytes(
          reinterpret_cast<char*>(
              rawAudioSamples),
          sizeof(rawAudioSamples));

  if (bytesRead == 0 ||
      bytesRead % sizeof(int32_t) != 0) {

    ++audioReadErrors;
    return;
  }

  const uint16_t samplesRead =
      static_cast<uint16_t>(
          min(
              bytesRead / sizeof(int32_t),
              static_cast<size_t>(
                  AUDIO_PACKET_SAMPLES)));

  int32_t peak = 0;

  for (uint16_t i = 0;
       i < samplesRead;
       ++i) {

    pcmAudioSamples[i] =
        convertAudioSample(
            rawAudioSamples[i]);

    const int32_t magnitude =
        abs(
            static_cast<int32_t>(
                pcmAudioSamples[i]));

    if (magnitude > peak) {
      peak = magnitude;
    }
  }

  lastAudioPeak = peak;

  sendAudioPacket(samplesRead);
}


/* =========================================================
   AUDIO STATUS
   ========================================================= */

static void printAudioStatus() {
  const uint32_t now = millis();

  if (now - lastAudioStatusMs <
      AUDIO_STATUS_INTERVAL_MS) {
    return;
  }

  lastAudioStatusMs = now;

  Serial.printf(
      "AUDIO packets=%lu errors=%lu peak=%ld\n",
      static_cast<unsigned long>(
          audioPacketsSent),
      static_cast<unsigned long>(
          audioReadErrors),
      static_cast<long>(
          lastAudioPeak));
}


/* =========================================================
   COMMAND SEQUENCE CHECK
   ========================================================= */

static bool sequenceIsNewer(
    uint32_t candidate,
    uint32_t reference) {

  return static_cast<int32_t>(
             candidate - reference) > 0;
}


/* =========================================================
   COPY COMMAND AS UPPERCASE
   ========================================================= */

static void copyUppercase(
    char* destination,
    size_t destinationSize,
    const char* source) {

  if (destinationSize == 0) {
    return;
  }

  size_t index = 0;

  while (source[index] != '\0' &&
         index + 1 < destinationSize) {

    destination[index] =
        static_cast<char>(
            toupper(source[index]));

    ++index;
  }

  destination[index] = '\0';
}


/* =========================================================
   PARSE UNSIGNED INTEGER
   ========================================================= */

static bool parseUnsigned(
    const char* text,
    uint32_t& value) {

  if (text == nullptr ||
      text[0] == '\0') {
    return false;
  }

  char* end = nullptr;

  const unsigned long parsed =
      strtoul(text, &end, 10);

  if (end == text ||
      *end != '\0') {
    return false;
  }

  value =
      static_cast<uint32_t>(parsed);

  return true;
}


/* =========================================================
   REMEMBER LAPTOP CONTROLLER
   ========================================================= */

static void rememberController(
    const IPAddress& ip,
    uint16_t port) {

  controllerIp = ip;
  controllerPort = port;
  controllerKnown = true;
}


/* =========================================================
   SEND COMMAND UDP PACKET
   ========================================================= */

static void sendPacket(
    const char* message) {

  if (!udpReady ||
      !controllerKnown ||
      controllerPort == 0) {
    return;
  }

  commandUdp.beginPacket(
      controllerIp,
      controllerPort);

  commandUdp.write(
      reinterpret_cast<const uint8_t*>(
          message),
      strlen(message));

  commandUdp.endPacket();
}


/* =========================================================
   SEND ACKNOWLEDGEMENT
   ========================================================= */

static void sendAck(
    uint32_t sequence,
    const char* command,
    const char* result) {

  char output[MAX_PACKET_BYTES];

  snprintf(
      output,
      sizeof(output),
      "%s|%u|ACK|%lu|%s|%s|%s",
      PROTOCOL_MAGIC,
      PROTOCOL_VERSION,
      static_cast<unsigned long>(
          sequence),
      command,
      result,
      motionController.currentMotionName());

  sendPacket(output);
}


/* =========================================================
   SEND HEARTBEAT RESPONSE
   ========================================================= */

static void sendPong(
    uint32_t sequence) {

  char output[MAX_PACKET_BYTES];

  snprintf(
      output,
      sizeof(output),
      "%s|%u|PONG|%lu|%s|%ld",
      PROTOCOL_MAGIC,
      PROTOCOL_VERSION,
      static_cast<unsigned long>(
          sequence),
      motionController.currentMotionName(),
      static_cast<long>(
          WiFi.RSSI()));

  sendPacket(output);
}


/* =========================================================
   SEND ROBOT STATE
   ========================================================= */

static void sendState() {
  if (!controllerKnown) {
    return;
  }

  char output[MAX_PACKET_BYTES];

  const char* linkState =
      linkTimedOut
          ? "LOST"
          : heartbeatEstablished
                ? "OK"
                : "WAITING";

  snprintf(
      output,
      sizeof(output),
      "%s|%u|STATE|%lu|%s|%s|%ld",
      PROTOCOL_MAGIC,
      PROTOCOL_VERSION,
      static_cast<unsigned long>(
          ++stateSequence),
      motionController.currentMotionName(),
      linkState,
      static_cast<long>(
          WiFi.RSSI()));

  sendPacket(output);
}


/* =========================================================
   MAP TEXT COMMAND TO MOTION
   ========================================================= */

static bool mapMotionCommand(
    const char* command,
    RobotMotion& motion) {

  if (strcmp(command, "STAND") == 0) {
    motion = RobotMotion::STAND;
  } else if (
      strcmp(command, "LOWER") == 0) {
    motion = RobotMotion::LOWER;
  } else if (
      strcmp(command, "RAISE") == 0) {
    motion = RobotMotion::RAISE;
  } else if (
      strcmp(command, "REST") == 0 ||
      strcmp(command, "SIT") == 0) {
    motion = RobotMotion::REST;
  } else if (
      strcmp(command, "FORWARD") == 0) {
    motion = RobotMotion::FORWARD;
  } else if (
      strcmp(command, "BACKWARD") == 0) {
    motion = RobotMotion::BACKWARD;
  } else if (
      strcmp(command, "TURN_LEFT") == 0 ||
      strcmp(command, "LEFT") == 0) {
    motion = RobotMotion::TURN_LEFT;
  } else if (
      strcmp(command, "TURN_RIGHT") == 0 ||
      strcmp(command, "RIGHT") == 0) {
    motion = RobotMotion::TURN_RIGHT;
  } else if (
      strcmp(command, "WAVE") == 0) {
    motion = RobotMotion::WAVE;
  } else if (
      strcmp(command, "GREETING") == 0) {
    motion = RobotMotion::GREETING;
  } else if (
      strcmp(command, "DANCE") == 0) {
    motion = RobotMotion::DANCE;
  } else if (
      strcmp(command, "CURIOUS") == 0) {
    motion = RobotMotion::CURIOUS;
  } else if (
      strcmp(command, "IDLE") == 0) {
    motion = RobotMotion::IDLE;
  } else {
    return false;
  }

  return true;
}


/* =========================================================
   EXECUTE COMMAND
   ========================================================= */

static const char* executeCommand(
    const char* command) {

  if (strcmp(command, "STOP") == 0 ||
      strcmp(command, "ESTOP") == 0) {

    motionController.emergencyStop();

    return "OK";
  }

  if (strcmp(command, "ENABLE") == 0) {
    return motionController.enable()
               ? "OK"
               : "REJECTED";
  }

  if (strcmp(command, "DISABLE") == 0) {
    motionController.disable();

    return "OK";
  }

  RobotMotion motion;

  if (!mapMotionCommand(
          command,
          motion)) {
    return "UNKNOWN";
  }

  return motionController.command(motion)
             ? "OK"
             : "REJECTED";
}


/* =========================================================
   HEARTBEAT LOSS SAFETY
   ========================================================= */

static void enterLinkLossSafeState() {
  if (linkTimedOut) {
    return;
  }

  linkTimedOut = true;

  Serial.println(
      "SAFETY: heartbeat lost; "
      "cancelling movement.");

  motionController.emergencyStop();

  if (RETURN_TO_STAND_ON_LINK_LOSS &&
      servoController.isEnabled()) {

    motionController.command(
        RobotMotion::STAND);

    Serial.println(
        "SAFETY: returning to "
        "calibrated stand pose.");
  }

  sendState();
}


/* =========================================================
   HANDLE HEARTBEAT
   ========================================================= */

static void handleHeartbeat(
    uint32_t sequence,
    const IPAddress& remoteIp,
    uint16_t remotePort) {

  rememberController(
      remoteIp,
      remotePort);

  lastHeartbeatMs = millis();

  heartbeatEstablished = true;
  linkTimedOut = false;

  sendPong(sequence);
}


/* =========================================================
   HANDLE COMMAND
   ========================================================= */

static void handleCommandPacket(
    uint32_t sequence,
    const char* rawCommand,
    const IPAddress& remoteIp,
    uint16_t remotePort) {

  rememberController(
      remoteIp,
      remotePort);

  char command[32];

  copyUppercase(
      command,
      sizeof(command),
      rawCommand);

  /*
    STOP is idempotent and is always processed,
    even if an old packet arrives.
  */

  const bool isStop =
      strcmp(command, "STOP") == 0 ||
      strcmp(command, "ESTOP") == 0;

  if (!isStop &&
      hasCommandSequence) {

    if (sequence ==
        lastCommandSequence) {

      sendAck(
          sequence,
          command,
          "DUPLICATE");

      return;
    }

    if (!sequenceIsNewer(
            sequence,
            lastCommandSequence)) {

      sendAck(
          sequence,
          command,
          "STALE");

      return;
    }
  }

  if (!isStop) {
    lastCommandSequence = sequence;
    hasCommandSequence = true;
  }

  const char* result =
      executeCommand(command);

  sendAck(
      sequence,
      command,
      result);
}


/* =========================================================
   PROCESS INCOMING UDP PACKET
   ========================================================= */

static void processIncomingPacket(
    int packetLength) {

  if (packetLength <= 0) {
    return;
  }

  const size_t bytesToRead =
      static_cast<size_t>(
          packetLength) <
              sizeof(packetBuffer) - 1
          ? static_cast<size_t>(
                packetLength)
          : sizeof(packetBuffer) - 1;

  const int bytesRead =
      commandUdp.read(
          packetBuffer,
          bytesToRead);

  if (bytesRead <= 0) {
    return;
  }

  packetBuffer[bytesRead] = '\0';

  char* savePointer = nullptr;

  char* magic =
      strtok_r(
          packetBuffer,
          "|",
          &savePointer);

  char* versionText =
      strtok_r(
          nullptr,
          "|",
          &savePointer);

  char* type =
      strtok_r(
          nullptr,
          "|",
          &savePointer);

  char* sequenceText =
      strtok_r(
          nullptr,
          "|",
          &savePointer);

  char* payload =
      strtok_r(
          nullptr,
          "|",
          &savePointer);

  if (magic == nullptr ||
      versionText == nullptr ||
      type == nullptr ||
      sequenceText == nullptr ||
      payload == nullptr) {
    return;
  }

  if (strcmp(
          magic,
          PROTOCOL_MAGIC) != 0) {
    return;
  }

  uint32_t version = 0;
  uint32_t sequence = 0;

  if (!parseUnsigned(
          versionText,
          version) ||
      version != PROTOCOL_VERSION ||
      !parseUnsigned(
          sequenceText,
          sequence)) {
    return;
  }

  const IPAddress remoteIp =
      commandUdp.remoteIP();

  const uint16_t remotePort =
      commandUdp.remotePort();

  if (strcmp(type, "HB") == 0) {
    handleHeartbeat(
        sequence,
        remoteIp,
        remotePort);
  } else if (
      strcmp(type, "CMD") == 0) {

    handleCommandPacket(
        sequence,
        payload,
        remoteIp,
        remotePort);
  }
}


/* =========================================================
   MAINTAIN WI-FI
   ========================================================= */

static void maintainWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!udpReady) {
      udpReady =
          commandUdp.begin(
              ROBOT_UDP_PORT) == 1;

      if (udpReady) {
        Serial.printf(
            "UDP READY: %s:%u\n",
            WiFi.localIP()
                .toString()
                .c_str(),
            ROBOT_UDP_PORT);
      } else {
        Serial.println(
            "ERROR: UDP listener "
            "could not start.");
      }
    }

    return;
  }

  if (udpReady) {
    commandUdp.stop();
    udpReady = false;
  }

  const uint32_t now = millis();

  if (now - lastWiFiAttemptMs <
      WIFI_RETRY_INTERVAL_MS) {
    return;
  }

  lastWiFiAttemptMs = now;

  Serial.println(
      "Wi-Fi disconnected; retrying...");

  WiFi.disconnect();

  WiFi.begin(
      WIFI_SSID,
      WIFI_PASSWORD);
}


/* =========================================================
   VALIDATE SERVO CONFIGURATION
   ========================================================= */

static void validateServoConfiguration() {
  bool valid = true;

  for (uint8_t i = 0;
       i < SERVO_COUNT;
       ++i) {

    const ServoConfig& config =
        SERVO_CONFIGS[i];

    if (!(config.minPulseUs <
              config.centerPulseUs &&
          config.centerPulseUs <
              config.maxPulseUs)) {

      Serial.printf(
          "CONFIG ERROR: "
          "invalid pulses for %s.\n",
          config.name);

      valid = false;
    }

    for (uint8_t j = i + 1;
         j < SERVO_COUNT;
         ++j) {

      if (config.pin ==
          SERVO_CONFIGS[j].pin) {

        Serial.printf(
            "CONFIG ERROR: "
            "GPIO %u is assigned twice.\n",
            config.pin);

        valid = false;
      }
    }
  }

  if (!valid) {
    Serial.println(
        "Correct servo_config.h "
        "before sending ENABLE.");
  }
}


/* =========================================================
   SETUP
   ========================================================= */

void setup() {
  Serial.begin(115200);
  delay(300);

  servoController.beginSafe();
  motionController.begin();

  validateServoConfiguration();

  WiFi.mode(WIFI_STA);

  if (DISABLE_WIFI_SLEEP) {
    WiFi.setSleep(false);
  }

  WiFi.begin(
      WIFI_SSID,
      WIFI_PASSWORD);

  lastWiFiAttemptMs = millis();

  audioUdp.begin(
      AUDIO_LOCAL_PORT);

  audioReady =
      startAudioI2S();

  Serial.println();

  Serial.println(
      "MIMORU PHASE 7 "
      "INTEGRATED ROBOT READY");

  Serial.println(
      "SAFE START: all servo "
      "outputs are detached.");

  Serial.printf(
      "Waiting for Wi-Fi "
      "and UDP port %u.\n",
      ROBOT_UDP_PORT);
}


/* =========================================================
   LOOP
   ========================================================= */

void loop() {
  maintainWiFi();

  streamAudioStep();

  motionController.update();

  printAudioStatus();

  if (udpReady) {
    /*
      Process a small burst without starving
      smooth servo interpolation.
    */

    for (uint8_t index = 0;
         index < 6;
         ++index) {

      const int packetLength =
          commandUdp.parsePacket();

      if (packetLength <= 0) {
        break;
      }

      processIncomingPacket(
          packetLength);
    }
  }

  const uint32_t now = millis();

  if (heartbeatEstablished &&
      now - lastHeartbeatMs >
          HEARTBEAT_TIMEOUT_MS) {

    enterLinkLossSafeState();
  }

  if (controllerKnown &&
      now - lastStateMs >=
          STATE_INTERVAL_MS) {

    lastStateMs = now;

    sendState();
  }
}
