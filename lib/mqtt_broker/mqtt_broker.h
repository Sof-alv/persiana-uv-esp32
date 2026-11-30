#pragma once

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <functional>

class MqttBroker {
 public:
  using CommandHandler = std::function<void(String)>;

  MqttBroker(const char* ssid, const char* password, const char* host,
             uint16_t port, const char* topicData, const char* topicCommand);

  void begin(CommandHandler handler);
  void loop();

  bool isWifiConnected() const;
  bool isMqttConnected();
  void publishTelemetry(int adc, float uvIndex, float vadc, const String& nivel,
                        int persianaPct, const String& modo);

 private:
  static void onMqttMessage(char* topic, byte* payload, unsigned int length);
  static MqttBroker* instance_;

  const char* ssid_;
  const char* password_;
  const char* host_;
  uint16_t port_;
  const char* topicData_;
  const char* topicCommand_;

  WiFiClient wifiClient_;
  PubSubClient mqtt_;
  CommandHandler commandHandler_;
  char clientId_[32]{};
  uint32_t lastWifiRetryMs_ = 0;
  uint32_t lastMqttRetryMs_ = 0;
};
