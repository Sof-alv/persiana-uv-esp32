# Medidor de Radiación UV con Control de Persiana (ESP32-WROOM + PlatformIO)

Sistema embebido IoT basado en **ESP32-WROOM-32** para medir radiación ultravioleta con un sensor **CJMCU-GUVA-S12SD**, controlar automáticamente una persiana enrollable con un motor paso a paso **28BYJ-48** (`ULN2003A`), mostrar estado local en **LCD 16x2 I2C** y **LEDs**, y publicar telemetría por **MQTT** hacia el dashboard web.

## Hardware (ESP32-WROOM-32)

- **Microcontrolador:** ESP32-WROOM-32 (`esp32dev`)
- **Sensor UV:** CJMCU-GUVA-S12SD (`GPIO 34` / `ADC1_CH6` con divisor `10 kΩ / 20 kΩ`)
- **Motor 28BYJ-48 + ULN2003A:** `GPIO 14, 27, 26, 25` (medio paso `HALF4WIRE`: `4096` pasos/vuelta, `12288` pasos = 3 vueltas, vel `600`, acel `300`)
- **LCD 16x2 I2C (`0x27`):** `SDA = GPIO 21`, `SCL = GPIO 22`
- **LED RGB:** `R = GPIO 13`, `G = GPIO 32`, `B = GPIO 33` (configurable cátodo/ánodo común en `config.h`)

Consulta el detalle completo en [docs/conexiones.md](docs/conexiones.md).

## Estructura del Proyecto

```text
persiana-uv-esp32/
├── platformio.ini                   # Entornos PlatformIO (principal, ejemplo MQTT, calibración UV)
├── include/
│   └── config.h                     # WiFi, MQTT, pines ESP32-WROOM, umbrales y pasos calibrados
├── lib/
│   ├── uv_guva_s12sd/               # Sensor UV, divisor, rangos y calibración en Preferences
│   ├── persiana_motor/              # Control del motor 28BYJ-48 (HALF4WIRE + FreeRTOS)
│   ├── ui_local/                    # Pantalla LCD 16x2 I2C y LEDs de nivel
│   └── mqtt_broker/                 # Gestión WiFi + cliente MQTT (broker.emqx.io)
├── src/
│   └── main.cpp                     # Orquestador principal (reducido y modular)
├── dashboard/
│   └── index.html                   # Dashboard web IoT (MQTT sobre WebSocket, sin buzzer)
├── examples/
│   └── mqtt_persiana/
│       └── main.cpp                 # Ejemplo mínimo alternativo solo motor + UV + MQTT
├── docs/
│   └── conexiones.md                # Tabla completa de pines ESP32-WROOM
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
- `A` / `AUTO` — Modo automático por índice UV:
  - UV `0–2` → `0%` (`0` pasos)
  - UV `3–5` → `25%` (`3072` pasos)
  - UV `6–7` → `75%` (`9216` pasos)
  - UV `≥ 8` → `100%` (`12288` pasos)
- `M` / `MANUAL` — Modo manual.
- `0`–`100` — Mueve la persiana a un porcentaje manual.
- `B` / `D` / `H` — Simula nivel `BAJO` (20%), `MED` (45%) o `ALTO` (100%).
- `P` / `STOP` — Pausa el motor en su posición actual.
- `ZERO` — Establece la posición actual como `0%`.

### 2. Dashboard Web ([dashboard/index.html](dashboard/index.html))
Abre `dashboard/index.html` directamente en tu navegador (o súbelo a Netlify / GitHub Pages). Se conecta por WebSocket a `broker.emqx.io:8084` usando los tópicos `uv_persiana/grupo1/datos` y `uv_persiana/grupo1/comando`.

### 3. Prueba y calibración del sensor UV (`esp32_test_uv`)
```powershell
pio run -e esp32_test_uv -t upload
pio device monitor
```
Consulta el procedimiento completo en [tests/README.md](tests/README.md).
