#pragma once
// Todo lo que depende del hardware. hal_esp32.cpp lo implementa con pines reales,
// hal_pc.cpp lo simula en la PC (teclado de la computadora, consola y curl).
#include <stdint.h>
#include <string>

void hal_iniciar();
void hal_ciclo();                 // tareas periódicas (WiFi, refrescar la ventana)
uint32_t hal_ms();

char hal_tecla();                 // tecla recién presionada ('0'-'9', '*', '#', 'A'-'D') o 0
float hal_distancia_cm();         // distancia del HC-SR04, o -1 si no hubo eco
void hal_motor(int carril, bool girando);  // gira continuo a FRECUENCIA_PASOS_HZ hasta apagarlo
void hal_led(bool encendido);
void hal_buzzer(bool encendido);

bool hal_red_lista();
// Devuelve el código HTTP, o -1 si falló la red. `ruta` es relativa a /api/maquinas/{id}
int hal_http(const char* metodo, const std::string& ruta, const std::string& cuerpo, std::string& respuesta);

// Memoria que sobrevive reinicios (NVS en el ESP32, archivos en la PC). Claves de hasta 15 caracteres.
std::string hal_nvs_leer(const char* clave);
void hal_nvs_guardar(const char* clave, const std::string& valor);

void hal_inyectar_tecla(char t);  // la siguiente hal_tecla() devuelve t (pruebas sin teclado)
