#include "hal.h"
#include "maquina.h"
#include "pantalla.h"
#ifndef SIMULADOR
#include "consola.h"
#endif

void setup() {
  hal_iniciar();
  pantalla_iniciar();
  maquina_iniciar();
}

void loop() {
  hal_ciclo();
#ifndef SIMULADOR
  consola_ciclo();
#endif
  maquina_ciclo();
}
