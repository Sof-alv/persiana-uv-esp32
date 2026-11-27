#pragma once

#include <Arduino.h>

// ============================================================================
// WiFi y MQTT (Dashboard: https://uvsystem.netlify.app/)
// ============================================================================
constexpr const char* WIFI_SSID = "MONTOYA";
constexpr const char* WIFI_PASSWORD = "75070842";

constexpr const char* MQTT_HOST = "broker.emqx.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr const char* TOPIC_DATA = "uv_persiana/grupo1/datos";
constexpr const char* TOPIC_COMMAND = "uv_persiana/grupo1/comando";

// ============================================================================
// Pines del motor paso a paso 28BYJ-48 con driver ULN2003 (ESP32-S3)
// Nota: AccelStepper::HALF4WIRE requiere el orden (IN1, IN3, IN2, IN4)
// Evitar GPIO 26..37 (Flash/PSRAM) y pines strapping (0, 3, 45, 46).
// ============================================================================
constexpr uint8_t PIN_MOTOR_IN1 = 15;
constexpr uint8_t PIN_MOTOR_IN2 = 16;
constexpr uint8_t PIN_MOTOR_IN3 = 17;
constexpr uint8_t PIN_MOTOR_IN4 = 18;

// ============================================================================
// Sensor UV analógico CJMCU-GUVA-S12SD
// En ESP32-S3 usar GPIO en ADC1 (1..10) para compatibilidad con WiFi.
// GPIO 4 corresponde a ADC1_CH3. Alimentar el módulo a 3.3V.
// ============================================================================
constexpr uint8_t PIN_UV_SENSOR = 4;
constexpr uint8_t UV_SAMPLE_COUNT = 30;

// Modelo lineal de voltaje del proyecto (0.0V - 3.3V)
constexpr float UV_VOLT_MIN = 0.0f;
constexpr float UV_VOLT_MAX = 3.3f;
constexpr float UV_THRESH_MED_V = 1.1f;   // < 1.1V -> BAJO, 1.1..2.2V -> MED
constexpr float UV_THRESH_HIGH_V = 2.2f;  // >= 2.2V -> ALTO

// Calibración de índice UV: 366 mV por cada grado UV (0V=0, 1.1V=3, 2.2V=6, 3.3V=9)
constexpr float UV_MV_PER_INDEX = 366.0f;
constexpr int32_t UV_OFFSET_MV = 0;
constexpr float UV_SCALE_FACTOR = 1.0f;

// ============================================================================
// Periféricos locales (LCD 16x2 I2C, LEDs de nivel, Buzzer 5V) - ESP32-S3
// ============================================================================
constexpr uint8_t PIN_I2C_SDA = 8;
constexpr uint8_t PIN_I2C_SCL = 9;
constexpr uint8_t LCD_I2C_ADDR = 0x27;  // Si no funciona, probar 0x3F

constexpr uint8_t PIN_LED_VERDE = 5;
constexpr uint8_t PIN_LED_AMARILLO = 6;
constexpr uint8_t PIN_LED_ROJO = 7;
constexpr uint8_t PIN_BUZZER = 12;

// ============================================================================
// Parámetros mecánicos de la persiana y el motor 28BYJ-48
// ============================================================================
constexpr long BLIND_MIN_STEPS = 0;       // 0%   -> Persiana totalmente abierta
constexpr long BLIND_MAX_STEPS = 14745;   // 100% -> Recorrido calibrado en maqueta
constexpr float MOTOR_MAX_SPEED = 600.0f;
constexpr float MOTOR_ACCELERATION = 300.0f;
constexpr int BLIND_CHANGE_THRESHOLD_PCT = 4;  // Banda muerta (%) para evitar oscilaciones

// ============================================================================
// Intervalos de actualización (ms)
// ============================================================================
constexpr uint32_t UV_READ_INTERVAL_MS = 300;
constexpr uint32_t SERIAL_LOG_INTERVAL_MS = 700;
constexpr uint32_t LCD_UPDATE_INTERVAL_MS = 400;
constexpr uint32_t BUZZER_INTERVAL_MS = 2000;
constexpr uint32_t BUZZER_DURATION_MS = 150;
constexpr uint32_t MQTT_PUBLISH_INTERVAL_MS = 1000;
