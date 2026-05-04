#ifndef DROWSINESS_DETECTOR_H
#define DROWSINESS_DETECTOR_H

#include <Arduino.h>
#include "esp_camera.h"
#include <vector>

// Структура для хранения точки
struct Point {
    int x;
    int y;
    Point(int _x = 0, int _y = 0) : x(_x), y(_y) {}
};

// Структура для хранения прямоугольника (bbox)
struct Rect {
    int x, y, width, height;
    Rect(int _x = 0, int _y = 0, int _w = 0, int _h = 0)
        : x(_x), y(_y), width(_w), height(_h) {}
};

// Landmarks глаз (упрощенная версия)
struct EyeLandmarks {
    Point p1, p2, p3, p4, p5, p6;  // 6 точек глаза
};

// Состояние сонливости
enum DrowsinessLevel {
    ALERT = 0,      // Водитель бодр
    WARNING = 1,    // Легкая сонливость
    DROWSY = 2,     // Средняя сонливость
    CRITICAL = 3    // Критическая сонливость - требуется немедленная остановка
};

// Параметры детекции
struct DetectionParams {
    float earThreshold = 0.21f;      // Порог EAR для определения закрытых глаз
    int earConsecutiveFrames = 20;   // Количество кадров подряд с закрытыми глазами (при 15 FPS ≈ 1.3 сек)
    float marThreshold = 0.6f;       // Порог MAR для зевания
    int marConsecutiveFrames = 15;   // Кадры для подтверждения зевания
    float perclosThreshold = 0.8f;   // Порог PERCLOS (80%)
    int perclosWindowFrames = 450;   // Окно для PERCLOS (30 сек при 15 FPS)
    int blinkMinFrames = 2;          // Минимум кадров для моргания
    int blinkMaxFrames = 10;         // Максимум кадров для моргания
};

class DrowsinessDetector {
private:
    DetectionParams params;

    // Счетчики и буферы
    int closedEyeFrameCounter = 0;
    int yawnFrameCounter = 0;
    std::vector<bool> eyeClosureHistory;  // История закрытия глаз для PERCLOS
    int totalBlinks = 0;
    unsigned long lastBlinkTime = 0;
    unsigned long sessionStartTime = 0;

    // Статистика
    float currentEAR = 0.0f;
    float currentMAR = 0.0f;
    float currentPERCLOS = 0.0f;
    int drowsinessScore = 100;  // 100 = полностью бодр, 0 = критическая сонливость

    // Калибровочные значения (персонализация)
    float calibratedEAR = 0.3f;  // Среднее значение EAR для открытых глаз
    bool isCalibrated = false;

public:
    DrowsinessDetector() {
        sessionStartTime = millis();
        eyeClosureHistory.reserve(params.perclosWindowFrames);
    }

    // Вычисление расстояния между точками
    float distance(const Point& p1, const Point& p2) {
        return sqrt(pow(p2.x - p1.x, 2) + pow(p2.y - p1.y, 2));
    }

    // Вычисление Eye Aspect Ratio (EAR)
    // EAR = (||p2-p6|| + ||p3-p5||) / (2 * ||p1-p4||)
    float calculateEAR(const EyeLandmarks& eye) {
        float vertical1 = distance(eye.p2, eye.p6);
        float vertical2 = distance(eye.p3, eye.p5);
        float horizontal = distance(eye.p1, eye.p4);

        if (horizontal < 0.01f) return 0.0f;  // Избегаем деления на ноль

        return (vertical1 + vertical2) / (2.0f * horizontal);
    }

    // Вычисление среднего EAR для обоих глаз
    float calculateAvgEAR(const EyeLandmarks& leftEye, const EyeLandmarks& rightEye) {
        float earLeft = calculateEAR(leftEye);
        float earRight = calculateEAR(rightEye);
        return (earLeft + earRight) / 2.0f;
    }

    // Вычисление Mouth Aspect Ratio (MAR) для детекции зевания
    // Упрощенная версия: MAR = vertical / horizontal
    float calculateMAR(const Point& top, const Point& bottom,
                       const Point& left, const Point& right) {
        float vertical = distance(top, bottom);
        float horizontal = distance(left, right);

        if (horizontal < 0.01f) return 0.0f;

        return vertical / horizontal;
    }

    // Вычисление PERCLOS (процент времени с закрытыми глазами)
    float calculatePERCLOS() {
        if (eyeClosureHistory.empty()) return 0.0f;

        int closedCount = 0;
        for (bool closed : eyeClosureHistory) {
            if (closed) closedCount++;
        }

        return (float)closedCount / eyeClosureHistory.size();
    }

    // Обновление истории закрытия глаз для PERCLOS
    void updateEyeClosureHistory(bool eyesClosed) {
        eyeClosureHistory.push_back(eyesClosed);

        // Ограничиваем размер буфера
        if (eyeClosureHistory.size() > params.perclosWindowFrames) {
            eyeClosureHistory.erase(eyeClosureHistory.begin());
        }
    }

    // Детекция моргания
    bool detectBlink(bool eyesClosed, bool previousState) {
        // Моргание = короткое закрытие глаз
        if (!previousState && eyesClosed) {
            // Начало закрытия
            return false;
        } else if (previousState && !eyesClosed) {
            // Открытие после закрытия
            if (closedEyeFrameCounter >= params.blinkMinFrames &&
                closedEyeFrameCounter <= params.blinkMaxFrames) {
                totalBlinks++;
                lastBlinkTime = millis();
                return true;
            }
        }
        return false;
    }

    // Главная функция обработки кадра
    DrowsinessLevel processFrame(const EyeLandmarks& leftEye,
                                  const EyeLandmarks& rightEye,
                                  bool hasMouthLandmarks = false,
                                  const Point& mouthTop = Point(),
                                  const Point& mouthBottom = Point(),
                                  const Point& mouthLeft = Point(),
                                  const Point& mouthRight = Point()) {

        // Вычисляем EAR
        currentEAR = calculateAvgEAR(leftEye, rightEye);

        // Определяем, закрыты ли глаза
        bool eyesClosed = currentEAR < params.earThreshold;

        // Обновляем историю
        static bool previousEyeState = false;
        detectBlink(eyesClosed, previousEyeState);
        previousEyeState = eyesClosed;

        // Счетчик последовательных кадров с закрытыми глазами
        if (eyesClosed) {
            closedEyeFrameCounter++;
        } else {
            closedEyeFrameCounter = 0;
        }

        // Обновляем историю для PERCLOS
        updateEyeClosureHistory(eyesClosed);
        currentPERCLOS = calculatePERCLOS();

        // Вычисляем MAR если есть landmarks рта
        if (hasMouthLandmarks) {
            currentMAR = calculateMAR(mouthTop, mouthBottom, mouthLeft, mouthRight);

            if (currentMAR > params.marThreshold) {
                yawnFrameCounter++;
            } else {
                yawnFrameCounter = 0;
            }
        }

        // Вычисляем общий счет сонливости (0-100)
        drowsinessScore = 100;

        // Штрафы за различные признаки
        if (closedEyeFrameCounter > params.earConsecutiveFrames) {
            drowsinessScore -= 40;  // Глаза закрыты долго
        }

        if (currentPERCLOS > params.perclosThreshold) {
            drowsinessScore -= 30;  // Высокий PERCLOS
        }

        if (yawnFrameCounter > params.marConsecutiveFrames) {
            drowsinessScore -= 20;  // Зевание
        }

        // Частота моргания (нормально 15-20 в минуту)
        unsigned long sessionDuration = millis() - sessionStartTime;
        if (sessionDuration > 60000) {  // Если прошла минута
            float blinksPerMinute = (totalBlinks / (sessionDuration / 60000.0f));
            if (blinksPerMinute < 10 || blinksPerMinute > 30) {
                drowsinessScore -= 10;  // Аномальная частота моргания
            }
        }

        // Ограничиваем диапазон
        if (drowsinessScore < 0) drowsinessScore = 0;
        if (drowsinessScore > 100) drowsinessScore = 100;

        // Определяем уровень сонливости
        return getDrowsinessLevel();
    }

    // Получение текущего уровня сонливости
    DrowsinessLevel getDrowsinessLevel() {
        if (drowsinessScore >= 70) return ALERT;
        if (drowsinessScore >= 50) return WARNING;
        if (drowsinessScore >= 30) return DROWSY;
        return CRITICAL;
    }

    // Получение статистики
    float getEAR() const { return currentEAR; }
    float getMAR() const { return currentMAR; }
    float getPERCLOS() const { return currentPERCLOS; }
    int getScore() const { return drowsinessScore; }
    int getTotalBlinks() const { return totalBlinks; }
    int getClosedEyeFrames() const { return closedEyeFrameCounter; }

    // Калибровка под конкретного пользователя
    void calibrate(float avgEAR) {
        calibratedEAR = avgEAR;
        params.earThreshold = calibratedEAR * 0.7f;  // 70% от среднего
        isCalibrated = true;
        Serial.printf("Calibrated: avgEAR=%.3f, threshold=%.3f\n",
                      calibratedEAR, params.earThreshold);
    }

    // Сброс статистики
    void reset() {
        closedEyeFrameCounter = 0;
        yawnFrameCounter = 0;
        eyeClosureHistory.clear();
        totalBlinks = 0;
        sessionStartTime = millis();
        drowsinessScore = 100;
    }

    // Получение строкового описания уровня
    const char* getLevelString() {
        switch (getDrowsinessLevel()) {
            case ALERT: return "ALERT";
            case WARNING: return "WARNING";
            case DROWSY: return "DROWSY";
            case CRITICAL: return "CRITICAL";
            default: return "UNKNOWN";
        }
    }

    // Вывод детальной статистики
    void printStats() {
        Serial.println("=== Drowsiness Detection Stats ===");
        Serial.printf("Level: %s (Score: %d/100)\n", getLevelString(), drowsinessScore);
        Serial.printf("EAR: %.3f (threshold: %.3f)\n", currentEAR, params.earThreshold);
        Serial.printf("PERCLOS: %.1f%% (threshold: %.1f%%)\n",
                      currentPERCLOS * 100, params.perclosThreshold * 100);
        Serial.printf("MAR: %.3f (threshold: %.3f)\n", currentMAR, params.marThreshold);
        Serial.printf("Closed eye frames: %d\n", closedEyeFrameCounter);
        Serial.printf("Total blinks: %d\n", totalBlinks);
        Serial.printf("Session duration: %.1f min\n",
                      (millis() - sessionStartTime) / 60000.0f);
        Serial.println("==================================");
    }
};

#endif // DROWSINESS_DETECTOR_H
