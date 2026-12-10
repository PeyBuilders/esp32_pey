# Contrato HTTP: ESP32 ↔ backend

El ESP32 de la máquina expendedora habla **solo** con nuestro backend por HTTP(S) y JSON. El backend es el único que habla con Pey y recibe su webhook.

> Este contrato está implementado en `mock-backend/server.js` y se verifica con `mock-backend/validar.js`. Ver [BACKEND.md](BACKEND.md).

## Reglas generales

- Base: `BACKEND_URL` (ej. `https://mi-backend.com`). Todas las rutas empiezan con `/api/maquinas/{id}`, donde `{id}` es el `MAQUINA_ID` (ej. `maq-01`).
- **Todas** las peticiones llevan el encabezado `X-Maquina-Clave: <clave>`. Es una clave propia de la máquina, **no** una credencial de Pey.
- Cuerpos en JSON (`Content-Type: application/json`), también en los errores. Montos en pesos MXN como número (`15.0`, no `"15.00"`).
- El ESP32 consulta el estado de la venta **cada 2 segundos** (polling). No hay push hacia el ESP32.
- El ESP32 espera **máximo 5 s** por respuesta; si tarda más, lo toma como error de red y reintenta.

## Errores comunes a todas las rutas

| Caso | HTTP | Cuerpo |
| --- | --- | --- |
| Falta `X-Maquina-Clave` o es incorrecta | `401` | `{ "error": "clave_invalida" }` |
| `{id}` no es una máquina conocida | `404` | `{ "error": "maquina_no_encontrada" }` |
| `{ventaId}` no existe | `404` | `{ "error": "venta_no_encontrada" }` |

## Rutas

### 1. `GET /api/maquinas/{id}/config`

Al encender. Nombres, precios y existencias por carril.

```json
{
  "carriles": [
    { "carril": 1, "nombre": "Chocolate", "precio": 15.0, "existencias": 8 },
    { "carril": 2, "nombre": "Papas",     "precio": 18.0, "existencias": 5 }
  ]
}
```

Tipos: `carril` entero (1, 2, …), `nombre` texto, `precio` número, `existencias` entero.

### 2. `POST /api/maquinas/{id}/ventas`

Pide un cobro CoDi para un carril.

Petición:
```json
{ "carril": 1 }
```

Respuesta `200`:
```json
{ "ventaId": "abc123", "qr": "<texto del QR CoDi>", "monto": 15.0, "expiraEnSeg": 120 }
```

- `qr`: texto **exacto** que va dentro del código QR. El firmware no lo interpreta, solo lo dibuja. Su formato lo define el backend según Pey. Mientras más corto, mejor se lee (ideal < 300 caracteres).
- `expiraEnSeg`: entero > 0. El ESP32 muestra la cuenta regresiva y deja de consultar al llegar a 0.

| Error | HTTP | Cuerpo |
| --- | --- | --- |
| Carril que no existe | `400` | `{ "error": "carril_invalido" }` |
| Carril sin existencias | `409` | `{ "error": "sin_existencias" }` |

### 3. `GET /api/maquinas/{id}/ventas/{ventaId}`

Polling cada 2 s.

```json
{ "estado": "pendiente" }
```

Estados: `pendiente`, `pagada`, `vencida`, `cancelada`. Una venta `pendiente` cuyo tiempo ya pasó debe responder `vencida`.

Cuando el estado es `pagada`, el backend **puede** incluir el campo opcional `urlPuntos`:

```json
{ "estado": "pagada", "urlPuntos": "https://puntos.ejemplo.com/v/abc123" }
```

- `urlPuntos` *(opcional, string, debe empezar con `http://` o `https://`)*: URL de la página de puntos de esta compra. Si viene, después de entregar el producto la pantalla muestra un segundo QR "Escanea para ver tus puntos" durante unos segundos. Si no viene, la máquina vuelve a la espera.
- **Que sea corta** (idealmente < 60 caracteres) para que el QR se lea bien en pantallas pequeñas.
- La app del banco no redirige después de pagar con CoDi, por eso se usa un QR aparte que el cliente escanea con la cámara.
- Cómo se identifica al cliente y se calculan los puntos lo decide el área de puntos; el ESP32 solo dibuja la URL.

### 4. `POST /api/maquinas/{id}/ventas/{ventaId}/entrega`

Resultado de la entrega física.

Petición:
```json
{ "resultado": "entregado" }
```

`resultado`: `entregado` o `fallo`. Respuesta `200`: `{ "ok": true }`.

- **Idempotente:** si el ESP32 no recibió la respuesta, reenvía el mismo reporte. Un segundo reporte de la misma venta responde `200 { "ok": true }` y **no** descuenta existencias otra vez.

| Error | HTTP | Cuerpo |
| --- | --- | --- |
| `resultado` distinto de `entregado`/`fallo` | `400` | `{ "error": "resultado_invalido" }` |
| La venta no está `pagada` | `409` | `{ "error": "no_pagada" }` |

### 5. `POST /api/maquinas/{id}/ventas/{ventaId}/cancelar`

El cliente canceló antes de pagar (mantuvo el botón 3 s). Respuesta `200`: `{ "ok": true }`.

- Cancelar una venta `pendiente` la deja `cancelada`. Si ya estaba `cancelada` o `vencida`, responde `200 { "ok": true }` sin cambiar nada.
- **Si ya está `pagada`, responde `409 { "error": "ya_pagada" }`.** Pasa cuando el cliente paga justo mientras mantiene el botón: el ESP32 entonces entrega el producto en vez de cancelar. Nunca convertir una venta pagada en cancelada.

## Notas para el backend

- Si el ESP32 se reinicia, puede volver a consultar una venta ya `pagada`. El firmware recuerda el último `ventaId` entregado y **no** vuelve a dispensar; el backend no tiene que hacer nada especial.
- Un error de red durante el polling no cancela la venta: el ESP32 reintenta hasta `expiraEnSeg`.
- Las existencias se descuentan al recibir `entrega` con `entregado` (no al crear la venta), así un cobro vencido o cancelado no consume producto.
