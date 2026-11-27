#pragma once

#include <Arduino.h>

struct UvReading {
  uint32_t millivolts;
  float uvIndex;
};

class GuvaS12sdSensor {
 public:
  explicit GuvaS12sdSensor(uint8_t analogPin, uint8_t sampleCount = 32,
                           int32_t offsetMv = 0, float scaleFactor = 1.0f);

  void begin();
  UvReading read() const;

  // Convierte mV de salida del CJMCU-GUVA-S12SD a índice UV (0.0 - 11.0+)
  static float millivoltsToUvIndex(uint32_t mv);

  // Calcula el porcentaje de cierre de persiana (0, 25, 50, 75, 100) con histéresis
  static int uvIndexToBlindPercent(float uvIndex, int currentPercent, float hysteresis = 0.35f);

 private:
  uint8_t pin_;
  uint8_t samples_;
  int32_t offsetMv_;
  float scaleFactor_;
};
