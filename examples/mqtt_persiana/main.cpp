/*
 * Ejemplo de uso integrado: Control de Persiana 28BYJ-48 + Sensor UV CJMCU-GUVA-S12SD + MQTT
 * Basado en ESP32_Motor_MQTT.ino, adaptado a PlatformIO ([env:esp32_mqtt_example]).
 *
 * Comandos aceptados por TOPIC_COMMAND:
 *   - "AUTO"           : Activa el ajuste automático de la persiana según índice UV
 *   - "STOP"           : Detiene el motor (cambia a modo manual)
 *   - "ZERO"           : Establece cero lógico cuando el motor está detenido
 *   - "<entero>"       : Mueve manualmente a una posición en pasos (-2000..2000)
 */

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <AccelStepper.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "uv_guva_s12sd.h"

// Edita estos cuatro datos con los de tu red y broker MQTT.
const char* WIFI_SSID = "TU_RED_WIFI";
const char* WIFI_PASSWORD = "TU_CLAVE_WIFI";
const char* MQTT_HOST = "192.168.1.100";  // IPv4 del computador / broker.
const char* MQTT_PASSWORD = "TU_CLAVE_MQTT";

const uint16_t MQTT_PORT = 1884;
const char* MQTT_USER = "esp32";
const char* TOPIC_COMMAND = "persiana/banco01/comando";
const char* TOPIC_STATE = "persiana/banco01/estado";
const char* TOPIC_CONNECTION = "persiana/banco01/conexion";
const char* TOPIC_REPLY = "persiana/banco01/respuesta";

// Límites para pruebas manuales con cero en el arranque.
const long MIN_POSITION = -2000;
const long MAX_POSITION = 2000;

// El constructor usa IN1, IN3, IN2, IN4 para HALF4WIRE.
AccelStepper motor(AccelStepper::HALF4WIRE, PIN_MOTOR_IN1, PIN_MOTOR_IN3,
                   PIN_MOTOR_IN2, PIN_MOTOR_IN4);
GuvaS12sdSensor uvSensor(PIN_UV_SENSOR, UV_SAMPLE_COUNT, UV_DIVIDER_FACTOR,
                         UV_OFFSET_V, UV_LIMIT_INFERIOR_V, UV_LIMIT_SUPERIOR_V);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

enum CommandType { GO_TO, STOP_MOTOR, SET_ZERO };
struct Command {
  CommandType type;
  long position;
};
struct MotorState {
  long position;
  long target;
  bool moving;
  char result[64];
};

QueueHandle_t commandQueue;
QueueHandle_t stateQueue;
char clientId[40];

bool autoUvMode = false;
int currentBlindPercent = 0;
int pendingBlindPercent = -1;
uint32_t pendingSinceMs = 0;
UvReading lastUv{0, 0.0f};

long percentToSteps(int percent) {
  int clamped = constrain(percent, 0, 100);
  return map(clamped, 0, 100, BLIND_MIN_STEPS, BLIND_MAX_STEPS);
}

void motorTask(void*) {
  MotorState state = {};
  strcpy(state.result, "Inicio: cero logico en la posicion de arranque");
  motor.setMaxSpeed(200);
  motor.setAcceleration(100);
  motor.setCurrentPosition(0);
  motor.disableOutputs();
  bool outputsEnabled = false;
  uint32_t previousState = 0;

  for (;;) {
    Command command;
    if (xQueueReceive(commandQueue, &command, 0) == pdTRUE) {
      switch (command.type) {
        case GO_TO:
          if (command.position != motor.currentPosition()) {
            motor.enableOutputs();
            outputsEnabled = true;
          }
          motor.moveTo(command.position);
          strcpy(state.result, "Objetivo aceptado");
          break;
        case STOP_MOTOR:
          motor.stop();
          strcpy(state.result, "Frenado solicitado");
          break;
        case SET_ZERO:
          if (motor.distanceToGo() == 0 && motor.speed() == 0) {
            motor.setCurrentPosition(0);
            strcpy(state.result, "Cero establecido");
          } else {
            strcpy(state.result, "ZERO rechazado: motor en movimiento");
          }
          break;
      }
    }

    motor.run();
    bool moving = motor.distanceToGo() != 0 || motor.speed() != 0;
    if (!moving && outputsEnabled) {
      motor.disableOutputs();
      outputsEnabled = false;
    }

    uint32_t now = millis();
    if (now - previousState >= 100) {
      previousState = now;
      state.position = motor.currentPosition();
      state.target = motor.targetPosition();
      state.moving = moving;
      xQueueOverwrite(stateQueue, &state);
    }
    // Una tarea independiente sigue generando pasos durante reconexiones MQTT.
    vTaskDelay(1);
  }
}

void reply(const char* message) {
  Serial.println(message);
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_REPLY, message, false);
  }
}

void onMessage(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, TOPIC_COMMAND) != 0) return;
  if (length == 0 || length >= 48) {
    reply("ERROR: comando vacio o demasiado largo");
    return;
  }
  char message[48];
  memcpy(message, payload, length);
  message[length] = '\0';
  if (memchr(message, '\0', length) != nullptr) {
    reply("ERROR: contenido no textual");
    return;
  }

  if (strcmp(message, "AUTO") == 0) {
    autoUvMode = true;
    pendingBlindPercent = -1;
    reply("Modo automatico UV activado");
    return;
  }

  Command command = {};
  if (strcmp(message, "STOP") == 0) {
    autoUvMode = false;
    command.type = STOP_MOTOR;
  } else if (strcmp(message, "ZERO") == 0) {
    command.type = SET_ZERO;
    currentBlindPercent = 0;
  } else {
    char* end;
    errno = 0;
    long position = strtol(message, &end, 10);
    if (errno == ERANGE || end == message || *end != '\0' ||
        position < MIN_POSITION || position > MAX_POSITION) {
      reply("ERROR: usa AUTO, STOP, ZERO o un entero entre -2000 y 2000");
      return;
    }
    autoUvMode = false;
    command.type = GO_TO;
    command.position = position;
  }

  xQueueOverwrite(commandQueue, &command);
  reply("Comando recibido; verificar resultado en estado");
}

void setup() {
  Serial.begin(115200);
  uvSensor.begin();

  commandQueue = xQueueCreate(1, sizeof(Command));
  stateQueue = xQueueCreate(1, sizeof(MotorState));
  if (commandQueue == nullptr || stateQueue == nullptr) {
    Serial.println("ERROR: no se pudo reservar memoria");
    while (true) delay(1000);
  }
  if (xTaskCreate(motorTask, "motor", 4096, nullptr, 2, nullptr) != pdPASS) {
    Serial.println("ERROR: no se pudo iniciar la tarea del motor");
    while (true) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  snprintf(clientId, sizeof(clientId), "motor-%012llX",
           static_cast<unsigned long long>(ESP.getEfuseMac()));
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setSocketTimeout(2);
  Serial.println("Ejemplo MQTT + UV preparado. Conectando WiFi...");
}

void loop() {
  static uint32_t previousWifi = 0;
  static uint32_t previousMqtt = 0;
  static uint32_t previousPublish = 0;
  static uint32_t previousUv = 0;
  uint32_t now = millis();

  // Lectura periódica del sensor UV (funciona incluso si MQTT está reconectando)
  if (now - previousUv >= UV_READ_INTERVAL_MS) {
    previousUv = now;
    lastUv = uvSensor.read();

    if (autoUvMode) {
      int desiredPercent = GuvaS12sdSensor::uvToBlindPercent(
          lastUv.uvIndex, currentBlindPercent, UV_HYSTERESIS);
      if (desiredPercent != currentBlindPercent) {
        if (desiredPercent != pendingBlindPercent) {
          pendingBlindPercent = desiredPercent;
          pendingSinceMs = now;
        } else if (now - pendingSinceMs >= UV_CONFIRM_DELAY_MS) {
          currentBlindPercent = desiredPercent;
          pendingBlindPercent = -1;
          Command cmd{GO_TO, percentToSteps(currentBlindPercent)};
          xQueueOverwrite(commandQueue, &cmd);
        }
      } else {
        pendingBlindPercent = -1;
      }
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    if (now - previousWifi >= 10000) {
      previousWifi = now;
      Serial.println("WiFi desconectado; reintentando");
      WiFi.reconnect();
    }
    delay(10);
    return;
  }

  if (!mqtt.connected()) {
    if (now - previousMqtt >= 5000) {
      previousMqtt = now;
      Serial.print("IP ESP32: ");
      Serial.println(WiFi.localIP());
      if (mqtt.connect(clientId, MQTT_USER, MQTT_PASSWORD,
                       TOPIC_CONNECTION, 1, false, "offline")) {
        if (!mqtt.subscribe(TOPIC_COMMAND, 0)) {
          Serial.println("Fallo al suscribirse");
          mqtt.disconnect();
          return;
        }
        mqtt.publish(TOPIC_CONNECTION, "online", false);
        Serial.println("MQTT conectado y suscrito");
      } else {
        Serial.print("Fallo MQTT, codigo: ");
        Serial.println(mqtt.state());
      }
    }
    delay(10);
    return;
  }

  mqtt.loop();
  if (millis() - previousPublish >= 500) {
    previousPublish = millis();
    MotorState state;
    if (xQueuePeek(stateQueue, &state, 0) == pdTRUE) {
      char payload[320];
      snprintf(
          payload, sizeof(payload),
          "{\"posicion\":%ld,\"objetivo\":%ld,\"moviendo\":%s,\"modo\":\"%s\","
          "\"uv_index\":%.2f,\"uv_vadc\":%.3f,\"resultado\":\"%s\"}",
          state.position, state.target, state.moving ? "true" : "false",
          autoUvMode ? "auto" : "manual", lastUv.uvIndex,
          lastUv.vadc, state.result);
      mqtt.publish(TOPIC_STATE, payload, false);
    }
  }
  delay(1);
}
