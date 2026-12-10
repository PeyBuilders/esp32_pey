#ifndef SIMULADOR
// Consola de pruebas por el puerto serial (115200). Escribe "ayuda" para ver los comandos.
// Los comandos de prueba bloquean unos segundos a propósito: la máquina se pausa mientras corren.
#include "consola.h"
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include "config.h"
#include "hal.h"
#include "maquina.h"
#include "pantalla.h"

static String linea;

static void ayuda() {
  Serial.println(
      "Comandos:\n"
      "  motor <1-4>     da una vuelta con ese motor\n"
      "  dist            distancia del HC-SR04 durante 10 s\n"
      "  teclado         muestra las teclas presionadas durante 10 s\n"
      "  i2c             busca dispositivos I2C (el PCF8574 suele estar en 0x20 o 0x38)\n"
      "  qr <texto>      dibuja un QR con ese texto\n"
      "  wifi            IP e intensidad de la señal\n"
      "  venta <carril>  inicia una venta como si se tecleara el código + #\n"
      "  tecla <c>       simula presionar una tecla (0-9 * # A-D)\n"
      "  mem             memoria libre (para detectar fugas)");
}

static void probarMotor(int carril) {
  if (carril < 1 || carril > NUM_CARRILES) return (void)Serial.printf("Motor de 1 a %d\n", NUM_CARRILES);
  uint32_t ms = PASOS_POR_PRODUCTO * 1000UL / FRECUENCIA_PASOS_HZ;
  Serial.printf("Motor %d: una vuelta (%lu ms)\n", carril, (unsigned long)ms);
  hal_motor(carril, true);
  delay(ms);
  hal_motor(carril, false);
  Serial.println("Listo");
}

static void probarDistancia() {
  Serial.println("Distancia (cm) durante 10 s. -1 = sin eco: revisa TRIG, ECHO y el divisor");
  for (uint32_t inicio = millis(); millis() - inicio < 10000;) {
    Serial.printf("%.1f\n", hal_distancia_cm());
    delay(200);
  }
}

static void probarTeclado() {
  Serial.println("Presiona teclas durante 10 s...");
  for (uint32_t inicio = millis(); millis() - inicio < 10000;) {
    char t = hal_tecla();
    if (t) Serial.printf("Tecla: %c\n", t);
    delay(5);
  }
  Serial.println("Listo");
}

static void escanearI2C() {
  int n = 0;
  for (uint8_t dir = 1; dir < 127; dir++) {
    Wire.beginTransmission(dir);
    if (Wire.endTransmission() == 0) { Serial.printf("  Dispositivo en 0x%02X\n", dir); n++; }
  }
  if (!n) Serial.println("  Nada. Revisa SDA (21), SCL (22), VCC y GND");
}

static void probarQr(const String& texto) {
  if (texto.isEmpty()) return (void)Serial.println("Uso: qr <texto>");
  lcd.fillScreen(TFT_WHITE);
  int lado = TFT_ANCHO - 20;
  int escala = pantalla_qr(texto.c_str(), 10, (TFT_ALTO - lado) / 2, lado);
  if (escala == 0) Serial.println("El texto no cabe en un QR");
  else Serial.printf("QR de %u caracteres a %d px por módulo%s. Escanéalo con el celular desde 20-30 cm\n",
                     texto.length(), escala, escala < 2 ? " (ADVERTENCIA: puede no leerse)" : "");
}

static void ejecutar(String cmd) {
  cmd.trim();
  int esp = cmd.indexOf(' ');
  String nombre = esp < 0 ? cmd : cmd.substring(0, esp);
  String arg = esp < 0 ? "" : cmd.substring(esp + 1);
  arg.trim();

  if (nombre == "motor") probarMotor(arg.toInt());
  else if (nombre == "dist") probarDistancia();
  else if (nombre == "teclado") probarTeclado();
  else if (nombre == "i2c") escanearI2C();
  else if (nombre == "qr") probarQr(arg);
  else if (nombre == "wifi") {
    if (WiFi.status() == WL_CONNECTED)
      Serial.printf("Conectado a %s, IP %s, señal %d dBm\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
    else Serial.println("Sin WiFi. Revisa WIFI_SSID/WIFI_PASS en secrets.h y que la red sea de 2.4 GHz");
  } else if (nombre == "venta") {
    if (!maquina_vender(arg.toInt())) Serial.println("La máquina no está en espera");
  } else if (nombre == "tecla" && arg.length() == 1) {
    hal_inyectar_tecla(arg[0]);
  } else if (nombre == "mem") {
    Serial.printf("Heap libre: %lu bytes, minimo historico: %lu bytes\n", (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap());
  } else if (!nombre.isEmpty()) ayuda();
}

void consola_ciclo() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (linea.length()) ejecutar(linea);
      linea = "";
    } else if (linea.length() < 200) {
      linea += c;
    }
  }
}
#endif
