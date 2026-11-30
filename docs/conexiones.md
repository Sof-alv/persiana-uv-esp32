# Guía de Conexiones — ESP32-WROOM + Persiana UV IoT

## 1. Sensor UV Analógico CJMCU-GUVA-S12SD (con divisor de tensión 10 kΩ / 20 kΩ)

| Pin Sensor | Conexión | Notas |
|------------|----------|-------|
| VCC        | 5V       | Alimentación 5V |
| GND        | GND      | Tierra común con ESP32-WROOM |
| OUT / SIG  | Divisor `10 kΩ` / `20 kΩ` → `GPIO 34` | `R1 = 10 kΩ` (OUT→GPIO34), `R2 = 20 kΩ` (GPIO34→GND). `GPIO 34` es `ADC1_CH6` |

## 2. Motor Paso a Paso 28BYJ-48 (Driver ULN2003A)

| Pin ULN2003A | GPIO ESP32-WROOM | Notas |
|--------------|------------------|-------|
| IN1          | GPIO 14          | Orden en `AccelStepper::HALF4WIRE`: `(14, 26, 27, 25)` |
| IN2          | GPIO 27          | |
| IN3          | GPIO 26          | |
| IN4          | GPIO 25          | |
| VCC (+)      | 5V externo       | Fuente externa 5V / 2A + capacitor 470–1000 µF |
| GND (-)      | GND común        | Unir GND de la fuente 5V con GND de la ESP32-WROOM |

## 3. Pantalla LCD 16x2 (Módulo I2C)

| Pin LCD I2C | GPIO ESP32-WROOM | Notas |
|-------------|------------------|-------|
| VCC         | 5V / VIN         | |
| GND         | GND              | |
| SDA         | GPIO 21          | Dirección `0x27` (o `0x3F`) |
| SCL         | GPIO 22          | |

## 4. LED RGB Indicador de Nivel UV

| Patita LED RGB | GPIO ESP32-WROOM | Notas |
|----------------|------------------|-------|
| Rojo (R)       | GPIO 13          | Con resistencia de 220–330 Ω |
| Verde (G)      | GPIO 32          | Con resistencia de 220–330 Ω |
| Azul (B)       | GPIO 33          | Con resistencia de 220–330 Ω |
| Común          | GND (o 3.3V)     | `GND` si es cátodo común (`LED_RGB_COMMON_ANODE = false`); `3.3V` si es ánodo común (`true`) |

Colores mostrados:
- **Verde:** `BAJO` (`0–2`)
- **Amarillo:** `MODERADO` (`3–5`)
- **Rojo:** `ALTO` (`6–7`)
- **Morado/Magenta:** `MUY ALTO` / `EXTREMO` (`≥ 8`)
