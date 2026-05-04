/*
 * Safe Drive — Driver Drowsiness Detection  v7
 * OV5640 · GRAYSCALE → RGB888 (Y,Y,Y) → face detection + eye variance
 *
 * v7 fixes:
 *  - Added WiFi AP  (SSID: ESP32-CAM-AP, matches Android app)
 *  - Added MJPEG stream on port 81  (/stream)
 *  - Added LED control on port 80   (/led?state=blink|off)  GPIO 21 (was wrong GPIO 4)
 *  - grab_mode → CAMERA_GRAB_LATEST for fresh frames to both ML and stream
 *  - Stream converts GRAYSCALE frames to JPEG via frame2jpg (no pixel format change,
 *    keeps grayscale stable for ML inference)
 */

#include <Arduino.h>
#include "esp_camera.h"
#include "img_converters.h"          /* frame2jpg */
#include <WiFi.h>
#include "esp_http_server.h"
#include "human_face_detect_msr01.hpp"
#include "human_face_detect_mnp01.hpp"

/* ── WiFi credentials — must match Android app ──────────────────────── */
static const char *AP_SSID = "ESP32-CAM-AP";
static const char *AP_PASS = "fiwi@768FU$#Nooo";

/* ── Camera pins — Freenove ESP32-S3-WROOM ─────────────────────────── */
#define CAM_PWDN   -1
#define CAM_RESET  -1
#define CAM_XCLK   15
#define CAM_SIOD    4
#define CAM_SIOC    5
#define CAM_D7     11
#define CAM_D6      9
#define CAM_D5      8
#define CAM_D4     10
#define CAM_D3     12
#define CAM_D2     18
#define CAM_D1     17
#define CAM_D0     16
#define CAM_VSYNC   6
#define CAM_HREF    7
#define CAM_PCLK   13

/* ── Alert GPIO ─────────────────────────────────────────────────────── */
#define IR_LED_PIN    48
#define BUZZER_PIN    47
#define ALERT_LED_PIN 21   /* FIX: ArduinoCode.txt wrongly used GPIO 4 (AI-Thinker flash) */

/* ── Frame size ─────────────────────────────────────────────────────── */
#define FRAME_W  320
#define FRAME_H  240

/* ── Eye-state: luma variance threshold
 *   Open eye ≈ 1500-6000 · Closed eye ≈ 100-700                      */
#define EYE_VAR_THRESHOLD  700.0f

/* ── Drowsiness counters (≈ 5-8 fps) ───────────────────────────────── */
#define ALERT_L1_FRAMES  15
#define ALERT_L2_FRAMES  40
#define ALERT_L3_FRAMES  80

/* ── ML detectors ───────────────────────────────────────────────────── */
static HumanFaceDetectMSR01 *s_stage1 = nullptr;
static HumanFaceDetectMNP01 *s_stage2 = nullptr;

/* ── State ──────────────────────────────────────────────────────────── */
static int      s_closed_frames = 0;
static int      s_alert_level   = 0;
static uint8_t *s_rgb_buf       = nullptr;

/* ── LED blink state (set by HTTP handler, used in main loop) ───────── */
static volatile bool g_blink_active = false;

/* ══════════════════════════════════════════════════════════════════════
 * init_camera
 * ══════════════════════════════════════════════════════════════════════ */
static bool init_camera()
{
    camera_config_t cfg = {
        .pin_pwdn     = CAM_PWDN,
        .pin_reset    = CAM_RESET,
        .pin_xclk     = CAM_XCLK,
        .pin_sscb_sda = CAM_SIOD,
        .pin_sscb_scl = CAM_SIOC,
        .pin_d7       = CAM_D7,
        .pin_d6       = CAM_D6,
        .pin_d5       = CAM_D5,
        .pin_d4       = CAM_D4,
        .pin_d3       = CAM_D3,
        .pin_d2       = CAM_D2,
        .pin_d1       = CAM_D1,
        .pin_d0       = CAM_D0,
        .pin_vsync    = CAM_VSYNC,
        .pin_href     = CAM_HREF,
        .pin_pclk     = CAM_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        /* GRAYSCALE: pure Y channel — avoids JPEG/YUV decoder crashes on ML path */
        .pixel_format = PIXFORMAT_GRAYSCALE,
        .frame_size   = FRAMESIZE_QVGA,   /* 320×240 */
        .jpeg_quality = 12,
        .fb_count     = 2,
        .fb_location  = CAMERA_FB_IN_PSRAM,
        /* FIX: GRAB_LATEST so both the ML loop and stream handler always
         * get a fresh frame without blocking each other                  */
        .grab_mode    = CAMERA_GRAB_LATEST,
    };

    if (esp_camera_init(&cfg) != ESP_OK) {
        Serial.println("Camera init failed");
        return false;
    }

    sensor_t *s = esp_camera_sensor_get();
    Serial.printf("Sensor PID: 0x%04X\n", s->id.PID);
    s->set_vflip(s,         1);
    s->set_hmirror(s,       0);
    s->set_brightness(s,    1);
    s->set_contrast(s,      2);
    s->set_sharpness(s,     2);
    s->set_exposure_ctrl(s, 1);
    s->set_aec2(s,          1);
    s->set_gainceiling(s,   GAINCEILING_4X);
    return true;
}

/* ══════════════════════════════════════════════════════════════════════
 * eye_variance
 * ══════════════════════════════════════════════════════════════════════ */
static float eye_variance(const uint8_t *rgb, int fw, int fh,
                           int cx, int cy, int hw, int hh)
{
    int x0 = max(0, cx - hw), x1 = min(fw - 1, cx + hw);
    int y0 = max(0, cy - hh), y1 = min(fh - 1, cy + hh);
    if (x0 >= x1 || y0 >= y1) return 99999.0f;

    uint32_t sum = 0;
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            sum += rgb[(y * fw + x) * 3];
            n++;
        }
    float mean = (float)sum / n;

    float vsum = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float d = (float)rgb[(y * fw + x) * 3] - mean;
            vsum += d * d;
        }
    return vsum / n;
}

/* ══════════════════════════════════════════════════════════════════════
 * set_alert
 * ══════════════════════════════════════════════════════════════════════ */
static void set_alert(int level)
{
    if (level == s_alert_level) return;
    s_alert_level = level;

    if (level == 0) {
        digitalWrite(ALERT_LED_PIN, LOW);
        digitalWrite(BUZZER_PIN,    LOW);
        return;
    }

    Serial.printf("[ALERT] Level %d\n", level);
    digitalWrite(ALERT_LED_PIN, HIGH);
    for (int i = 0; i < level; i++) {
        digitalWrite(BUZZER_PIN, HIGH);
        delay(150 * level);
        digitalWrite(BUZZER_PIN, LOW);
        if (i < level - 1) delay(120);
    }
    if (level < 3) {
        delay(200);
        digitalWrite(ALERT_LED_PIN, LOW);
    }
}

/* ══════════════════════════════════════════════════════════════════════
 * HTTP: MJPEG stream handler  (port 81, /stream)
 * Runs in httpd worker task — independent of ML main loop.
 * Grabs its own camera frame, converts GRAYSCALE→JPEG, sends multipart.
 * ══════════════════════════════════════════════════════════════════════ */
static esp_err_t stream_handler(httpd_req_t *req)
{
    static const char *BOUNDARY = "esp32";
    static const char *HDR_PART =
        "Content-Type: multipart/x-mixed-replace; boundary=esp32\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: keep-alive\r\n\r\n";

    esp_err_t res = httpd_resp_set_type(req,
        "multipart/x-mixed-replace; boundary=esp32");
    if (res != ESP_OK) return res;
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    /* Send opening headers */
    res = httpd_resp_send_chunk(req, HDR_PART, strlen(HDR_PART));
    if (res != ESP_OK) return res;

    Serial.println("[Stream] Client connected");

    char part_hdr[128];
    while (true) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            vTaskDelay(pdMS_TO_TICKS(30));
            continue;
        }

        /* Convert GRAYSCALE frame to JPEG for the Android MJPEG parser */
        uint8_t *jpg_buf = nullptr;
        size_t   jpg_len = 0;
        bool ok = frame2jpg(fb, 80, &jpg_buf, &jpg_len);
        esp_camera_fb_return(fb);          /* return immediately — don't hold it */

        if (!ok || !jpg_buf) continue;

        /* Multipart part header */
        int hlen = snprintf(part_hdr, sizeof(part_hdr),
            "--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
            BOUNDARY, (unsigned)jpg_len);

        res = httpd_resp_send_chunk(req, part_hdr, hlen);
        if (res == ESP_OK)
            res = httpd_resp_send_chunk(req, (const char *)jpg_buf, jpg_len);
        if (res == ESP_OK)
            res = httpd_resp_send_chunk(req, "\r\n", 2);

        free(jpg_buf);

        if (res != ESP_OK) break;   /* client disconnected */
    }

    Serial.println("[Stream] Client disconnected");
    return ESP_OK;
}

/* ══════════════════════════════════════════════════════════════════════
 * HTTP: LED control handler  (port 80, /led?state=blink|off)
 * FIX: now controls ALERT_LED_PIN (GPIO 21), not the wrong GPIO 4
 * ══════════════════════════════════════════════════════════════════════ */
static esp_err_t led_handler(httpd_req_t *req)
{
    char query[32] = {0};
    httpd_req_get_url_query_str(req, query, sizeof(query));

    if (strstr(query, "blink")) {
        g_blink_active = true;
        Serial.println("[LED] Blink ON");
    } else if (strstr(query, "off")) {
        g_blink_active = false;
        digitalWrite(ALERT_LED_PIN, LOW);
        Serial.println("[LED] OFF");
    }

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_sendstr(req, g_blink_active ? "blinking" : "off");
    return ESP_OK;
}

/* ══════════════════════════════════════════════════════════════════════
 * start_servers — port 80 (LED) + port 81 (stream)
 * ══════════════════════════════════════════════════════════════════════ */
static void start_servers()
{
    /* ── Port 80: LED control ── */
    httpd_handle_t ctrl_server = nullptr;
    httpd_config_t ctrl_cfg    = HTTPD_DEFAULT_CONFIG();
    ctrl_cfg.server_port       = 80;
    ctrl_cfg.ctrl_port         = 32768;   /* avoid clash with stream server */

    if (httpd_start(&ctrl_server, &ctrl_cfg) == ESP_OK) {
        httpd_uri_t led_uri = {
            .uri     = "/led",
            .method  = HTTP_GET,
            .handler = led_handler,
        };
        httpd_register_uri_handler(ctrl_server, &led_uri);
        Serial.println("[HTTP] LED ctrl  → http://192.168.4.1/led");
    }

    /* ── Port 81: MJPEG stream ── */
    httpd_handle_t stream_server = nullptr;
    httpd_config_t stream_cfg    = HTTPD_DEFAULT_CONFIG();
    stream_cfg.server_port       = 81;
    stream_cfg.ctrl_port         = 32769;
    stream_cfg.max_resp_headers  = 8;

    if (httpd_start(&stream_server, &stream_cfg) == ESP_OK) {
        httpd_uri_t stream_uri = {
            .uri     = "/stream",
            .method  = HTTP_GET,
            .handler = stream_handler,
        };
        httpd_register_uri_handler(stream_server, &stream_uri);
        Serial.println("[HTTP] MJPEG stream → http://192.168.4.1:81/stream");
    }
}

/* ══════════════════════════════════════════════════════════════════════
 * setup
 * ══════════════════════════════════════════════════════════════════════ */
void setup()
{
    Serial.begin(115200);
    delay(2000);

    pinMode(IR_LED_PIN,    OUTPUT); digitalWrite(IR_LED_PIN,    HIGH);
    pinMode(BUZZER_PIN,    OUTPUT); digitalWrite(BUZZER_PIN,    LOW);
    pinMode(ALERT_LED_PIN, OUTPUT); digitalWrite(ALERT_LED_PIN, LOW);

    Serial.println("\nSafe Drive v7 — GRAY + WiFi stream");
    Serial.printf("Heap: %u KB  PSRAM: %u KB\n",
                  ESP.getFreeHeap() / 1024, ESP.getFreePsram() / 1024);

    /* RGB888 output buffer in PSRAM (320×240×3 = 225 KB) */
    s_rgb_buf = (uint8_t *)heap_caps_malloc(FRAME_W * FRAME_H * 3,
                                             MALLOC_CAP_SPIRAM);
    if (!s_rgb_buf) {
        Serial.println("PSRAM alloc failed — halting");
        while (true) delay(1000);
    }

    s_stage1 = new HumanFaceDetectMSR01(0.05F, 0.5F, 10, 0.3F);
    s_stage2 = new HumanFaceDetectMNP01(0.30F, 0.3F, 5);
    Serial.println("ML detectors ready");

    if (!init_camera()) {
        Serial.println("Camera failed — halting");
        while (true) delay(1000);
    }

    /* Warmup: discard frames while AEC settles */
    Serial.print("Warming up");
    for (int i = 0; i < 8; i++) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb) esp_camera_fb_return(fb);
        delay(120);
        Serial.print(".");
    }
    Serial.println(" done");

    /* ── WiFi AP ── */
    WiFi.softAP(AP_SSID, AP_PASS, 1, true, 4);   /* ch1, hidden, max 4 clients */
    Serial.printf("WiFi AP: %s  IP: %s\n", AP_SSID,
                  WiFi.softAPIP().toString().c_str());

    /* ── HTTP servers ── */
    start_servers();

    Serial.println("Ready — face the camera");
    Serial.println("────────────────────────────────────");
}

/* ══════════════════════════════════════════════════════════════════════
 * loop  — ML detection + non-blocking LED blink
 * ══════════════════════════════════════════════════════════════════════ */
void loop()
{
    /* ── Non-blocking LED blink (10 Hz) controlled by HTTP handler ───── */
    if (g_blink_active) {
        digitalWrite(ALERT_LED_PIN, (millis() / 100) % 2);
    }

    /* ── Capture grayscale frame ─────────────────────────────────────── */
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) { delay(30); return; }

    /* ── Gray → RGB888 (inline) ──────────────────────────────────────── */
    const uint8_t *gray = fb->buf;
    uint8_t *dst = s_rgb_buf;
    for (int i = 0; i < FRAME_W * FRAME_H; i++) {
        uint8_t y = gray[i];
        *dst++ = y; *dst++ = y; *dst++ = y;
    }
    esp_camera_fb_return(fb);

    /* One-time brightness check */
    static bool checked = false;
    if (!checked) {
        checked = true;
        uint32_t sum = 0;
        for (int i = 0; i < FRAME_W * FRAME_H; i++) sum += s_rgb_buf[i * 3];
        int avg = (int)(sum / (FRAME_W * FRAME_H));
        Serial.printf("Image check: avg luma=%d/255\n", avg);
        if (avg < 10)
            Serial.println("WARNING: image very dark — check IR LED / lighting");
    }

    /* ── Face detection ──────────────────────────────────────────────── */
    yield();
    auto &candidates = s_stage1->infer(s_rgb_buf, {FRAME_H, FRAME_W, 3});
    yield();
    auto &results    = s_stage2->infer(s_rgb_buf, {FRAME_H, FRAME_W, 3}, candidates);
    yield();

    static uint32_t frame_n = 0;
    frame_n++;

    if (results.empty()) {
        if (frame_n % 20 == 0)
            Serial.printf("No face (frame %u)\n", frame_n);
        s_closed_frames = 0;
        set_alert(0);
        return;
    }

    /* ── Eye-state classification ────────────────────────────────────── */
    bool eyes_closed = false;
    const auto &face = results.front();

    if (face.keypoint.size() >= 4) {
        int lex = face.keypoint[0], ley = face.keypoint[1];
        int rex = face.keypoint[2], rey = face.keypoint[3];
        int fw  = abs(face.box[2] - face.box[0]);
        int fh  = abs(face.box[3] - face.box[1]);
        int hw  = max(6, fw / 6);
        int hh  = max(4, fh / 8);

        float lv  = eye_variance(s_rgb_buf, FRAME_W, FRAME_H, lex, ley, hw, hh);
        float rv  = eye_variance(s_rgb_buf, FRAME_W, FRAME_H, rex, rey, hw, hh);
        float avg = (lv + rv) * 0.5f;
        eyes_closed = (avg < EYE_VAR_THRESHOLD);

        if (frame_n % 5 == 0) {
            Serial.printf(
                "face[%d,%d→%d,%d] eye L=%.0f R=%.0f avg=%.0f  %s  streak=%d\n",
                face.box[0], face.box[1], face.box[2], face.box[3],
                lv, rv, avg,
                eyes_closed ? "CLOSED" : "open",
                s_closed_frames);
        }
    } else {
        if (frame_n % 20 == 0)
            Serial.printf("Face box, no landmarks (kp=%d)\n",
                          (int)face.keypoint.size());
    }

    /* ── Drowsiness state machine ────────────────────────────────────── */
    if (eyes_closed) {
        s_closed_frames++;
        if      (s_closed_frames >= ALERT_L3_FRAMES) set_alert(3);
        else if (s_closed_frames >= ALERT_L2_FRAMES) set_alert(2);
        else if (s_closed_frames >= ALERT_L1_FRAMES) set_alert(1);
    } else {
        s_closed_frames = 0;
        set_alert(0);
    }
}
