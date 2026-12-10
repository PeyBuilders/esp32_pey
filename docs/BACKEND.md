# Guía para el backend: conectar con la máquina (ESP32)

Todo lo que el backend necesita para que el ESP32 funcione a la primera. El contrato exacto (rutas, campos, errores) está en [API.md](API.md); esta guía es el checklist y cómo comprobarlo.

## 1. Qué tiene que existir en el backend

Las 5 rutas de [API.md](API.md), todas bajo `/api/maquinas/{id}`:

| Ruta | Lo usa el ESP32 para |
| --- | --- |
| `GET  /config` | Saber nombres, precios y existencias al encender |
| `POST /ventas` | Pedir el cobro CoDi (aquí el backend llama a Pey) |
| `GET  /ventas/{ventaId}` | Saber si ya se pagó (cada 2 s) |
| `POST /ventas/{ventaId}/entrega` | Avisar si el producto cayó (`entregado`) o no (`fallo`) |
| `POST /ventas/{ventaId}/cancelar` | El cliente se arrepintió antes de pagar |

Además, el **webhook de Pey** (ruta que define el backend, el ESP32 no la conoce) debe cambiar la venta de `pendiente` a `pagada`.

## 2. Datos que hay que compartir con IoT (Fernando)

Pasarlos por mensaje privado, **no** subirlos a ningún repo:

| Dato | Ejemplo | Notas |
| --- | --- | --- |
| `BACKEND_URL` | `https://algo.onrender.com` o `http://192.168.1.50:3000` | Si es la laptop: misma red WiFi que el ESP32, y su IP local, no `localhost` |
| `MAQUINA_ID` | `maq-01` | El `{id}` de las rutas |
| `MAQUINA_CLAVE` | salida de `openssl rand -hex 16` | Variable de entorno en el backend. **No** es la credencial de Pey |
| Ejemplo real de `qr` | el texto que devuelve Pey | Para medir si se lee en la pantalla |

## 3. Reglas que más fácil se rompen

1. **El encabezado es `X-Maquina-Clave`** (exacto). Sin él o con valor incorrecto → `401`.
2. **Las rutas empiezan con `/api/maquinas/{id}`**. Ojo con prefijos extra (`/v1`, `/backend`) o barras al final.
3. **Números como números**: `"precio": 15.0`, no `"15.00"`. `carril`, `existencias` y `expiraEnSeg` enteros.
4. **Nombres de campos exactos**, con estas mayúsculas: `ventaId`, `expiraEnSeg`, `urlPuntos`.
5. **Estados en minúsculas**: `pendiente`, `pagada`, `vencida`, `cancelada`.
6. **Errores también en JSON** (`{ "error": "..." }`), nunca una página HTML.
7. **Responder en menos de 5 s.** En `POST /ventas` la llamada a Pey cuenta dentro de ese tiempo.
8. **`entrega` es idempotente**: el segundo reporte de la misma venta responde `200` y no descuenta de nuevo.
9. **`cancelar` sobre una venta `pagada` → `409 ya_pagada`**, nunca cancelarla.
10. **Vencer las ventas**: pasado `expiraEnSeg`, una venta `pendiente` responde `vencida`.

## 4. Comprobarlo con el validador

En este repo, `mock-backend/validar.js` hace exactamente las peticiones que hará el ESP32 y revisa cada respuesta. No necesita instalar nada (Node 18+).

```bash
git clone https://github.com/PeyBuilders/esp32_pey.git
cd esp32_pey/mock-backend

# Sin pagar (revisa todo menos pago y entrega):
node validar.js http://localhost:3000 maq-01 <MAQUINA_CLAVE> --sin-pago

# Completo: crea un cobro, imprime el QR y espera a que alguien lo pague de verdad:
node validar.js https://tu-backend.com maq-01 <MAQUINA_CLAVE>
```

Ejemplo de salida:

```
POST /ventas
  ✔ carril inexistente responde 400
  ✔ "qr" es texto (201 caracteres)
  ✘ "expiraEnSeg" es entero > 0
...
1 prueba(s) fallaron
```

Cada `✘` dice qué regla no se cumple. Cuando termine en `Todo cumple el contrato ✔`, el ESP32 se puede conectar.

> La prueba completa hace un cobro CoDi real y descuenta 1 existencia del carril. Usar un producto de prueba con precio bajo.

## 5. Backend simulado de referencia

`mock-backend/server.js` es una implementación completa del contrato en memoria (Express). Sirve como ejemplo de código y para que IoT pruebe sin depender del backend real:

```bash
cd mock-backend
npm install
npm start                      # http://<ip-local>:3000, clave "clave-de-prueba"
AUTO_PAGO_SEG=8 npm start      # las ventas se pagan solas a los 8 s
curl -X POST http://localhost:3000/mock/pagar/<ventaId>   # simula el webhook de Pey
```

El simulado pasa el validador: `node validar.js http://localhost:3000 maq-01 clave-de-prueba --mock`.
