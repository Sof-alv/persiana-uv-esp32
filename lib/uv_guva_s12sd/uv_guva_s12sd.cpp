#include "uv_guva_s12sd.h"

GuvaS12sdSensor::GuvaS12sdSensor(uint8_t analogPin, uint8_t sampleCount,
                                 float dividerFactor, float offsetV,
                                 float limitInfV, float limitSupV)
    : pin_(analogPin),
      samples_(sampleCount == 0 ? 1 : sampleCount),
      dividerFactor_(dividerFactor),
      offsetV_(offsetV),
      limitInfV_(limitInfV),
      limitSupV_(limitSupV) {}

void GuvaS12sdSensor::begin(const char* prefsNamespace) {
  pinMode(pin_, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(pin_, ADC_11db);

  prefs_.begin(prefsNamespace, false);
  factorUV_ = prefs_.getFloat("factor", 0.0f);
  if (!isfinite(factorUV_) || factorUV_ < 0.0f) {
    factorUV_ = 0.0f;
  }
}

UvReading GuvaS12sdSensor::read() {
  uint32_t sumaADC = 0;
  uint32_t sumaMV = 0;
  bool saturadoADC = false;
  bool limiteBajoADC = false;

  for (uint8_t i = 0; i < samples_; ++i) {
    int lectura = analogRead(pin_);
    sumaADC += lectura;
    sumaMV += analogReadMilliVolts(pin_);

    if (lectura >= 4090) saturadoADC = true;
    if (lectura <= 1) limiteBajoADC = true;
    delayMicroseconds(200);
  }

  UvReading r{};
  r.adc = static_cast<int>(sumaADC / samples_);
  r.vadc = static_cast<float>(sumaMV) / static_cast<float>(samples_) / 1000.0f;
  r.vsensor = r.vadc * dividerFactor_;
  r.vCorregido = max(0.0f, r.vadc - offsetV_);

  r.saturadoADC = saturadoADC;
  r.fueraRangoInferior = limiteBajoADC || (r.vadc < limitInfV_);
  r.posibleSaturacionSensor = (r.vadc >= limitSupV_);
  r.medicionValida = !r.saturadoADC && !r.fueraRangoInferior && !r.posibleSaturacionSensor;

  if (r.saturadoADC || r.posibleSaturacionSensor) {
    r.uvValido = false;
    r.uvIndex = 11.0f;
    r.nivel = "FUERA DE RANGO";
  } else if (r.fueraRangoInferior) {
    r.uvValido = false;
    r.uvIndex = 0.0f;
    r.nivel = "LIMITE INFERIOR";
  } else if (factorUV_ <= 0.0f) {
    r.uvValido = false;
    r.uvIndex = 0.0f;
    r.nivel = "PENDIENTE REF";
  } else {
    r.uvValido = true;
    r.uvIndex = r.vCorregido * factorUV_;
    r.nivel = classifyUv(r.uvIndex);
  }

  return r;
}

bool GuvaS12sdSensor::calibrateRef(float uvRef, const UvReading& lastReading) {
  if (uvRef > 0.0f && isfinite(uvRef) && lastReading.medicionValida &&
      lastReading.vCorregido > 0.0f) {
    factorUV_ = uvRef / lastReading.vCorregido;
    prefs_.putFloat("factor", factorUV_);
    Serial.println("CALIBRACION REGISTRADA");
    Serial.printf("UV referencia: %.2f | Voltaje referencia: %.4f V | Factor UV: %.6f\n",
                  uvRef, lastReading.vadc, factorUV_);
    return true;
  }

  Serial.println("ERROR DE CALIBRACION: Sensor fuera de rango o referencia invalida");
  return false;
}

void GuvaS12sdSensor::resetCalibration() {
  factorUV_ = 0.0f;
  prefs_.remove("factor");
  Serial.println("CALIBRACION BORRADA");
}

void GuvaS12sdSensor::printStats(const UvReading& lastReading) const {
  Serial.println("========================");
  Serial.printf("Factor UV: %.6f\n", factorUV_);
  Serial.printf("Offset: %.4f V\n", offsetV_);
  Serial.printf("Factor divisor: %.4f\n", dividerFactor_);
  Serial.printf("UV maximo estimable: %.2f\n", (limitSupV_ - offsetV_) * factorUV_);
  Serial.printf("Vadc actual: %.3f V | UV actual: %.2f\n", lastReading.vadc, lastReading.uvIndex);
  Serial.println("========================");
}

String GuvaS12sdSensor::classifyUv(float uv) {
  if (uv < 3.0f) return "BAJO";
  if (uv < 6.0f) return "MODERADO";
  if (uv < 8.0f) return "ALTO";
  if (uv < 11.0f) return "MUY ALTO";
  return "EXTREMO";
}

int GuvaS12sdSensor::uvToBlindPercent(float uv, int currentPercent, float hysteresis) {
  // 0, 1, 2 (<3) -> 0% | 3, 4, 5 (3..5.9) -> 25% | 6, 7 (6..7.9) -> 75% | >=8 -> 100%
  constexpr int kLevels[] = {0, 25, 75, 100};
  constexpr float kThresholds[] = {3.0f, 6.0f, 8.0f};
  constexpr int kNumLevels = 4;

  int idx = 0;
  for (int i = 0; i < kNumLevels; ++i) {
    if (currentPercent >= kLevels[i]) {
      idx = i;
    }
  }

  while (idx < kNumLevels - 1 && uv >= kThresholds[idx] + hysteresis) {
    idx++;
  }
  while (idx > 0 && uv < kThresholds[idx - 1] - hysteresis) {
    idx--;
  }

  return kLevels[idx];
}
