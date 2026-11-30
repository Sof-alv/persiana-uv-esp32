#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct UvReading {
  int adc;
  float vadc;
  float vsensor;
  float vCorregido;
  float uvIndex;
  bool uvValido;
  bool medicionValida;
  bool saturadoADC;
  bool fueraRangoInferior;
  bool posibleSaturacionSensor;
  String nivel;
};

class GuvaS12sdSensor {
 public:
  GuvaS12sdSensor(uint8_t analogPin, uint8_t sampleCount, float dividerFactor,
                  float offsetV, float limitInfV, float limitSupV);

  void begin(const char* prefsNamespace = "calUV2");
  UvReading read();

  bool calibrateRef(float uvRef, const UvReading& lastReading);
  void resetCalibration();
  void printStats(const UvReading& lastReading) const;

  float getFactorUV() const { return factorUV_; }

  static String classifyUv(float uv);
  static int uvToBlindPercent(float uv, int currentPercent, float hysteresis = 0.20f);

 private:
  uint8_t pin_;
  uint8_t samples_;
  float dividerFactor_;
  float offsetV_;
  float limitInfV_;
  float limitSupV_;
  float factorUV_ = 0.0f;
  Preferences prefs_;
};
