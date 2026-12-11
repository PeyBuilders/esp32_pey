// Backend simulado: implementa docs/API.md en memoria para probar el firmware sin el backend real.
// Uso: npm start   (variables: PUERTO=3000, MAQUINA_ID=maq-01, MAQUINA_CLAVE=clave-de-prueba, AUTO_PAGO_SEG=8)
const express = require('express');
const os = require('os');
const crypto = require('crypto');

const PUERTO = Number(process.env.PUERTO || 3000);
const MAQUINA_ID = process.env.MAQUINA_ID || 'maq-01';
const MAQUINA_CLAVE = process.env.MAQUINA_CLAVE || 'clave-de-prueba';
const AUTO_PAGO_SEG = Number(process.env.AUTO_PAGO_SEG || 0);
const EXPIRA_SEG = Number(process.env.EXPIRA_SEG || 120);

const carriles = [
  { carril: 1, nombre: 'Chocolate', precio: 15.0, existencias: 8 },
  { carril: 2, nombre: 'Papas', precio: 18.0, existencias: 5 },
  { carril: 3, nombre: 'Galletas', precio: 12.0, existencias: 6 },
  { carril: 4, nombre: 'Refresco', precio: 20.0, existencias: 0 }, // agotado, para probar ese caso
];
const ventas = new Map(); // ventaId -> { carril, monto, estado, expira, resultado }

const app = express();
app.use(express.json());

app.use((req, res, next) => {
  console.log(new Date().toISOString(), req.method, req.originalUrl, JSON.stringify(req.body ?? {}));
  next();
});

// Página de puntos de mentira para probar el QR de urlPuntos
app.get('/puntos/:ventaId', (req, res) => res.send(`<h1>Ganaste 10 puntos</h1><p>Venta ${req.params.ventaId}</p>`));

// Simula el webhook de Pey
app.post('/mock/pagar/:ventaId', (req, res) => {
  const v = ventas.get(req.params.ventaId);
  if (!v) return res.status(404).json({ error: 'venta_no_encontrada' });
  if (v.estado === 'pendiente') v.estado = 'pagada';
  res.json({ ok: true, estado: v.estado });
});

const api = express.Router({ mergeParams: true });

api.use((req, res, next) => {
  if (req.get('X-Maquina-Clave') !== MAQUINA_CLAVE) return res.status(401).json({ error: 'clave_invalida' });
  if (req.params.id !== MAQUINA_ID) return res.status(404).json({ error: 'maquina_no_encontrada' });
  next();
});

// La expiración se evalúa al leer, sin timers
function venta(req, res) {
  const v = ventas.get(req.params.ventaId);
  if (!v) { res.status(404).json({ error: 'venta_no_encontrada' }); return null; }
  if (v.estado === 'pendiente' && Date.now() > v.expira) v.estado = 'vencida';
  return v;
}

api.get('/config', (req, res) => res.json({ carriles }));

api.post('/ventas', (req, res) => {
  const c = carriles.find((x) => x.carril === req.body?.carril);
  if (!c) return res.status(400).json({ error: 'carril_invalido' });
  if (c.existencias <= 0) return res.status(409).json({ error: 'sin_existencias' });
  const ventaId = crypto.randomBytes(6).toString('hex');
  ventas.set(ventaId, { carril: c.carril, monto: c.precio, estado: 'pendiente', expira: Date.now() + EXPIRA_SEG * 1000 });
  if (AUTO_PAGO_SEG > 0) setTimeout(() => { const v = ventas.get(ventaId); if (v.estado === 'pendiente') v.estado = 'pagada'; }, AUTO_PAGO_SEG * 1000);
  // ~200 caracteres, como un QR CoDi largo, para medir si se lee en la pantalla
  const qr = `MOCK-CODI|venta=${ventaId}|monto=${c.precio.toFixed(2)}|` + 'X'.repeat(160);
  res.json({ ventaId, qr, monto: c.precio, expiraEnSeg: EXPIRA_SEG });
});

api.get('/ventas/:ventaId', (req, res) => {
  const v = venta(req, res);
  if (!v) return;
  const cuerpo = { estado: v.estado };
  if (v.estado === 'pagada') cuerpo.urlPuntos = `http://${ipLocal()}:${PUERTO}/puntos/${req.params.ventaId}`;
  res.json(cuerpo);
});

api.post('/ventas/:ventaId/entrega', (req, res) => {
  const v = venta(req, res);
  if (!v) return;
  const r = req.body?.resultado;
  if (r !== 'entregado' && r !== 'fallo') return res.status(400).json({ error: 'resultado_invalido' });
  if (v.estado !== 'pagada') return res.status(409).json({ error: 'no_pagada' });
  if (!v.resultado) { // idempotente: un reporte repetido no descuenta dos veces
    v.resultado = r;
    if (r === 'entregado') carriles.find((x) => x.carril === v.carril).existencias--;
  }
  res.json({ ok: true });
});

api.post('/ventas/:ventaId/cancelar', (req, res) => {
  const v = venta(req, res);
  if (!v) return;
  if (v.estado === 'pagada') return res.status(409).json({ error: 'ya_pagada' });
  if (v.estado === 'pendiente') v.estado = 'cancelada';
  res.json({ ok: true });
});

app.use('/api/maquinas/:id', api);

function ipLocal() {
  for (const lista of Object.values(os.networkInterfaces()))
    for (const i of lista) if (i.family === 'IPv4' && !i.internal) return i.address;
  return 'localhost';
}

app.listen(PUERTO, () => {
  console.log(`Mock backend en http://${ipLocal()}:${PUERTO}  (máquina ${MAQUINA_ID}, clave ${MAQUINA_CLAVE})`);
  if (AUTO_PAGO_SEG) console.log(`Auto pago a los ${AUTO_PAGO_SEG} s`);
});
