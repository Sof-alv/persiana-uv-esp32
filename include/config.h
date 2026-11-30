#pragma once

#include <Arduino.h>

// ============================================================================
// WiFi y MQTT (Dashboard: https://uvsystem.netlify.app/)
// ============================================================================
constexpr const char* WIFI_SSID = "CASA_LYA.";
constexpr const char* WIFI_PASSWORD = "29621719";

constexpr const char* MQTT_HOST = "broker.emqx.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr const char* TOPIC_DATA = "uv_persiana/grupo1/datos";
constexpr const char* TOPIC_COMMAND = "uv_persiana/grupo1/comando";

// ============================================================================
// Pines del motor paso a paso 28BYJ-48 con driver ULN2003 (ESP32-WROOM)
// Nota: AccelStepper::HALF4WIRE requiere el orden (IN1, IN3, IN2, IN4)
// ============================================================================
constexpr uint8_t PIN_MOTOR_IN1 = 14;
constexpr uint8_t PIN_MOTOR_IN2 = 27;
constexpr uint8_t PIN_MOTOR_IN3 = 26;
constexpr uint8_t PIN_MOTOR_IN4 = 25;

// ============================================================================
// Sensor UV analógico CJMCU-GUVA-S12SD
// En ESP32-WROOM usar GPIO en ADC1 (32..39) para compatibilidad con WiFi.
// GPIO 34 corresponde a ADC1_CH6 (solo entrada).
// ============================================================================
constexpr uint8_t PIN_UV_SENSOR = 34;
constexpr uint8_t UV_SAMPLE_COUNT = 30;

// Divisor de tensión en GPIO 34 (R1=10k entre OUT y GPIO34, R2=20k entre GPIO34 y GND)
constexpr float UV_DIVIDER_R1 = 10000.0f;
constexpr float UV_DIVIDER_R2 = 20000.0f;
constexpr float UV_DIVIDER_FACTOR = (UV_DIVIDER_R1 + UV_DIVIDER_R2) / UV_DIVIDER_R2;

// Calibración UV compatible con tests/calibracion_uv (Preferences "calUV2")
constexpr float UV_OFFSET_V = 0.0f;
constexpr float UV_LIMIT_INFERIOR_V = 0.150f;
constexpr float UV_LIMIT_SUPERIOR_V = 2.100f;
constexpr float UV_HYSTERESIS = 0.20f;  // Evita oscilaciones en los bordes (3, 6, 8)

// ============================================================================
// Periféricos locales (LCD 16x2 I2C, LED RGB único) - ESP32-WROOM
// ============================================================================
constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;
constexpr uint8_t LCD_I2C_ADDR = 0x27;  // Si no funciona, probar 0x3F

constexpr uint8_t PIN_LED_R = 13;
constexpr uint8_t PIN_LED_G = 32;
constexpr uint8_t PIN_LED_B = 33;
constexpr bool LED_RGB_COMMON_ANODE = false;  // false = cátodo común (GND), true = ánodo común (3.3V)

// ============================================================================
// Parámetros mecánicos de la persiana y el motor 28BYJ-48 (modo HALF4WIRE)
// 1 vuelta en medio paso = 4096 pasos -> 3 vueltas completas = 12288 pasos.
// ============================================================================
constexpr long BLIND_MIN_STEPS = 0;       // 0%   -> Persiana totalmente arriba
constexpr long BLIND_MAX_STEPS = 12288;   // 100% -> 3 vueltas completas (3 * 4096)
constexpr float MOTOR_MAX_SPEED = 600.0f;
constexpr float MOTOR_ACCELERATION = 300.0f;

// ============================================================================
// Intervalos de actualización (ms)
// ============================================================================
constexpr uint32_t UV_READ_INTERVAL_MS = 300;
constexpr uint32_t SERIAL_LOG_INTERVAL_MS = 700;
constexpr uint32_t LCD_UPDATE_INTERVAL_MS = 400;
constexpr uint32_t MQTT_PUBLISH_INTERVAL_MS = 1000;
