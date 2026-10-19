#!/usr/bin/env python3
"""
Двусторонний аудиомост: ESP32-S3 <--> Google Gemini Multimodal Live API.

- Слушает входящие соединения от ESP32 по локальному WebSocket (порт 8765).
- Подключается к Gemini Live WebSocket API с использованием бесплатного ключа Google AI Studio.
- Пробрасывает 16kHz PCM аудио с микрофона ESP32 в Gemini в реальном времени.
- Пересылает обратно сгенерированный голос Gemini (24kHz PCM) прямо в ЦАП ESP32.
"""

import asyncio
import base64
import json
import logging
import os
import sys
import websockets

logging.basicConfig(level=logging.INFO, format="%(asctime)s [%(levelname)s] %(message)s")

API_KEY = os.environ.get("GEMINI_API_KEY")
if not API_KEY:
    logging.warning("ВНИМАНИЕ: Переменная окружения GEMINI_API_KEY не задана!")
    logging.warning("Задайте ее через: export GEMINI_API_KEY='ваш_ключ'")

# URL Live API сервиса Google Gemini
GEMINI_WS_URL = (
    f"wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key={API_KEY}"
)

MODEL = "models/gemini-2.0-flash-exp"

LOCAL_PORT = 8765

async def handle_esp32_connection(esp_ws):
    client_addr = esp_ws.remote_address
    logging.info(f"[ESP32] Новое подключение: {client_addr}")

    if not API_KEY:
        await esp_ws.send(json.dumps({"error": "GEMINI_API_KEY не задан на сервере"}))
        return

    try:
        logging.info("[Gemini] Установка сессии с Gemini Live API...")
        async with websockets.connect(GEMINI_WS_URL) as gemini_ws:
            logging.info("[Gemini] Соединение с Google установлено. Отправка конфигурации...")

            # 1. Отправляем конфигурацию сессии
            setup_msg = {
                "setup": {
                    "model": MODEL,
                    "generationConfig": {
                        "responseModalities": ["AUDIO"],
                        "speechConfig": {
                            "voiceConfig": {
                                "prebuiltVoiceConfig": {
                                    "voiceName": "Puck"  # Доступные голоса: Puck, Charon, Kore, Fenrir, Aoede
                                }
                            }
                        }
                    },
                    "systemInstruction": {
                        "parts": [
                            {
                                "text": "Ты голосовой ассистент Юи. Отвечай кратко, доброжелательно, по-русски, естественной живой речью."
                            }
                        ]
                    }
                }
            }
            await gemini_ws.send(json.dumps(setup_msg))

            # Ждем подтверждения от Gemini
            init_resp = await gemini_ws.recv()
            logging.info(f"[Gemini] Готов к общению: {init_resp[:100]}...")

            # Задача 1: Прием аудио от ESP32 -> отправка в Gemini
            async def esp_to_gemini():
                try:
                    async for msg in esp_ws:
                        if isinstance(msg, bytes):
                            # Бинарный аудио-фрейм PCM 16kHz Mono с микрофона
                            audio_b64 = base64.b64encode(msg).decode("utf-8")
                            payload = {
                                "realtimeInput": {
                                    "mediaChunks": [
                                        {
                                            "mimeType": "audio/pcm;rate=16000",
                                            "data": audio_b64
                                        }
                                    ]
                                }
                            }
                            await gemini_ws.send(json.dumps(payload))
                        elif isinstance(msg, str):
                            logging.info(f"[ESP32 Control]: {msg}")
                except Exception as e:
                    logging.info(f"ESP to Gemini stream closed: {e}")

            # Задача 2: Прием аудио от Gemini -> отправка в ESP32
            async def gemini_to_esp():
                try:
                    async for msg in gemini_ws:
                        data = json.loads(msg)
                        server_content = data.get("serverContent")
                        if server_content:
                            model_turn = server_content.get("modelTurn")
                            if model_turn:
                                for part in model_turn.get("parts", []):
                                    inline_data = part.get("inlineData")
                                    if inline_data:
                                        # Аудио от Gemini (24kHz PCM)
                                        audio_pcm = base64.b64decode(inline_data.get("data", ""))
                                        # Отправляем сырые бинарные сэмплы на ESP32 для воспроизведения
                                        await esp_ws.send(audio_pcm)

                            if server_content.get("turnComplete"):
                                logging.info("[Gemini] Ответ завершен.")
                except Exception as e:
                    logging.info(f"Gemini to ESP stream closed: {e}")

            # Запускаем два потока параллельно
            await asyncio.gather(esp_to_gemini(), gemini_to_esp())

    except Exception as e:
        logging.error(f"Ошибка в сессии: {e}")
    finally:
        logging.info(f"[ESP32] Клиент отключен: {client_addr}")

async def main():
    logging.info(f"Запуск Gemini Live Audio Bridge на порту {LOCAL_PORT}...")
    async with websockets.serve(handle_esp32_connection, "0.0.0.0", LOCAL_PORT):
        await asyncio.Future()

if __name__ == "__main__":
    asyncio.run(main())
