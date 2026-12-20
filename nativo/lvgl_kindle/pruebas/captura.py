"""Captura la pantalla del Kindle de pruebas por SSH y la guarda como PNG (1072x1448).

Uso:  python pruebas/captura.py [nombre] [--girar]
      (sin nombre: pantalla_<hora>). Guarda en _tmp/capturas/<nombre>.png

La pantalla se lee de /dev/fb0 (1088 bytes por fila, 1448 filas: 8 bpp gris),
comprimida con gzip para que la conexión del PW3 no se corte.
"""
import gzip
import io
import os
import subprocess
import sys
import time

from PIL import Image

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.dirname(AQUI)          # nativo/lvgl_kindle
DEST = os.path.join(RAIZ, "_tmp", "capturas")
IP = os.environ.get("KINDLE_IP", "192.168.1.3")
LLAVE = os.path.join(os.path.expanduser("~"), ".ssh", "kindle_bsh")
PUERTO = "2222"
ANCHO, PASO, ALTO = 1072, 1088, 1448


def ssh_bytes(comando, timeout=60):
    r = subprocess.run(["ssh", "-i", LLAVE, "-p", PUERTO, "-o", "StrictHostKeyChecking=accept-new",
                        "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", "root@" + IP, comando],
                       capture_output=True, timeout=timeout)
    if r.returncode != 0:
        sys.stderr.write(r.stderr.decode("utf-8", "replace"))
        raise SystemExit("ssh falló (rc %d)" % r.returncode)
    return r.stdout


def capturar(nombre=None, girar=False):
    crudo = ssh_bytes("dd if=/dev/fb0 bs=%d count=%d 2>/dev/null | gzip -1 -c" % (PASO, ALTO))
    datos = gzip.decompress(crudo)
    if len(datos) < PASO * ALTO:
        raise SystemExit("captura incompleta: %d bytes" % len(datos))
    img = Image.frombytes("L", (PASO, ALTO), datos[:PASO * ALTO]).crop((0, 0, ANCHO, ALTO))
    if girar:
        img = img.rotate(90, expand=True)
    os.makedirs(DEST, exist_ok=True)
    if not nombre:
        nombre = time.strftime("pantalla_%Y%m%d_%H%M%S")
    ruta = os.path.join(DEST, nombre + ".png")
    img.save(ruta)
    return ruta


if __name__ == "__main__":
    a = sys.argv[1:]
    nombre = next((x for x in a if not x.startswith("--")), None)
    print(capturar(nombre, "--girar" in a))
