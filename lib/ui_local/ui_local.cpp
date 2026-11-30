#include "ui_local.h"

#include <Wire.h>

UiLocal::UiLocal(uint8_t sdaPin, uint8_t sclPin, uint8_t lcdAddr,
                 uint8_t ledR, uint8_t ledG, uint8_t ledB, bool commonAnode)
    : sdaPin_(sdaPin),
      sclPin_(sclPin),
      ledR_(ledR),
      ledG_(ledG),
      ledB_(ledB),
      commonAnode_(commonAnode),
      lcd_(lcdAddr, 16, 2) {}

void UiLocal::begin() {
  pinMode(ledR_, OUTPUT);
  pinMode(ledG_, OUTPUT);
  pinMode(ledB_, OUTPUT);
  setRgb(false, false, false);

  Wire.begin(sdaPin_, sclPin_);
  lcd_.init();
  lcd_.backlight();
  updateLEDs("BAJO");
}

void UiLocal::showMessage(const char* line1, const char* line2) {
  lcd_.clear();
  lcd_.setCursor(0, 0);
  lcd_.print(line1);
  lcd_.setCursor(0, 1);
  lcd_.print(line2);
}

void UiLocal::setRgb(bool r, bool g, bool b) {
  auto level = [this](bool on) { return (on != commonAnode_) ? HIGH : LOW; };
  digitalWrite(ledR_, level(r));
  digitalWrite(ledG_, level(g));
  digitalWrite(ledB_, level(b));
}

void UiLocal::updateLEDs(const String& nivel) {
  if (nivel == "BAJO" || nivel == "LIMITE INFERIOR" || nivel == "PENDIENTE REF") {
    setRgb(false, true, false);  // Verde
  } else if (nivel == "MODERADO" || nivel == "MED") {
    setRgb(true, true, false);   // Amarillo (Rojo + Verde)
  } else if (nivel == "ALTO") {
    setRgb(true, false, false);  // Rojo
  } else {
    setRgb(true, false, true);   // Morado/Magenta (MUY ALTO / EXTREMO / FUERA DE RANGO)
  }
}

void UiLocal::updateLCD(const String& modo, float uvIndex, const String& nivel,
                        int porcentajeActual) {
  lcd_.setCursor(0, 0);
  if (modo == "AUTO") {
    lcd_.print("UV:");
    lcd_.print(uvIndex, 1);
    lcd_.print("  ");
  } else {
    lcd_.print("MANUAL  ");
  }

  if (nivel == "BAJO") {
    lcd_.print("BAJO    ");
  } else if (nivel == "MODERADO" || nivel == "MED") {
    lcd_.print("MODERAD ");
  } else if (nivel == "ALTO") {
    lcd_.print("ALTO    ");
  } else if (nivel == "MUY ALTO") {
    lcd_.print("MUY ALTO");
  } else if (nivel == "EXTREMO") {
    lcd_.print("EXTREMO ");
  } else if (nivel == "PENDIENTE REF") {
    lcd_.print("SIN REF ");
  } else if (nivel == "LIMITE INFERIOR") {
    lcd_.print("LIM INF ");
  } else {
    lcd_.print("FUERA R ");
  }

  lcd_.setCursor(0, 1);
  lcd_.print("Persiana:");
  if (porcentajeActual < 100) lcd_.print(" ");
  if (porcentajeActual < 10) lcd_.print(" ");
  lcd_.print(porcentajeActual);
  lcd_.print("%   ");
}
