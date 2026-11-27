#include "uv_guva_s12sd.h"

namespace {
// Escala lineal calibrada para este módulo: 366 mV por cada grado UV
// (0.37V ≈ UV 1, 1.10V ≈ UV 3, 2.20V ≈ UV 6, 3.30V ≈ UV 9)
constexpr float kMvPerUvIndex = 366.0f;
}  // namespace

GuvaS12sdSensor::GuvaS12sdSensor(uint8_t analogPin, uint8_t sampleCount,
                                 int32_t offsetMv, float scaleFactor)
    : pin_(analogPin),
      samples_(sampleCount == 0 ? 1 : sampleCount),
      offsetMv_(offsetMv),
      scaleFactor_(scaleFactor) {}

void GuvaS12sdSensor::begin() {
  pinMode(pin_, INPUT);
  analogReadResolution(12);
  // 11 dB permite leer hasta ~3.1V con la calibración eFuse de la ESP32
  analogSetPinAttenuation(pin_, ADC_11db);
}

UvReading GuvaS12sdSensor::read() const {
  uint32_t sumMv = 0;
  for (uint8_t i = 0; i < samples_; ++i) {
    sumMv += analogReadMilliVolts(pin_);
    delay(2);
  }
  uint32_t avgMv = sumMv / samples_;
  int32_t shiftedMv = static_cast<int32_t>(avgMv) - offsetMv_;
  uint32_t calMv = 0;
  if (shiftedMv > 0) {
    float scaled = static_cast<float>(shiftedMv) * scaleFactor_;
    if (scaled > 0.0f) {
      calMv = static_cast<uint32_t>(scaled + 0.5f);
    }
  }
  return UvReading{calMv, millivoltsToUvIndex(calMv)};
}

float GuvaS12sdSensor::millivoltsToUvIndex(uint32_t mv) {
  return static_cast<float>(mv) / kMvPerUvIndex;
}

int GuvaS12sdSensor::uvIndexToBlindPercent(float uvIndex, int currentPercent, float hysteresis) {
  // Niveles objetivo según radiación UV:
  //   < 2.0  ->   0% (abierta)
  //   2.0..4 ->  25%
  //   4.0..6 ->  50%
  //   6.0..8 ->  75%
  //   >= 8.0 -> 100% (cerrada)
  constexpr int kLevels[] = {0, 25, 50, 75, 100};
  constexpr float kThresholds[] = {2.0f, 4.0f, 6.0f, 8.0f};
  constexpr int kNumLevels = 5;

  int currentIdx = 0;
  for (int i = 0; i < kNumLevels; ++i) {
    if (currentPercent >= kLevels[i]) {
      currentIdx = i;
    }
  }

  int targetIdx = currentIdx;
  while (targetIdx < kNumLevels - 1 && uvIndex >= kThresholds[targetIdx] + hysteresis) {
    targetIdx++;
  }
  while (targetIdx > 0 && uvIndex <= kThresholds[targetIdx - 1] - hysteresis) {
    targetIdx--;
  }

  return kLevels[targetIdx];
}
