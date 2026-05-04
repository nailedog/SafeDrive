#ifndef ALERT_SYSTEM_H
#define ALERT_SYSTEM_H

#include <Arduino.h>
#include "drowsiness_detector.h"

// Тип алерта
enum AlertType {
    ALERT_NONE = 0,
    ALERT_VISUAL = 1,    // Только LED
    ALERT_AUDIO = 2,     // Только звук
    ALERT_BOTH = 3       // И LED и звук
};

class AlertSystem {
private:
    int ledPin;
    int buzzerPin;
    bool isAlerting = false;
    DrowsinessLevel currentLevel = ALERT;
    unsigned long lastAlertTime = 0;
    unsigned long alertStartTime = 0;

    // Параметры алертов
    struct AlertConfig {
        bool enabled;
        int frequency;        // Частота звука в Hz
        int ledPattern;       // Паттерн мигания: 0=выкл, 1=вкл, 2=медленное мигание, 3=быстрое
        int duration;         // Длительность алерта в мс
        int repeatInterval;   // Интервал повторения в мс
    };

    AlertConfig alertConfigs[4] = {
        // ALERT (бодрствование) - нет алерта
        {false, 0, 0, 0, 0},
        // WARNING - легкое предупреждение
        {true, 1000, 2, 500, 5000},
        // DROWSY - среднее предупреждение
        {true, 1500, 3, 1000, 3000},
        // CRITICAL - критическое предупреждение
        {true, 2000, 3, 2000, 1000}
    };

public:
    AlertSystem(int led, int buzzer) : ledPin(led), buzzerPin(buzzer) {
        pinMode(ledPin, OUTPUT);
        pinMode(buzzerPin, OUTPUT);
        digitalWrite(ledPin, LOW);
        digitalWrite(buzzerPin, LOW);
    }

    // Активация алерта на основе уровня сонливости
    void trigger(DrowsinessLevel level) {
        currentLevel = level;
        unsigned long now = millis();

        AlertConfig& config = alertConfigs[level];

        if (!config.enabled) {
            stop();
            return;
        }

        // Проверка интервала повторения
        if (isAlerting && (now - lastAlertTime < config.repeatInterval)) {
            return;  // Еще рано повторять
        }

        // Запускаем новый алерт
        lastAlertTime = now;
        alertStartTime = now;
        isAlerting = true;

        Serial.printf("🚨 ALERT TRIGGERED: Level %d (%s)\n",
                      level, getDrowsinessLevelString(level));
    }

    // Обновление состояния алерта (вызывать в loop)
    void update() {
        if (!isAlerting) return;

        unsigned long now = millis();
        AlertConfig& config = alertConfigs[currentLevel];

        // Проверка длительности
        if (now - alertStartTime > config.duration) {
            stop();
            return;
        }

        // Управление LED
        switch (config.ledPattern) {
            case 0:  // Выключен
                digitalWrite(ledPin, LOW);
                break;
            case 1:  // Постоянно включен
                digitalWrite(ledPin, HIGH);
                break;
            case 2:  // Медленное мигание (1 Hz)
                digitalWrite(ledPin, (now / 500) % 2);
                break;
            case 3:  // Быстрое мигание (4 Hz)
                digitalWrite(ledPin, (now / 125) % 2);
                break;
        }

        // Управление звуком (buzzer)
        if (config.frequency > 0) {
            // Генерация тона с заданной частотой
            // Используем паттерн: 200ms звук, 200ms пауза
            if ((now % 400) < 200) {
                tone(buzzerPin, config.frequency);
            } else {
                noTone(buzzerPin);
            }
        }
    }

    // Остановка алерта
    void stop() {
        if (!isAlerting) return;

        isAlerting = false;
        digitalWrite(ledPin, LOW);
        noTone(buzzerPin);
        digitalWrite(buzzerPin, LOW);
    }

    // Проверка активности
    bool isActive() const {
        return isAlerting;
    }

    // Тестирование системы алертов
    void test(DrowsinessLevel level, int durationMs = 2000) {
        Serial.printf("Testing alert system: Level %d\n", level);

        AlertConfig& config = alertConfigs[level];
        unsigned long startTime = millis();

        while (millis() - startTime < durationMs) {
            unsigned long now = millis();

            // LED
            switch (config.ledPattern) {
                case 1:
                    digitalWrite(ledPin, HIGH);
                    break;
                case 2:
                    digitalWrite(ledPin, (now / 500) % 2);
                    break;
                case 3:
                    digitalWrite(ledPin, (now / 125) % 2);
                    break;
            }

            // Sound
            if (config.frequency > 0 && (now % 400) < 200) {
                tone(buzzerPin, config.frequency);
            } else {
                noTone(buzzerPin);
            }

            delay(10);
        }

        stop();
        Serial.println("Test complete");
    }

    // Настройка конфигурации алерта
    void setConfig(DrowsinessLevel level, int freq, int pattern, int dur, int interval) {
        if (level < ALERT || level > CRITICAL) return;

        alertConfigs[level].frequency = freq;
        alertConfigs[level].ledPattern = pattern;
        alertConfigs[level].duration = dur;
        alertConfigs[level].repeatInterval = interval;
        alertConfigs[level].enabled = true;
    }

    // Включение/выключение алерта для уровня
    void enable(DrowsinessLevel level, bool state) {
        if (level < ALERT || level > CRITICAL) return;
        alertConfigs[level].enabled = state;
    }

private:
    const char* getDrowsinessLevelString(DrowsinessLevel level) {
        switch (level) {
            case ALERT: return "ALERT";
            case WARNING: return "WARNING";
            case DROWSY: return "DROWSY";
            case CRITICAL: return "CRITICAL";
            default: return "UNKNOWN";
        }
    }
};

#endif // ALERT_SYSTEM_H
