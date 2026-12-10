// Valida que un backend cumpla docs/API.md tal como lo usa el ESP32. Sin dependencias (Node 18+).
// Uso: node validar.js <BACKEND_URL> <MAQUINA_ID> <MAQUINA_CLAVE> [--mock | --sin-pago]
//   --mock      paga con POST /mock/pagar (solo contra el backend simulado)
//   --sin-pago  omite las pruebas que requieren pagar
//   (sin flag)  espera a que alguien pague el QR de verdad
const [url, id, clave, modo] = process.argv.slice(2);
if (!url || !id || !clave) {
  console.log('Uso: node validar.js <BACKEND_URL> <MAQUINA_ID> <MAQUINA_CLAVE> [--mock | --sin-pago]');
  process.exit(2);
}
const base = `${url.replace(/\/$/, '')}/api/maquinas/${id}`;
const TIMEOUT_MS = 5000; // igual que el ESP32

let fallas = 0;
const ok = (m) => console.log(`  ✔ ${m}`);
const mal = (m) => { console.log(`  ✘ ${m}`); fallas++; };
const revisar = (cond, m) => (cond ? ok(m) : mal(m));

async function pedir(metodo, ruta, cuerpo, conClave = true) {
  const inicio = Date.now();
  const r = await fetch(ruta.startsWith('http') ? ruta : base + ruta, {
    method: metodo,
    headers: { 'Content-Type': 'application/json', ...(conClave ? { 'X-Maquina-Clave': clave } : {}) },
    body: cuerpo ? JSON.stringify(cuerpo) : undefined,
    signal: AbortSignal.timeout(TIMEOUT_MS),
  });
  const ms = Date.now() - inicio;
  let json = null;
  try { json = await r.json(); } catch { /* cuerpo no JSON: se reporta abajo */ }
  if (json === null) mal(`${metodo} ${ruta} no respondió JSON (HTTP ${r.status})`);
  if (ms > 2000) console.log(`  ⚠ ${metodo} ${ruta} tardó ${ms} ms (el ESP32 corta a ${TIMEOUT_MS} ms)`);
  return { status: r.status, json: json ?? {} };
}

const esNum = (x) => typeof x === 'number' && Number.isFinite(x);
const esTexto = (x) => typeof x === 'string' && x.length > 0;

async function main() {
  console.log(`Validando ${base}\n`);

  console.log('Autenticación');
  revisar((await pedir('GET', '/config', null, false)).status === 401, 'sin X-Maquina-Clave responde 401');

  console.log('GET /config');
  const cfg = await pedir('GET', '/config');
  revisar(cfg.status === 200, `HTTP 200 (fue ${cfg.status})`);
  const carriles = cfg.json.carriles;
  revisar(Array.isArray(carriles) && carriles.length > 0, '"carriles" es un arreglo no vacío');
  for (const c of carriles ?? [])
    revisar(Number.isInteger(c.carril) && esTexto(c.nombre) && esNum(c.precio) && Number.isInteger(c.existencias),
      `carril ${c.carril}: carril(int) nombre(texto) precio(número) existencias(int)`);
  const carril = (carriles ?? []).find((c) => c.existencias > 0)?.carril;
  if (!carril) { mal('ningún carril tiene existencias; no se puede seguir'); return; }

  console.log('POST /ventas');
  revisar((await pedir('POST', '/ventas', { carril: 999 })).status === 400, 'carril inexistente responde 400');
  const crear = async () => {
    const v = await pedir('POST', '/ventas', { carril });
    revisar(v.status === 200, `HTTP 200 (fue ${v.status})`);
    revisar(esTexto(v.json.ventaId), '"ventaId" es texto');
    revisar(esTexto(v.json.qr), `"qr" es texto (${v.json.qr?.length ?? 0} caracteres)`);
    revisar(esNum(v.json.monto), '"monto" es número');
    revisar(Number.isInteger(v.json.expiraEnSeg) && v.json.expiraEnSeg > 0, '"expiraEnSeg" es entero > 0');
    if (v.json.qr?.length > 300) console.log('  ⚠ "qr" muy largo: puede no leerse en la OLED');
    return v.json;
  };
  const v1 = await crear();

  console.log('GET /ventas/{ventaId}');
  const e1 = await pedir('GET', `/ventas/${v1.ventaId}`);
  revisar(e1.status === 200 && e1.json.estado === 'pendiente', `venta nueva está "pendiente" (fue ${JSON.stringify(e1.json)})`);
  revisar((await pedir('GET', '/ventas/no-existe-123')).status === 404, 'venta inexistente responde 404');

  console.log('POST /ventas/{ventaId}/cancelar');
  const c1 = await pedir('POST', `/ventas/${v1.ventaId}/cancelar`);
  revisar(c1.status === 200 && c1.json.ok === true, 'responde { ok: true }');
  revisar((await pedir('GET', `/ventas/${v1.ventaId}`)).json.estado === 'cancelada', 'después queda "cancelada"');
  revisar((await pedir('POST', `/ventas/${v1.ventaId}/cancelar`)).status === 200, 'cancelar dos veces no falla');

  if (modo === '--sin-pago') { console.log('\n(--sin-pago: se omiten pago y entrega)'); return; }

  console.log('Pago');
  const v2 = await crear();
  revisar((await pedir('POST', `/ventas/${v2.ventaId}/entrega`, { resultado: 'entregado' })).status === 409,
    'entrega de venta NO pagada responde 409');
  if (modo === '--mock') await pedir('POST', `${url.replace(/\/$/, '')}/mock/pagar/${v2.ventaId}`);
  else console.log(`  → Paga ahora este QR (${v2.monto} MXN, ${v2.expiraEnSeg} s):\n    ${v2.qr}`);
  let estado;
  const limite = Date.now() + v2.expiraEnSeg * 1000;
  while (Date.now() < limite) { // mismo polling que el ESP32
    estado = await pedir('GET', `/ventas/${v2.ventaId}`);
    if (estado.json.estado !== 'pendiente') break;
    await new Promise((r) => setTimeout(r, 2000));
  }
  revisar(estado.json.estado === 'pagada', `cambia a "pagada" (fue "${estado.json.estado}")`);
  const up = estado.json.urlPuntos;
  revisar(up === undefined || /^https?:\/\//.test(up), `"urlPuntos" ausente o URL válida (${up ?? 'ausente'})`);
  if (up?.length > 80) console.log('  ⚠ "urlPuntos" larga: mejor < 60 caracteres');
  revisar((await pedir('POST', `/ventas/${v2.ventaId}/cancelar`)).status === 409, 'cancelar venta pagada responde 409');

  console.log('POST /ventas/{ventaId}/entrega');
  revisar((await pedir('POST', `/ventas/${v2.ventaId}/entrega`, { resultado: 'otro' })).status === 400, 'resultado inválido responde 400');
  const en = await pedir('POST', `/ventas/${v2.ventaId}/entrega`, { resultado: 'entregado' });
  revisar(en.status === 200 && en.json.ok === true, 'responde { ok: true }');
  revisar((await pedir('POST', `/ventas/${v2.ventaId}/entrega`, { resultado: 'entregado' })).status === 200,
    'reportar dos veces no falla (el ESP32 reintenta)');
  const despues = (await pedir('GET', '/config')).json.carriles.find((c) => c.carril === carril);
  const antes = carriles.find((c) => c.carril === carril);
  revisar(despues.existencias === antes.existencias - 1, `existencias bajan 1 (de ${antes.existencias} a ${despues.existencias})`);
}

main()
  .catch((e) => mal(`error de red: ${e.message}`))
  .finally(() => {
    console.log(fallas ? `\n${fallas} prueba(s) fallaron` : '\nTodo cumple el contrato ✔');
    process.exit(fallas ? 1 : 0);
  });
