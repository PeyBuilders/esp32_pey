#ifndef SIMULADOR
#include "hal.h"
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <Wire.h>
#include "config.h"
#include "secrets.h"

static Preferences prefs;
static uint32_t ultimoIntentoWifi = 0;

void hal_iniciar() {
  Serial.begin(115200);
  for (int i = 0; i < NUM_CARRILES; i++) {
    pinMode(PINES_ENABLE[i], OUTPUT);
    digitalWrite(PINES_ENABLE[i], HIGH);  // todos los drivers apagados
  }
  // Los pulsos de STEP los genera el PWM por hardware: no bloquea el loop
  ledcAttach(PIN_STEP, FRECUENCIA_PASOS_HZ, 8);
  ledcWrite(PIN_STEP, 0);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.beginTransmission(DIRECCION_TECLADO);
  if (Wire.endTransmission() != 0)
    Serial.printf("[hw] AVISO: no hay teclado PCF8574 en 0x%02X\n", DIRECCION_TECLADO);
  prefs.begin("expendedora", false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ultimoIntentoWifi = millis();
}

void hal_ciclo() {
  // Reintento sin bloquear si el WiFi lleva 10 s caído
  if (WiFi.status() != WL_CONNECTED && millis() - ultimoIntentoWifi > 10000) {
    ultimoIntentoWifi = millis();
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

uint32_t hal_ms() { return millis(); }

// Lee qué tecla está presionada: baja una fila a la vez y revisa las columnas
static char leerTeclado() {
  for (int fila = 0; fila < 4; fila++) {
    Wire.beginTransmission(DIRECCION_TECLADO);
    Wire.write(0xFF & ~(1 << fila));  // columnas en alto = entradas del PCF8574
    if (Wire.endTransmission() != 0) return 0;
    if (Wire.requestFrom(DIRECCION_TECLADO, 1) != 1) return 0;
    uint8_t columnas = Wire.read() >> 4;
    for (int col = 0; col < 4; col++)
      if (!(columnas & (1 << col))) return TECLAS[fila][col];
  }
  return 0;
}

static char teclaInyectada = 0;
void hal_inyectar_tecla(char t) { teclaInyectada = t; }

char hal_tecla() {
  if (teclaInyectada) { char t = teclaInyectada; teclaInyectada = 0; return t; }
  static uint32_t ultimaLectura = 0;
  static char anterior = 0, estable = 0;
  if (millis() - ultimaLectura < 25) return 0;  // escanea cada 25 ms: sirve de antirrebote
  ultimaLectura = millis();
  char t = leerTeclado();
  char nueva = 0;
  if (t == anterior && t != estable) {  // dos lecturas iguales seguidas
    if (t) nueva = t;
    estable = t;
  }
  anterior = t;
  return nueva;
}

float hal_distancia_cm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 6000);  // 6 ms = ~1 m máximo, no bloquea más
  return us ? us / 58.0f : -1;
}

void hal_motor(int carril, bool girando) {
  for (int i = 0; i < NUM_CARRILES; i++) digitalWrite(PINES_ENABLE[i], HIGH);
  if (girando) digitalWrite(PINES_ENABLE[carril - 1], LOW);
  ledcWrite(PIN_STEP, girando ? 128 : 0);  // 50% de ciclo = pulsos de STEP
}

void hal_led(bool encendido) { digitalWrite(PIN_LED, encendido); }
void hal_buzzer(bool encendido) { digitalWrite(PIN_BUZZER, encendido); }

bool hal_red_lista() { return WiFi.status() == WL_CONNECTED; }

int hal_http(const char* metodo, const std::string& ruta, const std::string& cuerpo, std::string& respuesta) {
  if (!hal_red_lista()) return -1;
  String url = String(BACKEND_URL) + "/api/maquinas/" + MAQUINA_ID + ruta.c_str();
  // Los clientes viven toda la ejecución. Si fueran locales declarados después de HTTPClient,
  // se destruirían antes que él y lwip liberaría memoria ya liberada (crash "pbuf_free").
  static WiFiClient plano;
  static WiFiClientSecure seguro;
  static bool seguroListo = false;
  if (!seguroListo) {
    // TODO: en la versión final cargar el certificado raíz del proveedor con seguro.setCACert(...)
    seguro.setInsecure();
    seguroListo = true;
  }
  HTTPClient http;
  http.setReuse(false);  // una conexión por petición: nada queda abierto entre llamadas
  bool ok = url.startsWith("https") ? http.begin(seguro, url) : http.begin(plano, url);
  if (!ok) return -1;
  http.setTimeout(TIMEOUT_HTTP_MS);
  http.addHeader("X-Maquina-Clave", MAQUINA_CLAVE);
  http.addHeader("Content-Type", "application/json");
  int codigo = http.sendRequest(metodo, (uint8_t*)cuerpo.data(), cuerpo.size());
  if (codigo > 0) respuesta = http.getString().c_str();
  http.end();
  return codigo > 0 ? codigo : -1;
}

std::string hal_nvs_leer(const char* clave) { return prefs.getString(clave, "").c_str(); }
void hal_nvs_guardar(const char* clave, const std::string& valor) { prefs.putString(clave, valor.c_str()); }
#endif
