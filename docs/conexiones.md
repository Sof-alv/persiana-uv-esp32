# Guía de Conexiones — ESP32-S3 + Persiana UV IoT

> **Nota sobre ESP32-S3:** Se evitaron los pines `GPIO 25` (inexistente), `GPIO 26–37` (Flash/PSRAM) y pines de strapping (`0, 3, 45, 46`).

## 1. Sensor UV Analógico CJMCU-GUVA-S12SD

| Pin Sensor | GPIO ESP32-S3 | Notas |
|------------|---------------|-------|
| VCC        | 3.3V          | Alimentar a 3.3V para proteger el ADC |
| GND        | GND           | |
| OUT / SIG  | GPIO 4        | `ADC1_CH3` (compatible con WiFi) |

## 2. Motor Paso a Paso 28BYJ-48 (Driver ULN2003A)

| Pin ULN2003A | GPIO ESP32-S3 | Notas |
|--------------|---------------|-------|
| IN1          | GPIO 15       | Orden en `AccelStepper::HALF4WIRE`: `(15, 17, 16, 18)` |
| IN2          | GPIO 16       | |
| IN3          | GPIO 17       | |
| IN4          | GPIO 18       | |
| VCC (+)      | 5V externo    | Fuente externa 5V / 2A + capacitor 470–1000 µF |
| GND (-)      | GND común     | Unir GND de la fuente 5V con GND de la ESP32-S3 |

## 3. Pantalla LCD 16x2 (Módulo I2C)

| Pin LCD I2C | GPIO ESP32-S3 | Notas |
|-------------|---------------|-------|
| VCC         | 5V / VIN      | |
| GND         | GND           | |
| SDA         | GPIO 8        | Dirección `0x27` (o `0x3F`) |
| SCL         | GPIO 9        | |

## 4. LEDs Indicadores de Nivel UV

| LED      | GPIO ESP32-S3 | Nivel UV |
|----------|---------------|----------|
| Verde    | GPIO 5        | `BAJO` (`0.0 – 1.1 V`) con resistencia 220–330 Ω |
| Amarillo | GPIO 6        | `MED` (`1.1 – 2.2 V`) con resistencia 220–330 Ω |
| Rojo     | GPIO 7        | `ALTO` (`2.2 – 3.3 V`) con resistencia 220–330 Ω |

## 5. Buzzer Activo 5V (con Transistor NPN 2N2222 / BC547 / S8050)

| Elemento              | Conexión ESP32-S3 |
|-----------------------|-------------------|
| Positivo del buzzer   | 5V                |
| Negativo del buzzer   | Colector del transistor |
| Base del transistor   | `GPIO 12` a través de resistencia de `1 kΩ` |
| Emisor del transistor | GND               |
