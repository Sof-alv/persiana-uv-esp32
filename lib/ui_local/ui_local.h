#pragma once

#include <Arduino.h>
#include <LiquidCrystal_I2C.h>

class UiLocal {
 public:
  UiLocal(uint8_t sdaPin, uint8_t sclPin, uint8_t lcdAddr,
          uint8_t ledR, uint8_t ledG, uint8_t ledB, bool commonAnode = false);

  void begin();
  void showMessage(const char* line1, const char* line2);
  void updateLEDs(const String& nivel);
  void updateLCD(const String& modo, float uvIndex, const String& nivel,
                 int porcentajeActual);

 private:
  void setRgb(bool r, bool g, bool b);

  uint8_t sdaPin_;
  uint8_t sclPin_;
  uint8_t ledR_;
  uint8_t ledG_;
  uint8_t ledB_;
  bool commonAnode_;
  LiquidCrystal_I2C lcd_;
};
