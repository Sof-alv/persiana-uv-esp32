# Medidor de Radiación UV con Control de Persiana (ESP32-S3 + PlatformIO)

Sistema embebido IoT basado en **ESP32-S3** para medir radiación ultravioleta con un sensor **CJMCU-GUVA-S12SD**, controlar automáticamente una persiana enrollable con un motor paso a paso **28BYJ-48** (`ULN2003A`), mostrar estado local en **LCD 16x2 I2C**, **LEDs** y **buzzer**, y publicar telemetría por **MQTT** hacia el dashboard web [uvsystem.netlify.app](https://uvsystem.netlify.app/).

## Hardware (Pines seguros para ESP32-S3)

- **Microcontrolador:** ESP32-S3 (`esp32-s3-devkitc-1`)
- **Sensor UV:** CJMCU-GUVA-S12SD (`GPIO 4` / `ADC1_CH3`)
- **Motor 28BYJ-48 + ULN2003A:** `GPIO 15, 16, 17, 18` (`14745` pasos máx., vel `600`, acel `300`)
- **LCD 16x2 I2C (`0x27`):** `SDA = GPIO 8`, `SCL = GPIO 9`
- **LEDs (Verde / Amarillo / Rojo):** `GPIO 5, 6, 7`
- **Buzzer activo 5V (transistor + 1 kΩ):** `GPIO 12`

Consulta el detalle completo en [docs/conexiones.md](docs/conexiones.md).

## Estructura del Proyecto

```text
persiana-uv-esp32/
├── platformio.ini                   # Entornos PlatformIO (principal, ejemplo MQTT, calibración UV)
├── include/
│   └── config.h                     # WiFi, MQTT, pines ESP32-S3, umbrales y pasos calibrados
├── lib/
│   └── uv_guva_s12sd/               # Driver auxiliar y tabla de conversión de índice UV
├── src/
│   └── main.cpp                     # Firmware completo (UV + Motor FreeRTOS + LCD + LEDs + Buzzer + MQTT)
├── examples/
│   └── mqtt_persiana/
│       └── main.cpp                 # Ejemplo mínimo alternativo solo motor + UV + MQTT
├── docs/
│   └── conexiones.md                # Tabla completa de pines ESP32-S3
└── tests/
    ├── calibracion_uv/
    │   └── main.cpp                 # Sketch independiente para probar y calibrar el sensor UV
    └── README.md                    # Guía de uso de las pruebas de banco
```

## Compilar y Cargar con PlatformIO

### 1. Firmware principal completo (`esp32_uv_auto`)
Edita `WIFI_SSID` y `WIFI_PASSWORD` en [include/config.h](include/config.h) si usas otra red, y sube con:
```powershell
pio run -e esp32_uv_auto -t upload
pio device monitor
```

Comandos disponibles por **Monitor Serie** (`115200` baudios) y por **MQTT** (`uv_persiana/grupo1/comando`):
- `A` / `AUTO` — Modo automático por sensor UV (`0–3.3 V` → `0–100%`).
- `M` / `MANUAL` — Modo manual.
- `0`–`100` — Mueve la persiana a un porcentaje manual.
- `B` / `D` / `H` — Simula nivel `BAJO` (20%), `MED` (45%) o `ALTO` (100%).
- `P` / `STOP` — Pausa el motor en su posición actual.
- `SILENCE` — Silencia el buzzer.
- `ZERO` — Establece la posición actual como `0%`.

### 2. Prueba y calibración del sensor UV (`esp32_test_uv`)
```powershell
pio run -e esp32_test_uv -t upload
pio device monitor
```
Consulta el procedimiento completo en [tests/README.md](tests/README.md).
