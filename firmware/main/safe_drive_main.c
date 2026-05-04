/*
 * Safe Drive - Driver Drowsiness Detection System
 *
 * Uses esp32-camera for frame capture and inter-frame motion analysis
 * as a drowsiness proxy. Low inter-frame motion sustained over multiple
 * frames triggers a multi-level alert (LED + buzzer).
 *
 * TODO: Integrate an ESP-DL v1.x ONNX face/eye model for proper
 *       EAR-based (Eye Aspect Ratio) detection. See:
 *       https://components.espressif.com/components/espressif/esp-dl
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_camera.h"
#include "driver/gpio.h"

static const char *TAG = "SAFE_DRIVE";

/* ── Camera pins (ESP32-S3 CAM WROOM with OV2640) ─────────────────── */
#define CAM_PIN_PWDN    -1
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK    15
#define CAM_PIN_SIOD    4
#define CAM_PIN_SIOC    5
#define CAM_PIN_D7      11
#define CAM_PIN_D6      9
#define CAM_PIN_D5      8
#define CAM_PIN_D4      10
#define CAM_PIN_D3      12
#define CAM_PIN_D2      18
#define CAM_PIN_D1      17
#define CAM_PIN_D0      16
#define CAM_PIN_VSYNC   6
#define CAM_PIN_HREF    7
#define CAM_PIN_PCLK    13

/* ── Alert GPIO ────────────────────────────────────────────────────── */
#define IR_LED_PIN      48
#define BUZZER_PIN      47
#define ALERT_LED_PIN   21

/* ── Drowsiness detection tuning ───────────────────────────────────── */
/* Sum of absolute differences on the downsampled frame below this
 * value is considered "no motion" (driver may be drowsy/asleep).
 * Increase if false alarms occur; decrease if misses occur.          */
#define MOTION_THRESHOLD        300

/* Consecutive low-motion frames before each alert level fires.
 * At 30 fps: 60 = 2 s, 150 = 5 s, 300 = 10 s                        */
#define ALERT_LEVEL1_FRAMES     60
#define ALERT_LEVEL2_FRAMES     150
#define ALERT_LEVEL3_FRAMES     300

/* Downsampled frame dimensions stored for inter-frame diff.
 * 80x60 = 4800 bytes in BSS — well within internal RAM budget.       */
#define DS_W    80
#define DS_H    60

/* ── Module state ──────────────────────────────────────────────────── */
static uint8_t s_prev_frame[DS_W * DS_H];
static int     s_low_motion_frames = 0;
static bool    s_prev_frame_valid  = false;

/* ── Camera init ───────────────────────────────────────────────────── */
static esp_err_t init_camera(void)
{
    camera_config_t config = {
        .pin_pwdn     = CAM_PIN_PWDN,
        .pin_reset    = CAM_PIN_RESET,
        .pin_xclk     = CAM_PIN_XCLK,
        .pin_sscb_sda = CAM_PIN_SIOD,
        .pin_sscb_scl = CAM_PIN_SIOC,
        .pin_d7       = CAM_PIN_D7,
        .pin_d6       = CAM_PIN_D6,
        .pin_d5       = CAM_PIN_D5,
        .pin_d4       = CAM_PIN_D4,
        .pin_d3       = CAM_PIN_D3,
        .pin_d2       = CAM_PIN_D2,
        .pin_d1       = CAM_PIN_D1,
        .pin_d0       = CAM_PIN_D0,
        .pin_vsync    = CAM_PIN_VSYNC,
        .pin_href     = CAM_PIN_HREF,
        .pin_pclk     = CAM_PIN_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_GRAYSCALE,  /* raw luma, no conversion needed */
        .frame_size   = FRAMESIZE_QVGA,       /* 320x240 */
        .jpeg_quality = 12,
        .fb_count     = 2,
        .fb_location  = CAMERA_FB_IN_PSRAM,
        .grab_mode    = CAMERA_GRAB_WHEN_EMPTY,
    };

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera init failed: 0x%x", err);
        return err;
    }

    sensor_t *s = esp_camera_sensor_get();
    s->set_vflip(s, 0);
    s->set_hmirror(s, 0);

    ESP_LOGI(TAG, "Camera initialized (QVGA grayscale)");
    return ESP_OK;
}

/* ── GPIO init ─────────────────────────────────────────────────────── */
static void init_gpio(void)
{
    gpio_set_direction(IR_LED_PIN,    GPIO_MODE_OUTPUT);
    gpio_set_level(IR_LED_PIN, 1);   /* IR illumination on by default */

    gpio_set_direction(BUZZER_PIN,    GPIO_MODE_OUTPUT);
    gpio_set_level(BUZZER_PIN, 0);

    gpio_set_direction(ALERT_LED_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(ALERT_LED_PIN, 0);

    ESP_LOGI(TAG, "GPIO initialized (IR LED ON)");
}

/* ── Alert ─────────────────────────────────────────────────────────── */
static void trigger_alert(int level)
{
    /* level 1: brief LED flash
     * level 2: LED + short buzzer
     * level 3: LED + long repeated buzzer */
    ESP_LOGW(TAG, "DROWSINESS ALERT level %d", level);

    gpio_set_level(ALERT_LED_PIN, 1);

    int pulses = level;
    for (int i = 0; i < pulses; i++) {
        gpio_set_level(BUZZER_PIN, 1);
        vTaskDelay(pdMS_TO_TICKS(200 * level));
        gpio_set_level(BUZZER_PIN, 0);
        if (i < pulses - 1) vTaskDelay(pdMS_TO_TICKS(150));
    }

    vTaskDelay(pdMS_TO_TICKS(300));
    gpio_set_level(ALERT_LED_PIN, 0);
}

/* ── Inter-frame motion ────────────────────────────────────────────── */
/*
 * Downsample a 320x240 grayscale frame to DS_W x DS_H by averaging
 * blocks, then compute the sum of absolute differences against the
 * previous frame. Returns the SAD value.
 */
static uint32_t compute_motion(const uint8_t *frame, int w, int h)
{
    int bw = w / DS_W;  /* block width  = 4 for 320->80  */
    int bh = h / DS_H;  /* block height = 4 for 240->60  */

    uint8_t curr[DS_W * DS_H];

    for (int dy = 0; dy < DS_H; dy++) {
        for (int dx = 0; dx < DS_W; dx++) {
            uint32_t sum = 0;
            for (int by = 0; by < bh; by++) {
                const uint8_t *row = frame + ((dy * bh + by) * w) + dx * bw;
                for (int bx = 0; bx < bw; bx++) {
                    sum += row[bx];
                }
            }
            curr[dy * DS_W + dx] = (uint8_t)(sum / (bw * bh));
        }
    }

    uint32_t sad = 0;
    if (s_prev_frame_valid) {
        for (int i = 0; i < DS_W * DS_H; i++) {
            int d = (int)curr[i] - (int)s_prev_frame[i];
            sad += (uint32_t)(d < 0 ? -d : d);
        }
    }

    memcpy(s_prev_frame, curr, DS_W * DS_H);
    s_prev_frame_valid = true;

    return sad;
}

/* ── Detection task ────────────────────────────────────────────────── */
void detection_task(void *arg)
{
    ESP_LOGI(TAG, "Detection task running on core %d", xPortGetCoreID());

    uint32_t frame_num = 0;

    while (1) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            ESP_LOGE(TAG, "Camera capture failed");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        uint32_t motion = compute_motion(fb->buf, fb->width, fb->height);
        esp_camera_fb_return(fb);

        if (motion < MOTION_THRESHOLD) {
            s_low_motion_frames++;

            if      (s_low_motion_frames >= ALERT_LEVEL3_FRAMES) trigger_alert(3);
            else if (s_low_motion_frames >= ALERT_LEVEL2_FRAMES) trigger_alert(2);
            else if (s_low_motion_frames >= ALERT_LEVEL1_FRAMES) trigger_alert(1);
        } else {
            s_low_motion_frames = 0;
        }

        if (frame_num % 30 == 0) {
            ESP_LOGI(TAG, "frame=%lu  motion_SAD=%lu  low_streak=%d",
                     frame_num, motion, s_low_motion_frames);
        }

        frame_num++;
        vTaskDelay(pdMS_TO_TICKS(33));  /* ~30 fps cap */
    }
}

/* ── Entry point ───────────────────────────────────────────────────── */
void app_main(void)
{
    ESP_LOGI(TAG, "Safe Drive starting");
    ESP_LOGI(TAG, "Free heap: %lu KB", esp_get_free_heap_size() / 1024);

    init_gpio();

    if (init_camera() != ESP_OK) {
        ESP_LOGE(TAG, "Halting — camera required");
        return;
    }

    xTaskCreatePinnedToCore(
        detection_task,
        "detection",
        4096,
        NULL,
        5,
        NULL,
        1   /* core 1, leaving core 0 for system/wifi */
    );
}
