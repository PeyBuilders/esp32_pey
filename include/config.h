#pragma once
// Configuración de hardware y tiempos. Evitar pines de arranque (0, 2, 12, 15) en salidas.

#define NUM_CARRILES 2

// Tipo de actuador: 1 = motor TT con L298N, 2 = servo
#define ACTUADOR_MOTOR_TT 1
#define ACTUADOR_SERVO    2
#define TIPO_ACTUADOR ACTUADOR_MOTOR_TT

// L298N
#define PIN_ENA 25
#define PIN_IN1 26
#define PIN_IN2 27
#define PIN_ENB 33
#define PIN_IN3 32
#define PIN_IN4 14

// Entradas
#define PIN_BOTON_1 13
#define PIN_BOTON_2 4
#define PIN_SENSOR_IR 34   // solo entrada, sin pull-up interno

// OLED I2C
#define PIN_SDA 21
#define PIN_SCL 22

// TFT SPI
#define PIN_TFT_SCK  18
#define PIN_TFT_MOSI 23
#define PIN_TFT_CS   5
#define PIN_TFT_DC   16
#define PIN_TFT_RST  17

// Extras
#define PIN_BUZZER 19
#define PIN_LED 2

// Tiempos
#define TIEMPO_MAX_DISPENSADO_MS 6000
#define INTERVALO_POLLING_MS     2000
#define TIEMPO_CANCELAR_MS       3000
