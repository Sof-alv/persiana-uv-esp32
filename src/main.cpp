/*
 * Medidor de Radiación UV con Control Automático de Persiana (ESP32-S3)
 * - Sensor UV: CJMCU-GUVA-S12SD (GPIO 4 / ADC1_CH3)
 * - Motor: 28BYJ-48 + ULN2003A (GPIO 15, 16, 17, 18) en tarea FreeRTOS
 * - LCD 16x2 I2C (SDA=8, SCL=9), LEDs (5, 6, 7) y Buzzer (12)
 * - WiFi + MQTT (broker.emqx.io:1883) -> Dashboard: https://uvsystem.netlify.app/
 *
 * Comandos aceptados por Monitor Serie y MQTT (uv_persiana/grupo1/comando):
 *   A / AUTO       -> Modo automático (sensor real)
 *   M / MANUAL     -> Modo manual
 *   0..100         -> Porcentaje manual (también MANUAL <0-100>)
 *   B / D / H      -> Simular nivel BAJO / MED / ALTO
 *   P / STOP       -> Pausar motor en posición actual
 *   SILENCE        -> Silenciar buzzer
 *   ZERO           -> Establecer posición actual como 0% (motor detenido)
 */

#include <Arduino.h>
#include <AccelStepper.h>
#include <LiquidCrystal_I2C.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "config.h"

// AccelStepper::HALF4WIRE usa la secuencia (IN1, IN3, IN2, IN4)
AccelStepper motor(AccelStepper::HALF4WIRE, PIN_MOTOR_IN1, PIN_MOTOR_IN3,
                   PIN_MOTOR_IN2, PIN_MOTOR_IN4);
LiquidCrystal_I2C lcd(LCD_I2C_ADDR, 16, 2);
WiFiClient espClient;
PubSubClient mqtt(espClient);

enum class MotorCmdType { GO_TO, STOP_MOTOR, SET_ZERO };

struct MotorCommand {
  MotorCmdType type;
  long targetSteps;
};

struct MotorStatus {
  long position;
  long target;
  bool moving;
};

QueueHandle_t commandQueue = nullptr;
QueueHandle_t statusQueue = nullptr;

// Estado del sistema
int adcUV = 0;
float voltajeUV = 0.0f;
int porcentajeObjetivo = 0;
int porcentajeActual = 0;

String nivelUV = "BAJO";
String modoSistema = "AUTO";
String estadoAlerta = "Normal";

bool buzzerSilenciado = false;
bool buzzerEncendido = false;
uint32_t tiempoBuzzerAnterior = 0;
uint32_t tiempoApagarBuzzer = 0;

char mqttClientId[32];

long percentToSteps(int percent) {
  int clamped = constrain(percent, 0, 100);
  return map(clamped, 0, 100, BLIND_MIN_STEPS, BLIND_MAX_STEPS);
}

void sendMotorCommand(MotorCmdType type, long targetSteps = 0) {
  MotorCommand cmd{type, constrain(targetSteps, BLIND_MIN_STEPS, BLIND_MAX_STEPS)};
  xQueueOverwrite(commandQueue, &cmd);
}

void motorTask(void*) {
  motor.setMaxSpeed(MOTOR_MAX_SPEED);
  motor.setAcceleration(MOTOR_ACCELERATION);
  motor.setCurrentPosition(0);
  motor.disableOutputs();

  bool outputsEnabled = false;
  uint32_t lastStatusMs = 0;

  for (;;) {
    MotorCommand cmd;
    if (xQueueReceive(commandQueue, &cmd, 0) == pdTRUE) {
      switch (cmd.type) {
        case MotorCmdType::GO_TO:
          if (cmd.targetSteps != motor.currentPosition()) {
            motor.enableOutputs();
            outputsEnabled = true;
          }
          motor.moveTo(cmd.targetSteps);
          break;
        case MotorCmdType::STOP_MOTOR:
          motor.stop();
          motor.moveTo(motor.currentPosition());
          break;
        case MotorCmdType::SET_ZERO:
          if (motor.distanceToGo() == 0 && motor.speed() == 0) {
            motor.setCurrentPosition(0);
          }
          break;
      }
    }

    motor.run();

    bool moving = (motor.distanceToGo() != 0) || (motor.speed() != 0);
    if (!moving && outputsEnabled) {
      // Apaga las bobinas en reposo para evitar calentamiento del 28BYJ-48
      motor.disableOutputs();
      outputsEnabled = false;
    }

    uint32_t now = millis();
    if (now - lastStatusMs >= 50) {
      lastStatusMs = now;
      MotorStatus st{motor.currentPosition(), motor.targetPosition(), moving};
      xQueueOverwrite(statusQueue, &st);
    }

    vTaskDelay(1);
  }
}

int leerPromedioUV() {
  long suma = 0;
  for (uint8_t i = 0; i < UV_SAMPLE_COUNT; ++i) {
    suma += analogRead(PIN_UV_SENSOR);
    delay(1);
  }
  return static_cast<int>(suma / UV_SAMPLE_COUNT);
}

int calcularPorcentajeCierre(float voltaje) {
  float pct = ((voltaje - UV_VOLT_MIN) / (UV_VOLT_MAX - UV_VOLT_MIN)) * 100.0f;
  return constrain(static_cast<int>(pct), 0, 100);
}

String clasificarNivelUV(float voltaje) {
  if (voltaje < UV_THRESH_MED_V) {
    return "BAJO";
  } else if (voltaje < UV_THRESH_HIGH_V) {
    return "MED";
  }
  return "ALTO";
}

void actualizarLEDs(const String& nivel) {
  digitalWrite(PIN_LED_VERDE, LOW);
  digitalWrite(PIN_LED_AMARILLO, LOW);
  digitalWrite(PIN_LED_ROJO, LOW);

  if (nivel == "BAJO") {
    digitalWrite(PIN_LED_VERDE, HIGH);
  } else if (nivel == "MED") {
    digitalWrite(PIN_LED_AMARILLO, HIGH);
  } else {
    digitalWrite(PIN_LED_ROJO, HIGH);
  }
}

void actualizarBuzzer(const String& nivel) {
  uint32_t ahora = millis();

  if (buzzerSilenciado) {
    digitalWrite(PIN_BUZZER, LOW);
    buzzerEncendido = false;
    return;
  }

  if (nivel == "ALTO" && !buzzerEncendido &&
      (ahora - tiempoBuzzerAnterior >= BUZZER_INTERVAL_MS)) {
    tiempoBuzzerAnterior = ahora;
    tiempoApagarBuzzer = ahora + BUZZER_DURATION_MS;
    buzzerEncendido = true;
    digitalWrite(PIN_BUZZER, HIGH);
  }

  if (buzzerEncendido && ahora >= tiempoApagarBuzzer) {
    buzzerEncendido = false;
    digitalWrite(PIN_BUZZER, LOW);
  }

  if (nivel != "ALTO") {
    buzzerEncendido = false;
    digitalWrite(PIN_BUZZER, LOW);
  }
}

void actualizarMotor(int nuevoPorcentaje, bool forzar = false) {
  nuevoPorcentaje = constrain(nuevoPorcentaje, 0, 100);

  if (forzar || abs(nuevoPorcentaje - porcentajeObjetivo) >= BLIND_CHANGE_THRESHOLD_PCT) {
    porcentajeObjetivo = nuevoPorcentaje;
    long posicionObjetivo = percentToSteps(porcentajeObjetivo);
    sendMotorCommand(MotorCmdType::GO_TO, posicionObjetivo);
    Serial.printf("Nueva orden motor -> %d%% | %ld pasos\n",
                  porcentajeObjetivo, posicionObjetivo);
  }
}

void actualizarLCD() {
  lcd.setCursor(0, 0);
  if (modoSistema == "AUTO") {
    lcd.print("UV:");
    lcd.print(voltajeUV, 2);
    lcd.print("V ");
  } else {
    lcd.print("MANUAL   ");
  }

  if (nivelUV == "BAJO") {
    lcd.print("BAJO ");
  } else if (nivelUV == "MED") {
    lcd.print("MED  ");
  } else {
    lcd.print("ALTO ");
  }

  lcd.setCursor(0, 1);
  lcd.print("Persiana:");
  if (porcentajeActual < 100) lcd.print(" ");
  if (porcentajeActual < 10) lcd.print(" ");
  lcd.print(porcentajeActual);
  lcd.print("%   ");
}

void simularNivel(const String& nivel) {
  modoSistema = "MANUAL";
  nivelUV = nivel;
  buzzerSilenciado = false;

  int porcentaje = 0;
  if (nivel == "BAJO") {
    voltajeUV = 0.7f;
    porcentaje = 20;
  } else if (nivel == "MED") {
    voltajeUV = 1.5f;
    porcentaje = 45;
  } else {
    voltajeUV = 3.3f;
    porcentaje = 100;
  }

  estadoAlerta = (nivelUV == "ALTO") ? "Activa" : "Normal";
  actualizarLEDs(nivelUV);
  actualizarBuzzer(nivelUV);
  actualizarMotor(porcentaje, true);

  Serial.printf("Simulacion nivel %s -> Persiana %d%%\n", nivelUV.c_str(), porcentaje);
}

void procesarComando(String entrada) {
  entrada.trim();
  entrada.toUpperCase();
  if (entrada.isEmpty()) return;

  Serial.printf("Comando recibido: %s\n", entrada.c_str());

  if (entrada == "A" || entrada == "AUTO") {
    modoSistema = "AUTO";
    buzzerSilenciado = false;
    Serial.println("Modo automatico activado.");
  } else if (entrada == "M" || entrada == "MANUAL") {
    modoSistema = "MANUAL";
    Serial.println("Modo manual activado.");
  } else if (entrada == "P" || entrada == "STOP") {
    modoSistema = "MANUAL";
    sendMotorCommand(MotorCmdType::STOP_MOTOR);
    Serial.println("Motor pausado en posicion actual.");
  } else if (entrada == "ZERO") {
    sendMotorCommand(MotorCmdType::SET_ZERO);
    porcentajeObjetivo = 0;
    Serial.println("Cero logico solicitado (0%).");
  } else if (entrada == "SILENCE") {
    buzzerSilenciado = true;
    digitalWrite(PIN_BUZZER, LOW);
    estadoAlerta = "Silenciada";
    Serial.println("Buzzer silenciado.");
  } else if (entrada == "B") {
    simularNivel("BAJO");
  } else if (entrada == "D") {
    simularNivel("MED");
  } else if (entrada == "H") {
    simularNivel("ALTO");
  } else {
    String numStr = entrada.startsWith("MANUAL ") ? entrada.substring(7) : entrada;
    numStr.trim();
    char* endPtr = nullptr;
    long val = strtol(numStr.c_str(), &endPtr, 10);
    if (endPtr != numStr.c_str() && *endPtr == '\0' && val >= 0 && val <= 100) {
      int porcentaje = static_cast<int>(val);
      modoSistema = "MANUAL";

      if (porcentaje < 33) {
        nivelUV = "BAJO";
        voltajeUV = 0.7f;
      } else if (porcentaje < 67) {
        nivelUV = "MED";
        voltajeUV = 1.5f;
      } else {
        nivelUV = "ALTO";
        voltajeUV = 3.3f;
      }

      estadoAlerta = (nivelUV == "ALTO") ? "Activa" : "Normal";
      actualizarLEDs(nivelUV);
      actualizarBuzzer(nivelUV);
      actualizarMotor(porcentaje, true);

      Serial.printf("Manual -> Persiana %d%% | Nivel %s\n", porcentaje, nivelUV.c_str());
    } else {
      Serial.println("Comandos: A/AUTO | M/MANUAL | 0-100 | B | D | H | P/STOP | SILENCE | ZERO");
    }
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, TOPIC_COMMAND) != 0) return;

  String mensaje;
  mensaje.reserve(length);
  for (unsigned int i = 0; i < length; ++i) {
    mensaje += static_cast<char>(payload[i]);
  }
  procesarComando(mensaje);
}

void publicarDatosMQTT() {
  estadoAlerta = (nivelUV == "ALTO") ? "Activa" : "Normal";
  if (buzzerSilenciado) {
    estadoAlerta = "Silenciada";
  }

  char payload[220];
  snprintf(payload, sizeof(payload),
           "{\"adc\":%d,\"uv\":%.3f,\"nivel\":\"%s\",\"persiana\":%d,"
           "\"modo\":\"%s\",\"alerta\":\"%s\"}",
           adcUV, voltajeUV, nivelUV.c_str(), porcentajeActual,
           modoSistema.c_str(), estadoAlerta.c_str());

  mqtt.publish(TOPIC_DATA, payload);
  Serial.printf("MQTT publicado: %s\n", payload);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_UV_SENSOR, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_UV_SENSOR, ADC_11db);

  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_AMARILLO, OUTPUT);
  pinMode(PIN_LED_ROJO, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  digitalWrite(PIN_LED_VERDE, LOW);
  digitalWrite(PIN_LED_AMARILLO, LOW);
  digitalWrite(PIN_LED_ROJO, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Proyecto UV S3");
  lcd.setCursor(0, 1);
  lcd.print("Conectando...");

  commandQueue = xQueueCreate(1, sizeof(MotorCommand));
  statusQueue = xQueueCreate(1, sizeof(MotorStatus));
  if (!commandQueue || !statusQueue) {
    Serial.println("ERROR: no se pudo reservar memoria para colas FreeRTOS");
    while (true) delay(1000);
  }
  if (xTaskCreate(motorTask, "motorTask", 4096, nullptr, 2, nullptr) != pdPASS) {
    Serial.println("ERROR: no se pudo crear la tarea del motor");
    while (true) delay(1000);
  }

  actualizarLEDs("BAJO");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  snprintf(mqttClientId, sizeof(mqttClientId), "ESP32S3_UV_%06llX",
           static_cast<unsigned long long>(ESP.getEfuseMac() & 0xFFFFFFULL));
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
  mqtt.setSocketTimeout(2);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("MQTT + UV");
  lcd.setCursor(0, 1);
  lcd.print("Sistema listo");
  delay(800);

  Serial.println("\n======================================");
  Serial.println(" PROYECTO UV IoT - ESP32-S3 MQTT");
  Serial.println("======================================");
  Serial.println("Dashboard: https://uvsystem.netlify.app/");
  Serial.println("Comandos: A/AUTO | M/MANUAL | 0-100 | B | D | H | P/STOP | SILENCE | ZERO");
}

void loop() {
  static uint32_t tiempoSensorAnterior = 0;
  static uint32_t tiempoSerialAnterior = 0;
  static uint32_t tiempoLCDAnterior = 0;
  static uint32_t tiempoMQTTAnterior = 0;
  static uint32_t tiempoReintentoWifi = 0;
  static uint32_t tiempoReintentoMqtt = 0;

  uint32_t ahora = millis();

  // Comandos desde Monitor Serie
  if (Serial.available() > 0) {
    String entrada = Serial.readStringUntil('\n');
    procesarComando(entrada);
  }

  // Modo automático con sensor real
  if (modoSistema == "AUTO" && (ahora - tiempoSensorAnterior >= UV_READ_INTERVAL_MS)) {
    tiempoSensorAnterior = ahora;

    adcUV = leerPromedioUV();
    voltajeUV = (static_cast<float>(adcUV) * UV_VOLT_MAX) / 4095.0f;

    nivelUV = clasificarNivelUV(voltajeUV);
    actualizarLEDs(nivelUV);
    actualizarBuzzer(nivelUV);

    int nuevoPorcentaje = calcularPorcentajeCierre(voltajeUV);
    actualizarMotor(nuevoPorcentaje);
  }

  // En modo manual, mantener gestión del buzzer si nivel es ALTO
  if (modoSistema == "MANUAL") {
    actualizarBuzzer(nivelUV);
  }

  // Leer posición actual del motor desde la tarea FreeRTOS
  MotorStatus st{0, 0, false};
  if (xQueuePeek(statusQueue, &st, 0) == pdTRUE) {
    porcentajeActual = map(st.position, BLIND_MIN_STEPS, BLIND_MAX_STEPS, 0, 100);
    porcentajeActual = constrain(porcentajeActual, 0, 100);
  }

  // Actualizar LCD
  if (ahora - tiempoLCDAnterior >= LCD_UPDATE_INTERVAL_MS) {
    tiempoLCDAnterior = ahora;
    actualizarLCD();
  }

  // Gestión no bloqueante de WiFi y MQTT (el motor y la LCD siguen funcionando sin WiFi)
  if (WiFi.status() != WL_CONNECTED) {
    if (ahora - tiempoReintentoWifi >= 10000) {
      tiempoReintentoWifi = ahora;
      Serial.println("WiFi desconectado; reintentando...");
      WiFi.reconnect();
    }
  } else {
    if (!mqtt.connected()) {
      if (ahora - tiempoReintentoMqtt >= 5000) {
        tiempoReintentoMqtt = ahora;
        Serial.print("Conectando a MQTT... ");
        if (mqtt.connect(mqttClientId)) {
          Serial.println("conectado.");
          mqtt.subscribe(TOPIC_COMMAND);
          Serial.printf("Suscrito a: %s\n", TOPIC_COMMAND);
        } else {
          Serial.printf("fallo, rc=%d\n", mqtt.state());
        }
      }
    } else {
      mqtt.loop();
      if (ahora - tiempoMQTTAnterior >= MQTT_PUBLISH_INTERVAL_MS) {
        tiempoMQTTAnterior = ahora;
        publicarDatosMQTT();
      }
    }
  }

  // Log periódico por Monitor Serie
  if (ahora - tiempoSerialAnterior >= SERIAL_LOG_INTERVAL_MS) {
    tiempoSerialAnterior = ahora;
    Serial.printf("Modo: %s | ADC: %d | UV: %.3f V | Nivel: %s | Obj: %d%% | Act: %d%% | WiFi: %s | MQTT: %s\n",
                  modoSistema.c_str(), adcUV, voltajeUV, nivelUV.c_str(),
                  porcentajeObjetivo, porcentajeActual,
                  WiFi.status() == WL_CONNECTED ? "OK" : "NO",
                  mqtt.connected() ? "OK" : "NO");
  }

  delay(5);
}
