# Сборка с ESP-IDF и реальной ESP-DL MTCNN

## ✅ Что изменилось

Проект переведен на **ESP-IDF framework** с полной поддержкой ESP-DL MTCNN!

```
Arduino Framework ❌ (ESP-DL не поддерживается)
    ↓
ESP-IDF Framework ✅ (ESP-DL полностью работает)
```

## 📁 Новая структура проекта

```
safe-drive/
├── CMakeLists.txt              # ESP-IDF build система
├── sdkconfig.defaults          # Настройки ESP-IDF
├── partitions.csv              # Разделы памяти
├── platformio.ini              # Обновлен для ESP-IDF
├── main/
│   ├── CMakeLists.txt          # Компонент main
│   ├── idf_component.yml       # Зависимости (ESP-DL, esp32-camera)
│   └── safe_drive_main.c       # Главный файл (C код)
└── [старые файлы]              # Можно удалить include/ и src/
```

## 🚀 Сборка проекта

### Шаг 1: Очистка старой сборки

```bash
cd safe-drive
rm -rf .pio
```

### Шаг 2: Сборка с ESP-IDF

```bash
pio run
```

**Первая сборка займет 10-20 минут!**

Что происходит:
1. PlatformIO скачивает ESP-IDF (~500MB)
2. Скачивается ESP-DL через IDF Component Manager
3. Скачивается esp32-camera
4. Компилируется весь проект

### Ожидаемый вывод:

```
Library Manager: Installing espressif/esp-dl
Downloading espressif/esp-dl @ 1.0.1
Unpacking...
✓ espressif/esp-dl @ 1.0.1

Library Manager: Installing espressif/esp32-camera
Downloading espressif/esp32-camera @ 2.0.4
✓ espressif/esp32-camera @ 2.0.4

Building...
Compiling .pio/build/esp32-s3-devkitc-1/main/safe_drive_main.c.o
Linking .pio/build/esp32-s3-devkitc-1/firmware.elf
Building .pio/build/esp32-s3-devkitc-1/firmware.bin

SUCCESS
```

### Шаг 3: Загрузка на ESP32

```bash
pio run --target upload
```

### Шаг 4: Мониторинг

```bash
pio device monitor
```

## ✅ Проверка что ML работает

После загрузки вы должны увидеть:

```
I (1234) SAFE_DRIVE: ════════════════════════════════════════════════
I (1235) SAFE_DRIVE:     SAFE DRIVE - Drowsiness Detection System
I (1236) SAFE_DRIVE: ════════════════════════════════════════════════
I (1237) SAFE_DRIVE:
I (1238) SAFE_DRIVE: Chip: esp32s3, Cores: 2, Revision: 0
I (1239) SAFE_DRIVE: Free heap: 312 KB
I (1240) SAFE_DRIVE:
I (1241) SAFE_DRIVE: [1/3] Initializing GPIO...
I (1242) SAFE_DRIVE: GPIO initialized (IR LED ON)
I (1243) SAFE_DRIVE: [2/3] Initializing camera...
I (1500) SAFE_DRIVE: Camera initialized successfully
I (1501) SAFE_DRIVE: [3/3] Starting ML detection task...
I (1502) SAFE_DRIVE: Using ESP-DL MTCNN for face detection       ← ML работает!
I (1503) SAFE_DRIVE:
I (1504) SAFE_DRIVE: ════════════════════════════════════════════════
I (1505) SAFE_DRIVE:          SYSTEM READY - MONITORING STARTED
I (1506) SAFE_DRIVE: ════════════════════════════════════════════════
I (1507) SAFE_DRIVE:
I (2000) SAFE_DRIVE: Face at (120,95) 140x165 | EAR: 0.285 | Blinks: 3
I (2500) SAFE_DRIVE: FPS: 11.2                                   ← FPS 10-12!
```

**✅ Признаки что ML работает:**
- "Using ESP-DL MTCNN for face detection"
- "Face at (X,Y)" - координаты лица
- FPS: 10-12 (не 30+)
- EAR меняется при закрытии глаз

## 🧪 Тестирование

### Тест 1: Открытые глаза
Смотрите на камеру:
```
I (5000) SAFE_DRIVE: Face at (125,100) 135x155 | EAR: 0.295 | Blinks: 5
```

### Тест 2: Закрытые глаза >3 секунд
Закройте глаза:
```
W (8000) SAFE_DRIVE: 🚨 ALERT TRIGGERED: Level 3
```

Должны услышать звук buzzer и увидеть мигание LED!

## ⚙️ Настройка параметров

### Изменение порога EAR

В `main/safe_drive_main.c`:
```c
#define EAR_THRESHOLD        0.21f  // Уменьшите для более строгой детекции
#define CONSECUTIVE_FRAMES   20     // Кадров подряд для алерта
```

### Изменение разрешения камеры

В `main/safe_drive_main.c` в функции `init_camera()`:
```c
.frame_size = FRAMESIZE_QQVGA,  // 160x120 для +5 FPS
// или
.frame_size = FRAMESIZE_QVGA,   // 320x240 (текущее)
```

### Настройка MTCNN

После `mtmn_config_t mtmn_config = mtmn_init_config();` добавьте:
```c
mtmn_config.type = FAST;  // FAST или NORMAL
mtmn_config.min_face_size = 80;  // Минимальный размер лица
mtmn_config.pyramid = 0.707;
```

## 🔧 Решение проблем

### Ошибка: "esp-dl: not found"

**Проблема**: IDF Component Manager не установлен

**Решение**:
```bash
pip install idf-component-manager
```

Затем снова:
```bash
pio run
```

### Ошибка компиляции: "undefined reference to face_detect"

**Проблема**: ESP-DL не подключена в CMakeLists.txt

**Решение**: Проверьте что в `main/CMakeLists.txt` есть:
```cmake
REQUIRES esp32-camera esp-dl
```

### Ошибка: "Failed to allocate image matrix"

**Проблема**: Недостаточно PSRAM

**Решение**: Проверьте что в `sdkconfig.defaults`:
```
CONFIG_SPIRAM=y
CONFIG_SPIRAM_USE_MALLOC=y
```

Пересоберите:
```bash
pio run -t clean
pio run
```

### FPS слишком низкий (<8)

**Решения**:
1. Уменьшите разрешение до QQVGA
2. Измените MTCNN на FAST режим
3. Увеличьте min_face_size до 100

## 📊 Производительность

### Ожидаемые показатели (QVGA 320x240):

- **FPS**: 10-12
- **Latency**: 80-120ms
- **Free Heap**: ~250-300KB
- **PSRAM используется**: ~4-6MB
- **Точность детекции лица**: 90-95%

### Разбивка времени обработки:

```
Захват кадра: ~10ms
RGB565→RGB888: ~15ms
MTCNN P-Net: ~25ms
MTCNN R-Net: ~20ms
MTCNN O-Net: ~15ms
EAR расчет: ~2ms
─────────────────────
Итого: ~87ms ≈ 11-12 FPS
```

## 📈 Улучшения

### Добавьте детальные landmarks

Текущая версия использует только 5 точек от MTCNN.
Для более точного EAR нужно:
1. Использовать дополнительную модель для 68 landmarks
2. Или интерполировать из 5 точек в 6 точек на глаз

### Добавьте PERCLOS

Отслеживайте процент времени с закрытыми глазами за последние 30 сек.

### Добавьте детекцию зевания

Используйте landmarks рта для MAR (Mouth Aspect Ratio).

## 📚 Дополнительная информация

### Документация ESP-DL:
https://github.com/espressif/esp-dl

### Документация ESP-IDF:
https://docs.espressif.com/projects/esp-idf/

### Примеры ESP-WHO:
https://github.com/espressif/esp-who

## ✅ Итоговый чеклист

После сборки и загрузки проверьте:

- [ ] "Using ESP-DL MTCNN" в логах
- [ ] FPS: 10-12 (не 30+)
- [ ] "Face at (X,Y)" появляется
- [ ] EAR меняется (0.28 → 0.10 при закрытии глаз)
- [ ] Алерт срабатывает при закрытых глазах
- [ ] Buzzer издает звук
- [ ] LED мигает при алерте

**Если все пункты ✅ - ESP-DL MTCNN работает! 🎉**

---

## Следующие шаги

1. Протестируйте в разных условиях освещения
2. Откалибруйте EAR_THRESHOLD под себя
3. Добавьте расширенные метрики (PERCLOS, MAR)
4. Добавьте веб-интерфейс для мониторинга
5. Добавьте сохранение статистики

**Теперь у вас НАСТОЯЩАЯ ML детекция лица с ESP-DL MTCNN! 🚀**
