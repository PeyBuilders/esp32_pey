# Contrato HTTP: ESP32 ↔ backend

El ESP32 de la máquina expendedora habla **solo** con nuestro backend por HTTP(S) y JSON. El backend es el único que habla con Pey y recibe su webhook.

## Reglas generales

- Base: `BACKEND_URL` (ej. `https://mi-backend.com`). Todas las rutas empiezan con `/api/maquinas/{id}`, donde `{id}` es el `MAQUINA_ID` (ej. `maq-01`).
- **Todas** las peticiones llevan el encabezado `X-Maquina-Clave: <clave>`. Es una clave propia de la máquina, **no** una credencial de Pey. Si falta o es incorrecta, responder `401`.
- Cuerpos en JSON (`Content-Type: application/json`). Montos en pesos MXN como número (`15.0`).
- El ESP32 consulta el estado de la venta **cada 2 segundos** (polling). No hay push hacia el ESP32.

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

- `qr`: texto **exacto** que va dentro del código QR. El firmware no lo interpreta, solo lo dibuja. Su formato lo define el backend según Pey.
- Sin existencias: `409` con `{ "error": "sin_existencias" }`.

### 3. `GET /api/maquinas/{id}/ventas/{ventaId}`

Polling cada 2 s.

```json
{ "estado": "pendiente" }
```

Estados: `pendiente`, `pagada`, `vencida`, `cancelada`.

Cuando el estado es `pagada`, el backend **puede** incluir el campo opcional `urlPuntos`:

```json
{ "estado": "pagada", "urlPuntos": "https://puntos.ejemplo.com/v/abc123" }
```

- `urlPuntos` *(opcional, string)*: URL de la página de puntos de esta compra. Si viene, después de entregar el producto la pantalla muestra un segundo QR "Escanea para ver tus puntos" durante unos segundos. Si no viene o está vacío, la máquina simplemente vuelve a la espera.
- **Que sea corta** (idealmente < 60 caracteres) para que el QR se lea bien en pantallas pequeñas.
- La app del banco no redirige después de pagar con CoDi, por eso se usa un QR aparte que el cliente escanea con la cámara.
- Cómo se identifica al cliente y se calculan los puntos lo decide el área de puntos; el ESP32 solo dibuja la URL.

### 4. `POST /api/maquinas/{id}/ventas/{ventaId}/entrega`

Resultado de la entrega física.

Petición:
```json
{ "resultado": "entregado" }
```

`resultado`: `entregado` o `fallo`. Respuesta: `{ "ok": true }`.

### 5. `POST /api/maquinas/{id}/ventas/{ventaId}/cancelar`

El cliente canceló antes de pagar (mantuvo el botón 3 s). Respuesta: `{ "ok": true }`.

## Notas para el backend

- Si el ESP32 se reinicia, puede volver a consultar una venta ya `pagada`. El firmware recuerda el último `ventaId` entregado y **no** vuelve a dispensar; el backend no tiene que hacer nada especial.
- Un error de red durante el polling no cancela la venta: el ESP32 reintenta hasta `expiraEnSeg`. La venta debe pasar a `vencida` del lado del backend al expirar.
- Sugerencia (a acordar): descontar existencias al recibir `entrega` con `entregado`, no al crear la venta.
