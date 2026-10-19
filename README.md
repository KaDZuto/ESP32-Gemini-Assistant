# ESP32 Gemini Live Voice Assistant

Голосовой ассистент на базе **ESP32-S3** с аппаратным звуком через I2S (микрофон INMP441 + ЦАП PCM5102) и прямой голосовой связью с **Google Gemini Multimodal Live API** через локальный мост.

## Архитектура системы

```
[ ESP32-S3 ] (INMP441 Mic + PCM5102 DAC)
      │ ▲
      │ │  16kHz PCM (микрофон) / 24kHz PCM (динамик)
      ▼ │  WebSocket (локальная сеть)
[ server/gemini_live_bridge.py ] (Python мост на ПК/Raspberry Pi)
      │ ▲
      │ │  BidiGenerateContent (Gemini Multimodal Live WebSocket)
      ▼ │  (Бесплатный ключ Google AI Studio)
[ Google Gemini 2.0 / 2.5 Flash Live ]
```

### Преимущества подхода:
- **Бесплатно**: используем бесплатный ключ из [Google AI Studio](https://aistudio.google.com/) (до 1500 запросов в день, обновление лимитов каждый день).
- **Сквозное аудио (Audio-to-Audio)**: Gemini напрямую воспринимает голос и напрямую отвечает голосом с интонациями, паузами и эмоциями. Без отдельных STT/TTS модулей.
- **Минимальная задержка**: потоковая передача звука по WebSockets.

---

## 🔌 Подключение аппаратуры (Hardware)

### ESP32-S3 → I2S ЦАП PCM5102
- **GPIO7**  → BCK (Bit Clock)
- **GPIO18** → DIN (Data In)
- **GPIO8**  → LRCK (Left-Right Clock)
- **GND**    → GND
- **5V**     → VCC

### ESP32-S3 → I2S Микрофон INMP441
- **3.3V**   → VDD
- **GND**    → GND
- **GPIO4**  → SD (Serial Data)
- **GPIO3**  → WS (Word Select / LRCK)
- **GPIO2**  → SCK (Serial Clock)
- **GND**    → L/R (Левый канал)

---

## 🚀 Быстрый старт

### 1. Запуск Python-моста (Сервер)
1. Установите зависимости:
   ```bash
   cd server
   pip install -r requirements.txt
   ```
2. Установите ваш бесплатный ключ из Google AI Studio:
   ```bash
   export GEMINI_API_KEY="ваш_ключ_здесь"
   ```
3. Запустите мост:
   ```bash
   python gemini_live_bridge.py
   ```

### 2. Прошивка ESP32
1. Откройте проект в VS Code (PlatformIO) или Arduino IDE.
2. В файле `src/main.cpp` укажите IP-адрес вашего компьютера в локальной сети, где запущен `gemini_live_bridge.py`.
3. Скомпилируйте и прошейте ESP32-S3.
