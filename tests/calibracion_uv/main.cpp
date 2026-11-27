/*
 * Sketch independiente de prueba y calibración del sensor UV CJMCU-GUVA-S12SD
 * Entorno PlatformIO: [env:esp32_test_uv]
 *
 * Conexiones:
 *   - VCC   -> 3.3V (ESP32)
 *   - GND   -> GND
 *   - OUT/S -> GPIO 4 (PIN_UV_SENSOR en ADC1_CH3 definido en include/config.h)
 *
 * Comandos por Monitor Serie (115200 baudios):
 *   DARK / CERO     : Calibra el offset en oscuridad (tapa el sensor por completo).
 *   REF <uv_real>   : Ajusta factor de escala con un índice UV de referencia (ej: REF 6.5).
 *   RESET           : Restaura calibración de fábrica (offset = 0 mV, escala = 1.000).
 *   STATS           : Muestra resumen (mín/máx) y parámetros listos para copiar.
 *   CSV             : Activa/desactiva salida en formato CSV (útil para graficar).
 *   PAUSA           : Pausa/reanuda la impresión continua.
 *   HELP            : Muestra la ayuda de comandos.
 */

#include <Arduino.h>

#include "config.h"
#include "uv_guva_s12sd.h"

namespace {
constexpr uint32_t kPrintIntervalMs = 500;
constexpr uint8_t kCalibrationSamples = 100;

// Parámetros de calibración actuales (en RAM durante la prueba)
int32_t gOffsetMv = 0;
float gScaleFactor = 1.0f;

// Estado de visualización
bool gPaused = false;
bool gCsvMode = false;

// Estadísticas acumuladas desde el inicio o último RESET
uint32_t gSessionMinMv = UINT32_MAX;
uint32_t gSessionMaxMv = 0;
float gSessionMaxUv = 0.0f;

struct SampleStats {
  uint32_t rawAdcAvg;
  uint32_t mvMin;
  uint32_t mvAvg;
  uint32_t mvMax;
};

SampleStats readSensorDetailed(uint8_t sampleCount) {
  uint32_t sumRaw = 0;
  uint32_t sumMv = 0;
  uint32_t minMv = UINT32_MAX;
  uint32_t maxMv = 0;

  for (uint8_t i = 0; i < sampleCount; ++i) {
    uint16_t raw = analogRead(PIN_UV_SENSOR);
    uint32_t mv = analogReadMilliVolts(PIN_UV_SENSOR);
    sumRaw += raw;
    sumMv += mv;
    if (mv < minMv) minMv = mv;
    if (mv > maxMv) maxMv = mv;
    delay(2);
  }

  return SampleStats{
      sumRaw / sampleCount,
      minMv,
      sumMv / sampleCount,
      maxMv,
  };
}

uint32_t applyCalibrationMv(uint32_t rawMv) {
  int32_t shifted = static_cast<int32_t>(rawMv) - gOffsetMv;
  if (shifted < 0) shifted = 0;
  float scaled = static_cast<float>(shifted) * gScaleFactor;
  if (scaled < 0.0f) return 0;
  return static_cast<uint32_t>(scaled + 0.5f);
}

void printUvBar(float uvIndex) {
  constexpr int kBarWidth = 20;
  int filled = static_cast<int>((constrain(uvIndex, 0.0f, 11.0f) / 11.0f) * kBarWidth + 0.5f);
  Serial.print('[');
  for (int i = 0; i < kBarWidth; ++i) {
    Serial.print(i < filled ? '#' : '.');
  }
  Serial.print(']');
}

void printHelp() {
  Serial.println();
  Serial.println("=== Prueba y Calibracion Sensor UV (CJMCU-GUVA-S12SD) ===");
  Serial.printf("Pin configurado: GPIO %u (ADC1, 12 bits, 11 dB)\n", PIN_UV_SENSOR);
  Serial.println("Comandos disponibles:");
  Serial.println("  DARK (o CERO)  -> Tapa totalmente el sensor y mide el offset base (mV).");
  Serial.println("  REF <uv_real>  -> Expone el sensor a luz UV conocida (ej: REF 5.5).");
  Serial.println("  STATS          -> Muestra min/max de la sesion y valores de calibracion.");
  Serial.println("  CSV            -> Alterna formato tabla legible / formato CSV.");
  Serial.println("  PAUSA          -> Pausa o reanuda la impresion continua.");
  Serial.println("  RESET          -> Borra calibracion y reinicia estadisticas.");
  Serial.println("  HELP           -> Muestra esta ayuda.");
  Serial.println("---------------------------------------------------------");
}

void calibrateDarkOffset() {
  Serial.println("\n[CALIBRACION OSCURIDAD] Mantenga el sensor completamente tapado...");
  delay(500);
  SampleStats st = readSensorDetailed(kCalibrationSamples);
  gOffsetMv = static_cast<int32_t>(st.mvAvg);
  Serial.printf("[OK] Lectura en oscuridad: promedio=%lu mV (min=%lu, max=%lu, ruido=%lu mV)\n",
                static_cast<unsigned long>(st.mvAvg),
                static_cast<unsigned long>(st.mvMin),
                static_cast<unsigned long>(st.mvMax),
                static_cast<unsigned long>(st.mvMax - st.mvMin));
  Serial.printf("[OK] Offset aplicado: %ld mV\n\n", static_cast<long>(gOffsetMv));
}

void calibrateReferenceUv(float targetUv) {
  if (targetUv <= 0.0f || targetUv > 15.0f) {
    Serial.println("[ERROR] Usa un indice UV valido entre 0.1 y 15.0 (ej: REF 6.0)");
    return;
  }

  Serial.printf("\n[CALIBRACION REF] Midiendo contra UV real = %.2f...\n", targetUv);
  delay(300);
  SampleStats st = readSensorDetailed(kCalibrationSamples);
  int32_t shiftedMv = static_cast<int32_t>(st.mvAvg) - gOffsetMv;

  if (shiftedMv <= 5) {
    Serial.printf("[ERROR] Senal muy baja (%lu mV crudos, %ld mV tras offset).\n",
                  static_cast<unsigned long>(st.mvAvg),
                  static_cast<long>(shiftedMv));
    Serial.println("        Asegurate de exponer el sensor al sol o luz UV antes de usar REF.");
    return;
  }

  // Voltaje esperado aproximado según tabla del GUVA-S12SD (~100 mV por índice UV)
  // Buscamos el mV objetivo invirtiendo la función millivoltsToUvIndex por búsqueda binaria.
  uint32_t lowMv = 50;
  uint32_t highMv = 2000;
  for (int i = 0; i < 20; ++i) {
    uint32_t mid = (lowMv + highMv) / 2;
    if (GuvaS12sdSensor::millivoltsToUvIndex(mid) < targetUv) {
      lowMv = mid;
    } else {
      highMv = mid;
    }
  }
  uint32_t expectedMv = (lowMv + highMv) / 2;

  gScaleFactor = static_cast<float>(expectedMv) / static_cast<float>(shiftedMv);
  uint32_t calMv = applyCalibrationMv(st.mvAvg);
  float calUv = GuvaS12sdSensor::millivoltsToUvIndex(calMv);

  Serial.printf("[OK] Lectura cruda=%lu mV | Sin offset=%ld mV | Esperado=%lu mV\n",
                static_cast<unsigned long>(st.mvAvg),
                static_cast<long>(shiftedMv),
                static_cast<unsigned long>(expectedMv));
  Serial.printf("[OK] Nuevo factor de escala: %.4f -> UV calibrado ahora: %.2f\n\n",
                gScaleFactor, calUv);
}

void printStats() {
  Serial.println("\n================ RESUMEN DE CALIBRACION ================");
  Serial.printf("Offset oscuridad : %ld mV\n", static_cast<long>(gOffsetMv));
  Serial.printf("Factor de escala : %.4f\n", gScaleFactor);
  if (gSessionMinMv != UINT32_MAX) {
    Serial.printf("Rango mV crudos  : min=%lu mV | max=%lu mV\n",
                  static_cast<unsigned long>(gSessionMinMv),
                  static_cast<unsigned long>(gSessionMaxMv));
    Serial.printf("Pico UV medido   : %.2f\n", gSessionMaxUv);
  }
  Serial.println("Constantes sugeridas para config.h:");
  Serial.printf("  constexpr int32_t UV_OFFSET_MV = %ld;\n", static_cast<long>(gOffsetMv));
  Serial.printf("  constexpr float UV_SCALE_FACTOR = %.4ff;\n", gScaleFactor);
  Serial.println("========================================================\n");
}

void handleSerial() {
  if (!Serial.available()) return;

  String line = Serial.readStringUntil('\n');
  line.trim();
  line.toUpperCase();
  if (line.isEmpty()) return;

  if (line == "DARK" || line == "CERO" || line == "OSCURO") {
    calibrateDarkOffset();
  } else if (line.startsWith("REF ")) {
    float refUv = line.substring(4).toFloat();
    calibrateReferenceUv(refUv);
  } else if (line == "RESET") {
    gOffsetMv = 0;
    gScaleFactor = 1.0f;
    gSessionMinMv = UINT32_MAX;
    gSessionMaxMv = 0;
    gSessionMaxUv = 0.0f;
    Serial.println("[RESET] Calibracion y estadisticas restauradas.");
  } else if (line == "STATS") {
    printStats();
  } else if (line == "CSV") {
    gCsvMode = !gCsvMode;
    Serial.printf("[MODO] Salida CSV: %s\n", gCsvMode ? "ACTIVADA" : "DESACTIVADA");
    if (gCsvMode) {
      Serial.println("ms,adc_raw,mv_raw,mv_min,mv_max,mv_cal,uv_index,persiana_pct");
    }
  } else if (line == "PAUSA" || line == "PAUSE" || line == "P") {
    gPaused = !gPaused;
    Serial.printf("[MODO] Lectura continua %s.\n", gPaused ? "PAUSADA" : "REANUDADA");
  } else if (line == "HELP" || line == "?") {
    printHelp();
  } else {
    Serial.println("Comando no reconocido. Escribe HELP para ver opciones.");
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_UV_SENSOR, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_UV_SENSOR, ADC_11db);

  printHelp();
}

void loop() {
  static uint32_t lastPrintMs = 0;
  handleSerial();

  uint32_t now = millis();
  if (!gPaused && (now - lastPrintMs >= kPrintIntervalMs)) {
    lastPrintMs = now;

    SampleStats st = readSensorDetailed(UV_SAMPLE_COUNT);
    uint32_t calMv = applyCalibrationMv(st.mvAvg);
    float uvIndex = GuvaS12sdSensor::millivoltsToUvIndex(calMv);
    int blindPct = GuvaS12sdSensor::uvIndexToBlindPercent(uvIndex, 0, 0.0f);

    if (st.mvAvg < gSessionMinMv) gSessionMinMv = st.mvAvg;
    if (st.mvAvg > gSessionMaxMv) gSessionMaxMv = st.mvAvg;
    if (uvIndex > gSessionMaxUv) gSessionMaxUv = uvIndex;

    if (gCsvMode) {
      Serial.printf("%lu,%lu,%lu,%lu,%lu,%lu,%.2f,%d\n",
                    static_cast<unsigned long>(now),
                    static_cast<unsigned long>(st.rawAdcAvg),
                    static_cast<unsigned long>(st.mvAvg),
                    static_cast<unsigned long>(st.mvMin),
                    static_cast<unsigned long>(st.mvMax),
                    static_cast<unsigned long>(calMv),
                    uvIndex,
                    blindPct);
    } else {
      Serial.printf("ADC:%4lu | Raw:%4lu mV (ruido:%3lu) | Cal:%4lu mV | UV:%5.2f ",
                    static_cast<unsigned long>(st.rawAdcAvg),
                    static_cast<unsigned long>(st.mvAvg),
                    static_cast<unsigned long>(st.mvMax - st.mvMin),
                    static_cast<unsigned long>(calMv),
                    uvIndex);
      printUvBar(uvIndex);
      Serial.printf(" | Persiana:%3d%%", blindPct);

      if (st.mvAvg >= 3000) {
        Serial.print("  [!] Saturado (>3V): revisa si alimentaste a 5V o pin suelto");
      }
      Serial.println();
    }
  }

  delay(10);
}