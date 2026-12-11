#ifdef SIMULADOR
// Simulación en la PC. Teclas (con la ventana enfocada):
//   0-9          -> teclado numérico de la máquina
//   Enter        -> '#' (confirmar)
//   Retroceso    -> '*' (borrar / cancelar)
//   S (mantener) -> hay un producto en la bandeja (el sensor ve 5 cm en vez de 20)
// Motores, LED y buzzer se muestran en el título de la ventana y en la consola.
#include "hal.h"
#include <LovyanGFX.hpp>
#include <curl/curl.h>
#include <cstdio>
#include <fstream>
#include "config.h"
#include "secrets.h"
#include "pantalla.h"

static int motorGirando = 0;  // carril o 0
static bool led, buzzer;
static bool cambioEstado = true;

// Cada tecla de la PC se vuelve un GPIO emulado (LOW = presionada)
static const int GPIO_TECLAS = 60, GPIO_SENSOR = 90;
static const struct { SDL_KeyCode sdl; char tecla; } MAPA[] = {
    {SDLK_0, '0'}, {SDLK_1, '1'}, {SDLK_2, '2'}, {SDLK_3, '3'}, {SDLK_4, '4'},
    {SDLK_5, '5'}, {SDLK_6, '6'}, {SDLK_7, '7'}, {SDLK_8, '8'}, {SDLK_9, '9'},
    {SDLK_KP_0, '0'}, {SDLK_KP_1, '1'}, {SDLK_KP_2, '2'}, {SDLK_KP_3, '3'}, {SDLK_KP_4, '4'},
    {SDLK_KP_5, '5'}, {SDLK_KP_6, '6'}, {SDLK_KP_7, '7'}, {SDLK_KP_8, '8'}, {SDLK_KP_9, '9'},
    {SDLK_RETURN, '#'}, {SDLK_KP_ENTER, '#'}, {SDLK_BACKSPACE, '*'},
};
static const int N_MAPA = sizeof(MAPA) / sizeof(MAPA[0]);

void hal_iniciar() {
  curl_global_init(CURL_GLOBAL_DEFAULT);
  for (int i = 0; i < N_MAPA; i++) lgfx::Panel_sdl::addKeyCodeMapping(MAPA[i].sdl, GPIO_TECLAS + i);
  lgfx::Panel_sdl::addKeyCodeMapping(SDLK_s, GPIO_SENSOR);
  printf("Simulador: 0-9 = teclado, Enter = #, Retroceso = *, S = producto en bandeja. Backend: %s\n", BACKEND_URL);
}

void hal_ciclo() {
  if (cambioEstado) {
    cambioEstado = false;
    static char titulo[128];  // static: Panel_sdl guarda el puntero, no copia el texto
    char motor[16] = "--";
    if (motorGirando) snprintf(motor, sizeof motor, "%d GIRA", motorGirando);
    snprintf(titulo, sizeof titulo, "Expendedora | Motor: %s | LED: %s | Buzzer: %s",
             motor, led ? "ON" : "--", buzzer ? "PIIP" : "--");
    ((lgfx::Panel_sdl*)lcd.getPanel())->setWindowTitle(titulo);
  }
  lgfx::delay(5);  // no ocupar 100% de CPU
}

uint32_t hal_ms() { return lgfx::millis(); }

static char teclaInyectada = 0;
void hal_inyectar_tecla(char t) { teclaInyectada = t; }

char hal_tecla() {
  if (teclaInyectada) { char t = teclaInyectada; teclaInyectada = 0; return t; }
  static bool antes[N_MAPA];
  char nueva = 0;
  for (int i = 0; i < N_MAPA; i++) {
    bool p = !lgfx::gpio_in(GPIO_TECLAS + i);
    if (p && !antes[i] && !nueva) nueva = MAPA[i].tecla;
    antes[i] = p;
  }
  return nueva;
}

float hal_distancia_cm() { return lgfx::gpio_in(GPIO_SENSOR) ? 20.0f : 5.0f; }

void hal_motor(int carril, bool girando) {
  int nuevo = girando ? carril : 0;
  if (motorGirando == nuevo) return;
  motorGirando = nuevo;
  cambioEstado = true;
  printf("[hw] motor %d %s\n", carril, girando ? "GIRANDO" : "detenido");
}
void hal_led(bool e) { if (led != e) { led = e; cambioEstado = true; } }
void hal_buzzer(bool e) { if (buzzer != e) { buzzer = e; cambioEstado = true; } }

bool hal_red_lista() { return true; }

static size_t juntar(char* datos, size_t t, size_t n, void* destino) {
  ((std::string*)destino)->append(datos, t * n);
  return t * n;
}

int hal_http(const char* metodo, const std::string& ruta, const std::string& cuerpo, std::string& respuesta) {
  std::string url = std::string(BACKEND_URL) + "/api/maquinas/" + MAQUINA_ID + ruta;
  CURL* c = curl_easy_init();
  if (!c) return -1;
  curl_slist* encabezados = curl_slist_append(nullptr, "X-Maquina-Clave: " MAQUINA_CLAVE);
  encabezados = curl_slist_append(encabezados, "Content-Type: application/json");
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, metodo);
  curl_easy_setopt(c, CURLOPT_HTTPHEADER, encabezados);
  curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, (long)TIMEOUT_HTTP_MS);
  if (std::string(metodo) == "POST") curl_easy_setopt(c, CURLOPT_POSTFIELDS, cuerpo.c_str());
  respuesta.clear();
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, juntar);
  curl_easy_setopt(c, CURLOPT_WRITEDATA, &respuesta);
  long codigo = -1;
  if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &codigo);
  curl_slist_free_all(encabezados);
  curl_easy_cleanup(c);
  return (int)codigo;
}

// Un archivo .simulador_nvs_<clave> por clave
std::string hal_nvs_leer(const char* clave) {
  std::ifstream f(std::string(".simulador_nvs_") + clave);
  std::string s;
  std::getline(f, s);
  return s;
}
void hal_nvs_guardar(const char* clave, const std::string& valor) {
  std::ofstream(std::string(".simulador_nvs_") + clave) << valor;
}

// Punto de entrada en la PC: LovyanGFX abre la ventana SDL y corre setup()/loop() en un hilo
void setup();
void loop();
static int programa(bool* corriendo) {
  setup();
  while (*corriendo) loop();
  return 0;
}
int main(int, char**) { return lgfx::Panel_sdl::main(programa); }
#endif
