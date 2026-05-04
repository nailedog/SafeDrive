/*
 * Safe Drive — Live Camera Stream
 * MJPEG over WiFi AP
 *
 * 1. Флэш: pio run -e preview -t upload
 * 2. Подключись к WiFi "SafeDrive-Cam" (без пароля)
 * 3. Открой http://192.168.4.1/ в браузере
 */

#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>

/* ── Camera pins ────────────────────────────────────────────────────── */
#define CAM_PWDN  -1
#define CAM_RESET -1
#define CAM_XCLK  15
#define CAM_SIOD   4
#define CAM_SIOC   5
#define CAM_D7    11
#define CAM_D6     9
#define CAM_D5     8
#define CAM_D4    10
#define CAM_D3    12
#define CAM_D2    18
#define CAM_D1    17
#define CAM_D0    16
#define CAM_VSYNC  6
#define CAM_HREF   7
#define CAM_PCLK  13
#define IR_LED_PIN 48

static WiFiServer tcpServer(80);

/* ══════════════════════════════════════════════════════════════════════ */
static bool init_camera()
{
    camera_config_t cfg = {};
    cfg.pin_pwdn     = CAM_PWDN;   cfg.pin_reset    = CAM_RESET;
    cfg.pin_xclk     = CAM_XCLK;   cfg.pin_sscb_sda = CAM_SIOD;
    cfg.pin_sscb_scl = CAM_SIOC;   cfg.pin_d7       = CAM_D7;
    cfg.pin_d6       = CAM_D6;     cfg.pin_d5       = CAM_D5;
    cfg.pin_d4       = CAM_D4;     cfg.pin_d3       = CAM_D3;
    cfg.pin_d2       = CAM_D2;     cfg.pin_d1       = CAM_D1;
    cfg.pin_d0       = CAM_D0;     cfg.pin_vsync    = CAM_VSYNC;
    cfg.pin_href     = CAM_HREF;   cfg.pin_pclk     = CAM_PCLK;
    cfg.xclk_freq_hz = 20000000;
    cfg.ledc_timer   = LEDC_TIMER_0;
    cfg.ledc_channel = LEDC_CHANNEL_0;
    cfg.pixel_format = PIXFORMAT_JPEG;
    cfg.frame_size   = FRAMESIZE_QVGA;  /* 320×240 */
    cfg.jpeg_quality = 12;
    cfg.fb_count     = 2;
    cfg.fb_location  = CAMERA_FB_IN_PSRAM;
    cfg.grab_mode    = CAMERA_GRAB_LATEST;

    if (esp_camera_init(&cfg) != ESP_OK) return false;

    sensor_t *s = esp_camera_sensor_get();
    s->set_vflip(s, 1);
    s->set_hmirror(s, 0);
    s->set_brightness(s, 1);
    s->set_contrast(s, 1);
    s->set_saturation(s, 0);
    s->set_whitebal(s, 1);
    s->set_awb_gain(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_aec2(s, 1);
    s->set_gainceiling(s, GAINCEILING_4X);
    return true;
}

/* ── Send HTML page ─────────────────────────────────────────────────── */
static void sendPage(WiFiClient &client)
{
    client.print(
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html\r\n\r\n"
        "<!DOCTYPE html><html><head>"
        "<meta charset='utf-8'><title>Safe Drive Camera</title>"
        "<style>body{margin:0;background:#000;display:flex;"
        "justify-content:center;align-items:center;height:100vh}"
        "img{max-width:100%;max-height:100vh}</style>"
        "</head><body>"
        "<img src='/stream'>"
        "</body></html>\r\n");
}

/* ── Send MJPEG stream (blocks until client disconnects) ────────────── */
static void sendStream(WiFiClient &client)
{
    client.print(
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: multipart/x-mixed-replace; boundary=esp32\r\n"
        "Cache-Control: no-cache\r\n\r\n");

    Serial.println("Stream started");
    while (client.connected()) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) { delay(30); continue; }

        client.printf(
            "--esp32\r\n"
            "Content-Type: image/jpeg\r\n"
            "Content-Length: %u\r\n\r\n",
            (unsigned)fb->len);
        client.write(fb->buf, fb->len);
        client.print("\r\n");

        esp_camera_fb_return(fb);
    }
    Serial.println("Stream ended");
}

/* ══════════════════════════════════════════════════════════════════════ */
void setup()
{
    Serial.begin(115200);
    delay(1000);

    pinMode(IR_LED_PIN, OUTPUT);
    digitalWrite(IR_LED_PIN, HIGH);

    Serial.println("\nSafe Drive — Camera Test");

    if (!init_camera()) {
        Serial.println("Camera init FAILED");
        while (true) delay(1000);
    }
    Serial.printf("Camera OK  PSRAM free: %u KB\n", ESP.getFreePsram() / 1024);

    WiFi.softAP("SafeDrive-Cam");
    Serial.printf("WiFi: SafeDrive-Cam (no password)\n");
    Serial.printf("Open: http://%s/\n", WiFi.softAPIP().toString().c_str());

    tcpServer.begin();
    Serial.println("Server ready — waiting for browser...");
}

void loop()
{
    WiFiClient client = tcpServer.accept();
    if (!client) return;

    Serial.printf("Client: %s\n", client.remoteIP().toString().c_str());

    /* Read HTTP request line */
    String reqLine = client.readStringUntil('\n');
    Serial.println(reqLine);

    /* Drain remaining headers */
    while (client.connected()) {
        String line = client.readStringUntil('\n');
        if (line == "\r" || line.isEmpty()) break;
    }

    if (reqLine.indexOf("/stream") >= 0) {
        sendStream(client);          /* blocks until client closes */
    } else {
        sendPage(client);            /* sends HTML then returns    */
        delay(10);
    }

    client.stop();
}
