# Полная инструкция по установке и проверке ML

## Шаг 1: Проверка оборудования

### Что вам нужно:
- ✅ ESP32-S3 CAM **WROOM** (8MB PSRAM обязательно!)
- ✅ Камера OV2640
- ✅ USB-кабель для прошивки
- ✅ Компьютер (Windows/Mac/Linux)

### Проверьте плату:
```
На плате должно быть написано:
"ESP32-S3-WROOM-1" или "ESP32-S3-WROOM-1U"

Если написано просто "ESP32-S3" без WROOM - это НЕ подойдет!
```

## Шаг 2: Установка PlatformIO

### Вариант A: VS Code (рекомендуется)

1. Скачайте VS Code: https://code.visualstudio.com/
2. Откройте VS Code
3. Перейдите в Extensions (Ctrl+Shift+X)
4. Найдите "PlatformIO IDE"
5. Нажмите Install
6. Перезапустите VS Code

### Вариант B: PlatformIO Core (командная строка)

```bash
# Установите Python 3.7+ если нет
python --version

# Установите PlatformIO
pip install platformio

# Проверьте установку
pio --version
```

## Шаг 3: Загрузка проекта

### Если проект уже на компьютере:

```bash
cd safe-drive
```

### Если нужно клонировать (если есть git репозиторий):

```bash
git clone <url-репозитория>
cd safe-drive
```

## Шаг 4: Первая сборка (ВАЖНО!)

**⏱️ Первая сборка займет 5-10 минут!**

Почему долго?
- PlatformIO скачивает ESP-IDF (~500MB)
- Скачивается ESP-DL библиотека (~2MB моделей)
- Компилируются все зависимости

### В VS Code:

1. Откройте папку `safe-drive` (File → Open Folder)
2. Подождите пока PlatformIO инициализируется (смотрите статус бар внизу)
3. Нажмите кнопку "Build" (✓) внизу
4. Ждите завершения...

### В командной строке:

```bash
cd safe-drive

# Первая сборка (долго!)
pio run

# Вы увидите:
# Downloading espressif/esp32-camera...
# Downloading espressif/esp-dl...
# Compiling...
```

**Ожидаемый вывод**:
```
Building in release mode
Compiling .pio/build/esp32-s3-devkitc-1/src/main.cpp.o
Linking .pio/build/esp32-s3-devkitc-1/firmware.elf
Building .pio/build/esp32-s3-devkitc-1/firmware.bin
SUCCESS
```

## Шаг 5: Подключение ESP32

### Подключите плату:

1. Вставьте USB-кабель в ESP32-S3 CAM
2. Подключите к компьютеру
3. ESP32 должна появиться как COM-порт

### Проверка порта:

**Windows:**
```bash
# В командной строке
mode

# Или в Device Manager ищите "USB Serial Port (COM3)" например
```

**Mac:**
```bash
ls /dev/cu.*

# Должно быть что-то вроде:
# /dev/cu.usbserial-0001
```

**Linux:**
```bash
ls /dev/ttyUSB*

# Или
ls /dev/ttyACM*
```

### Если порт НЕ появился:

1. **Установите драйвер USB-Serial**:
   - Windows: CH340 driver или CP210x driver
   - Mac: обычно работает без драйверов
   - Linux: обычно работает без драйверов

2. **Переведите ESP32 в режим загрузки**:
   - Зажмите кнопку BOOT на плате
   - Нажмите и отпустите RESET
   - Отпустите BOOT
   - Плата должна появиться как COM-порт

## Шаг 6: Загрузка на ESP32

### В VS Code:

1. Нажмите кнопку "Upload" (→) внизу
2. Ждите загрузки...
3. Вы увидите:
   ```
   Writing at 0x00010000... (10%)
   Writing at 0x00020000... (20%)
   ...
   Writing at 0x00100000... (100%)
   Hash of data verified.

   Leaving...
   Hard resetting via RTS pin...
   SUCCESS
   ```

### В командной строке:

```bash
# Загрузка
pio run --target upload

# Если нужно указать порт вручную:
pio run --target upload --upload-port /dev/cu.usbserial-0001
```

**Если ошибка "Failed to connect":**

1. Зажмите кнопку BOOT на ESP32
2. Запустите команду загрузки снова
3. Когда появится "Connecting...", отпустите BOOT

## Шаг 7: Открытие Serial Monitor

### В VS Code:

1. Нажмите кнопку "Serial Monitor" (🔌) внизу
2. Выберите правильный порт
3. Скорость: 115200

### В командной строке:

```bash
pio device monitor

# Или с указанием порта:
pio device monitor -p /dev/cu.usbserial-0001
```

**Для выхода**: Ctrl+C

## Шаг 8: Проверка что ML работает

### Ожидаемый вывод при старте:

```
════════════════════════════════════════════════
    SAFE DRIVE - Drowsiness Detection System
════════════════════════════════════════════════

System Information:
- Chip Model: ESP32-S3
- Chip Revision: 0
- CPU Frequency: 240 MHz
- Flash Size: 8 MB
- PSRAM Size: 8 MB                    ← ВАЖНО: должно быть 8MB!
- Free Heap: 312 KB

[1/4] Initializing camera...
✅ Camera initialized

[2/4] Initializing IR LED...
✅ IR LED enabled

[3/4] Initializing alert system...
Testing alert system (2 sec each level)...
✅ Alert test complete

[4/4] Initializing face detector...
Initializing ESP-DL MTCNN face detection...     ← ML инициализируется
✅ ESP-DL MTCNN initialized successfully        ← ML работает!
   Mode: FAST
   Min face size: 80 px

════════════════════════════════════════════════
         SYSTEM READY - MONITORING STARTED
════════════════════════════════════════════════

Status: ALERT | Score: 100 | EAR: 0.285 | PERCLOS: 0.0% | FPS: 11.2
```

### ✅ Признаки что ML работает:

1. **"ESP-DL MTCNN initialized successfully"** - главный индикатор!
2. **"Face detected at (160,120) size 120x140"** - лицо детектируется
3. **FPS: 10-12** - нормальная скорость для ML
4. **EAR: 0.2-0.3** - значения Eye Aspect Ratio вычисляются

### ❌ Признаки что ML НЕ работает:

1. **"SIMULATED MODE"** - симуляция включена
2. **FPS: 30+** - слишком быстро, значит ML не загружена
3. **Ошибки компиляции** - ESP-DL не установлена
4. **"PSRAM Size: 2 MB"** - мало памяти, ML не влезет

## Шаг 9: Тестирование детекции

### Тест 1: Смотрите на камеру с открытыми глазами

Вы должны увидеть:
```
Status: ALERT | Score: 95 | EAR: 0.285 | PERCLOS: 5.0% | FPS: 11.2
```

### Тест 2: Закройте глаза на 3-5 секунд

Вы должны увидеть:
```
Status: WARNING | Score: 65 | EAR: 0.120 | PERCLOS: 45.0% | FPS: 11.2
🚨 ALERT TRIGGERED: Level 1 (WARNING)
```

И услышать звуковой сигнал + LED должен мигать!

### Тест 3: Держите глаза закрытыми >5 секунд

Вы должны увидеть:
```
Status: CRITICAL | Score: 15 | EAR: 0.090 | PERCLOS: 85.0% | FPS: 11.2
🚨 ALERT TRIGGERED: Level 3 (CRITICAL)
```

Громкий звук + быстрое мигание LED!

### Тест 4: Используйте команды

В Serial Monitor введите:

```bash
stats
```

Вы увидите:
```
=== Drowsiness Detection Stats ===
Level: ALERT (Score: 95/100)
EAR: 0.285 (threshold: 0.210)
PERCLOS: 12.3% (threshold: 80.0%)
MAR: 0.245 (threshold: 0.600)
Closed eye frames: 0
Total blinks: 47
Session duration: 5.2 min
==================================
Performance: 11.2 FPS | Frame time: 89 ms
```

**Ключевой показатель**: FPS должен быть **10-12**. Это значит ML работает!

## Шаг 10: Детальная проверка ML

### Включите подробный debug:

В `src/main.cpp` измените:
```cpp
#define ENABLE_SERIAL_DEBUG 1  // Уже должно быть 1
```

### Добавьте вывод детекции:

В `src/main.cpp` в функции `loop()` после строки `bool faceFound = faceDetector.detectFace(fb);` добавьте:

```cpp
if (faceFound) {
    faceDetector.printDetection();  // Выведет координаты лица
}
```

Пересоберите и загрузите:
```bash
pio run --target upload
```

Теперь вы увидите:
```
Face detected at (145,98) size 135x158
Status: ALERT | Score: 95 | EAR: 0.285 | PERCLOS: 5.0% | FPS: 11.2
```

**Это доказывает что ML детектирует лицо!**

## Проверочный чеклист

- [ ] PlatformIO установлен
- [ ] Проект собирается без ошибок
- [ ] ESP32-S3 WROOM с 8MB PSRAM
- [ ] Код загружается на плату
- [ ] Serial Monitor показывает "ESP-DL MTCNN initialized"
- [ ] FPS: 10-12 (не 30+)
- [ ] "Face detected" появляется когда смотрите на камеру
- [ ] EAR изменяется при закрытии/открытии глаз
- [ ] Алерты срабатывают при закрытых глазах
- [ ] Команда `stats` работает

## Частые проблемы

### "PSRAM Size: 2 MB" (должно быть 8MB)

**Проблема**: Неправильная плата или неправильные настройки

**Решение**:
1. Убедитесь что плата ESP32-S3-WROOM (не просто ESP32-S3)
2. В `platformio.ini` должно быть:
   ```ini
   board = esp32-s3-devkitc-1
   board_build.arduino.memory_type = qio_opi
   board_build.psram_type = opi
   ```

### "Failed to allocate image matrix"

**Проблема**: Недостаточно PSRAM

**Решение**:
1. Перезагрузите ESP32 (кнопка RESET)
2. Уменьшите разрешение камеры до QQVGA
3. Проверьте что PSRAM 8MB

### "No face detected" постоянно

**Решение**:
1. Включите ИК-подсветку: введите `ir on` в Serial Monitor
2. Улучшите освещение
3. Подойдите ближе к камере
4. Убедитесь что лицо занимает хотя бы 1/4 кадра
5. Проверьте что камера подключена правильно

### FPS: 30+ (слишком быстро)

**Проблема**: ML не работает, используется симуляция

**Решение**:
1. Проверьте в `include/face_detection.h`:
   ```cpp
   #define USE_SIMULATED_DETECTION 0  // Должно быть 0!
   ```
2. Пересоберите проект:
   ```bash
   pio run -t clean
   pio run --target upload
   ```

### Ошибки компиляции ESP-DL

```
error: 'face_detect' was not declared
```

**Решение**:
```bash
# Обновите библиотеки
pio lib update

# Или попробуйте другую версию ESP-DL
# В platformio.ini измените:
espressif/esp-dl @ ^1.0.1
# на
espressif/esp-dl @ 1.0.0
```

### Плата не подключается

**Решение**:
1. Установите драйвер CH340 или CP210x
2. Попробуйте другой USB-кабель (некоторые только для зарядки)
3. Зажмите BOOT при загрузке
4. Попробуйте другой USB-порт

## Как убедиться что модель загружена?

### Проверка 1: Размер прошивки

```bash
pio run
```

В конце вы увидите:
```
RAM:   [=         ]  12.3% (used 40256 bytes from 327680 bytes)
Flash: [====      ]  42.1% (used 2756432 bytes from 6553600 bytes)
```

**Flash ~2.7MB** - значит ML модель загружена! (без ML было бы ~500KB)

### Проверка 2: Проверка в коде

Добавьте в `src/main.cpp` после инициализации:

```cpp
Serial.printf("Firmware size: %d KB\n", ESP.getSketchSize() / 1024);
```

Если выводит **>2000 KB** - ML модель внутри!

### Проверка 3: Замерьте время обработки

Добавьте в `loop()`:

```cpp
unsigned long detectStart = millis();
bool faceFound = faceDetector.detectFace(fb);
unsigned long detectTime = millis() - detectStart;
Serial.printf("Detection time: %lu ms\n", detectTime);
```

**Если 50-120ms** - ML работает!
**Если <10ms** - симуляция или ошибка

## Итоговая проверка

Если вы видите это в Serial Monitor:

```
✅ ESP-DL MTCNN initialized successfully
Face detected at (145,98) size 135x158
Status: ALERT | Score: 95 | EAR: 0.285 | FPS: 11.2
Performance: 11.2 FPS | Frame time: 89 ms
```

**ПОЗДРАВЛЯЮ! ML работает! 🎉**

## Дополнительная информация

### Что внутри ESP-DL MTCNN?

MTCNN состоит из 3 нейронных сетей:
1. **P-Net** (Proposal Network) - быстрое сканирование ~20ms
2. **R-Net** (Refine Network) - уточнение ~15ms
3. **O-Net** (Output Network) - финальная детекция + landmarks ~20ms

**Итого**: ~55-80ms на кадр при QVGA (320x240)

### Где хранятся модели?

Модели **встроены** в библиотеку ESP-DL как константные массивы:
```
.pio/libdeps/esp32-s3-devkitc-1/esp-dl/model_zoo/
├── mtmn/
│   ├── pnet_weights.c      (~200KB)
│   ├── rnet_weights.c      (~400KB)
│   └── onet_weights.c      (~1.2MB)
```

При компиляции они включаются в прошивку автоматически!

### Можно ли использовать свою модель?

Да, но сложно:
1. Обучите модель в TensorFlow/PyTorch
2. Конвертируйте в TFLite
3. Квантизируйте в int8
4. Используйте ESP-DL API для загрузки

Но для детекции лица проще использовать готовую MTCNN!

---

**Проект готов! Если у вас все работает - переходите к калибровке и установке в автомобиль! 🚗**
