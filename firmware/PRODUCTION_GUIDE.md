# Руководство по переходу на продакшен

Этот документ описывает шаги для перехода от симулированной детекции к реальной ML модели на основе ESP-DL.

## Текущее состояние

Проект работает в **режиме симуляции** (`USE_SIMULATED_DETECTION = 1`), который:
- Генерирует виртуальные landmarks лица
- Позволяет тестировать логику детекции сонливости
- Работает без реальной ML модели

Это идеально для:
✅ Разработки и тестирования алгоритмов
✅ Проверки системы алертов
✅ Обучения работе с системой

## Переход на ESP-DL (реальная детекция)

### Шаг 1: Понимание ESP-DL

ESP-DL - это библиотека от Espressif для запуска ML моделей на ESP32.

**Доступные модели**:
1. **MTMN (MTCNN)** - Multi-task Cascaded CNN
   - Детекция лица + 5 ключевых точек
   - Скорость: ~50-100ms на кадр
   - Точность: хорошая

2. **MobileNet Face Detection**
   - Более быстрая, но менее точная
   - ~30-50ms на кадр

3. **68 Facial Landmarks**
   - Детальные landmarks (68 точек)
   - Медленнее, но максимально точно

### Шаг 2: Установка ESP-DL

ESP-DL уже добавлена в `platformio.ini`:
```ini
lib_deps =
    espressif/esp32-camera @ ^2.0.4
    espressif/esp-dl @ ^1.0.1
```

### Шаг 3: Включение реальной детекции

В `include/face_detection.h`:

```cpp
// Измените эту строку:
#define USE_SIMULATED_DETECTION 0  // Было: 1

// Раскомментируйте:
#include "dl_lib_matrix3d.h"
#include "fd_forward.h"
#include "fr_forward.h"
```

### Шаг 4: Реализация detectFaceReal()

Замените заглушку в `face_detection.h`:

```cpp
bool detectFaceReal(camera_fb_t* fb) {
    // 1. Конвертация frame buffer в формат ESP-DL
    dl_matrix3du_t *image_matrix = dl_matrix3du_alloc(1, fb->width, fb->height, 3);

    if (!image_matrix) {
        Serial.println("Failed to allocate image matrix");
        return false;
    }

    // 2. Заполнение матрицы данными
    if (fb->format == PIXFORMAT_RGB565) {
        // Конвертация RGB565 → RGB888
        fmt2rgb888(fb->buf, fb->len, fb->format, image_matrix->item);
    } else if (fb->format == PIXFORMAT_JPEG) {
        // Конвертация JPEG → RGB888
        jpg2rgb888(fb->buf, fb->len, image_matrix->item, JPG_SCALE_NONE);
    }

    // 3. Настройка MTCNN
    static mtmn_config_t mtmn_config = {0};
    if (mtmn_config.min_face_size == 0) {
        mtmn_config.type = FAST;
        mtmn_config.min_face_size = 80;
        mtmn_config.pyramid = 0.707;
        mtmn_config.pyramid_times = 4;
        mtmn_config.p_threshold.score = 0.6;
        mtmn_config.p_threshold.nms = 0.7;
        mtmn_config.p_threshold.candidate_number = 20;
        mtmn_config.r_threshold.score = 0.7;
        mtmn_config.r_threshold.nms = 0.7;
        mtmn_config.r_threshold.candidate_number = 10;
        mtmn_config.o_threshold.score = 0.7;
        mtmn_config.o_threshold.nms = 0.7;
        mtmn_config.o_threshold.candidate_number = 1;
    }

    // 4. Детекция лица
    box_array_t *detected = face_detect(image_matrix, &mtmn_config);

    bool result = false;
    if (detected && detected->len > 0) {
        faceDetected = true;

        // Первое обнаруженное лицо
        box_t *box = &detected->box[0];
        faceBox = Rect(
            box->box_p[0],
            box->box_p[1],
            box->box_p[2] - box->box_p[0],
            box->box_p[3] - box->box_p[1]
        );

        // 5. Извлечение landmarks (5 точек от MTCNN)
        // Landmarks: левый глаз, правый глаз, нос, левый рот, правый рот
        if (box->landmark.landmark_p) {
            // Координаты landmarks
            int *ldmk = box->landmark.landmark_p;

            // Левый глаз (landmarks[0], landmarks[1])
            Point leftEyeCenter(ldmk[0], ldmk[1]);

            // Правый глаз (landmarks[2], landmarks[3])
            Point rightEyeCenter(ldmk[2], ldmk[3]);

            // Нос (landmarks[4], landmarks[5])
            Point nose(ldmk[4], ldmk[5]);

            // Левая сторона рта (landmarks[6], landmarks[7])
            Point mouthL(ldmk[6], ldmk[7]);

            // Правая сторона рта (landmarks[8], landmarks[9])
            Point mouthR(ldmk[8], ldmk[9]);

            // 6. Преобразование 5 точек в 6 точек для каждого глаза
            // MTCNN дает только центры глаз, нужно аппроксимировать 6 точек
            convertToEyeLandmarks(leftEyeCenter, rightEyeCenter, nose);
            convertToMouthLandmarks(mouthL, mouthR, nose);
        }

        result = true;

        // Очистка
        free(detected->score);
        free(detected->box);
        free(detected->landmark);
        free(detected);
    } else {
        faceDetected = false;
    }

    // Освобождение памяти
    dl_matrix3du_free(image_matrix);

    return result;
}

// Преобразование центра глаза в 6 точек для EAR
void convertToEyeLandmarks(const Point& leftCenter, const Point& rightCenter, const Point& nose) {
    // Аппроксимация 6 точек на основе 1 центральной точки
    // Предполагаем стандартные пропорции глаза
    int eyeWidth = 24;   // Примерная ширина глаза в пикселях
    int eyeHeight = 8;   // Примерная высота глаза

    // Левый глаз
    leftEye.p1 = Point(leftCenter.x - eyeWidth/2, leftCenter.y);
    leftEye.p2 = Point(leftCenter.x - eyeWidth/4, leftCenter.y - eyeHeight/2);
    leftEye.p3 = Point(leftCenter.x + eyeWidth/4, leftCenter.y - eyeHeight/2);
    leftEye.p4 = Point(leftCenter.x + eyeWidth/2, leftCenter.y);
    leftEye.p5 = Point(leftCenter.x + eyeWidth/4, leftCenter.y + eyeHeight/2);
    leftEye.p6 = Point(leftCenter.x - eyeWidth/4, leftCenter.y + eyeHeight/2);

    // Правый глаз
    rightEye.p1 = Point(rightCenter.x - eyeWidth/2, rightCenter.y);
    rightEye.p2 = Point(rightCenter.x - eyeWidth/4, rightCenter.y - eyeHeight/2);
    rightEye.p3 = Point(rightCenter.x + eyeWidth/4, rightCenter.y - eyeHeight/2);
    rightEye.p4 = Point(rightCenter.x + eyeWidth/2, rightCenter.y);
    rightEye.p5 = Point(rightCenter.x + eyeWidth/4, rightCenter.y + eyeHeight/2);
    rightEye.p6 = Point(rightCenter.x - eyeWidth/4, rightCenter.y + eyeHeight/2);
}

void convertToMouthLandmarks(const Point& mouthL, const Point& mouthR, const Point& nose) {
    // Рот - 4 точки
    int mouthCenterX = (mouthL.x + mouthR.x) / 2;
    int mouthCenterY = (mouthL.y + mouthR.y) / 2;
    int mouthHeight = 12;  // Примерная высота рта

    mouthTop = Point(mouthCenterX, mouthCenterY - mouthHeight/2);
    mouthBottom = Point(mouthCenterX, mouthCenterY + mouthHeight/2);
    this->mouthLeft = mouthL;
    this->mouthRight = mouthR;
}
```

### Шаг 5: Оптимизация для лучшей производительности

#### 5.1. Настройка камеры

В `camera_config.h`:
```cpp
config.frame_size = FRAMESIZE_QQVGA;  // 160x120 вместо 320x240
config.pixel_format = PIXFORMAT_RGB565;  // Или GRAYSCALE для экономии
```

#### 5.2. Настройка MTCNN

```cpp
// В detectFaceReal()
mtmn_config.type = FAST;  // Быстрый режим (vs NORMAL)
mtmn_config.min_face_size = 60;  // Увеличить для скорости (было 80)
mtmn_config.pyramid_times = 3;  // Меньше уровней пирамиды
```

#### 5.3. Пропуск кадров

В `main.cpp`:
```cpp
// Обрабатываем только каждый 2-й кадр
static int skipCounter = 0;
if (skipCounter++ % 2 == 0) {
    bool faceFound = faceDetector.detectFace(fb);
    // ...
}
```

### Шаг 6: Альтернативный подход - упрощенный EAR

Если производительность MTCNN недостаточна, используйте упрощенную формулу EAR с 2 точками:

```cpp
// Вместо 6 точек используем только 2 (центр и угол глаза)
float calculateSimpleEAR(const Point& eyeCenter, const Point& eyeCorner) {
    float distance = sqrt(pow(eyeCenter.x - eyeCorner.x, 2) +
                         pow(eyeCenter.y - eyeCorner.y, 2));
    // Нормализация
    return distance / 30.0f;  // 30px - примерная ширина глаза
}
```

## Сравнение методов

| Метод | FPS | Точность | Сложность | Рекомендация |
|-------|-----|----------|-----------|--------------|
| **Симуляция** | 30+ | N/A | Низкая | Только для разработки |
| **MTCNN + 6 точек** | 8-12 | Высокая | Высокая | Лучшая точность |
| **MTCNN + 2 точки** | 10-15 | Средняя | Средняя | **Рекомендуется** |
| **Haar Cascade** | 15-20 | Низкая | Низкая | Для слабого железа |

## Тестирование продакшен версии

### Проверочный список

- [ ] Детекция лица работает при хорошем освещении
- [ ] Детекция работает при плохом освещении (с ИК)
- [ ] EAR корректно вычисляется
- [ ] Моргание распознается правильно
- [ ] Зевание детектируется
- [ ] Алерты срабатывают на нужных уровнях
- [ ] FPS не менее 10
- [ ] Нет утечек памяти (проверить через long-running test)

### Команды для тестирования

```cpp
// В Serial Monitor (115200 baud)
stats    // Проверить текущую производительность
test     // Протестировать алерты
reset    // Сбросить счетчики
```

### Мониторинг памяти

Добавьте в `main.cpp`:
```cpp
void printMemoryStats() {
    Serial.printf("Free Heap: %d KB\n", ESP.getFreeHeap() / 1024);
    Serial.printf("Free PSRAM: %d KB\n", ESP.getFreePsram() / 1024);
    Serial.printf("Min Free Heap: %d KB\n", ESP.getMinFreeHeap() / 1024);
}
```

## Калибровка под конкретного водителя

Для максимальной точности включите режим калибровки:

1. В `main.cpp` установите:
   ```cpp
   #define ENABLE_CALIBRATION_MODE 1
   ```

2. При первом запуске:
   - Смотрите на камеру 10 секунд с ОТКРЫТЫМИ глазами
   - Система определит ваш базовый EAR
   - Порог автоматически адаптируется

3. Сохранение калибровки (опционально):
   ```cpp
   // Добавьте в drowsiness_detector.h
   void saveCalibration() {
       preferences.begin("safe-drive", false);
       preferences.putFloat("ear_thresh", params.earThreshold);
       preferences.end();
   }

   void loadCalibration() {
       preferences.begin("safe-drive", true);
       params.earThreshold = preferences.getFloat("ear_thresh", 0.21f);
       preferences.end();
   }
   ```

## Дополнительные улучшения

### 1. Веб-интерфейс для мониторинга

```cpp
#include <WiFi.h>
#include <ESPAsyncWebServer.h>

AsyncWebServer server(80);

void setupWebServer() {
    server.on("/stats", HTTP_GET, [](AsyncWebServerRequest *request){
        String json = "{";
        json += "\"ear\":" + String(drowsinessDetector.getEAR()) + ",";
        json += "\"score\":" + String(drowsinessDetector.getScore()) + ",";
        json += "\"level\":\"" + String(drowsinessDetector.getLevelString()) + "\"";
        json += "}";
        request->send(200, "application/json", json);
    });

    server.begin();
}
```

### 2. Логирование на SD-карту

```cpp
#include <SD.h>

void logEvent(const char* event) {
    File logFile = SD.open("/drowsiness_log.txt", FILE_APPEND);
    if (logFile) {
        logFile.printf("[%lu] %s | EAR: %.3f | Score: %d\n",
                      millis(), event,
                      drowsinessDetector.getEAR(),
                      drowsinessDetector.getScore());
        logFile.close();
    }
}
```

### 3. MQTT телеметрия

```cpp
#include <PubSubClient.h>

WiFiClient espClient;
PubSubClient mqtt(espClient);

void publishTelemetry() {
    char payload[200];
    snprintf(payload, sizeof(payload),
             "{\"ear\":%.3f,\"score\":%d,\"level\":\"%s\"}",
             drowsinessDetector.getEAR(),
             drowsinessDetector.getScore(),
             drowsinessDetector.getLevelString());

    mqtt.publish("safedrive/status", payload);
}
```

## Поддержка и помощь

При возникновении проблем:

1. **Проверьте Serial Monitor** - все ошибки выводятся туда
2. **Используйте команду `stats`** - для детальной информации
3. **Уменьшите разрешение** - если FPS слишком низкий
4. **Включите отладку ESP-DL** - в `platformio.ini`:
   ```ini
   build_flags = -DCORE_DEBUG_LEVEL=5
   ```

## Заключение

Переход на продакшен требует:
- Интеграции ESP-DL для реальной детекции
- Оптимизации производительности
- Калибровки под конкретного пользователя
- Тестирования в реальных условиях

Рекомендуемый путь:
1. ✅ Начните с симуляции (текущее состояние)
2. Протестируйте алгоритмы детекции
3. Перейдите на MTCNN с упрощенным EAR (2 точки)
4. Оптимизируйте производительность
5. Проведите калибровку
6. Тестируйте в реальных условиях

**Удачи в разработке! 🚀**
