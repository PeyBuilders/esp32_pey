#include "pantalla.h"
#include <cstdio>
#include <vector>
#include "qrcode.h"

#ifdef SIMULADOR
LGFX lcd(TFT_ANCHO, TFT_ALTO, 2);  // ventana al doble de tamaño
#else
LGFX lcd;
#endif

static const uint16_t FONDO = TFT_BLACK;
static const uint16_t ACENTO = 0x2D7F;  // azul
static const int W = TFT_ANCHO, H = TFT_ALTO;
static const int M = 10;                // margen: las esquinas de la pantalla son redondeadas
static const int QR_LADO = 200, QR_X = (TFT_ANCHO - 200) / 2, QR_Y = 46;
static const int FILA_Y = TFT_ALTO - 34;  // fila de precio y cuenta regresiva

void pantalla_iniciar() {
  lcd.init();
  lcd.fillScreen(FONDO);
}

static void encabezado(const char* texto) {
  lcd.fillRect(0, 0, W, 40, ACENTO);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(middle_center);
  lcd.setFont(&fonts::FreeSansBold12pt7b);
  lcd.drawString(texto, W / 2, 21);
}

static const int CODIGO_Y = TFT_ALTO - 46;  // línea donde se ve lo que teclea el cliente

void pantalla_espera(const Carril* carriles, int n, bool enLinea) {
  lcd.fillScreen(FONDO);
  encabezado("Expendedora");
  lcd.setFont(&fonts::FreeSans9pt7b);
  for (int i = 0; i < n; i++) {
    const Carril& c = carriles[i];
    int y = 48 + i * 48;
    bool agotado = c.existencias <= 0;
    uint16_t color = agotado ? TFT_DARKGREY : ACENTO;
    lcd.drawRoundRect(M, y, W - 2 * M, 42, 8, color);
    lcd.fillRoundRect(M, y, 36, 42, 8, color);
    lcd.setTextColor(TFT_WHITE);
    lcd.setTextDatum(middle_center);
    lcd.drawNumber(c.carril, M + 18, y + 22);
    lcd.setTextDatum(middle_left);
    lcd.setTextColor(agotado ? TFT_DARKGREY : TFT_WHITE);
    lcd.drawString(c.nombre.c_str(), M + 46, y + 22);
    char precio[16];
    if (agotado) snprintf(precio, sizeof precio, "Agotado");
    else snprintf(precio, sizeof precio, "$%.2f", c.precio);
    lcd.setTextDatum(middle_right);
    lcd.setTextColor(agotado ? TFT_RED : TFT_GREEN);
    lcd.drawString(precio, W - M - 8, y + 22);
  }
  pantalla_codigo("");
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(bottom_center);
  lcd.setTextColor(enLinea ? TFT_DARKGREEN : TFT_RED);
  lcd.drawString(enLinea ? "En linea" : "Sin conexion", W / 2, H - 4);
}

void pantalla_codigo(const std::string& codigo) {
  lcd.fillRect(0, CODIGO_Y - 14, W, 28, FONDO);
  lcd.setTextDatum(middle_center);
  if (codigo.empty()) {
    lcd.setFont(&fonts::Font2);
    lcd.setTextColor(TFT_LIGHTGREY);
    lcd.drawString("Teclea el numero y presiona #", W / 2, CODIGO_Y);
  } else {
    lcd.setFont(&fonts::FreeSansBold12pt7b);
    lcd.setTextColor(TFT_YELLOW);
    lcd.drawString(("Producto " + codigo + "_").c_str(), W / 2, CODIGO_Y);
  }
}

static void dibujarCuenta(int s, bool reconectando) {
  char texto[24];
  snprintf(texto, sizeof texto, "%d:%02d", s / 60, s % 60);
  lcd.fillRect(0, FILA_Y - 11, W, 22, FONDO);
  lcd.setFont(&fonts::FreeSansBold9pt7b);
  lcd.setTextDatum(middle_center);
  lcd.setTextColor(s <= 15 ? TFT_ORANGE : TFT_WHITE);
  lcd.drawString(reconectando ? "Reconectando..." : texto, W / 2, FILA_Y);
}

void pantalla_cobro(const std::string& qr, float monto, int segundosRestantes, bool reconectando) {
  lcd.fillScreen(FONDO);
  encabezado("Paga con CoDi");
  lcd.fillRoundRect(QR_X, QR_Y, QR_LADO, QR_LADO, 6, TFT_WHITE);
  int escala = pantalla_qr(qr, QR_X, QR_Y, QR_LADO);
  if (escala == 0) printf("[pantalla] el QR (%u caracteres) no cabe\n", (unsigned)qr.size());
  else if (escala < 2) printf("[pantalla] ADVERTENCIA: QR a %d px por modulo, puede no leerse\n", escala);
  char precio[24];
  snprintf(precio, sizeof precio, "$%.2f", monto);
  lcd.setFont(&fonts::FreeSansBold9pt7b);
  lcd.setTextDatum(middle_left);
  lcd.setTextColor(TFT_GREEN);
  lcd.drawString(precio, M + 4, FILA_Y);
  dibujarCuenta(segundosRestantes, reconectando);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(bottom_center);
  lcd.setTextColor(TFT_LIGHTGREY);
  lcd.drawString("Presiona * para cancelar", W / 2, H - 4);
}

void pantalla_actualizar_cuenta(int segundosRestantes, bool reconectando) {
  // Solo la parte central para no borrar el precio
  lcd.setClipRect(70, FILA_Y - 11, W - 140, 22);
  dibujarCuenta(segundosRestantes, reconectando);
  lcd.clearClipRect();
}

void pantalla_mensaje(const char* titulo, const char* detalle, uint16_t color) {
  lcd.fillScreen(color);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(middle_center);
  lcd.setFont(&fonts::FreeSansBold12pt7b);
  lcd.drawString(titulo, W / 2, H / 2 - 14);
  lcd.setFont(&fonts::FreeSans9pt7b);
  lcd.drawString(detalle, W / 2, H / 2 + 18);
}

void pantalla_puntos(const std::string& url) {
  lcd.fillScreen(FONDO);
  encabezado("Tus puntos");
  lcd.fillRoundRect(QR_X, QR_Y, QR_LADO, QR_LADO, 6, TFT_WHITE);
  pantalla_qr(url, QR_X, QR_Y, QR_LADO);
  lcd.setFont(&fonts::FreeSans9pt7b);
  lcd.setTextDatum(middle_center);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString("Escanea con tu camara", W / 2, FILA_Y);
}

// Capacidad en bytes con corrección M, versiones 1..20 (tabla del estándar QR)
static const uint16_t CAPACIDAD_M[] = {14, 26, 42, 62, 84, 106, 122, 152, 180, 213,
                                       251, 287, 331, 362, 412, 450, 504, 560, 624, 666};

int pantalla_qr(const std::string& texto, int x0, int y0, int lado) {
  int version = 0;
  for (int v = 1; v <= 20; v++)
    if (texto.size() <= CAPACIDAD_M[v - 1]) { version = v; break; }
  if (version == 0) return 0;
  std::vector<uint8_t> buffer(qrcode_getBufferSize(version));
  QRCode qr;
  qrcode_initBytes(&qr, buffer.data(), version, ECC_MEDIUM, (uint8_t*)texto.data(), texto.size());
  int escala = lado / (qr.size + 4);  // margen blanco de 2 módulos por lado
  if (escala < 1) return 0;
  int ox = x0 + (lado - qr.size * escala) / 2;
  int oy = y0 + (lado - qr.size * escala) / 2;
  lcd.startWrite();
  for (int y = 0; y < qr.size; y++)
    for (int x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) lcd.fillRect(ox + x * escala, oy + y * escala, escala, escala, TFT_BLACK);
  lcd.endWrite();
  return escala;
}
