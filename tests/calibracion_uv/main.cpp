#include <Arduino.h>
#include <Preferences.h>

// ========================================
// CONFIGURACION DEL SENSOR
// ========================================

const int pinUV = 34;
const int muestras = 30;

// Divisor de tension
const float R1 = 10000.0;
const float R2 = 20000.0;

const float factorDivisor = (R1 + R2) / R2;

// ========================================
// CALIBRACION
// ========================================

float factorUV = 0.0;

// Offset provisional
const float offsetUV = 0.0;

// Limites experimentales del ADC
const float limiteInferior = 0.150;
const float limiteSuperior = 2.100;

Preferences memoria;

// ========================================
// CLASIFICACION UV
// ========================================

String clasificarUV(float uv) {
  if (uv < 3.0) {
    return "BAJO";
  } else if (uv < 6.0) {
    return "MODERADO";
  } else if (uv < 8.0) {
    return "ALTO";
  } else if (uv < 11.0) {
    return "MUY ALTO";
  } else {
    return "EXTREMO";
  }
}

// ========================================
// CONTROL DE LA PERSIANA
// ========================================

float calcularCierre(float uv) {
  float porcentaje = (uv - 3.0) / 8.0 * 100.0;
  return constrain(porcentaje, 0.0f, 100.0f);
}

// ========================================
// SETUP
// ========================================

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);

  pinMode(pinUV, INPUT);

  analogReadResolution(12);
  analogSetPinAttenuation(pinUV, ADC_11db);

  memoria.begin("calUV2", false);

  factorUV = memoria.getFloat("factor", 0.0);

  if (!isfinite(factorUV) || factorUV < 0) {
    factorUV = 0.0;
  }

  delay(1000);

  Serial.println("==============================");
  Serial.println("MEDIDOR DE INDICE UV");
  Serial.println("ESP32 + GUVA-S12SD");
  Serial.println("==============================");

  Serial.print("Factor UV: ");
  Serial.println(factorUV, 6);

  Serial.println("REF 11 : Calibrar con UV 11");
  Serial.println("STATS  : Consultar calibracion");
  Serial.println("RESET  : Borrar calibracion");
}

// ========================================
// LOOP
// ========================================

void loop() {
  uint32_t sumaADC = 0;
  uint32_t sumaMV = 0;

  bool saturadoADC = false;
  bool limiteBajoADC = false;

  // Adquisicion de 30 muestras
  for (int i = 0; i < muestras; i++) {
    int lectura = analogRead(pinUV);

    sumaADC += lectura;
    sumaMV += analogReadMilliVolts(pinUV);

    if (lectura >= 4090) {
      saturadoADC = true;
    }

    if (lectura <= 1) {
      limiteBajoADC = true;
    }

    delayMicroseconds(200);
  }

  float adc = sumaADC / float(muestras);
  float Vadc = sumaMV / float(muestras) / 1000.0;
  float Vsensor = Vadc * factorDivisor;
  float Vcorregido = max(0.0f, Vadc - offsetUV);

  // ========================================
  // VERIFICACION DEL RANGO
  // ========================================

  bool fueraRangoInferior = limiteBajoADC || Vadc < limiteInferior;
  bool posibleSaturacionSensor = Vadc >= limiteSuperior;
  bool medicionValida =
      !saturadoADC && !fueraRangoInferior && !posibleSaturacionSensor;

  // ========================================
  // COMANDOS DE CALIBRACION
  // ========================================

  if (Serial.available()) {
    String comando = Serial.readStringUntil('\n');
    comando.trim();
    comando.toUpperCase();

    if (comando.startsWith("REF ")) {
      float UVref = comando.substring(4).toFloat();

      if (UVref > 0 && isfinite(UVref) && medicionValida && Vcorregido > 0) {
        factorUV = UVref / Vcorregido;
        memoria.putFloat("factor", factorUV);

        Serial.println("CALIBRACION REGISTRADA");
        Serial.print("UV referencia: ");
        Serial.println(UVref, 2);
        Serial.print("Voltaje referencia: ");
        Serial.println(Vadc, 4);
        Serial.print("Factor UV: ");
        Serial.println(factorUV, 6);
      } else {
        Serial.println("ERROR DE CALIBRACION");
        Serial.println("Sensor fuera de rango o referencia invalida");
      }
    } else if (comando == "STATS") {
      Serial.println("========================");
      Serial.print("Factor UV: ");
      Serial.println(factorUV, 6);
      Serial.print("Offset: ");
      Serial.println(offsetUV, 4);
      Serial.print("Factor divisor: ");
      Serial.println(factorDivisor, 4);
      Serial.print("UV maximo estimable: ");
      Serial.println((limiteSuperior - offsetUV) * factorUV, 2);
      Serial.println("========================");
    } else if (comando == "RESET") {
      factorUV = 0.0;
      memoria.remove("factor");
      Serial.println("CALIBRACION BORRADA");
    }
  }

  // ========================================
  // CALCULO DEL INDICE UV
  // ========================================

  float indiceUV = NAN;
  float porcentaje = NAN;
  String nivelUV;

  if (saturadoADC || posibleSaturacionSensor) {
    nivelUV = "FUERA DE RANGO";
    porcentaje = 100.0;
  } else if (fueraRangoInferior) {
    nivelUV = "LIMITE INFERIOR";
    porcentaje = 0.0;
  } else if (factorUV <= 0) {
    nivelUV = "PENDIENTE REF";
  } else {
    indiceUV = Vcorregido * factorUV;
    nivelUV = clasificarUV(indiceUV);
    porcentaje = calcularCierre(indiceUV);
  }

  // ========================================
  // MONITOR SERIAL
  // ========================================

  Serial.print("ADC: ");
  Serial.print(adc, 2);

  Serial.print(" | Vadc: ");
  Serial.print(Vadc, 3);
  Serial.print(" V");

  Serial.print(" | Vsensor: ");
  if (saturadoADC || fueraRangoInferior) {
    Serial.print("N/D");
  } else {
    Serial.print(Vsensor, 3);
    Serial.print(" V");
  }

  Serial.print(" | UV estimado: ");
  if (isnan(indiceUV)) {
    Serial.print("N/D");
  } else {
    Serial.print(indiceUV, 2);
  }

  Serial.print(" | Nivel: ");
  Serial.print(nivelUV);

  Serial.print(" | Persiana: ");
  if (isnan(porcentaje)) {
    Serial.print("N/D");
  } else {
    Serial.print(porcentaje, 1);
    Serial.print(" %");
  }

  if (saturadoADC) {
    Serial.print(" | ADC SATURADO");
  } else if (posibleSaturacionSensor) {
    Serial.print(" | POSIBLE SATURACION SENSOR");
  }

  Serial.println();

  delay(300);
}
