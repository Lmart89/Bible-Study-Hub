"""Atajo para lanzar comandos en el Kindle de pruebas por SSH sin pelearse con las comillas.

Uso:  python pruebas/kssh.py 'comando remoto'   (una sola orden, tal cual la vería «sh»)
      python pruebas/kssh.py --tocar X Y [X2 Y2]  (como /mnt/us/consola/tocar)
      python pruebas/kssh.py --tail N             (lo último del registro de bshlvgl)

IP por defecto 192.168.1.3 (se puede cambiar con KINDLE_IP).
"""
import os
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.dirname(AQUI)
IP = os.environ.get("KINDLE_IP", "192.168.1.3")
LLAVE = os.path.join(os.path.expanduser("~"), ".ssh", "kindle_bsh")


def ssh(comando, timeout=60):
    # La orden va por la entrada estándar de «sh»: el ssh de Windows se come las comillas dobles
    # del argumento y una orden con comillas llegaba truncada (y grep esperaba datos para siempre).
    r = subprocess.run(["ssh", "-i", LLAVE, "-p", "2222", "-o", "StrictHostKeyChecking=accept-new",
                        "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", "root@" + IP, "sh -s"],
                       input=(comando + "\n").encode("utf-8"), capture_output=True, timeout=timeout)
    sys.stdout.write(r.stdout.decode("utf-8", "replace"))
    sys.stderr.write(r.stderr.decode("utf-8", "replace"))
    return r.returncode


if __name__ == "__main__":
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == "--tocar":
        rc = ssh("/mnt/us/consola/tocar " + " ".join(a[1:]))
    elif a[0] == "--tail":
        rc = ssh("tail -n %s /mnt/us/lvglprueba/bshlvgl.log" % (a[1] if len(a) > 1 else "20"))
    else:
        rc = ssh(a[0])
    sys.exit(rc)
