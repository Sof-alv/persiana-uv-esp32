/*
 * Medidor de Radiación UV con Control Automático de Persiana (ESP32-WROOM)
 * Arquitectura modular por librerías:
 *   - lib/uv_guva_s12sd  -> Sensor UV + calibración en Preferences ("calUV2")
 *   - lib/persiana_motor -> Motor 28BYJ-48 (HALF4WIRE, 12288 pasos = 3 vueltas)
 *   - lib/ui_local       -> LCD 16x2 I2C + LEDs de nivel
 *   - lib/mqtt_broker    -> WiFi + MQTT (broker.emqx.io)
 */

#include <Arduino.h>

#include "config.h"
#include "mqtt_broker.h"
#include "persiana_motor.h"
#include "ui_local.h"
#include "uv_guva_s12sd.h"

GuvaS12sdSensor uvSensor(PIN_UV_SENSOR, UV_SAMPLE_COUNT, UV_DIVIDER_FACTOR,
                         UV_OFFSET_V, UV_LIMIT_INFERIOR_V, UV_LIMIT_SUPERIOR_V);
PersianaMotor motorCtrl(PIN_MOTOR_IN1, PIN_MOTOR_IN2, PIN_MOTOR_IN3, PIN_MOTOR_IN4,
                        BLIND_MIN_STEPS, BLIND_MAX_STEPS, MOTOR_MAX_SPEED,
                        MOTOR_ACCELERATION);
UiLocal ui(PIN_I2C_SDA, PIN_I2C_SCL, LCD_I2C_ADDR, PIN_LED_R, PIN_LED_G,
           PIN_LED_B, LED_RGB_COMMON_ANODE);
MqttBroker broker(WIFI_SSID, WIFI_PASSWORD, MQTT_HOST, MQTT_PORT, TOPIC_DATA,
                  TOPIC_COMMAND);

UvReading ultimaLectura{};
String modoSistema = "AUTO";
String nivelActual = "BAJO";
float uvActual = 0.0f;

void simularNivel(const String& nivel) {
  modoSistema = "MANUAL";
  nivelActual = nivel;

  int porcentaje = 0;
  if (nivel == "BAJO") {
    uvActual = 1.0f;
    porcentaje = 0;
  } else if (nivel == "MODERADO") {
    uvActual = 4.0f;
    porcentaje = 25;
  } else {
    uvActual = 9.0f;
    porcentaje = 100;
  }

  ui.updateLEDs(nivelActual);
  motorCtrl.moveToPercent(porcentaje, true);
  Serial.printf("Simulacion %s (UV %.1f) -> Persiana %d%%\n",
                nivelActual.c_str(), uvActual, porcentaje);
}

void procesarComando(String entrada) {
  entrada.trim();
  entrada.toUpperCase();
  if (entrada.isEmpty()) return;

  Serial.printf("Comando recibido: %s\n", entrada.c_str());

  if (entrada == "A" || entrada == "AUTO") {
    modoSistema = "AUTO";
    Serial.println("Modo automatico activado.");
  } else if (entrada == "M" || entrada == "MANUAL") {
    modoSistema = "MANUAL";
    Serial.println("Modo manual activado.");
  } else if (entrada == "P" || entrada == "STOP") {
    modoSistema = "MANUAL";
    motorCtrl.stop();
    Serial.println("Motor pausado en posicion actual.");
  } else if (entrada == "ZERO") {
    motorCtrl.setZero();
    Serial.println("Cero logico solicitado (0%).");
  } else if (entrada == "B") {
    simularNivel("BAJO");
  } else if (entrada == "D") {
    simularNivel("MODERADO");
  } else if (entrada == "H") {
    simularNivel("ALTO");
  } else if (entrada.startsWith("REF ")) {
    uvSensor.calibrateRef(entrada.substring(4).toFloat(), ultimaLectura);
  } else if (entrada == "STATS") {
    uvSensor.printStats(ultimaLectura);
  } else if (entrada == "RESET") {
    uvSensor.resetCalibration();
  } else {
    String numStr = entrada.startsWith("MANUAL ") ? entrada.substring(7) : entrada;
    numStr.trim();
    char* endPtr = nullptr;
    long val = strtol(numStr.c_str(), &endPtr, 10);

    if (endPtr != numStr.c_str() && *endPtr == '\0' && val >= 0 && val <= 100) {
      int porcentaje = static_cast<int>(val);
      modoSistema = "MANUAL";
      uvActual = (porcentaje < 25) ? 1.0f : (porcentaje < 75) ? 4.0f : 8.0f;
      nivelActual = GuvaS12sdSensor::classifyUv(uvActual);

      ui.updateLEDs(nivelActual);
      motorCtrl.moveToPercent(porcentaje, true);
      Serial.printf("Manual -> Persiana %d%% | Nivel %s\n", porcentaje,
                    nivelActual.c_str());
    } else {
      Serial.println("Comandos: A/AUTO | M/MANUAL | 0-100 | B | D | H | P/STOP | ZERO | REF <uv> | STATS | RESET");
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  uvSensor.begin("calUV2");
  ui.begin();
  ui.showMessage("Proyecto UV", "Conectando...");

  if (!motorCtrl.begin()) {
    Serial.println("ERROR: no se pudo iniciar la tarea del motor");
    while (true) delay(1000);
  }

  broker.begin(procesarComando);

  ui.showMessage("MQTT + UV", "Sistema listo");
  delay(800);

  Serial.println("\n======================================");
  Serial.println(" PROYECTO UV IoT - ESP32-WROOM MQTT");
  Serial.println("======================================");
  Serial.printf("factorUV cargado: %.6f | Max pasos (3 vueltas): %ld\n",
                uvSensor.getFactorUV(), BLIND_MAX_STEPS);
  if (uvSensor.getFactorUV() <= 0.0f) {
    Serial.println("[AVISO] factorUV=0. Calibra con 'REF <uv>' antes de usar AUTO.");
  }
}

void loop() {
  static uint32_t lastSensorMs = 0;
  static uint32_t lastLcdMs = 0;
  static uint32_t lastMqttMs = 0;
  static uint32_t lastSerialMs = 0;

  uint32_t ahora = millis();

  if (Serial.available() > 0) {
    procesarComando(Serial.readStringUntil('\n'));
  }

  if (modoSistema == "AUTO" && (ahora - lastSensorMs >= UV_READ_INTERVAL_MS)) {
    lastSensorMs = ahora;
    ultimaLectura = uvSensor.read();
    uvActual = ultimaLectura.uvIndex;
    nivelActual = ultimaLectura.nivel;

    int nuevoPorcentaje = motorCtrl.getTargetPercent();
    if (ultimaLectura.saturadoADC || ultimaLectura.posibleSaturacionSensor) {
      nuevoPorcentaje = 100;
    } else if (ultimaLectura.fueraRangoInferior) {
      nuevoPorcentaje = 0;
    } else if (ultimaLectura.uvValido) {
      nuevoPorcentaje = GuvaS12sdSensor::uvToBlindPercent(
          uvActual, motorCtrl.getTargetPercent(), UV_HYSTERESIS);
    }

    ui.updateLEDs(nivelActual);
    motorCtrl.moveToPercent(nuevoPorcentaje);
  }

  MotorStatus motorSt = motorCtrl.getStatus();

  if (ahora - lastLcdMs >= LCD_UPDATE_INTERVAL_MS) {
    lastLcdMs = ahora;
    ui.updateLCD(modoSistema, uvActual, nivelActual, motorSt.percent);
  }

  broker.loop();
  if (ahora - lastMqttMs >= MQTT_PUBLISH_INTERVAL_MS) {
    lastMqttMs = ahora;
    broker.publishTelemetry(ultimaLectura.adc, uvActual, ultimaLectura.vadc,
                            nivelActual, motorSt.percent, modoSistema);
  }

  if (ahora - lastSerialMs >= SERIAL_LOG_INTERVAL_MS) {
    lastSerialMs = ahora;
    Serial.printf("Modo: %s | ADC: %d | Vadc: %.3f V | Vsensor: %.3f V | UV: %.2f | Nivel: %s | Obj: %d%% | Act: %d%% | WiFi: %s | MQTT: %s%s\n",
                  modoSistema.c_str(), ultimaLectura.adc, ultimaLectura.vadc,
                  ultimaLectura.vsensor, uvActual, nivelActual.c_str(),
                  motorCtrl.getTargetPercent(), motorSt.percent,
                  broker.isWifiConnected() ? "OK" : "NO",
                  broker.isMqttConnected() ? "OK" : "NO",
                  ultimaLectura.saturadoADC
                      ? " | ADC SATURADO"
                      : (ultimaLectura.posibleSaturacionSensor ? " | POSIBLE SATURACION SENSOR" : ""));
  }

  delay(5);
}
