"""Datos del boceto de BSH con LVGL (lo llama armar.py).

1. biblia(destino): exporta la RV1960 de BSH (rv1960.ebb, SQLite) a un archivo de texto que el
   boceto lee entero al arrancar (así el boceto no necesita SQLite todavía). Una línea por versículo:
       libro TAB capítulo TAB versículo TAB fin_de_párrafo TAB texto
   El HTML del versículo pasa a marcas de un byte: \x01 cursiva, \x02 fin de cursiva, \x03 negrita,
   \x04 fin de negrita, \x05 salto de línea (<br/>). Lo demás (<span class="jesus">) se quita.

2. iconos(obj): convierte los SVG de BSH (app/iconos) en imágenes A8 de LVGL (bsh_iconos.c/.h):
   solo la tinta, para que LVGL las pinte del color que se pida (negro, o blanco sobre negro).
   Los SVG son sencillos (path M/L/H/V/Q/C/A/Z, circle, rect con rx): se dibujan con Pillow a 8×
   y se reducen. Tamaños en píxeles de la pantalla de 1072 de ancho (PW3, PW4).
"""
import math
import os
import re
import sqlite3
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.abspath(os.path.join(AQUI, "..", ".."))
APP = os.path.join(RAIZ, "bible_study_hub", "biblestudyhub", "app")
EBB = os.path.join(APP, "data", "biblias", "rv1960.ebb")
SVGS = os.path.join(APP, "iconos")
# Logotipo de Zig (ziglang/logo, CC BY-SA 4.0): no está en los iconos de BSH; va aparte.
ZIGSVG = os.path.join(AQUI, "iconos", "zig-mark-neg-black.svg")
# Iconos de línea de la interfaz «Inicio» (lienzo de 64, se pintan a 56 px en el PW3)
UISVG = os.path.join(AQUI, "iconos", "ui")

# nombre en C, archivo SVG, ancho, alto (px en 1072)
ICONOS = [
    ("ic_menu", "lista.svg", 60, 60),
    ("ic_logo", "logo.svg", 120, 120),
    ("ic_logo_grande", "logo.svg", 400, 400),
    ("ic_menos", "fic_menos.svg", 72, 72),
    ("ic_mas", "fic_mas.svg", 72, 72),
    ("ic_izq", "fic_izq.svg", 72, 72),
    ("ic_der", "fic_der.svg", 72, 72),
    ("ic_pastilla_izq", "fic_pastilla_izq.svg", 500, 80),
    ("ic_pastilla_der", "fic_pastilla_der.svg", 500, 80),
    ("ic_ovalo", "fic_ovalo.svg", 300, 80),
    ("ic_ovalo_activo", "fic_ovalo_activo.svg", 300, 80),
    ("ic_ayuda", "ayuda.svg", 48, 48),
    ("ic_cita", "cita.svg", 48, 48),
    ("ic_puntos", "puntos.svg", 48, 48),
    # «Acerca de»: GitHub (icono de BSH), logo de BSH más grande y logotipo de Zig
    ("ic_github", "github.svg", 60, 60),
    ("ic_logo_med", "logo.svg", 252, 252),   # 10 % menos que los 280 de la 0.1.4
    ("ic_zig", ZIGSVG, 66, 60),
    # Interfaz de inicio tipo tableta (Inicio / Estudiar / Biblia / Ajustes)
    ("ic_ui_home", os.path.join(UISVG, "home.svg"), 56, 56),
    ("ic_ui_book", os.path.join(UISVG, "book.svg"), 56, 56),
    ("ic_ui_search", os.path.join(UISVG, "search.svg"), 56, 56),
    ("ic_ui_apps", os.path.join(UISVG, "apps.svg"), 56, 56),
    ("ic_ui_settings", os.path.join(UISVG, "settings.svg"), 56, 56),
    ("ic_ui_sliders", os.path.join(UISVG, "sliders.svg"), 56, 56),
    ("ic_ui_calendar", os.path.join(UISVG, "calendar.svg"), 56, 56),
    ("ic_ui_notes", os.path.join(UISVG, "notes.svg"), 56, 56),
    ("ic_ui_heart", os.path.join(UISVG, "heart.svg"), 56, 56),
    ("ic_ui_comment", os.path.join(UISVG, "comment.svg"), 56, 56),
    ("ic_ui_info", os.path.join(UISVG, "info.svg"), 56, 56),
    ("ic_ui_arrow", os.path.join(UISVG, "arrow.svg"), 56, 56),
]


# ---------------------------------------------------------------------------------------------
# Biblia
# ---------------------------------------------------------------------------------------------

def marcas(html):
    h = html.replace("\r", " ").replace("\n", " ").replace("\t", " ")
    h = re.sub(r"<br\s*/?>", "\x05", h)
    h = h.replace("<i>", "\x01").replace("</i>", "\x02")
    h = h.replace("<b>", "\x03").replace("</b>", "\x04")
    h = re.sub(r"<[^>]*>", "", h)
    h = h.replace("&nbsp;", " ").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
    return re.sub(r" {2,}", " ", h).strip()


def biblia(destino):
    c = sqlite3.connect(EBB)
    n = 0
    with open(destino, "w", encoding="utf-8", newline="\n") as s:
        for libro, cap, ver, fin, html in c.execute(
                "SELECT book, chapter, verse, fin_parrafo, html FROM verses ORDER BY book, chapter, verse"):
            s.write(f"{libro}\t{cap}\t{ver}\t{fin}\t{marcas(html)}\n")
            n += 1
    print(f"biblia: {n} versículos, {os.path.getsize(destino) // 1024} KB")


# ---------------------------------------------------------------------------------------------
# SVG → máscara de tinta
# ---------------------------------------------------------------------------------------------

SS = 8  # sobremuestreo


def tinta(color):
    """Cuánta tinta pone un color de relleno/trazo (0 blanco … 255 negro); None si no pinta."""
    if not color or color == "none":
        return None
    color = color.strip().lower()
    if color in ("#000", "#000000", "black"):
        return 255
    if color in ("#fff", "#ffffff", "white"):
        return 0
    m = re.fullmatch(r"#([0-9a-f]{6})", color)
    if m:
        v = int(m.group(1)[0:2], 16)
        return 255 - v
    m = re.fullmatch(r"#([0-9a-f]{3})", color)
    if m:
        return 255 - int(m.group(1)[0] * 2, 16)
    return 255


def numeros(s):
    return [float(x) for x in re.findall(r"-?\d*\.?\d+(?:e-?\d+)?", s)]


def arco(x1, y1, rx, ry, rot, grande, barrido, x2, y2):
    """Puntos de un arco SVG (de extremos a centro, SVG 1.1 F.6.5)."""
    if rx == 0 or ry == 0:
        return [(x2, y2)]
    phi = math.radians(rot)
    cp, sp = math.cos(phi), math.sin(phi)
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    x1p, y1p = cp * dx + sp * dy, -sp * dx + cp * dy
    rx, ry = abs(rx), abs(ry)
    lam = (x1p ** 2) / (rx ** 2) + (y1p ** 2) / (ry ** 2)
    if lam > 1:
        rx, ry = rx * math.sqrt(lam), ry * math.sqrt(lam)
    num = rx ** 2 * ry ** 2 - rx ** 2 * y1p ** 2 - ry ** 2 * x1p ** 2
    den = rx ** 2 * y1p ** 2 + ry ** 2 * x1p ** 2
    co = math.sqrt(max(0, num / den)) if den else 0
    if grande == barrido:
        co = -co
    cxp, cyp = co * rx * y1p / ry, -co * ry * x1p / rx
    cx = cp * cxp - sp * cyp + (x1 + x2) / 2
    cy = sp * cxp + cp * cyp + (y1 + y2) / 2

    def ang(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)
        return a

    t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not barrido and dt > 0:
        dt -= 2 * math.pi
    elif barrido and dt < 0:
        dt += 2 * math.pi
    pasos = max(8, int(abs(dt) * 16))
    pts = []
    for i in range(1, pasos + 1):
        t = t1 + dt * i / pasos
        x, y = rx * math.cos(t), ry * math.sin(t)
        pts.append((cp * x - sp * y + cx, sp * x + cp * y + cy))
    return pts


def subcaminos(d):
    """Lista de (puntos, cerrado) de un atributo d (absolutos y relativos)."""
    fichas = re.findall(r"[MmLlHhVvCcQqAaZz]|-?\d*\.?\d+(?:e-?\d+)?", d)
    i, cmd = 0, None
    x = y = sx = sy = 0.0
    caminos, actual = [], []

    def num():
        nonlocal i
        v = float(fichas[i])
        i += 1
        return v

    while i < len(fichas):
        f = fichas[i]
        if re.fullmatch(r"[A-Za-z]", f):
            cmd = f
            i += 1
            if cmd in "Zz":
                if actual:
                    caminos.append((actual, True))
                actual = []
                x, y = sx, sy
                continue
        rel = cmd.islower()
        c = cmd.upper()
        if c == "M":
            nx, ny = num(), num()
            if rel:
                nx, ny = x + nx, y + ny
            if actual:
                caminos.append((actual, False))
            actual = [(nx, ny)]
            x, y, sx, sy = nx, ny, nx, ny
            cmd = "l" if rel else "L"
        elif c == "L":
            nx, ny = num(), num()
            if rel:
                nx, ny = x + nx, y + ny
            actual.append((nx, ny))
            x, y = nx, ny
        elif c == "H":
            nx = num()
            x = x + nx if rel else nx
            actual.append((x, y))
        elif c == "V":
            ny = num()
            y = y + ny if rel else ny
            actual.append((x, y))
        elif c in "QC":
            n = 2 if c == "Q" else 3
            ps = []
            for _ in range(n):
                px, py = num(), num()
                if rel:
                    px, py = x + px, y + py
                ps.append((px, py))
            p0 = (x, y)
            for k in range(1, 25):
                t = k / 24
                if c == "Q":
                    a, b = ps
                    px = (1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * a[0] + t * t * b[0]
                    py = (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * a[1] + t * t * b[1]
                else:
                    a, b, e = ps
                    px = ((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * a[0] + 3 * (1 - t) * t * t * b[0]
                          + t ** 3 * e[0])
                    py = ((1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * a[1] + 3 * (1 - t) * t * t * b[1]
                          + t ** 3 * e[1])
                actual.append((px, py))
            x, y = ps[-1]
        elif c == "A":
            rx, ry, rot = num(), num(), num()
            # Los indicadores de arco (grande, barrido) pueden venir pegados al número
            # siguiente: en github.svg «… 0 0016 8» es grande=0, barrido=0, x=16, y=8.
            if len(fichas[i]) > 1 and fichas[i][0] in "01" and fichas[i][1] in "01":
                tok = fichas[i]
                grande, barrido = int(tok[0]), int(tok[1])
                resto = tok[2:]
                if resto:
                    fichas[i] = resto
                else:
                    del fichas[i]
            else:
                grande, barrido = int(num()), int(num())
            nx, ny = num(), num()
            if rel:
                nx, ny = x + nx, y + ny
            actual.extend(arco(x, y, rx, ry, rot, int(grande), int(barrido), nx, ny))
            x, y = nx, ny
        else:
            raise ValueError("orden de path no soportada: " + cmd)
    if actual:
        caminos.append((actual, False))
    return caminos


def mascara(ruta, w, h):
    raiz = ET.parse(ruta).getroot()
    vb = numeros(raiz.get("viewBox") or f"0 0 {raiz.get('width')} {raiz.get('height')}")
    esc_x, esc_y = w * SS / vb[2], h * SS / vb[3]
    esc = min(esc_x, esc_y)
    img = Image.new("L", (w * SS, h * SS), 0)
    dib = ImageDraw.Draw(img)

    def P(px, py):
        return ((px - vb[0]) * esc_x, (py - vb[1]) * esc_y)

    for el in raiz.iter():
        tag = el.tag.split("}")[-1]
        relleno = tinta(el.get("fill", "#000" if tag != "svg" else "none"))
        trazo = tinta(el.get("stroke"))
        grosor = float(el.get("stroke-width", "1")) * esc
        if tag == "circle":
            cx, cy = P(float(el.get("cx")), float(el.get("cy")))
            r = float(el.get("r")) * esc
            if relleno is not None:
                dib.ellipse((cx - r, cy - r, cx + r, cy + r), fill=relleno)
            if trazo is not None:
                g = grosor / 2
                dib.ellipse((cx - r - g, cy - r - g, cx + r + g, cy + r + g), outline=trazo, width=round(grosor))
        elif tag == "rect":
            x0, y0 = P(float(el.get("x", 0)), float(el.get("y", 0)))
            x1, y1 = x0 + float(el.get("width")) * esc_x, y0 + float(el.get("height")) * esc_y
            rx = float(el.get("rx", el.get("ry", 0))) * esc
            if relleno is not None:
                dib.rounded_rectangle((x0, y0, x1, y1), radius=rx, fill=relleno)
            if trazo is not None:
                g = grosor / 2
                dib.rounded_rectangle((x0 - g, y0 - g, x1 + g, y1 + g), radius=rx + g, outline=trazo,
                                      width=round(grosor))
        elif tag == "path":
            caminos = subcaminos(el.get("d"))
            if relleno is not None:
                for pts, _ in caminos:
                    if len(pts) > 2:
                        dib.polygon([P(*p) for p in pts], fill=relleno)
            if trazo is not None:
                redondo = el.get("stroke-linecap") == "round" or el.get("stroke-linejoin") == "round"
                for pts, cerrado in caminos:
                    q = [P(*p) for p in pts] + ([P(*pts[0])] if cerrado else [])
                    for a, b in zip(q, q[1:]):
                        dib.line((a, b), fill=trazo, width=round(grosor))
                    if redondo or True:
                        # uniones (y puntas) redondas: tapan las muescas entre segmentos
                        r = grosor / 2
                        extremos = q if redondo else q[1:-1]
                        for px, py in extremos:
                            dib.ellipse((px - r, py - r, px + r, py + r), fill=trazo)
        elif tag == "polygon":
            ps = numeros(el.get("points"))
            pts = [(ps[i], ps[i + 1]) for i in range(0, len(ps) - 1, 2)]
            if relleno is not None and len(pts) > 2:
                dib.polygon([P(*p) for p in pts], fill=relleno)
    return img.resize((w, h), Image.BOX)


def iconos(obj):
    os.makedirs(obj, exist_ok=True)
    c = ['/* Generado por bsh_datos.py desde los SVG de BSH (app/iconos). No editar. */',
         '#include "lvgl.h"', '#include "bsh_iconos.h"', '']
    hdr = ['/* Generado por bsh_datos.py. Iconos de BSH en A8 (solo tinta: se pintan del color que se pida). */',
           '#pragma once', '#include "lvgl.h"', '']
    for nombre, archivo, w, h in ICONOS:
        ruta = archivo if os.path.isabs(archivo) else os.path.join(SVGS, archivo)
        m = mascara(ruta, w, h)
        datos = m.tobytes()
        filas = []
        for i in range(0, len(datos), 32):
            filas.append("    " + ",".join(str(b) for b in datos[i:i + 32]) + ",")
        c.append(f"static const uint8_t {nombre}_map[] = {{")
        c.extend(filas)
        c.append("};")
        c.append(f"const lv_image_dsc_t {nombre} = {{")
        c.append(f"    .header = {{ .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = {w}, .h = {h},"
                 f" .stride = {w} }},")
        c.append(f"    .data_size = {len(datos)},")
        c.append(f"    .data = {nombre}_map,")
        c.append("};")
        c.append("")
        hdr.append(f"extern const lv_image_dsc_t {nombre};   /* {archivo}, {w}x{h} */")
    with open(os.path.join(obj, "bsh_iconos.c"), "w", encoding="utf-8", newline="\n") as s:
        s.write("\n".join(c) + "\n")
    with open(os.path.join(obj, "bsh_iconos.h"), "w", encoding="utf-8", newline="\n") as s:
        s.write("\n".join(hdr) + "\n")
    print(f"iconos: {len(ICONOS)} imágenes A8")


if __name__ == "__main__":
    # prueba suelta: deja los iconos como PNG para mirarlos
    import sys
    dest = sys.argv[1] if len(sys.argv) > 1 else "."
    for nombre, archivo, w, h in ICONOS:
        ruta = archivo if os.path.isabs(archivo) else os.path.join(SVGS, archivo)
        m = mascara(ruta, w, h)
        Image.eval(m, lambda v: 255 - v).save(os.path.join(dest, nombre + ".png"))
    print("PNG en", dest)
