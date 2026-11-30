#include "mqtt_broker.h"

MqttBroker* MqttBroker::instance_ = nullptr;

MqttBroker::MqttBroker(const char* ssid, const char* password, const char* host,
                       uint16_t port, const char* topicData,
                       const char* topicCommand)
    : ssid_(ssid),
      password_(password),
      host_(host),
      port_(port),
      topicData_(topicData),
      topicCommand_(topicCommand),
      mqtt_(wifiClient_) {}

void MqttBroker::begin(CommandHandler handler) {
  instance_ = this;
  commandHandler_ = handler;

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid_, password_);

  snprintf(clientId_, sizeof(clientId_), "ESP32_UV_%06llX",
           static_cast<unsigned long long>(ESP.getEfuseMac() & 0xFFFFFFULL));
  mqtt_.setServer(host_, port_);
  mqtt_.setCallback(onMqttMessage);
  mqtt_.setSocketTimeout(2);
}

void MqttBroker::loop() {
  uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastWifiRetryMs_ >= 10000) {
      lastWifiRetryMs_ = now;
      Serial.println("WiFi desconectado; reintentando...");
      WiFi.reconnect();
    }
    return;
  }

  if (!mqtt_.connected()) {
    if (now - lastMqttRetryMs_ >= 5000) {
      lastMqttRetryMs_ = now;
      Serial.print("Conectando a MQTT... ");
      if (mqtt_.connect(clientId_)) {
        Serial.println("conectado.");
        mqtt_.subscribe(topicCommand_);
        Serial.printf("Suscrito a: %s\n", topicCommand_);
      } else {
        Serial.printf("fallo, rc=%d\n", mqtt_.state());
      }
    }
    return;
  }

  mqtt_.loop();
}

bool MqttBroker::isWifiConnected() const {
  return WiFi.status() == WL_CONNECTED;
}

bool MqttBroker::isMqttConnected() {
  return mqtt_.connected();
}

void MqttBroker::publishTelemetry(int adc, float uvIndex, float vadc,
                                  const String& nivel, int persianaPct,
                                  const String& modo) {
  if (!mqtt_.connected()) return;

  char payload[192];
  snprintf(payload, sizeof(payload),
           "{\"adc\":%d,\"uv\":%.2f,\"vadc\":%.3f,\"nivel\":\"%s\",\"persiana\":%d,"
           "\"modo\":\"%s\"}",
           adc, uvIndex, vadc, nivel.c_str(), persianaPct, modo.c_str());

  mqtt_.publish(topicData_, payload);
  Serial.printf("MQTT publicado: %s\n", payload);
}

void MqttBroker::onMqttMessage(char* topic, byte* payload, unsigned int length) {
  if (!instance_ || strcmp(topic, instance_->topicCommand_) != 0) return;

  String msg;
  msg.reserve(length);
  for (unsigned int i = 0; i < length; ++i) {
    msg += static_cast<char>(payload[i]);
  }

  if (instance_->commandHandler_) {
    instance_->commandHandler_(msg);
  }
}
