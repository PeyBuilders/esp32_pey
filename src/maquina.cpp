// Máquina de estados de la expendedora. Igual en el ESP32 y en el simulador: todo el hardware pasa por hal.h.
#include "maquina.h"
#include <ArduinoJson.h>
#include <cstdio>
#include <utility>
#include <cstdlib>
#include "config.h"
#include "hal.h"
#include "pantalla.h"

enum Estado { INICIO, ESPERA, ESPERANDO_PAGO, DISPENSANDO, MENSAJE, PUNTOS };
static const char* NOMBRES[] = {"INICIO", "ESPERA", "ESPERANDO_PAGO", "DISPENSANDO", "MENSAJE", "PUNTOS"};

static Estado estado = INICIO;
static uint32_t entradaMs = 0;      // cuándo se entró al estado actual
static Carril carriles[NUM_CARRILES];
static int numCarriles = 0;

// Venta en curso
static std::string ventaId, qr, urlPuntos;
static float monto = 0;
static int carrilVenta = 0;
static uint32_t expiraMs = 0, ultimoPollMs = 0, ultimoSegundo = 0;
static bool reconectando = false;
static std::string tecleado;        // lo que va tecleando el cliente
static float pisoCm = -1;           // distancia al piso de la bandeja antes de entregar
static bool productoVisto = false;
static uint32_t ultimaMedicionMs = 0;
static const uint32_t VUELTA_MS = PASOS_POR_PRODUCTO * 1000UL / FRECUENCIA_PASOS_HZ;
static Estado despuesDelMensaje = ESPERA;

static void cambiar(Estado nuevo) {
  printf("[maquina] %s -> %s\n", NOMBRES[estado], NOMBRES[nuevo]);
  estado = nuevo;
  entradaMs = hal_ms();
}

static void mensaje(const char* titulo, const char* detalle, uint16_t color, Estado siguiente = ESPERA) {
  pantalla_mensaje(titulo, detalle, color);
  despuesDelMensaje = siguiente;
  cambiar(MENSAJE);
}

static bool cargarConfig() {
  std::string resp;
  int codigo = hal_http("GET", "/config", "", resp);
  JsonDocument doc;
  if (codigo != 200 || deserializeJson(doc, resp)) {
    printf("[api] GET /config fallo (HTTP %d)\n", codigo);
    return false;
  }
  numCarriles = 0;
  for (JsonObject c : doc["carriles"].as<JsonArray>()) {
    if (numCarriles >= NUM_CARRILES) break;
    carriles[numCarriles++] = {c["carril"] | 0, c["nombre"] | "?", c["precio"] | 0.0f, c["existencias"] | 0};
  }
  printf("[api] config: %d carriles\n", numCarriles);
  return numCarriles > 0;
}

static void irAEspera() {
  hal_nvs_guardar("encurso", "");  // la venta terminó, sea como sea
  hal_led(false);
  cargarConfig();  // refresca existencias; si falla se quedan las anteriores
  pantalla_espera(carriles, numCarriles, hal_red_lista());
  cambiar(ESPERA);
}

static void pedirCobro(int carril) {
  Carril* c = nullptr;
  for (int i = 0; i < numCarriles; i++) if (carriles[i].carril == carril) c = &carriles[i];
  if (!c) return mensaje("Codigo invalido", ("No existe el producto " + std::to_string(carril)).c_str(), TFT_DARKGREY);
  if (c->existencias <= 0) return mensaje("Agotado", c->nombre.c_str(), TFT_DARKGREY);

  pantalla_mensaje("Generando cobro", "Un momento...", TFT_NAVY);
  std::string resp;
  int codigo = hal_http("POST", "/ventas", "{\"carril\":" + std::to_string(carril) + "}", resp);
  JsonDocument doc;
  if (codigo == 409) { c->existencias = 0; return mensaje("Agotado", c->nombre.c_str(), TFT_DARKGREY); }
  if (codigo != 200 || deserializeJson(doc, resp) || !doc["ventaId"].is<const char*>()) {
    printf("[api] POST /ventas fallo (HTTP %d): %s\n", codigo, resp.c_str());
    return mensaje("Sin conexion", "Intenta de nuevo", TFT_MAROON);
  }
  ventaId = doc["ventaId"].as<const char*>();
  qr = doc["qr"] | "";
  monto = doc["monto"] | c->precio;
  expiraMs = hal_ms() + (doc["expiraEnSeg"] | 120) * 1000u;
  carrilVenta = carril;
  urlPuntos.clear();
  reconectando = false;
  ultimoPollMs = ultimoSegundo = hal_ms();
  hal_nvs_guardar("encurso", ventaId + "|" + std::to_string(carril));  // por si se reinicia antes de terminar
  printf("[api] venta %s, %u caracteres de QR\n", ventaId.c_str(), (unsigned)qr.size());
  pantalla_cobro(qr, monto, (expiraMs - hal_ms()) / 1000, false);
  cambiar(ESPERANDO_PAGO);
}

static void reportarEntrega(const char* resultado) {
  std::string resp;
  for (int intento = 0; intento < 3; intento++) {  // el backend acepta reportes repetidos
    int codigo = hal_http("POST", "/ventas/" + ventaId + "/entrega", std::string("{\"resultado\":\"") + resultado + "\"}", resp);
    if (codigo == 200) return;
    printf("[api] entrega fallo (HTTP %d), reintento\n", codigo);
  }
}

// Mediana de 3 lecturas para ignorar un eco perdido
static float medirPiso() {
  float m[3];
  for (float& x : m) x = hal_distancia_cm();
  if (m[0] > m[1]) std::swap(m[0], m[1]);
  if (m[1] > m[2]) std::swap(m[1], m[2]);
  if (m[0] > m[1]) std::swap(m[0], m[1]);
  return m[1];
}

static void empezarEntrega() {
  // Se guarda ANTES de mover el motor: si se reinicia a medio entregar, no se repite
  hal_nvs_guardar("ultima", ventaId);
  pisoCm = medirPiso();
  productoVisto = false;
  printf("[maquina] piso de la bandeja a %.1f cm\n", pisoCm);
  pantalla_mensaje("Entregando...", "Espera tu producto", TFT_DARKGREEN);
  hal_motor(carrilVenta, true);
  cambiar(DISPENSANDO);
}

static void cicloEsperandoPago() {
  uint32_t ahora = hal_ms();
  int restantes = ahora < expiraMs ? (expiraMs - ahora) / 1000 : 0;

  if (ahora - ultimoSegundo >= 1000) {
    ultimoSegundo = ahora;
    pantalla_actualizar_cuenta(restantes, reconectando);
  }

  if (hal_tecla() == '*') {
    std::string resp;
    int codigo = hal_http("POST", "/ventas/" + ventaId + "/cancelar", "", resp);
    if (codigo == 409) { ultimoPollMs = 0; return; }  // ya estaba pagada: el siguiente poll entrega
    return mensaje("Cancelado", "", TFT_DARKGREY);
  }

  if (ahora - ultimoPollMs < INTERVALO_POLLING_MS) return;
  ultimoPollMs = ahora;
  std::string resp;
  int codigo = hal_http("GET", "/ventas/" + ventaId, "", resp);
  JsonDocument doc;
  if (codigo != 200 || deserializeJson(doc, resp)) {
    // Error de red: no se cancela, se reintenta hasta que expire (con 10 s de gracia)
    reconectando = true;
    if (ahora > expiraMs + 10000) mensaje("Tiempo agotado", "No se realizo el cobro", TFT_DARKGREY);
    return;
  }
  reconectando = false;
  std::string e = doc["estado"] | "";
  if (e == "pagada") {
    urlPuntos = doc["urlPuntos"] | "";
    if (ventaId == hal_nvs_leer("ultima")) {
      printf("[maquina] venta %s ya entregada antes, no se repite\n", ventaId.c_str());
      return mensaje("Venta ya entregada", "", TFT_DARKGREY);
    }
    return empezarEntrega();
  }
  if (e == "vencida") return mensaje("Tiempo agotado", "No se realizo el cobro", TFT_DARKGREY);
  if (e == "cancelada") return mensaje("Cancelado", "", TFT_DARKGREY);
}

// El motor siempre completa su vuelta (así la espiral queda en la misma posición) y mientras tanto
// el sensor vigila la bandeja. Si al terminar la vuelta + ESPERA_EXTRA_CAIDA_MS no vio nada, es fallo.
static void cicloDispensando() {
  uint32_t enEstado = hal_ms() - entradaMs;
  if (enEstado >= VUELTA_MS) hal_motor(carrilVenta, false);

  if (!productoVisto && hal_ms() - ultimaMedicionMs >= 40) {  // el HC-SR04 necesita ~30 ms entre mediciones
    ultimaMedicionMs = hal_ms();
    float d = hal_distancia_cm();
    if (d > 0 && pisoCm > 0 && d < pisoCm - BAJA_CAIDA_CM) {
      productoVisto = true;
      printf("[maquina] producto detectado a %.1f cm, %u ms\n", d, (unsigned)enEstado);
    }
  }

  if (productoVisto && enEstado >= VUELTA_MS) {
    reportarEntrega("entregado");
    hal_led(true);
    hal_buzzer(true);
    return mensaje("Pago recibido", "Toma tu producto", TFT_DARKGREEN, urlPuntos.empty() ? ESPERA : PUNTOS);
  }
  if (enEstado >= VUELTA_MS + ESPERA_EXTRA_CAIDA_MS) {
    if (pisoCm <= 0) printf("[maquina] el sensor no responde: revisa TRIG/ECHO y el divisor\n");
    reportarEntrega("fallo");
    mensaje("Fallo la entrega", "Llama al encargado", TFT_RED);
  }
}

// Al arrancar: si quedó una venta sin terminar (reinicio a media venta), resolverla antes de vender.
// Devuelve true si ya se puede pasar a ESPERA; false si sigue pendiente (sin red) o si empezó a entregar.
static bool recuperarVenta() {
  std::string guardada = hal_nvs_leer("encurso");
  size_t sep = guardada.find('|');
  if (sep == std::string::npos) return true;
  ventaId = guardada.substr(0, sep);
  carrilVenta = std::atoi(guardada.c_str() + sep + 1);
  printf("[maquina] se reinicio a media venta %s (carril %d)\n", ventaId.c_str(), carrilVenta);

  std::string resp;
  int codigo = hal_http("GET", "/ventas/" + ventaId, "", resp);
  JsonDocument doc;
  if (codigo == 404) { hal_nvs_guardar("encurso", ""); return true; }
  if (codigo != 200 || deserializeJson(doc, resp)) return false;  // sin respuesta: se reintenta en 3 s
  std::string e = doc["estado"] | "";

  if (e == "pendiente") {
    // El QR ya no está en pantalla: se cancela. Si el backend dice que ya se pagó, se entrega.
    codigo = hal_http("POST", "/ventas/" + ventaId + "/cancelar", "", resp);
    if (codigo == 409) e = "pagada";
    else if (codigo != 200) return false;
  }
  if (e == "pagada" && ventaId != hal_nvs_leer("ultima")) {
    urlPuntos = "";
    printf("[maquina] estaba pagada y no se entrego: se entrega ahora\n");
    empezarEntrega();
    return false;
  }
  // Se reinició en plena entrega: no se repite (podría duplicar el producto), pero se avisa para que revisen
  if (e == "pagada") reportarEntrega("fallo");
  hal_nvs_guardar("encurso", "");
  return true;
}

bool maquina_vender(int carril) {
  if (estado != ESPERA) return false;
  tecleado.clear();
  pedirCobro(carril);
  return true;
}

void maquina_iniciar() {
  pantalla_mensaje("Conectando...", "", TFT_NAVY);
}

void maquina_ciclo() {
  uint32_t enEstado = hal_ms() - entradaMs;
  switch (estado) {
    case INICIO:
      // Reintenta cada 3 s hasta tener red y config
      if (enEstado >= 3000 || entradaMs == 0) {
        entradaMs = hal_ms();
        if (hal_red_lista() && cargarConfig() && recuperarVenta()) { pantalla_espera(carriles, numCarriles, true); cambiar(ESPERA); }
      }
      break;
    case ESPERA: {
      char t = hal_tecla();
      if (t >= '0' && t <= '9' && tecleado.size() < 2) { tecleado += t; pantalla_codigo(tecleado); }
      else if (t == '*' && !tecleado.empty()) { tecleado.pop_back(); pantalla_codigo(tecleado); }
      else if (t == '#' && !tecleado.empty()) { int c = std::stoi(tecleado); tecleado.clear(); pedirCobro(c); }
      break;
    }
    case ESPERANDO_PAGO: cicloEsperandoPago(); break;
    case DISPENSANDO: cicloDispensando(); break;
    case MENSAJE:
      if (enEstado >= 300) hal_buzzer(false);
      if (enEstado >= TIEMPO_MENSAJE_MS) {
        if (despuesDelMensaje == PUNTOS) { pantalla_puntos(urlPuntos); cambiar(PUNTOS); }
        else irAEspera();
      }
      break;
    case PUNTOS:
      if (hal_tecla() || enEstado >= TIEMPO_QR_PUNTOS_MS) irAEspera();
      break;
  }
}
