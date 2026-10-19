/**
 * ESP32-S3 Gemini Live Voice Assistant
 * 
 * Hardware:
 *   ESP32-S3 (с PSRAM)
 *   Микрофон INMP441: SCK=2, WS=3, SD=4
 *   ЦАП PCM5102:     BCK=7, LRCK=8, DIN=18
 * 
 * Аудиопоток:
 *   Микрофон -> PCM 16kHz 16-bit Mono -> WebSocket
 *   WebSocket -> PCM 24kHz 16-bit Mono -> ЦАП PCM5102
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebSocketsClient.h>
#include <driver/i2s.h>

// ================= НАСТРОЙКИ СЕТИ И СЕРВЕРА =================
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// IP-адрес компьютера, где запущен gemini_live_bridge.py
const char* BRIDGE_SERVER_HOST = "192.168.1.100"; 
const int   BRIDGE_SERVER_PORT = 8765;

// ================= ПИНЫ I2S =================
// ЦАП PCM5102 (Вывод аудио)
#define I2S_DAC_PORT   I2S_NUM_0
#define PIN_DAC_BCK    7
#define PIN_DAC_LRCK   8
#define PIN_DAC_DIN    18

// Микрофон INMP441 (Ввод аудио)
#define I2S_MIC_PORT   I2S_NUM_1
#define PIN_MIC_SCK    2
#define PIN_MIC_WS     3
#define PIN_MIC_SD     4

// ================= НАСТРОЙКИ АУДИО =================
#define MIC_SAMPLE_RATE 16000
#define DAC_SAMPLE_RATE 24000
#define AUDIO_CHUNK_SIZE 512

WebSocketsClient webSocket;
bool isConnectedToBridge = false;

// Буфер для считывания с микрофона
uint8_t micBuffer[AUDIO_CHUNK_SIZE];

void initI2S() {
    // 1. Настройка I2S для ЦАП PCM5102 (Воспроизведение, 24kHz, 16bit, Mono)
    i2s_config_t dac_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = DAC_SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_RIGHT,
        .communication_format = (i2s_comm_format_t)(I2S_COMM_FORMAT_STAND_I2S),
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = false
    };

    i2s_pin_config_t dac_pins = {
        .bck_io_num = PIN_DAC_BCK,
        .ws_io_num = PIN_DAC_LRCK,
        .data_out_num = PIN_DAC_DIN,
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    i2s_driver_install(I2S_DAC_PORT, &dac_config, 0, NULL);
    i2s_set_pin(I2S_DAC_PORT, &dac_pins);

    // 2. Настройка I2S для микрофона INMP441 (Запись, 16kHz, 16bit, Mono)
    i2s_config_t mic_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
        .sample_rate = MIC_SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
        .communication_format = (i2s_comm_format_t)(I2S_COMM_FORMAT_STAND_I2S),
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = false
    };

    i2s_pin_config_t mic_pins = {
        .bck_io_num = PIN_MIC_SCK,
        .ws_io_num = PIN_MIC_WS,
        .data_out_num = I2S_PIN_NO_CHANGE,
        .data_in_num = PIN_MIC_SD
    };

    i2s_driver_install(I2S_MIC_PORT, &mic_config, 0, NULL);
    i2s_set_pin(I2S_MIC_PORT, &mic_pins);

    Serial.println("[I2S] Микрофон и ЦАП успешно настроены.");
}

void webSocketEvent(WStype_t type, uint8_t * payload, size_t length) {
    switch(type) {
        case WStype_DISCONNECTED:
            Serial.println("[WS] Отключено от Gemini моста");
            isConnectedToBridge = false;
            break;
        case WStype_CONNECTED:
            Serial.println("[WS] Подключено к Gemini мосту!");
            isConnectedToBridge = true;
            break;
        case WStype_TEXT:
            Serial.printf("[WS Текст]: %s\n", payload);
            break;
        case WStype_BIN:
            // Получен аудиопоток от Gemini -> воспроизводим в ЦАП PCM5102
            size_t bytesWritten;
            i2s_write(I2S_DAC_PORT, payload, length, &bytesWritten, portMAX_DELAY);
            break;
        case WStype_ERROR:
            Serial.println("[WS] Ошибка соединения");
            break;
        default:
            break;
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== Запуск ESP32-S3 Gemini Live Assistant ===");

    initI2S();

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Подключение к WiFi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\n[WiFi] Подключено! IP: " + WiFi.localIP().toString());

    // Настройка подключения к локальному WebSocket мосту
    webSocket.begin(BRIDGE_SERVER_HOST, BRIDGE_SERVER_PORT, "/");
    webSocket.onEvent(webSocketEvent);
    webSocket.setReconnectInterval(3000);
}

void loop() {
    webSocket.loop();

    if (isConnectedToBridge) {
        // Считываем аудиокадр с микрофона INMP441
        size_t bytesRead = 0;
        esp_err_t res = i2s_read(I2S_MIC_PORT, micBuffer, sizeof(micBuffer), &bytesRead, 10);

        if (res == ESP_OK && bytesRead > 0) {
            // Передаем бинарный PCM кадр в Gemini мост
            webSocket.sendBIN(micBuffer, bytesRead);
        }
    }
}
