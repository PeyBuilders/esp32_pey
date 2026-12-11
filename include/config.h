#pragma once
// Configuración de hardware y tiempos. Evitar pines de arranque (0, 2, 12, 15) en salidas.
// Cableado completo en docs/CABLEADO.md

#define NUM_CARRILES 4

// Motores a pasos con DRV8825: un STEP compartido y un ENABLE por motor (activo en LOW).
// Solo gira el motor habilitado. DIR va fijo por hardware.
#define PIN_STEP 26
static const int PINES_ENABLE[NUM_CARRILES] = {27, 32, 33, 14};
#define PASOS_POR_PRODUCTO 3200     // 1 vuelta = 200 pasos x 16 micropasos (M2 en alto en el DRV8825)
#define FRECUENCIA_PASOS_HZ 1250    // 800 us por paso, igual que la máquina original: 1 vuelta = 2.56 s

// Teclado 4x4 por I2C con módulo PCF8574 (P0-P3 = filas, P4-P7 = columnas)
#define PIN_SDA 21
#define PIN_SCL 22
#define DIRECCION_TECLADO 0x20      // PCF8574 = 0x20..0x27, PCF8574A = 0x38..0x3F (según puentes A0-A2)
static const char TECLAS[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'},
};

// Sensor ultrasónico HC-SR04 apuntando al piso de la bandeja de salida.
// ECHO sale a 5 V: usar divisor (1 kΩ en serie + 2 kΩ a GND) antes del pin 34.
#define PIN_TRIG 25
#define PIN_ECHO 34                 // solo entrada
#define BAJA_CAIDA_CM 3.0f          // el producto se detecta si la distancia baja al menos esto

// Pantalla TFT JD9853 240x296, SPI de 8 pines (VCC GND DIN CLK CS DC RST BL). BL va directo a 3.3 V.
#define PIN_TFT_SCK  18
#define PIN_TFT_MOSI 23             // "DIN" o "SDA" en la placa
#define PIN_TFT_CS   5
#define PIN_TFT_DC   16
#define PIN_TFT_RST  17
#define TFT_ANCHO    240
#define TFT_ALTO     296
// Si la imagen sale recorrida o con una franja de basura arriba/abajo, ajustar este desplazamiento.
#define TFT_OFFSET_Y 0

// Extras
#define PIN_BUZZER 19
#define PIN_LED 2

// Tiempos
#define ESPERA_EXTRA_CAIDA_MS    2000   // tras terminar la vuelta, cuánto más se espera a que caiga
#define INTERVALO_POLLING_MS     2000
#define TIEMPO_MENSAJE_MS        2500
#define TIEMPO_QR_PUNTOS_MS      20000
#define TIMEOUT_HTTP_MS          5000
