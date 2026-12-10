# Cableado

Un solo ESP32 (DevKit de 38 pines) controla todo. Los pines se cambian en `include/config.h`.

> **Tierra común:** el GND de la fuente de 12 V, del ESP32, de los DRV8825 y del HC-SR04 deben estar unidos.

## Resumen de pines

| Pin ESP32 | Va a | Notas |
| --- | --- | --- |
| 18 | TFT `CLK` / `SCL` | SPI reloj |
| 23 | TFT `DIN` / `SDA` | SPI datos |
| 5 | TFT `CS` | |
| 16 | TFT `DC` | |
| 17 | TFT `RST` | |
| 3V3 | TFT `VCC` y `BL` | `BL` (luz de fondo) siempre encendida |
| 21 | PCF8574 `SDA` | Teclado por I2C |
| 22 | PCF8574 `SCL` | |
| 26 | `STEP` de los 4 DRV8825 | Una sola línea compartida |
| 27 | `EN` del DRV8825 del producto 1 | Activo en LOW |
| 32 | `EN` del DRV8825 del producto 2 | |
| 33 | `EN` del DRV8825 del producto 3 | |
| 14 | `EN` del DRV8825 del producto 4 | |
| 25 | HC-SR04 `TRIG` | Directo |
| 34 | HC-SR04 `ECHO` **con divisor** | Ver abajo. Pin solo de entrada |
| 19 | Buzzer (+) | Buzzer activo de 3.3–5 V |
| 2 | LED integrado | No requiere cableado |
| VIN (5 V) | HC-SR04 `VCC`, PCF8574 `VCC` | Con el ESP32 alimentado por USB |

Pines libres para crecer: 4, 13, 35 (35 solo entrada).

## Pantalla TFT JD9853 (8 pines)

```
TFT        ESP32
VCC  ───── 3V3
GND  ───── GND
DIN  ───── 23
CLK  ───── 18
CS   ───── 5
DC   ───── 16
RST  ───── 17
BL   ───── 3V3
```

Si la imagen sale recorrida o con una franja de basura, ajustar `TFT_OFFSET_Y` en `config.h`.

## Teclado 4x4 con PCF8574

El teclado tiene 8 cables: 4 filas y 4 columnas. Conectarlos al módulo PCF8574 en este orden:

```
Teclado (de izquierda a derecha, viendo las teclas)   PCF8574
Fila 1 (1 2 3 A) ──────────────────────────────────── P0
Fila 2 (4 5 6 B) ──────────────────────────────────── P1
Fila 3 (7 8 9 C) ──────────────────────────────────── P2
Fila 4 (* 0 # D) ──────────────────────────────────── P3
Columna 1 (1 4 7 *) ───────────────────────────────── P4
Columna 2 (2 5 8 0) ───────────────────────────────── P5
Columna 3 (3 6 9 #) ───────────────────────────────── P6
Columna 4 (A B C D) ───────────────────────────────── P7

PCF8574 VCC → 5 V,  GND → GND,  SDA → 21,  SCL → 22
```

- Dirección I2C: `0x20` para PCF8574 con A0-A2 a GND; `0x38` si el chip es PCF8574**A**. Se cambia en `DIRECCION_TECLADO`. Si al arrancar sale `AVISO: no hay teclado PCF8574` por serial, la dirección o el cableado están mal.
- Si las teclas salen cambiadas, se corrige el orden en la tabla `TECLAS` de `config.h`, sin recablear.

## Motores a pasos con DRV8825 (4 productos)

Todos los drivers reciben los mismos pulsos de `STEP`; solo gira el que tiene `EN` en LOW.

```
                 ┌─────────── DRV8825 (uno por motor) ───────────┐
ESP32 26 ────────┤ STEP          VMOT ├──── +12 V  (capacitor 100 µF entre VMOT y GND)
ESP32 27/32/33/14┤ EN            GND  ├──── GND común
3V3 ─────────────┤ RST + SLP     B2 B1├──── bobina B del motor
DIR: a GND o 3V3 ┤ DIR           A1 A2├──── bobina A del motor
M2 a 3V3 ────────┤ M2 (M0 y M1 a GND) │
                 └────────────────────────────────────────────────┘
```

- **Micropasos:** `M2` en alto y `M0`, `M1` en bajo = 1/16, que es lo que espera `PASOS_POR_PRODUCTO = 3200`. Si la placa de expansión tiene interruptores, configurar 1/16 ahí.
- **RST y SLP** deben estar en alto (muchas placas de expansión ya lo hacen).
- **DIR:** fijo. Si la espiral gira al revés, mover `DIR` al otro nivel o invertir una bobina.
- **Corriente:** ajustar el potenciómetro del DRV8825 según el motor (en los módulos tipo Pololu, corriente ≈ 2 × Vref). Revisar la ficha del motor antes; con la corriente muy alta el driver y el motor se calientan.
- **Nunca** conectar o desconectar un motor con el driver energizado.

## Sensor ultrasónico HC-SR04 (5 V)

Apuntarlo **al piso de la bandeja de salida**, desde arriba. Antes de cada entrega mide la distancia al piso; cuando baja al menos `BAJA_CAIDA_CM` (3 cm), hay producto.

El pin `ECHO` saca **5 V** y el ESP32 solo aguanta 3.3 V. Usar un divisor:

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬──── ESP32 34
                         │
                       [ 2 kΩ ]
                         │
                        GND

HC-SR04 VCC → 5 V (VIN),  GND → GND,  TRIG → 25
```

(Con 1 kΩ y 2 kΩ, 5 V se vuelven ~3.3 V. También sirve 1 kΩ + 2.2 kΩ.)

## Alimentación

- **12 V, mínimo 4 A** para los DRV8825 (`VMOT`).
- El ESP32 por USB para las pruebas. En la máquina final se puede alimentar con un convertidor LM2596 de 12 V a 5 V hacia `VIN`.
- Tierra común entre todo.
