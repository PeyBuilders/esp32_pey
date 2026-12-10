# Expendedora CoDi — firmware IoT (ESP32)

Firmware de una máquina expendedora de 4 productos que cobra con **CoDi** (vía Pey) para el Hackatón México 2026. El cliente teclea el código del producto, paga escaneando un QR con la app de su banco y la máquina entrega el producto.

Este repositorio es **solo la parte IoT**. El backend que habla con Pey vive en otro repositorio y se comunica con el ESP32 por HTTP según [docs/API.md](docs/API.md).

```
Cliente ──teclea 2 #──▶ ESP32 ──POST /ventas──▶ Backend ──▶ Pey (CoDi)
        ◀──QR en pantalla──    ◀──qr, ventaId──
Cliente paga con su banco ─────────────────────▶ Pey ──webhook──▶ Backend
                        ESP32 ──GET /ventas/{id} cada 2 s──▶ "pagada"
                        motor gira 1 vuelta, el sensor confirma ──POST /entrega──▶
```

## Hardware

| Pieza | Modelo |
| --- | --- |
| Microcontrolador | ESP32 DevKit (38 pines) |
| Pantalla | TFT 2.01" 240×296, controlador JD9853, SPI |
| Selección | Teclado 4×4 con módulo PCF8574 (I2C) |
| Motores | 4 motores a pasos NEMA 17 con DRV8825 (1 producto = 1 vuelta) |
| Sensor | HC-SR04 apuntando a la bandeja de salida |
| Mecánica | Espirales del diseño [Full-size modular vending machine](https://makerworld.com/es/models/2380835) |

Pines, diagramas y advertencias (divisor de voltaje del HC-SR04, micropasos del DRV8825): **[docs/CABLEADO.md](docs/CABLEADO.md)**.

## Preparar el entorno

```bash
pipx install platformio           # o: pip install platformio
cp include/secrets.example.h include/secrets.h   # y llenarlo (no se sube a git)
```

`include/secrets.h`:

| Constante | Qué es |
| --- | --- |
| `WIFI_SSID`, `WIFI_PASS` | Red WiFi de **2.4 GHz** (el ESP32 no ve redes de 5 GHz) |
| `BACKEND_URL` | `http://<IP de tu laptop>:3000` para el simulado, o la URL del backend real |
| `MAQUINA_ID`, `MAQUINA_CLAVE` | Las que te dé el backend (`maq-01` / `clave-de-prueba` en el simulado). La clave **no** es de Pey |

En el simulador (PC) también hacen falta SDL2 y libcurl (`pacman -S sdl2 curl`, `apt install libsdl2-dev libcurl4-openssl-dev`).

## Probar sin hardware: simulador

La misma lógica del firmware corre en una ventana de la PC del tamaño de la pantalla real.

```bash
cd mock-backend && npm install && AUTO_PAGO_SEG=8 npm start   # terminal 1
pio run -e simulador -t exec                                   # terminal 2
```

| Tecla | Simula |
| --- | --- |
| `0`–`9` | Teclado de la máquina |
| `Enter` / `Retroceso` | `#` (confirmar) / `*` (borrar o cancelar) |
| `S` (mantener mientras gira) | Hay producto en la bandeja |

Motores, LED y buzzer aparecen en el título de la ventana y en la terminal.

## Subir al ESP32

```bash
pio run -e esp32 -t upload -t monitor
```

Si el backend corre en tu laptop y el ESP32 no lo alcanza (`GET /config fallo (HTTP -1)`), abre el puerto en el firewall solo para tu red: `sudo ufw allow from 192.168.1.0/24 to any port 3000 proto tcp`.

### Consola de pruebas (monitor serial, 115200)

| Comando | Qué hace |
| --- | --- |
| `motor <1-4>` | Una vuelta con ese motor |
| `dist` | Distancia del HC-SR04 durante 10 s (`-1` = sin eco) |
| `teclado` | Muestra las teclas presionadas durante 10 s |
| `i2c` | Busca dispositivos I2C (el PCF8574 suele estar en `0x20` o `0x38`) |
| `qr <texto>` | Dibuja un QR para probarlo con el celular |
| `wifi` | Red, IP e intensidad de señal |
| `venta <carril>` | Inicia una venta como si se tecleara el código + `#` |
| `tecla <c>` | Simula presionar una tecla |
| `mem` | Memoria libre (para detectar fugas) |

## Pruebas

| Qué | Cómo |
| --- | --- |
| Un backend cumple el contrato | `node mock-backend/validar.js <URL> <MAQUINA_ID> <CLAVE> [--sin-pago]` — ver [docs/BACKEND.md](docs/BACKEND.md) |
| Robustez del firmware en el ESP32 real | `~/.local/share/pipx/venvs/platformio/bin/python pruebas/robustez.py` (20 ventas seguidas, cancelar, agotado, backend caído, cobro vencido, reinicios a media venta, fugas de memoria) |

## Garantías del firmware

- **Nunca entrega dos veces la misma venta**, aunque se reinicie: el `ventaId` se guarda en NVS antes de mover el motor.
- **Si se reinicia esperando el pago**, al volver consulta esa venta: si ya se pagó la entrega; si no, la cancela.
- **Un error de red no cancela la venta**: reintenta hasta que el cobro expire.
- **Si pagan justo al presionar `*`**, gana el pago y se entrega.

## Estructura

```
include/config.h        pines, tiempos, número de productos
include/secrets.h       WiFi, backend y clave de la máquina (no se sube)
src/maquina.cpp         máquina de estados y llamadas al backend (igual en ESP32 y simulador)
src/pantalla.cpp        pantallas y QR (LovyanGFX)
src/hal.h               interfaz del hardware
src/hal_esp32.cpp       implementación real: pines, WiFi, HTTP, NVS
src/hal_pc.cpp          implementación del simulador: teclado de la PC, curl, archivos
src/consola.cpp         consola de pruebas por serial
lib/QRCode/             ricmoo/QRCode (MIT) parchada para GCC 14
mock-backend/           backend simulado (server.js) y validador del contrato (validar.js)
pruebas/robustez.py     pruebas automáticas contra el ESP32 real
docs/                   API.md, BACKEND.md, CABLEADO.md
```

## Créditos

- Mecánica: [Full-size modular vending machine](https://makerworld.com/es/models/2380835) y [kreativwelt3d/ESP32-Vending-Machine](https://github.com/kreativwelt3d/ESP32-Vending-Machine) (MIT).
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX), [ArduinoJson](https://arduinojson.org/), [ricmoo/QRCode](https://github.com/ricmoo/QRCode).
