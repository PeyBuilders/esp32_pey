// Fase 1 (arranque): escáner I2C para identificar la pantalla.
// Al encender y con el comando "i2c" por serial lista los dispositivos I2C.
// OLED SSD1306 suele responder en 0x3C o 0x3D. Si no aparece nada, probablemente es TFT SPI.
#include <Arduino.h>
#include <Wire.h>
#include "config.h"

static void escanearI2C() {
  Serial.println("Escaneando I2C...");
  int encontrados = 0;
  for (uint8_t dir = 1; dir < 127; dir++) {
    Wire.beginTransmission(dir);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  Dispositivo en 0x%02X\n", dir);
      encontrados++;
    }
  }
  if (encontrados == 0) Serial.println("  Nada. Revisa cables o la pantalla es SPI.");
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(500);  // dar tiempo al monitor serial
  escanearI2C();
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "i2c") escanearI2C();
  }
}
