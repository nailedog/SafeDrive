#ifndef CAMERA_CONFIG_H
#define CAMERA_CONFIG_H

#include "esp_camera.h"

// Пины для ESP32-S3 CAM с OV2640
#define PWDN_GPIO_NUM     -1  // Power down pin (не используется)
#define RESET_GPIO_NUM    -1  // Reset pin (не используется)
#define XCLK_GPIO_NUM     15
#define SIOD_GPIO_NUM     4
#define SIOC_GPIO_NUM     5

#define Y9_GPIO_NUM       11
#define Y8_GPIO_NUM       9
#define Y7_GPIO_NUM       8
#define Y6_GPIO_NUM       10
#define Y5_GPIO_NUM       12
#define Y4_GPIO_NUM       18
#define Y3_GPIO_NUM       17
#define Y2_GPIO_NUM       16
#define VSYNC_GPIO_NUM    6
#define HREF_GPIO_NUM     7
#define PCLK_GPIO_NUM     13

// Дополнительные пины
#define IR_LED_GPIO       48  // ИК-подсветка
#define BUZZER_GPIO       47  // Buzzer
#define ALERT_LED_GPIO    21  // Красный LED для алерта

// Настройки камеры для оптимальной производительности
camera_config_t getCameraConfig() {
    camera_config_t config;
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
    config.pin_sscb_sda = SIOD_GPIO_NUM;
    config.pin_sscb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM;
    config.pin_reset = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;  // 20MHz для OV2640

    // Формат пикселей - RGB565 для цветного изображения (требуется для ESP-DL)
    // RGB565: 2 байта/пиксель, хороший баланс качества и производительности
    // GRAYSCALE: если нужна максимальная скорость (но ESP-DL работает лучше с RGB)
    config.pixel_format = PIXFORMAT_RGB565;

    // Разрешение - QVGA (320x240) оптимально для ESP-DL MTCNN
    // QVGA (320x240): рекомендуется, баланс точности и скорости (~10-12 FPS)
    // QQVGA (160x120): для максимальной скорости (~15-20 FPS, но ниже точность)
    // VGA (640x480): только если нужна высокая точность (очень медленно <5 FPS)
    config.frame_size = FRAMESIZE_QVGA;  // 320x240

    // JPEG качество (не используется для RGB565)
    config.jpeg_quality = 12;

    // Количество буферов кадров
    config.fb_count = 2;  // Двойная буферизация

    // Использование PSRAM обязательно
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    config.fb_location = CAMERA_FB_IN_PSRAM;

    return config;
}

// Инициализация камеры
esp_err_t initCamera() {
    camera_config_t config = getCameraConfig();

    // Инициализация камеры
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed with error 0x%x", err);
        return err;
    }

    // Получение сенсора для дополнительных настроек
    sensor_t * s = esp_camera_sensor_get();

    // Настройки изображения для улучшения качества
    s->set_brightness(s, 0);     // -2 to 2
    s->set_contrast(s, 0);       // -2 to 2
    s->set_saturation(s, 0);     // -2 to 2
    s->set_special_effect(s, 0); // 0 to 6 (0 - No Effect)
    s->set_whitebal(s, 1);       // 0 = disable , 1 = enable
    s->set_awb_gain(s, 1);       // 0 = disable , 1 = enable
    s->set_wb_mode(s, 0);        // 0 to 4 - if awb_gain enabled
    s->set_exposure_ctrl(s, 1);  // 0 = disable , 1 = enable
    s->set_aec2(s, 0);           // 0 = disable , 1 = enable
    s->set_ae_level(s, 0);       // -2 to 2
    s->set_aec_value(s, 300);    // 0 to 1200
    s->set_gain_ctrl(s, 1);      // 0 = disable , 1 = enable
    s->set_agc_gain(s, 0);       // 0 to 30
    s->set_gainceiling(s, (gainceiling_t)0);  // 0 to 6
    s->set_bpc(s, 0);            // 0 = disable , 1 = enable
    s->set_wpc(s, 1);            // 0 = disable , 1 = enable
    s->set_raw_gma(s, 1);        // 0 = disable , 1 = enable
    s->set_lenc(s, 1);           // 0 = disable , 1 = enable
    s->set_hmirror(s, 0);        // 0 = disable , 1 = enable (зеркало по горизонтали)
    s->set_vflip(s, 0);          // 0 = disable , 1 = enable (переворот по вертикали)
    s->set_dcw(s, 1);            // 0 = disable , 1 = enable
    s->set_colorbar(s, 0);       // 0 = disable , 1 = enable

    Serial.println("Camera initialized successfully");
    return ESP_OK;
}

// Инициализация ИК-подсветки
void initIRLED() {
    pinMode(IR_LED_GPIO, OUTPUT);
    digitalWrite(IR_LED_GPIO, LOW);  // Выключена по умолчанию
}

// Управление ИК-подсветкой
void setIRLED(bool state) {
    digitalWrite(IR_LED_GPIO, state ? HIGH : LOW);
}

// Инициализация системы оповещения
void initAlertSystem() {
    pinMode(ALERT_LED_GPIO, OUTPUT);
    pinMode(BUZZER_GPIO, OUTPUT);
    digitalWrite(ALERT_LED_GPIO, LOW);
    digitalWrite(BUZZER_GPIO, LOW);
}

#endif // CAMERA_CONFIG_H
