#pragma once
#include <LovyanGFX.hpp>
#include <string>
#include "config.h"

#ifdef SIMULADOR
#include <LGFX_AUTODETECT.hpp>   // en la PC: ventana SDL del mismo tamaño que la pantalla real
#else
// Pantalla real: controlador JD9853 por SPI
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_JD9853 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    auto b = _bus.config();
    b.spi_host = SPI3_HOST;  // VSPI: pines 18 (SCK) y 23 (MOSI)
    b.spi_mode = 0;
    b.freq_write = 40000000;
    b.pin_sclk = PIN_TFT_SCK;
    b.pin_mosi = PIN_TFT_MOSI;
    b.pin_miso = -1;
    b.pin_dc = PIN_TFT_DC;
    _bus.config(b);
    _panel.setBus(&_bus);

    auto p = _panel.config();
    p.pin_cs = PIN_TFT_CS;
    p.pin_rst = PIN_TFT_RST;
    p.pin_busy = -1;
    p.panel_width = TFT_ANCHO;
    p.panel_height = TFT_ALTO;
    p.memory_width = TFT_ANCHO;
    p.memory_height = 320;          // el JD9853 maneja hasta 240x320
    p.offset_y = TFT_OFFSET_Y;
    p.readable = false;
    p.bus_shared = false;
    _panel.config(p);

    setPanel(&_panel);
  }
};
#endif

extern LGFX lcd;

struct Carril {
  int carril;
  std::string nombre;
  float precio;
  int existencias;
};

void pantalla_iniciar();
void pantalla_espera(const Carril* carriles, int n, bool enLinea);
void pantalla_codigo(const std::string& codigo);  // lo que va tecleando el cliente
void pantalla_cobro(const std::string& qr, float monto, int segundosRestantes, bool reconectando);
void pantalla_actualizar_cuenta(int segundosRestantes, bool reconectando);
void pantalla_mensaje(const char* titulo, const char* detalle, uint16_t color);
void pantalla_puntos(const std::string& url);

// Dibuja un QR centrado en x0..x0+lado. Devuelve la escala (px por módulo) o 0 si el texto no cabe.
int pantalla_qr(const std::string& texto, int x0, int y0, int lado);
