"""Pruebas de robustez del firmware en el ESP32 real, sin motores, sensor ni pantalla.

Levanta el backend simulado, controla el ESP32 por la consola serial y revisa lo que pasa.
Uso (desde la raíz del repo, con el ESP32 conectado y el mismo WiFi que la laptop):
    ~/.local/share/pipx/venvs/platformio/bin/python pruebas/robustez.py [--ventas 20] [--puerto /dev/ttyUSB0]

Sin sensor conectado, cada entrega termina en "fallo": es lo esperado y no cuenta como error.
"""
import argparse, json, os, re, signal, subprocess, sys, time, urllib.request
import serial

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("--puerto", default="/dev/ttyUSB0")
ap.add_argument("--ventas", type=int, default=20)
args = ap.parse_args()

EXPIRA = 30
MOCK = "http://localhost:3000"
resultados = []


def registrar(nombre, ok, detalle=""):
    resultados.append((nombre, ok))
    print(f"{'✔' if ok else '✘'} {nombre}{' — ' + detalle if detalle else ''}", flush=True)


# --- backend simulado ---------------------------------------------------------
log_mock = open("/tmp/robustez_mock.log", "w")
mock = subprocess.Popen(["node", "server.js"], cwd=os.path.join(RAIZ, "mock-backend"),
                        env={**os.environ, "EXPIRA_SEG": str(EXPIRA)}, stdout=log_mock, stderr=subprocess.STDOUT)
time.sleep(1.5)
if mock.poll() is not None:
    sys.exit("El backend simulado no arrancó (¿el puerto 3000 ya está ocupado?). Ver /tmp/robustez_mock.log")


def peticiones(patron):
    """Cuántas peticiones del log del mock coinciden con el patrón."""
    with open("/tmp/robustez_mock.log") as f:
        return sum(1 for l in f if re.search(patron, l))


def pagar(venta):
    if not venta:
        return
    urllib.request.urlopen(urllib.request.Request(f"{MOCK}/mock/pagar/{venta}", method="POST")).read()


# --- ESP32 por serial ---------------------------------------------------------
esp = serial.Serial()
esp.port, esp.baudrate, esp.timeout = args.puerto, 115200, 0.1
esp.dtr = esp.rts = False  # si no, la placa se queda en modo de descarga al abrir el puerto
esp.open()
pendiente = ""
reinicios = 0           # reinicios vistos en el serial ("rst:0x...")
reinicios_provocados = 0


def lineas(segundos):
    global pendiente
    fin = time.time() + segundos
    while time.time() < fin:
        pendiente += esp.read(512).decode(errors="replace")
        while "\n" in pendiente:
            l, pendiente = pendiente.split("\n", 1)
            if "rst:0x" in l:
                global reinicios
                reinicios += 1
            if "Backtrace" in l or "assert failed" in l or "Guru Meditation" in l:
                print("   ⚠ CRASH:", l.strip()[:150], flush=True)
            yield l.strip()


def esperar(patron, segundos):
    """Lee hasta que una línea coincide con el patrón. Devuelve el match o None."""
    for l in lineas(segundos):
        m = re.search(patron, l)
        if m:
            return m
    return None


def enviar(cmd):
    esp.write((cmd + "\n").encode())


def reiniciar_esp():
    global reinicios_provocados
    reinicios_provocados += 1
    esp.rts = True
    time.sleep(0.1)
    esp.rts = False


def venta_nueva(carril=1):
    enviar(f"venta {carril}")
    m = esperar(r"\[api\] venta (\w+)", 10)
    return m.group(1) if m else None


def a_espera(segundos=20):
    return esperar(r"-> ESPERA$", segundos) is not None


try:
    reiniciar_esp()
    registrar("Arranca, carga config y queda en ESPERA", a_espera(20))

    enviar("mem")
    m = esperar(r"Heap libre: (\d+)", 3)
    heap_inicial = int(m.group(1)) if m else 0

    # 1. Muchas ventas seguidas ------------------------------------------------
    ok_ventas = 0
    for i in range(args.ventas):
        v = venta_nueva()
        ok = False
        if v and esperar(r"-> ESPERANDO_PAGO", 5):
            pagar(v)
            ok = bool(esperar(r"-> DISPENSANDO", 6) and a_espera(12) and peticiones(f"{v}/entrega") == 1)
        ok_ventas += ok
        print(f"   venta {i + 1}/{args.ventas}: {'ok' if ok else 'FALLÓ'}", flush=True)
        if not ok:
            a_espera(40)  # dejar que la máquina se recupere antes de la siguiente
    enviar("mem")
    m = esperar(r"Heap libre: (\d+) bytes, minimo historico: (\d+)", 3)
    heap_final, heap_min = (int(m.group(1)), int(m.group(2))) if m else (0, 0)
    registrar(f"{args.ventas} ventas seguidas sin fallas", ok_ventas == args.ventas, f"{ok_ventas}/{args.ventas}")
    registrar("Sin fuga de memoria", heap_final >= heap_inicial - 4096,
              f"heap {heap_inicial} → {heap_final} bytes, mínimo {heap_min}")

    # 2. Selección por teclado -------------------------------------------------
    antes = peticiones(r"POST /api/maquinas/maq-01/ventas ")
    enviar("tecla 9"); time.sleep(0.2); enviar("tecla #")
    time.sleep(1)
    registrar("Código inexistente (9 #) no crea cobro", peticiones(r"POST /api/maquinas/maq-01/ventas ") == antes)
    a_espera(6)
    enviar("tecla 2"); time.sleep(0.2); enviar("tecla #")
    m = esperar(r"\[api\] venta (\w+)", 8)
    registrar("Teclear 2 # crea un cobro del carril 2", m is not None and peticiones(r'"carril":2') >= 1)

    # 3. Cancelar con * ---------------------------------------------------------
    if m:
        esperar(r"-> ESPERANDO_PAGO", 3)
        enviar("tecla *")
        registrar("* cancela el cobro", a_espera(8) and peticiones(f"{m.group(1)}/cancelar") == 1)

    # 4. Agotado (carril 4 tiene 0 existencias en el mock) -----------------------
    antes = peticiones(r"POST /api/maquinas/maq-01/ventas ")
    enviar("venta 4")
    registrar("Producto agotado no crea cobro", a_espera(8) and peticiones(r"POST /api/maquinas/maq-01/ventas ") == antes)

    # 5. Pagan justo al presionar * (la cancelación debe perder) ------------------
    v = venta_nueva()
    esperar(r"-> ESPERANDO_PAGO", 3)
    pagar(v)
    enviar("tecla *")
    ok = esperar(r"-> DISPENSANDO|Cancelado|-> MENSAJE", 8)
    registrar("Si ya pagaron, * no cancela y se entrega", ok is not None and "DISPENSANDO" in ok.group(0))
    a_espera(12)

    # 6. Backend congelado durante el cobro -------------------------------------
    v = venta_nueva()
    esperar(r"-> ESPERANDO_PAGO", 3)
    mock.send_signal(signal.SIGSTOP)
    time.sleep(10)  # varias consultas fallan por timeout
    mock.send_signal(signal.SIGCONT)
    pagar(v)
    registrar("Sobrevive al backend caído y entrega al volver", esperar(r"-> DISPENSANDO", 15) is not None)
    a_espera(12)

    # 7. Cobro vencido ----------------------------------------------------------
    v = venta_nueva()
    esperar(r"-> ESPERANDO_PAGO", 3)
    registrar(f"Cobro sin pagar vence (~{EXPIRA} s) y vuelve a ESPERA",
              esperar(r"ESPERANDO_PAGO -> MENSAJE", EXPIRA + 15) is not None and a_espera(6))

    # 8. Reinicio esperando pago; pagan mientras arranca -------------------------
    v = venta_nueva()
    esperar(r"-> ESPERANDO_PAGO", 3)
    reiniciar_esp()
    time.sleep(0.5)
    pagar(v)
    ok = esperar(r"se entrega ahora", 20) and a_espera(15)
    registrar("Reinicio a media venta pagada: la retoma y entrega 1 vez",
              bool(ok) and peticiones(f"{v}/entrega") == 1)

    # 9. Reinicio durante la entrega: no debe volver a girar -----------------------
    v = venta_nueva()
    esperar(r"-> ESPERANDO_PAGO", 3)
    pagar(v)
    esperar(r"-> DISPENSANDO", 6)
    reiniciar_esp()
    giro_otra_vez = False
    for l in lineas(15):
        if "DISPENSANDO" in l:
            giro_otra_vez = True
        if l.endswith("-> ESPERA"):
            break
    registrar("Reinicio durante la entrega: NO entrega dos veces", not giro_otra_vez)
    registrar("...y reporta la venta interrumpida como fallo", peticiones(f'{v}/entrega .*"fallo"') >= 1)

    # 10. Reinicio con la máquina en espera: arranca limpio ---------------------
    reiniciar_esp()
    limpio = True
    for l in lineas(15):
        if "media venta" in l:
            limpio = False
        if l.endswith("-> ESPERA"):
            break
    registrar("Reinicio normal no arrastra ventas viejas", limpio)

    for _ in lineas(2):
        pass
    registrar("Sin reinicios inesperados (crashes)", reinicios <= reinicios_provocados,
              f"{reinicios} reinicios vistos, {reinicios_provocados} provocados por la prueba")

finally:
    esp.close()
    mock.send_signal(signal.SIGCONT)
    mock.terminate()
    total, bien = len(resultados), sum(ok for _, ok in resultados)
    print(f"\n{bien}/{total} pruebas pasaron. Log del backend: /tmp/robustez_mock.log")
    sys.exit(0 if bien == total else 1)
