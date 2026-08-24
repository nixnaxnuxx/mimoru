#include <Arduino.h>
#include <WiFi.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "img_converters.h"
#include "esp_heap_caps.h"

// ============================================================
// MIMORU ESP32-CAM - STABLE QVGA STREAM
// Target: AI Thinker ESP32-CAM + GC2145 + PSRAM
// ============================================================

// ---------------- Wi-Fi ----------------
// Replace with your current hotspot/Wi-Fi values.
constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
constexpr char CAMERA_HOSTNAME[] = "mimoru-camera";

// ---------------- Camera settings ----------------
constexpr framesize_t CAMERA_FRAME_SIZE = FRAMESIZE_QVGA;  // 320x240
constexpr uint8_t SOFTWARE_JPEG_QUALITY = 40;
constexpr int STREAM_FPS = 5;
constexpr int CAMERA_XCLK_HZ = 20000000;
constexpr bool CAMERA_VFLIP = false;
constexpr bool CAMERA_HMIRROR = false;

// ---------------- HTTP ----------------
constexpr uint16_t CONTROL_PORT = 80;
constexpr uint16_t STREAM_PORT = 81;

// ---------------- AI Thinker pins ----------------
constexpr int PWDN_GPIO_NUM = 32;
constexpr int RESET_GPIO_NUM = -1;
constexpr int XCLK_GPIO_NUM = 0;
constexpr int SIOD_GPIO_NUM = 26;
constexpr int SIOC_GPIO_NUM = 27;
constexpr int Y9_GPIO_NUM = 35;
constexpr int Y8_GPIO_NUM = 34;
constexpr int Y7_GPIO_NUM = 39;
constexpr int Y6_GPIO_NUM = 36;
constexpr int Y5_GPIO_NUM = 21;
constexpr int Y4_GPIO_NUM = 19;
constexpr int Y3_GPIO_NUM = 18;
constexpr int Y2_GPIO_NUM = 5;
constexpr int VSYNC_GPIO_NUM = 25;
constexpr int HREF_GPIO_NUM = 23;
constexpr int PCLK_GPIO_NUM = 22;

// ---------------- Globals ----------------
httpd_handle_t controlServer = nullptr;
httpd_handle_t streamServer = nullptr;
SemaphoreHandle_t cameraMutex = nullptr;

constexpr size_t JPEG_BUFFER_CAPACITY = 128 * 1024;
uint8_t* jpegBuffer = nullptr;
bool jpegBufferInPsram = false;
unsigned long lastWifiAttemptMs = 0;

constexpr char STREAM_CONTENT_TYPE[] =
    "multipart/x-mixed-replace;boundary=frame";
constexpr char STREAM_BOUNDARY[] = "\r\n--frame\r\n";
constexpr char STREAM_PART_HEADER[] =
    "Content-Type: image/jpeg\r\n"
    "Content-Length: %u\r\n"
    "Cache-Control: no-store\r\n"
    "\r\n";

// ---------------- Full-screen page ----------------
const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
  <title>Mimoru Camera</title>
  <style>
    html, body {
      margin: 0;
      padding: 0;
      width: 100%;
      height: 100%;
      background: #000;
      overflow: hidden;
      font-family: Arial, sans-serif;
    }
    body {
      display: flex;
      align-items: center;
      justify-content: center;
    }
    #stream {
      width: 100vw;
      height: 100vh;
      object-fit: contain;
      display: block;
      background: #000;
    }
    #title {
      position: fixed;
      top: 12px;
      left: 12px;
      padding: 7px 10px;
      border-radius: 7px;
      background: rgba(0,0,0,0.55);
      color: white;
      font-size: 17px;
      z-index: 10;
    }
    #fullscreen {
      position: fixed;
      top: 12px;
      right: 12px;
      padding: 8px 12px;
      border: 1px solid rgba(255,255,255,0.55);
      border-radius: 7px;
      background: rgba(0,0,0,0.60);
      color: white;
      font-size: 15px;
      cursor: pointer;
      z-index: 10;
    }
  </style>
</head>
<body>
  <div id="title">Mimoru Camera</div>
  <button id="fullscreen" onclick="goFullscreen()">Fullscreen</button>
  <img id="stream" alt="Mimoru camera stream">
  <script>
    const streamUrl = `http://${location.hostname}:81/stream`;
    document.getElementById('stream').src = streamUrl;
    function goFullscreen() {
      if (document.documentElement.requestFullscreen) {
        document.documentElement.requestFullscreen();
      }
    }
  </script>
</body>
</html>
)HTML";

// ============================================================
// JPEG encoder output writer
// ============================================================
struct JpegWriter {
  uint8_t* data;
  size_t capacity;
  size_t length;
  bool overflow;
};

size_t jpegWriteCallback(void* argument,
                         size_t index,
                         const void* data,
                         size_t length) {
  JpegWriter* writer = static_cast<JpegWriter*>(argument);
  if (writer == nullptr || writer->data == nullptr || data == nullptr) {
    return 0;
  }
  if (index + length > writer->capacity) {
    writer->overflow = true;
    return 0;
  }
  memcpy(writer->data + index, data, length);
  writer->length = index + length;
  return length;
}

bool encodeFrameToJpeg(camera_fb_t* frame, size_t& jpegLength) {
  jpegLength = 0;
  if (frame == nullptr || jpegBuffer == nullptr) return false;

  JpegWriter writer = {
      jpegBuffer,
      JPEG_BUFFER_CAPACITY,
      0,
      false
  };

  const bool converted = frame2jpg_cb(
      frame,
      SOFTWARE_JPEG_QUALITY,
      jpegWriteCallback,
      &writer);

  if (!converted || writer.overflow || writer.length == 0) return false;
  jpegLength = writer.length;
  return true;
}

// ============================================================
// HTTP handlers
// ============================================================
esp_err_t indexHandler(httpd_req_t* request) {
  httpd_resp_set_type(request, "text/html");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store, no-cache, must-revalidate");
  return httpd_resp_send(request, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

esp_err_t statusHandler(httpd_req_t* request) {
  sensor_t* sensor = esp_camera_sensor_get();
  const IPAddress ip = WiFi.localIP();
  char json[512];

  snprintf(
      json,
      sizeof(json),
      "{\"connected\":%s,\"ip\":\"%u.%u.%u.%u\",\"rssi\":%ld,"
      "\"psram\":%s,\"psram_size\":%u,\"free_psram\":%u,"
      "\"free_heap\":%u,\"sensor_pid\":%u,\"width\":320,"
      "\"height\":240,\"fps\":%d,\"jpeg_quality\":%u}",
      WiFi.status() == WL_CONNECTED ? "true" : "false",
      ip[0], ip[1], ip[2], ip[3],
      static_cast<long>(WiFi.RSSI()),
      psramFound() ? "true" : "false",
      static_cast<unsigned int>(ESP.getPsramSize()),
      static_cast<unsigned int>(ESP.getFreePsram()),
      static_cast<unsigned int>(ESP.getFreeHeap()),
      sensor != nullptr ? static_cast<unsigned int>(sensor->id.PID) : 0,
      STREAM_FPS,
      SOFTWARE_JPEG_QUALITY);

  httpd_resp_set_type(request, "application/json");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, json, HTTPD_RESP_USE_STRLEN);
}

esp_err_t captureHandler(httpd_req_t* request) {
  if (cameraMutex == nullptr ||
      xSemaphoreTake(cameraMutex, pdMS_TO_TICKS(3000)) != pdTRUE) {
    httpd_resp_send_err(request, HTTPD_503_SERVICE_UNAVAILABLE, "Camera busy");
    return ESP_FAIL;
  }

  camera_fb_t* frame = esp_camera_fb_get();
  if (frame == nullptr) {
    xSemaphoreGive(cameraMutex);
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Camera capture failed");
    return ESP_FAIL;
  }

  size_t jpegLength = 0;
  const bool converted = encodeFrameToJpeg(frame, jpegLength);
  esp_camera_fb_return(frame);

  if (!converted) {
    xSemaphoreGive(cameraMutex);
    Serial.println("ERROR: JPEG conversion failed.");
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "JPEG conversion failed");
    return ESP_FAIL;
  }

  httpd_resp_set_type(request, "image/jpeg");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store, no-cache, must-revalidate");

  const esp_err_t result = httpd_resp_send(
      request,
      reinterpret_cast<const char*>(jpegBuffer),
      jpegLength);

  xSemaphoreGive(cameraMutex);
  return result;
}

esp_err_t streamHandler(httpd_req_t* request) {
  esp_err_t result = httpd_resp_set_type(request, STREAM_CONTENT_TYPE);
  if (result != ESP_OK) return result;

  httpd_resp_set_hdr(request, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(request, "Cache-Control", "no-store, no-cache, must-revalidate");
  httpd_resp_set_hdr(request, "Pragma", "no-cache");

  char header[128];
  Serial.println("Stream client connected.");

  while (true) {
    const unsigned long frameStart = millis();

    if (cameraMutex == nullptr ||
        xSemaphoreTake(cameraMutex, pdMS_TO_TICKS(3000)) != pdTRUE) {
      Serial.println("WARNING: Camera mutex timeout.");
      result = ESP_FAIL;
      break;
    }

    camera_fb_t* frame = esp_camera_fb_get();
    if (frame == nullptr) {
      xSemaphoreGive(cameraMutex);
      Serial.println("WARNING: Camera capture failed.");
      result = ESP_FAIL;
      break;
    }

    size_t jpegLength = 0;
    const bool converted = encodeFrameToJpeg(frame, jpegLength);
    esp_camera_fb_return(frame);

    if (!converted) {
      xSemaphoreGive(cameraMutex);
      Serial.println("WARNING: Stream JPEG conversion failed.");
      result = ESP_FAIL;
      break;
    }

    result = httpd_resp_send_chunk(
        request,
        STREAM_BOUNDARY,
        strlen(STREAM_BOUNDARY));

    if (result == ESP_OK) {
      const int headerLength = snprintf(
          header,
          sizeof(header),
          STREAM_PART_HEADER,
          static_cast<unsigned int>(jpegLength));
      result = httpd_resp_send_chunk(request, header, headerLength);
    }

    if (result == ESP_OK) {
      result = httpd_resp_send_chunk(
          request,
          reinterpret_cast<const char*>(jpegBuffer),
          jpegLength);
    }

    xSemaphoreGive(cameraMutex);

    if (result != ESP_OK) {
      Serial.println("Stream client disconnected.");
      break;
    }

    const unsigned long targetPeriod =
        1000UL / static_cast<unsigned long>(STREAM_FPS);
    const unsigned long elapsed = millis() - frameStart;

    if (elapsed < targetPeriod) {
      vTaskDelay(pdMS_TO_TICKS(targetPeriod - elapsed));
    } else {
      taskYIELD();
    }
  }

  return result;
}

// ============================================================
// Servers
// ============================================================
void startServers() {
  httpd_config_t controlConfig = HTTPD_DEFAULT_CONFIG();
  controlConfig.server_port = CONTROL_PORT;
  controlConfig.max_uri_handlers = 6;
  controlConfig.lru_purge_enable = true;
  controlConfig.stack_size = 4096;

  if (httpd_start(&controlServer, &controlConfig) == ESP_OK) {
    const httpd_uri_t indexUri = {"/", HTTP_GET, indexHandler, nullptr};
    const httpd_uri_t statusUri = {"/status", HTTP_GET, statusHandler, nullptr};
    const httpd_uri_t captureUri = {"/capture", HTTP_GET, captureHandler, nullptr};

    httpd_register_uri_handler(controlServer, &indexUri);
    httpd_register_uri_handler(controlServer, &statusUri);
    httpd_register_uri_handler(controlServer, &captureUri);

    Serial.println("Control server started on port 80.");
  } else {
    Serial.println("ERROR: Control server failed to start.");
  }

  httpd_config_t streamConfig = HTTPD_DEFAULT_CONFIG();
  streamConfig.server_port = STREAM_PORT;
  streamConfig.ctrl_port = controlConfig.ctrl_port + 1;
  streamConfig.max_uri_handlers = 2;
  streamConfig.lru_purge_enable = true;
  streamConfig.stack_size = 8192;

  if (httpd_start(&streamServer, &streamConfig) == ESP_OK) {
    const httpd_uri_t streamUri = {"/stream", HTTP_GET, streamHandler, nullptr};
    httpd_register_uri_handler(streamServer, &streamUri);
    Serial.println("Stream server started on port 81.");
  } else {
    Serial.println("ERROR: Stream server failed to start.");
  }
}

// ============================================================
// Camera
// ============================================================
bool initialiseCamera() {
  const bool hasPsram = psramFound();

  Serial.printf("PSRAM detected: %s\n", hasPsram ? "YES" : "NO");
  Serial.printf("PSRAM size: %u bytes\n",
                static_cast<unsigned int>(ESP.getPsramSize()));
  Serial.printf("Free PSRAM before camera: %u bytes\n",
                static_cast<unsigned int>(ESP.getFreePsram()));
  Serial.printf("Free heap before camera: %u bytes\n",
                static_cast<unsigned int>(ESP.getFreeHeap()));

  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = CAMERA_XCLK_HZ;

  // GC2145 is captured as RGB565; JPEG is produced in software.
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = CAMERA_FRAME_SIZE;
  config.jpeg_quality = 12;  // ignored for RGB565 capture
  config.fb_count = 1;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = hasPsram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  const esp_err_t error = esp_camera_init(&config);
  if (error != ESP_OK) {
    Serial.printf("ERROR: Camera init failed: 0x%X\n", error);
    return false;
  }

  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor != nullptr) {
    Serial.printf("Camera sensor PID: 0x%02X\n", sensor->id.PID);
    sensor->set_framesize(sensor, CAMERA_FRAME_SIZE);
    sensor->set_vflip(sensor, CAMERA_VFLIP ? 1 : 0);
    sensor->set_hmirror(sensor, CAMERA_HMIRROR ? 1 : 0);
  }

  // One reusable JPEG buffer. Prefer PSRAM so frame-to-frame malloc/free
  // does not fragment internal heap.
  if (hasPsram) {
    jpegBuffer = static_cast<uint8_t*>(
        heap_caps_malloc(
            JPEG_BUFFER_CAPACITY,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    jpegBufferInPsram = jpegBuffer != nullptr;
  }

  if (jpegBuffer == nullptr) {
    jpegBuffer = static_cast<uint8_t*>(malloc(JPEG_BUFFER_CAPACITY));
    jpegBufferInPsram = false;
  }

  if (jpegBuffer == nullptr) {
    Serial.println("ERROR: Could not allocate JPEG output buffer.");
    return false;
  }

  cameraMutex = xSemaphoreCreateMutex();
  if (cameraMutex == nullptr) {
    Serial.println("ERROR: Could not create camera mutex.");
    return false;
  }

  Serial.printf("JPEG buffer: %u bytes in %s\n",
                static_cast<unsigned int>(JPEG_BUFFER_CAPACITY),
                jpegBufferInPsram ? "PSRAM" : "internal RAM");
  Serial.printf("Free PSRAM after camera: %u bytes\n",
                static_cast<unsigned int>(ESP.getFreePsram()));
  Serial.printf("Free heap after camera: %u bytes\n",
                static_cast<unsigned int>(ESP.getFreeHeap()));
  Serial.println("Camera ready: RGB565 QVGA -> software JPEG.");

  return true;
}

// ============================================================
// Wi-Fi
// ============================================================
void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setHostname(CAMERA_HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to Wi-Fi");
  const unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000UL) {
    delay(300);
    Serial.print('.');
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    const String ip = WiFi.localIP().toString();
    Serial.printf("Wi-Fi connected. RSSI: %ld dBm\n",
                  static_cast<long>(WiFi.RSSI()));
    Serial.printf("Open this page: http://%s/\n", ip.c_str());
    Serial.printf("Stream URL:   http://%s:%u/stream\n", ip.c_str(), STREAM_PORT);
    Serial.printf("Capture URL:  http://%s/capture\n", ip.c_str());
    Serial.printf("Status URL:   http://%s/status\n", ip.c_str());
  } else {
    Serial.println("WARNING: Initial Wi-Fi connection timed out.");
  }
}

// ============================================================
// Setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("==========================================");
  Serial.println("MIMORU ESP32-CAM STABLE STREAM");
  Serial.println("QVGA RGB565 + reusable PSRAM JPEG buffer");
  Serial.println("==========================================");

  if (!initialiseCamera()) {
    Serial.println("FATAL: Camera setup failed.");
    while (true) delay(1000);
  }

  connectWifi();
  startServers();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED &&
      millis() - lastWifiAttemptMs >= 5000UL) {
    lastWifiAttemptMs = millis();
    Serial.println("Wi-Fi disconnected; reconnecting...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  delay(20);
}
