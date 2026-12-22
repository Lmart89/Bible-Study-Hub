"""Arma la prueba de LVGL para Kindle ARMv7 hard-float (PW3, PW4, K4...).

Pasos:
  1. Genera lv_conf.h a partir de la plantilla de LVGL (lv_conf_template.h),
     cambiando solo lo necesario para el Kindle (ver AJUSTES).
  2. Compila las fuentes de LVGL en paralelo con Zig (objetos en obj/, se
     reutilizan si no cambiaron) y enlaza con main.c y kindle_pantalla.c.
  3. Deja en salida/lvglprueba/ el binario, el lanzador y la letra Noto Sans.

LVGL se espera en ../terceros/lvgl-9.6.0 (descargado de GitHub, no va al repo).
Uso: python armar.py          (PW3, PW4, K4 → salida/)
     python armar.py --k3     (Kindle 3, ARMv6 → salida-k3/, sin probar)
"""
import base64
import os
import re
import shutil
import subprocess
import sys
import zipfile
from concurrent.futures import ThreadPoolExecutor

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.abspath(os.path.join(AQUI, "..", ".."))
LVGL = os.path.join(AQUI, "..", "terceros", "lvgl-9.6.0")
ZIG = r"C:\Users\LyB\tools\zig-x86_64-windows-0.17.1\zig.exe"
TTF = os.path.join(RAIZ, "koreader_2510", "fonts", "noto", "NotoSans-Regular.ttf")
# Inter, la letra de la interfaz de BSH Inicio (copia propia con su licencia OFL)
INTER = os.path.join(AQUI, "fuentes")
SIMBOLOS = os.path.join(RAIZ, "bible_study_hub", "biblestudyhub", "fonts", "nerdfonts")
SQLITE = os.path.join(AQUI, "..", "terceros", "sqlite-amalgamation-3550000")
K3 = "--k3" in sys.argv
if K3:
    # Kindle 3: ARMv6 (ARM1136JF-S), coma flotante por software. SIN PROBAR.
    OBJETIVO = ["-target", "arm-linux-musleabi", "-mcpu=arm1136jf_s"]
    OBJ = os.path.join(AQUI, "obj-k3")
    SALIDA = os.path.join(AQUI, "salida-k3")
else:
    # PW3, PW4, K4: ARMv7 con coma flotante por hardware
    OBJETIVO = ["-target", "arm-linux-musleabihf", "-mcpu=cortex_a9"]
    OBJ = os.path.join(AQUI, "obj")
    SALIDA = os.path.join(AQUI, "salida")
CFLAGS = OBJETIVO + ["-O2", "-DLV_CONF_INCLUDE_SIMPLE", "-I", AQUI, "-I", LVGL,
                     "-Wno-everything"]

# (nombre de la macro, valor) en lv_conf.h
AJUSTES = [
    ("LV_COLOR_FORMAT_DEFAULT", "LV_COLOR_FORMAT_L8"),   # 8 bits gris, como el fb
    ("LV_USE_STDLIB_MALLOC", "LV_STDLIB_CLIB"),          # malloc de musl, sin tope fijo
    ("LV_USE_STDLIB_STRING", "LV_STDLIB_CLIB"),
    ("LV_USE_STDLIB_SPRINTF", "LV_STDLIB_CLIB"),
    ("LV_DEF_REFR_PERIOD", "50"),                        # la tinta no da para más
    ("LV_USE_LOG", "1"),
    ("LV_LOG_LEVEL", "LV_LOG_LEVEL_WARN"),
    ("LV_LOG_PRINTF", "1"),
    ("LV_USE_TINY_TTF", "1"),                            # letras TTF con tildes
    ("LV_TINY_TTF_CACHE_GLYPH_CNT", "256"),
    ("LV_USE_EVDEV", "1"),                               # táctil
    ("LV_USE_TJPGD", "1"),                               # portadas JPEG (KAP)
    ("LV_USE_LODEPNG", "1"),                             # portadas PNG (KAP)
    ("LV_USE_QRCODE", "1"),                              # el QR de «Songs over Wi-Fi» (KAP)
    ("LV_USE_THEME_MONO", "1"),
    ("LV_BUILD_EXAMPLES", "0"),
    # Con 0 LVGL apaga todas las demos. Solo entran las que tienen su LV_USE_DEMO_*.
    ("LV_BUILD_DEMOS", "1"),
    # Demo de widgets (solo esa: ni música ni las demás)
    ("LV_USE_DEMO_WIDGETS", "1"),
    # Respaldo de Noto Sans para los iconos (LV_SYMBOL_*) en la demo
    ("LV_FONT_MONTSERRAT_28", "1"),
    ("LV_FONT_MONTSERRAT_40", "1"),
]

DEMO = os.path.join(LVGL, "demos")
# La demo elige sus letras en lv_demo_widgets_components.c. Se compila una copia
# con esta línea añadida antes del tema, que las cambia por las nuestras.
PARCHE_ANTES = "#if LV_USE_THEME_DEFAULT\n    lv_theme_default_init("
PARCHE = ("    { extern void kindle_demo_letras(const lv_font_t **, const lv_font_t **);\n"
          "      kindle_demo_letras(&font_large, &font_normal); } /* parche de armar.py */\n")

# Lo que va en el paquete de una versión (lo descarga bsh-actualizar.sh de GitHub Releases).
# Solo lo de BSH-LVGL: los otros binarios de /mnt/us/lvglprueba no se tocan al actualizar.
PAQUETE = ["bshlvgl", "lvglprueba.sh", "bsh-actualizar.sh", "VERSION",
           "bsh-devdescargar.lua", "bsh-kaf.lua",
           "NotoSans-Regular.ttf", "NotoSans-Bold.ttf",
           "NotoSerif-Regular.ttf", "NotoSerif-Bold.ttf", "NotoSerif-Italic.ttf",
           "NotoSerif-BoldItalic.ttf", "symbols.ttf", "LICENSE-symbols.txt",
           "Inter-Regular.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf", "LICENSE-Inter.txt"]


def version_bsh():
    """La versión de BSH-LVGL (BSH_VERSION en bsh_comun.h)."""
    with open(os.path.join(AQUI, "bsh_comun.h"), encoding="utf-8") as e:
        m = re.search(r'#define\s+BSH_VERSION\s+"([^"]+)"', e.read())
    if not m:
        sys.exit("No encuentro BSH_VERSION en bsh_comun.h")
    return m.group(1)


def generar_conf():
    with open(os.path.join(LVGL, "lv_conf_template.h"), encoding="utf-8") as e:
        t = e.read()
    t = t.replace("#if 0 /* Set this to \"1\" to enable content */", "#if 1", 1)
    for macro, valor in AJUSTES:
        t, n = re.subn(rf"^(\s*#define {macro}\s+)\S.*$", rf"\g<1>{valor}", t, count=1,
                       flags=re.M)
        if n != 1:
            sys.exit(f"lv_conf: no encontré {macro} en la plantilla")
    t = "/* Generado por armar.py desde lv_conf_template.h. No editar a mano. */\n" + t
    ruta = os.path.join(AQUI, "lv_conf.h")
    viejo = open(ruta, encoding="utf-8").read() if os.path.exists(ruta) else None
    if viejo != t:
        with open(ruta, "w", encoding="utf-8", newline="\n") as s:
            s.write(t)
        # cambió la configuración: recompilar todo, para los dos objetivos
        shutil.rmtree(os.path.join(AQUI, "obj"), ignore_errors=True)
        shutil.rmtree(os.path.join(AQUI, "obj-k3"), ignore_errors=True)


def fuentes_lvgl():
    for raiz, _, archivos in os.walk(os.path.join(LVGL, "src")):
        for a in archivos:
            if a.endswith(".c"):
                yield os.path.join(raiz, a)


def compilar_uno(c, extra=()):
    rel = os.path.relpath(c, LVGL) if c.startswith(LVGL) else os.path.relpath(c, OBJ)
    o = os.path.join(OBJ, rel.replace(os.sep, "__").replace("..", "")[:-2] + ".o")
    if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(c):
        return o, None
    r = subprocess.run([ZIG, "cc", *CFLAGS, *extra, "-c", c, "-o", o],
                       capture_output=True, text=True)
    return o, (r.stderr if r.returncode else None)


def fuentes_demo():
    """La demo de widgets: sus .c, sus imágenes, lv_demos.c y la copia parcheada
    de lv_demo_widgets_components.c (en OBJ, sin tocar el original)."""
    w = os.path.join(DEMO, "widgets")
    lista = [os.path.join(DEMO, "lv_demos.c")]
    for raiz, _, archivos in os.walk(w):
        for a in archivos:
            if a.endswith(".c") and a != "lv_demo_widgets_components.c":
                lista.append(os.path.join(raiz, a))
    with open(os.path.join(w, "lv_demo_widgets_components.c"), encoding="utf-8") as e:
        t = e.read().replace("\r\n", "\n")
    if t.count(PARCHE_ANTES) != 1:
        sys.exit("demo: no encontré dónde parchear las letras en lv_demo_widgets_components.c")
    t = t.replace(PARCHE_ANTES, PARCHE + PARCHE_ANTES)
    copia = os.path.join(OBJ, "demo_componentes_kindle.c")
    viejo = open(copia, encoding="utf-8").read() if os.path.exists(copia) else None
    if viejo != t:
        with open(copia, "w", encoding="utf-8", newline="\n") as s:
            s.write(t)
    lista.append(copia)
    return lista


def enlazar(nombre, propios, objetos_extra, defs=()):
    destino = os.path.join(SALIDA, "lvglprueba")
    bin_ = os.path.join(destino, nombre)
    flags = [f for f in CFLAGS if f != "-Wno-everything"] + ["-Wall", *defs]
    orden = [ZIG, "cc", *flags, "-static", "-s", "-o", bin_, *propios, *objetos_extra,
             os.path.join(OBJ, "liblvgl.a"), "-lm"]
    print(f"enlazando {nombre}...")
    subprocess.run(orden, check=True)
    print(f"{nombre}: {os.path.getsize(bin_) // 1024} KB")


def compilar():
    os.makedirs(OBJ, exist_ok=True)
    lista = list(fuentes_lvgl())
    print(f"LVGL: {len(lista)} archivos .c")
    objetos, errores = [], []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as p:
        for i, (o, err) in enumerate(p.map(compilar_uno, lista), 1):
            if err:
                errores.append(err)
            objetos.append(o)
            if i % 50 == 0:
                print(f"  {i}/{len(lista)}")
    if errores:
        print("\n".join(errores[:5]))
        sys.exit(f"{len(errores)} archivos de LVGL no compilaron")

    # La demo: sus .h se buscan junto a ella (y «../../lvgl_private.h» desde ahí)
    inc_demo = ["-I", os.path.join(DEMO, "widgets"), "-I", DEMO]
    objetos_demo, errores = [], []
    for o, err in (compilar_uno(c, inc_demo) for c in fuentes_demo()):
        if err:
            errores.append(err)
        objetos_demo.append(o)
    if errores:
        print("\n".join(errores[:5]))
        sys.exit(f"{len(errores)} archivos de la demo no compilaron")

    destino = os.path.join(SALIDA, "lvglprueba")
    os.makedirs(destino, exist_ok=True)
    # LVGL va en un archivo .a para que el enlazador tome solo lo que se usa
    lib = os.path.join(OBJ, "liblvgl.a")
    if os.path.exists(lib):
        os.remove(lib)
    lista_ar = os.path.join(OBJ, "objetos.txt")
    with open(lista_ar, "w") as s:
        s.write("\n".join('"' + o.replace("\\", "/") + '"' for o in objetos))
    subprocess.run([ZIG, "ar", "rcs", lib, "@" + lista_ar], check=True)
    # Las fuentes propias sí con avisos
    propios = [os.path.join(AQUI, "main.c"), os.path.join(AQUI, "kindle_pantalla.c")]
    enlazar("lvglprueba", propios, [])
    enlazar("lvgldemo", propios + ["-I", os.path.join(DEMO, "widgets"), "-I", DEMO],
            objetos_demo, defs=["-DDEMO_WIDGETS", "-DMINUTOS_INACTIVO=15"])
    # Vitrina vertical propia (sustituye a la demo para la pantalla del Kindle)
    enlazar("lvglvitrina", propios + [os.path.join(AQUI, "vitrina.c"), os.path.join(AQUI, "teclado_kindle.c")], [],
            defs=["-DVITRINA", "-DMINUTOS_INACTIVO=15"])
    # Consola con LVGL (la Consola de nativo/consola rehecha con widgets de LVGL)
    enlazar("lvglconsola", propios + [os.path.join(AQUI, "consola_lv.c"), os.path.join(AQUI, "sistema.c"),
                                      "-I", os.path.join(AQUI, "..", "consola")], [],
            defs=["-DCONSOLA", "-DMINUTOS_INACTIVO=15"])
    # Boceto de KAP nativo: la pantalla «Sonando» con datos de mentira
    enlazar("kapboceto", propios + [os.path.join(AQUI, "kap_boceto.c"), os.path.join(AQUI, "kap_canciones.c"), os.path.join(AQUI, "kap_radio.c"), os.path.join(AQUI, "kap_mas.c"), os.path.join(AQUI, "kap_portada.c"), os.path.join(AQUI, "kap_wifi.c"), os.path.join(AQUI, "kap_idioma.c"), os.path.join(AQUI, "teclado_kindle.c"), os.path.join(AQUI, "kap_dialogo.c")], [],
            defs=["-DKAPBOCETO", "-DMINUTOS_INACTIVO=15"])
    # Boceto de BSH nativo (BSH-LVGL): el lector con la RV1960 y los iconos SVG de BSH
    import bsh_datos
    bsh_datos.iconos(OBJ)
    # SQLite (amalgamación de sqlite.org en ../terceros, sin el repo): lee los módulos de BSH
    # (.ebb/.ebc/.ebd), con FTS5 para la búsqueda. Se compila una vez (tarda) y se reutiliza.
    sqlite_c = os.path.join(SQLITE, "sqlite3.c")
    if not os.path.exists(sqlite_c):
        sys.exit(f"No encuentro SQLite en {SQLITE} (ver LEEME.md)")
    sqlite_o = os.path.join(OBJ, "sqlite3.o")
    if not os.path.exists(sqlite_o) or os.path.getmtime(sqlite_o) < os.path.getmtime(sqlite_c):
        print("compilando SQLite...")
        subprocess.run([ZIG, "cc", *OBJETIVO, "-O2", "-Wno-everything", "-DSQLITE_THREADSAFE=0",
                        "-DSQLITE_ENABLE_FTS5", "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_DEFAULT_MEMSTATUS=0",
                        "-DSQLITE_DQS=0", "-c", sqlite_c, "-o", sqlite_o], check=True)
    fuentes_bsh = [os.path.join(AQUI, "bsh_boceto.c"), os.path.join(AQUI, "bsh_texto.c"),
                   os.path.join(AQUI, "bsh_modulos.c"), os.path.join(AQUI, "teclado_kindle.c"),
                   os.path.join(OBJ, "bsh_iconos.c"), "-I", OBJ, "-I", SQLITE]
    # BSH-LVGL 1.0: el lector, los módulos y la portada tipo tableta en el mismo binario.
    # `BSH_CASA` activa la capa Inicio (inicio.c) como pantalla de entrada.
    enlazar("bshlvgl", propios + fuentes_bsh + [os.path.join(AQUI, "inicio.c")], [sqlite_o],
            defs=["-DBSHLVGL", "-DBSH_CASA", "-DMINUTOS_INACTIVO=1440"])
    for letra in ("NotoSerif-Regular.ttf", "NotoSerif-Bold.ttf", "NotoSerif-Italic.ttf",
                  "NotoSerif-BoldItalic.ttf", "NotoSans-Bold.ttf"):
        shutil.copy(os.path.join(os.path.dirname(TTF), letra), os.path.join(destino, letra))
    for letra in ("Inter-Regular.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf", "LICENSE-Inter.txt"):
        shutil.copy(os.path.join(INTER, letra), os.path.join(destino, letra))
    # los iconos de «More»: la fuente de símbolos de KOReader (nerdfonts, licencia MIT)
    shutil.copy(os.path.join(SIMBOLOS, "symbols.ttf"), os.path.join(destino, "symbols.ttf"))
    shutil.copy(os.path.join(SIMBOLOS, "LICENSE"), os.path.join(destino, "LICENSE-symbols.txt"))
    # la página de «Songs over Wi-Fi»
    shutil.copy(os.path.join(AQUI, "kap_wifi.html"), os.path.join(destino, "kap_wifi.html"))
    # Herramienta de pruebas: inyecta pulsaciones de botones por SSH
    subprocess.run([ZIG, "cc", *OBJETIVO, "-static", "-O2", "-s", "-Wall", "-o",
                    os.path.join(destino, "pulsar"),
                    os.path.join(AQUI, "pruebas", "pulsar.c")], check=True)

    shutil.copy(TTF, os.path.join(destino, "NotoSans-Regular.ttf"))
    with open(os.path.join(AQUI, "lvglprueba.sh"), "rb") as e:
        sh = e.read().replace(b"\r\n", b"\n")
    with open(os.path.join(destino, "lvglprueba.sh"), "wb") as s:
        s.write(sh)
    # El actualizador y la versión instalada (los lee bsh-actualizar.sh y «Acerca de»).
    with open(os.path.join(AQUI, "bsh-actualizar.sh"), "rb") as e:
        sh = e.read().replace(b"\r\n", b"\n")
    with open(os.path.join(destino, "bsh-actualizar.sh"), "wb") as s:
        s.write(sh)
    os.chmod(os.path.join(destino, "bsh-actualizar.sh"), 0o755)
    with open(os.path.join(destino, "VERSION"), "w", newline="\n", encoding="ascii") as s:
        s.write(version_bsh() + "\n")
    # Ayudantes en Lua (LuaJIT de KOReader): descarga de devocionales y frameworkStarted
    for aux in ("bsh-devdescargar.lua", "bsh-kaf.lua"):
        with open(os.path.join(AQUI, aux), "rb") as e:
            lua = e.read().replace(b"\r\n", b"\n")
        with open(os.path.join(destino, aux), "wb") as s:
            s.write(lua)


def paquete():
    """El ZIP de la versión (BSH-LVGL-X.Y.Z.zip) para publicarlo en GitHub Releases."""
    if K3:
        return
    v = version_bsh()
    ruta = os.path.join(SALIDA, "BSH-LVGL-%s.zip" % v)
    destino = os.path.join(SALIDA, "lvglprueba")
    faltan = [n for n in PAQUETE if not os.path.exists(os.path.join(destino, n))]
    if faltan:
        sys.exit("paquete: faltan " + ", ".join(faltan))
    with zipfile.ZipFile(ruta, "w", zipfile.ZIP_DEFLATED) as z:
        for n in PAQUETE:
            z.write(os.path.join(destino, n), "lvglprueba/" + n)
        z.write(os.path.join(SALIDA, "documents", "BSH-LVGL.sh"), "documents/BSH-LVGL.sh")
    print("paquete:", ruta, "(%d KB)" % (os.path.getsize(ruta) // 1024))


def lanzador():
    docs = os.path.join(SALIDA, "documents")
    os.makedirs(docs, exist_ok=True)
    with open(os.path.join(docs, "LVGL prueba.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: LVGL prueba\n# Author: prueba nativa\n"
                "# DontUseFBInk\n\n/mnt/us/lvglprueba/lvglprueba.sh\n")
    with open(os.path.join(docs, "LVGL demo.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: LVGL demo\n# Author: demo de widgets de LVGL\n"
                "# DontUseFBInk\n\n/mnt/us/lvglprueba/lvglprueba.sh lvgldemo\n")
    with open(os.path.join(docs, "LVGL vitrina.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: LVGL vitrina\n# Author: widgets de LVGL en vertical\n"
                "# DontUseFBInk\n\n/mnt/us/lvglprueba/lvglprueba.sh lvglvitrina\n")
    with open(os.path.join(docs, "LVGL Consola.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: LVGL Consola\n# Author: la Consola con LVGL\n"
                "# DontUseFBInk\n\n/mnt/us/lvglprueba/lvglprueba.sh lvglconsola\n")
    with open(os.path.join(docs, "KAP boceto.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: KAP boceto\n# Author: KAP nativo con LVGL (boceto)\n"
                "# DontUseFBInk\n\n/mnt/us/lvglprueba/lvglprueba.sh kapboceto\n")
    # BSH-LVGL: el mismo icono y nombre que BSH-Touch, con «LVGL» de subtexto (Author).
    # El icono sale del PNG versionado en el repo, no de un archivo de instalación externo.
    icono_png = os.path.join(AQUI, "iconos", "lanzador.png")
    with open(icono_png, "rb") as e:
        icono = "# Icon: data:image/png;base64," + base64.b64encode(e.read()).decode("ascii")
    with open(os.path.join(docs, "BSH-LVGL.sh"), "w", newline="\n", encoding="ascii") as s:
        s.write("#!/bin/sh\n# Name: Bible Study Hub\n# Author: LVGL\n" + icono + "\n# DontUseFBInk\n\n"
                "/mnt/us/lvglprueba/lvglprueba.sh bshlvgl\n")


def kual():
    """Menú de KUAL para los Kindle sin scriptlets en la biblioteca (K4)."""
    ext = os.path.join(SALIDA, "extensions", "lvglprueba")
    os.makedirs(ext, exist_ok=True)
    with open(os.path.join(ext, "config.xml"), "w", newline="\n", encoding="utf-8") as s:
        s.write('<?xml version="1.0" encoding="UTF-8"?>\n'
                "<extension>\n"
                "  <information>\n"
                "    <name>LVGL prueba</name>\n"
                "    <version>0.1</version>\n"
                "    <author>prueba nativa</author>\n"
                "    <id>lvglprueba</id>\n"
                "  </information>\n"
                "  <menus>\n"
                '    <menu type="json" dynamic="true">menu.json</menu>\n'
                "  </menus>\n"
                "</extension>\n")
    with open(os.path.join(ext, "menu.json"), "w", newline="\n", encoding="utf-8") as s:
        s.write('{\n\t"items": [\n\t\t{\n\t\t\t"name": "LVGL prueba",\n'
                '\t\t\t"priority": 0,\n\t\t\t"action": "/mnt/us/lvglprueba/lvglprueba.sh"\n'
                "\t\t}\n\t]\n}\n")


if __name__ == "__main__":
    if not os.path.isdir(LVGL):
        sys.exit(f"No encuentro LVGL en {LVGL}")
    for sub in ("lvglprueba", "documents", "extensions"):
        shutil.rmtree(os.path.join(SALIDA, sub), ignore_errors=True)
    generar_conf()
    compilar()
    lanzador()
    kual()
    paquete()
    print("Listo:", SALIDA)
