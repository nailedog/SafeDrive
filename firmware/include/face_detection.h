#ifndef FACE_DETECTION_H
#define FACE_DETECTION_H

#include <Arduino.h>
#include "drowsiness_detector.h"
#include "esp_camera.h"

// Режим детекции: 0 = реальная ML, 1 = симуляция
#define USE_SIMULATED_DETECTION 0

#if !USE_SIMULATED_DETECTION
// ESP-DL библиотеки для детекции лица
#include "esp_heap_caps.h"
#include "fb_gfx.h"
#include "fd_forward.h"
#include "fr_forward.h"
#endif

class FaceDetection {
private:
    bool faceDetected = false;
    Rect faceBox;
    EyeLandmarks leftEye;
    EyeLandmarks rightEye;
    Point mouthTop, mouthBottom, mouthLeft, mouthRight;

#if USE_SIMULATED_DETECTION
    // Для симуляции
    unsigned long frameCount = 0;
    float simulatedEAR = 0.3f;
    int blinkCycle = 0;
#else
    // Конфигурация MTCNN для реальной детекции
    mtmn_config_t mtmn_config;
    bool mtmn_initialized = false;
#endif

public:
    FaceDetection() {
#if !USE_SIMULATED_DETECTION
        // Инициализация конфигурации MTCNN
        mtmn_config = mtmn_init_config();
#endif
    }

    // Инициализация детектора
    bool init() {
#if USE_SIMULATED_DETECTION
        Serial.println("Face detection initialized (SIMULATED MODE)");
        Serial.println("⚠️  WARNING: Using simulated landmarks for testing!");
        Serial.println("⚠️  For production, set USE_SIMULATED_DETECTION=0 and integrate ESP-DL");
        return true;
#else
        Serial.println("Initializing ESP-DL MTCNN face detection...");

        // Настройка параметров MTCNN для оптимальной производительности
        mtmn_config.type = FAST;  // FAST режим для скорости (или NORMAL для точности)
        mtmn_config.min_face_size = 80;  // Минимальный размер лица (пиксели)
        mtmn_config.pyramid = 0.707;  // Масштабная пирамида
        mtmn_config.pyramid_times = 4;  // Количество уровней пирамиды

        // Пороги для P-Net (Proposal Network)
        mtmn_config.p_threshold.score = 0.6;
        mtmn_config.p_threshold.nms = 0.7;
        mtmn_config.p_threshold.candidate_number = 20;

        // Пороги для R-Net (Refine Network)
        mtmn_config.r_threshold.score = 0.7;
        mtmn_config.r_threshold.nms = 0.7;
        mtmn_config.r_threshold.candidate_number = 10;

        // Пороги для O-Net (Output Network)
        mtmn_config.o_threshold.score = 0.7;
        mtmn_config.o_threshold.nms = 0.7;
        mtmn_config.o_threshold.candidate_number = 1;

        mtmn_initialized = true;

        Serial.println("✅ ESP-DL MTCNN initialized successfully");
        Serial.printf("   Mode: %s\n", mtmn_config.type == FAST ? "FAST" : "NORMAL");
        Serial.printf("   Min face size: %d px\n", mtmn_config.min_face_size);

        return true;
#endif
    }

    // Обработка кадра и детекция лица
    bool detectFace(camera_fb_t* fb) {
        if (!fb || !fb->buf) {
            return false;
        }

#if USE_SIMULATED_DETECTION
        return detectFaceSimulated(fb);
#else
        return detectFaceReal(fb);
#endif
    }

    // Симулированная детекция для тестирования
    bool detectFaceSimulated(camera_fb_t* fb) {
        frameCount++;

        // Симулируем что лицо всегда детектируется в центре кадра
        faceDetected = true;
        int centerX = fb->width / 2;
        int centerY = fb->height / 2;

        faceBox = Rect(centerX - 80, centerY - 80, 160, 160);

        // Симулируем landmarks глаз
        // Левый глаз
        leftEye.p1 = Point(centerX - 40, centerY - 20);
        leftEye.p2 = Point(centerX - 35, centerY - 25);
        leftEye.p3 = Point(centerX - 30, centerY - 25);
        leftEye.p4 = Point(centerX - 25, centerY - 20);
        leftEye.p5 = Point(centerX - 30, centerY - 15);
        leftEye.p6 = Point(centerX - 35, centerY - 15);

        // Правый глаз
        rightEye.p1 = Point(centerX + 25, centerY - 20);
        rightEye.p2 = Point(centerX + 30, centerY - 25);
        rightEye.p3 = Point(centerX + 35, centerY - 25);
        rightEye.p4 = Point(centerX + 40, centerY - 20);
        rightEye.p5 = Point(centerX + 35, centerY - 15);
        rightEye.p6 = Point(centerX + 30, centerY - 15);

        // Симулируем рот
        mouthTop = Point(centerX, centerY + 30);
        mouthBottom = Point(centerX, centerY + 45);
        mouthLeft = Point(centerX - 20, centerY + 37);
        mouthRight = Point(centerX + 20, centerY + 37);

        // Симулируем моргание каждые 3-5 секунд (при 15 FPS)
        blinkCycle++;
        if (blinkCycle > 45 && blinkCycle < 50) {  // Моргание на 3-3.3 сек
            // Закрываем глаза (уменьшаем вертикальное расстояние)
            leftEye.p2.y = leftEye.p1.y;
            leftEye.p3.y = leftEye.p1.y;
            leftEye.p5.y = leftEye.p1.y;
            leftEye.p6.y = leftEye.p1.y;

            rightEye.p2.y = rightEye.p1.y;
            rightEye.p3.y = rightEye.p1.y;
            rightEye.p5.y = rightEye.p1.y;
            rightEye.p6.y = rightEye.p1.y;
        } else if (blinkCycle > 75) {
            blinkCycle = 0;
        }

        // Симулируем редкое зевание
        if (frameCount % 600 == 0) {  // Каждые 40 секунд при 15 FPS
            mouthBottom.y = centerY + 60;  // Открываем рот
        }

        return true;
    }

    // Реальная детекция с использованием ESP-DL
    bool detectFaceReal(camera_fb_t* fb) {
#if !USE_SIMULATED_DETECTION
        if (!mtmn_initialized) {
            Serial.println("❌ MTCNN not initialized!");
            return false;
        }

        // Конвертация frame buffer в формат RGB888 для ESP-DL
        dl_matrix3du_t *image_matrix = dl_matrix3du_alloc(1, fb->width, fb->height, 3);
        if (!image_matrix) {
            Serial.println("❌ Failed to allocate image matrix");
            return false;
        }

        // Конвертация в зависимости от формата
        if (fb->format == PIXFORMAT_RGB565) {
            fmt2rgb888(fb->buf, fb->len, fb->format, image_matrix->item);
        } else if (fb->format == PIXFORMAT_JPEG) {
            if (!fmt2rgb888(fb->buf, fb->len, fb->format, image_matrix->item)) {
                Serial.println("❌ JPEG conversion failed");
                dl_matrix3du_free(image_matrix);
                return false;
            }
        } else {
            Serial.println("⚠️  Unsupported pixel format, trying conversion...");
            fmt2rgb888(fb->buf, fb->len, fb->format, image_matrix->item);
        }

        // Детекция лица с помощью MTCNN
        box_array_t *detected = face_detect(image_matrix, &mtmn_config);

        bool result = false;
        if (detected && detected->len > 0) {
            faceDetected = true;

            // Берем первое обнаруженное лицо (самое уверенное)
            box_t *box = &detected->box[0];

            // Сохраняем bounding box
            faceBox = Rect(
                box->box_p[0],
                box->box_p[1],
                box->box_p[2] - box->box_p[0],
                box->box_p[3] - box->box_p[1]
            );

            // Извлечение landmarks (MTCNN дает 5 точек)
            // Порядок: левый_глаз, правый_глаз, нос, левый_угол_рта, правый_угол_рта
            landmarkt *landmark = &box->landmark;

            if (landmark->landmark_p) {
                // MTCNN landmarks: [x0,y0, x1,y1, x2,y2, x3,y3, x4,y4]
                // 0: левый глаз, 1: правый глаз, 2: нос, 3: левый рот, 4: правый рот
                Point leftEyeCenter(landmark->landmark_p[0], landmark->landmark_p[1]);
                Point rightEyeCenter(landmark->landmark_p[2], landmark->landmark_p[3]);
                Point nose(landmark->landmark_p[4], landmark->landmark_p[5]);
                Point mouthL(landmark->landmark_p[6], landmark->landmark_p[7]);
                Point mouthR(landmark->landmark_p[8], landmark->landmark_p[9]);

                // Преобразуем 5 точек в детальные landmarks для глаз и рта
                convertLandmarksToEyes(leftEyeCenter, rightEyeCenter, nose);
                convertLandmarksToMouth(mouthL, mouthR, nose);

                result = true;
            } else {
                Serial.println("⚠️  Face detected but no landmarks found");
                faceDetected = false;
            }

            // Очистка памяти
            free(detected->score);
            free(detected->box);
            free(detected->landmark);
            free(detected);
        } else {
            faceDetected = false;
        }

        // Освобождение image matrix
        dl_matrix3du_free(image_matrix);

        return result;
#else
        return false;
#endif
    }

    // Преобразование центров глаз из MTCNN в 6 точек для EAR
    void convertLandmarksToEyes(const Point& leftCenter, const Point& rightCenter, const Point& nose) {
        // Вычисляем расстояние между глазами для масштабирования
        float eyeDistance = sqrt(pow(rightCenter.x - leftCenter.x, 2) +
                                pow(rightCenter.y - leftCenter.y, 2));

        // Пропорции глаза относительно межзрачкового расстояния
        int eyeWidth = eyeDistance * 0.3;   // ~30% от расстояния между глазами
        int eyeHeight = eyeWidth * 0.33;     // Высота = 33% от ширины

        // Вычисляем угол наклона лица
        float angle = atan2(rightCenter.y - leftCenter.y,
                           rightCenter.x - leftCenter.x);

        // Левый глаз - 6 точек по контуру
        // p1: левый угол, p4: правый угол, p2-p3: верх, p5-p6: низ
        leftEye.p1 = Point(leftCenter.x - eyeWidth/2, leftCenter.y);
        leftEye.p2 = Point(leftCenter.x - eyeWidth/4, leftCenter.y - eyeHeight/2);
        leftEye.p3 = Point(leftCenter.x + eyeWidth/4, leftCenter.y - eyeHeight/2);
        leftEye.p4 = Point(leftCenter.x + eyeWidth/2, leftCenter.y);
        leftEye.p5 = Point(leftCenter.x + eyeWidth/4, leftCenter.y + eyeHeight/2);
        leftEye.p6 = Point(leftCenter.x - eyeWidth/4, leftCenter.y + eyeHeight/2);

        // Правый глаз - 6 точек
        rightEye.p1 = Point(rightCenter.x - eyeWidth/2, rightCenter.y);
        rightEye.p2 = Point(rightCenter.x - eyeWidth/4, rightCenter.y - eyeHeight/2);
        rightEye.p3 = Point(rightCenter.x + eyeWidth/4, rightCenter.y - eyeHeight/2);
        rightEye.p4 = Point(rightCenter.x + eyeWidth/2, rightCenter.y);
        rightEye.p5 = Point(rightCenter.x + eyeWidth/4, rightCenter.y + eyeHeight/2);
        rightEye.p6 = Point(rightCenter.x - eyeWidth/4, rightCenter.y + eyeHeight/2);

        // Применяем поворот для компенсации наклона головы (опционально)
        // Можно добавить для улучшения точности при наклоне головы
    }

    // Преобразование углов рта из MTCNN в 4 точки
    void convertLandmarksToMouth(const Point& mouthL, const Point& mouthR, const Point& nose) {
        // Центр рта
        int mouthCenterX = (mouthL.x + mouthR.x) / 2;
        int mouthCenterY = (mouthL.y + mouthR.y) / 2;

        // Ширина рта
        int mouthWidth = sqrt(pow(mouthR.x - mouthL.x, 2) +
                             pow(mouthR.y - mouthL.y, 2));

        // Примерная высота рта (20% от ширины в нормальном состоянии)
        int mouthHeight = mouthWidth * 0.2;

        // 4 точки рта для MAR (верх, низ, лево, право)
        mouthTop = Point(mouthCenterX, mouthCenterY - mouthHeight/2);
        mouthBottom = Point(mouthCenterX, mouthCenterY + mouthHeight/2);
        this->mouthLeft = mouthL;
        this->mouthRight = mouthR;
    }

    // Получение результатов
    bool isFaceDetected() const { return faceDetected; }
    Rect getFaceBox() const { return faceBox; }
    EyeLandmarks getLeftEye() const { return leftEye; }
    EyeLandmarks getRightEye() const { return rightEye; }
    Point getMouthTop() const { return mouthTop; }
    Point getMouthBottom() const { return mouthBottom; }
    Point getMouthLeft() const { return mouthLeft; }
    Point getMouthRight() const { return mouthRight; }

    // Рисование bbox и landmarks на изображении (для отладки)
    void drawResults(uint8_t* img, int width, int height) {
        if (!faceDetected) return;

        // В продакшене можно добавить рисование прямоугольника и точек
        // Для визуализации через веб-сервер или отладки
    }

    // Вывод информации о детекции
    void printDetection() {
        if (faceDetected) {
            Serial.printf("Face detected at (%d,%d) size %dx%d\n",
                         faceBox.x, faceBox.y, faceBox.width, faceBox.height);
        } else {
            Serial.println("No face detected");
        }
    }
};

// Интеграция ESP-DL - инструкции для продакшена
/*
 * ════════════════════════════════════════════════════════════════════
 * ИНТЕГРАЦИЯ ESP-DL ДЛЯ ПРОДАКШЕНА
 * ════════════════════════════════════════════════════════════════════
 *
 * 1. Установка ESP-DL:
 *    - В platformio.ini уже добавлена зависимость: espressif/esp-dl @ ^1.0.1
 *
 * 2. Включение реального детектора:
 *    - Установите USE_SIMULATED_DETECTION = 0
 *    - Раскомментируйте include'ы ESP-DL
 *
 * 3. Модели для использования:
 *    a) MTCNN (Multi-task Cascaded Convolutional Networks)
 *       - Детекция лица + 5 landmarks (глаза, нос, рот)
 *       - Скорость: средняя (~50-100ms на кадр)
 *
 *    b) MobileNet для лица + Facial Landmark Detection
 *       - Детекция + 68 landmarks
 *       - Более точно, но медленнее
 *
 * 4. Пример кода для MTCNN:
 *    ```cpp
 *    #include "fd_forward.h"
 *    #include "fr_forward.h"
 *
 *    mtmn_config_t mtmn_config = mtmn_init_config();
 *    box_array_t *detected = face_detect(image_matrix, &mtmn_config);
 *    ```
 *
 * 5. Оптимизация производительности:
 *    - Уменьшите разрешение до QQVGA (160x120)
 *    - Используйте grayscale вместо RGB
 *    - Обрабатывайте каждый 2-й кадр
 *    - Используйте quantized модели
 *
 * 6. Калибровка landmarks под EyeLandmarks:
 *    - MTCNN дает 5 точек, нужно интерполировать до 6 для каждого глаза
 *    - Или адаптировать формулу EAR под 2-3 точки
 *
 * 7. Ресурсы:
 *    - https://github.com/espressif/esp-dl
 *    - https://docs.espressif.com/projects/esp-dl/
 */

#endif // FACE_DETECTION_H
