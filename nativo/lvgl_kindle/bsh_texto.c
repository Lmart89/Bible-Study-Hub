/* Motor de texto del boceto de BSH con LVGL (ver bsh_texto.h).

   1. Trocea los bloques en piezas: el número (negrita), las palabras (con su estilo) y los
      saltos de línea. Una palabra con un cambio de estilo en medio son dos piezas pegadas.
   2. Reparte las piezas en líneas del ancho del objeto (solo se corta en los espacios) y las
      líneas en páginas del alto del objeto. Cada bloque empieza en línea nueva, como los <p>
      de la app de KOReader, con medio renglón después (uno entero al final de un párrafo).
   3. Al pintar, cada pieza es un lv_draw_label; justificado, el sobrante de la línea se
      reparte entre sus espacios (no en la última línea del bloque ni antes de un salto). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bsh_texto.h"

typedef struct {
    const char *s;
    uint16_t bytes;
    int16_t w;
    uint8_t estilo;    /* 0 normal, 1 negrita, 2 cursiva, 3 las dos */
    uint8_t espacio;   /* hay un espacio antes (se puede cortar aquí) */
    uint8_t salto;     /* <br/>: sin texto */
    int16_t x;         /* desde el borde izquierdo del contenido (con el justificado) */
    int32_t bloque;    /* índice del bloque */
    const char *enlace;   /* el href (termina en \x07) o NULL */
} Pieza;

typedef struct {
    int16_t pag;
    int32_t y, alto;
    int ini, fin;          /* piezas [ini, fin) */
    int32_t num;           /* número del versículo (0 en el título o sin número) */
    int32_t extra, huecos; /* justificado: píxeles que sobran y entre cuántos espacios */
} Linea;

struct BtVista {
    lv_obj_t *obj;
    BtEstilo est;
    const char *titulo;
    Pieza *piezas;
    int n_piezas, cap_piezas;
    Linea *lineas;
    int n_lineas, cap_lineas;
    char (*numeros)[8];
    int pagina, paginas, seleccionado;
    int32_t ancho_espacio;
};

/* ------------------------------------------------------------------ */

static uint32_t utf8_sig(const char **p, const char *fin) {
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = *s++;
    int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (extra) c &= 0x3f >> extra;
    while (extra-- && (const char *)s < fin) c = (c << 6) | (*s++ & 0x3f);
    *p = (const char *)s;
    return c;
}

static int32_t medir(const char *s, int bytes, const lv_font_t *f) {
    const char *p = s, *fin = s + bytes;
    int32_t w = 0;
    uint32_t c = p < fin ? utf8_sig(&p, fin) : 0;
    while (c) {
        uint32_t sig = p < fin ? utf8_sig(&p, fin) : 0;
        w += lv_font_get_glyph_width(f, c, sig);
        c = sig;
    }
    return w;
}

static Pieza *nueva_pieza(BtVista *v) {
    if (v->n_piezas == v->cap_piezas) {
        v->cap_piezas = v->cap_piezas ? v->cap_piezas * 2 : 1024;
        v->piezas = realloc(v->piezas, (size_t)v->cap_piezas * sizeof *v->piezas);
    }
    Pieza *p = &v->piezas[v->n_piezas++];
    memset(p, 0, sizeof *p);
    return p;
}

static Linea *nueva_linea(BtVista *v) {
    if (v->n_lineas == v->cap_lineas) {
        v->cap_lineas = v->cap_lineas ? v->cap_lineas * 2 : 256;
        v->lineas = realloc(v->lineas, (size_t)v->cap_lineas * sizeof *v->lineas);
    }
    Linea *l = &v->lineas[v->n_lineas++];
    memset(l, 0, sizeof *l);
    return l;
}

static void trocear(BtVista *v, const BtVerso *b, int i) {
    Pieza *p;
    int espacio = 0;
    if (b->num > 0) {
        snprintf(v->numeros[i], sizeof v->numeros[i], "%d", b->num);
        p = nueva_pieza(v);
        p->s = v->numeros[i];
        p->bytes = (uint16_t)strlen(v->numeros[i]);
        p->estilo = 1;
        p->bloque = i;
        p->w = (int16_t)medir(p->s, p->bytes, v->est.f[1]);
        espacio = 1;
    }
    int estilo = 0;
    const char *s = b->txt, *enlace = NULL;
    while (*s) {
        unsigned char c = (unsigned char)*s;
        if (c == 6) {   /* empieza un enlace: el href hasta \x07 */
            enlace = s + 1;
            while (*s && *s != 7) s++;
            if (*s) s++;
            continue;
        }
        if (c == 7) { s++; continue; }
        if (c == 8) { enlace = NULL; s++; continue; }
        if (c == 1) { estilo |= 2; s++; continue; }
        if (c == 2) { estilo &= ~2; s++; continue; }
        if (c == 3) { estilo |= 1; s++; continue; }
        if (c == 4) { estilo &= ~1; s++; continue; }
        if (c == 5) {
            p = nueva_pieza(v);
            p->salto = 1;
            p->bloque = i;
            espacio = 0;
            s++;
            continue;
        }
        if (c == ' ') { espacio = 1; s++; continue; }
        const char *ini = s;
        /* una palabra larguísima (un enlace) se parte cada 120 bytes para que quepa */
        while (*s && *s != ' ' && (unsigned char)*s > 8 && s - ini < 120) s++;
        while ((((unsigned char)*s) & 0xc0) == 0x80 && s > ini) s--;   /* sin partir una letra */
        if (s == ini) s++;
        p = nueva_pieza(v);
        p->s = ini;
        p->bytes = (uint16_t)(s - ini);
        p->estilo = (uint8_t)estilo;
        p->espacio = (uint8_t)espacio;
        p->bloque = i;
        p->enlace = enlace;
        p->w = (int16_t)medir(ini, p->bytes, v->est.f[estilo]);
        espacio = 0;
    }
}

/* ------------------------------------------------------------------ */

int bt_cargar(BtVista *v, const char *titulo, const BtVerso *b, int n, const BtEstilo *e) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    v->est = *e;
    v->titulo = titulo;
    v->n_piezas = v->n_lineas = 0;
    free(v->numeros);
    v->numeros = calloc((size_t)(n > 0 ? n : 1), sizeof *v->numeros);
    for (int i = 0; i < n; i++) trocear(v, &b[i], i);

    lv_obj_update_layout(v->obj);
    int32_t W = lv_obj_get_content_width(v->obj), H = lv_obj_get_content_height(v->obj);
    int32_t lh = lv_font_get_line_height(v->est.f[0]) * v->est.interlineado / 100;
    int32_t medio = v->est.letra_px / 2;
    v->ancho_espacio = lv_font_get_glyph_width(v->est.f[0], ' ', 0);
    Pieza *pz = v->piezas;

    int pag = 0;
    /* el título (línea 0, siempre: sin título mide 0) */
    Linea *l = nueva_linea(v);
    l->alto = titulo && *titulo ? lv_font_get_line_height(v->est.titulo) * 120 / 100 : 0;
    int32_t y = l->alto ? l->alto + medio : 0;

    int k = 0;
    for (int i = 0; i < n; i++) {
        while (k < v->n_piezas && pz[k].bloque == i) {
            /* una línea: palabras enteras mientras quepan */
            int ini = k, huecos = 0, corte_salto = 0;
            int32_t usado = 0;
            while (k < v->n_piezas && pz[k].bloque == i) {
                if (pz[k].salto) { k++; corte_salto = 1; break; }
                /* la palabra: esta pieza y las pegadas que siguen */
                int j = k + 1;
                int32_t ww = pz[k].w;
                while (j < v->n_piezas && pz[j].bloque == i && !pz[j].salto && !pz[j].espacio) ww += pz[j++].w;
                int con_espacio = k > ini && pz[k].espacio;
                int32_t sp = con_espacio ? v->ancho_espacio : 0;
                if (k > ini && usado + sp + ww > W) break;   /* no cabe: a la línea siguiente */
                usado += sp + ww;
                huecos += con_espacio;
                k = j;
            }
            int fin_bloque = k >= v->n_piezas || pz[k].bloque != i;
            if (y + lh > H && y > 0) { pag++; y = 0; }
            l = nueva_linea(v);
            l->pag = (int16_t)pag;
            l->y = y;
            l->alto = lh;
            l->ini = ini;
            l->fin = k;
            l->num = b[i].num;
            if (v->est.justificar && !fin_bloque && !corte_salto && huecos > 0 && usado < W) {
                l->extra = W - usado;
                l->huecos = huecos;
            }
            int32_t x = 0;
            int hueco = 0, primero = 1;
            for (int q = ini; q < k; q++) {
                if (pz[q].salto) continue;
                if (!primero && pz[q].espacio) {
                    x += v->ancho_espacio;
                    if (l->huecos) {
                        x += l->extra * (hueco + 1) / l->huecos - l->extra * hueco / l->huecos;
                        hueco++;
                    }
                }
                pz[q].x = (int16_t)x;
                x += pz[q].w;
                primero = 0;
            }
            y += lh;
        }
        y += b[i].fin_parrafo ? 2 * medio : medio;
        if (y >= H) { pag++; y = 0; }
    }
    v->paginas = v->n_lineas > 1 ? v->lineas[v->n_lineas - 1].pag + 1 : 1;
    if (v->pagina >= v->paginas) v->pagina = v->paginas - 1;
    if (v->pagina < 0) v->pagina = 0;
    lv_obj_invalidate(v->obj);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (int)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000);
}

lv_obj_t *bt_obj(BtVista *v) { return v->obj; }
int bt_paginas(BtVista *v) { return v->paginas; }
int bt_pagina(BtVista *v) { return v->pagina; }
int bt_seleccionado(BtVista *v) { return v->seleccionado; }

void bt_ir_pagina(BtVista *v, int p) {
    if (p < 0) p = 0;
    if (p >= v->paginas) p = v->paginas - 1;
    v->pagina = p;
    lv_obj_invalidate(v->obj);
}

int bt_pagina_de_verso(BtVista *v, int num) {
    for (int i = 1; i < v->n_lineas; i++)
        if (v->lineas[i].num == num) return v->lineas[i].pag;
    return 0;
}

int bt_verso_en(BtVista *v, int32_t x, int32_t y) {
    lv_area_t c;
    lv_obj_get_content_coords(v->obj, &c);
    (void)x;
    y -= c.y1;
    for (int i = 1; i < v->n_lineas; i++) {
        Linea *l = &v->lineas[i];
        if (l->pag == v->pagina && y >= l->y && y < l->y + l->alto) return l->num;
    }
    return 0;
}

const char *bt_enlace_en(BtVista *v, int32_t x, int32_t y) {
    lv_area_t c;
    lv_obj_get_content_coords(v->obj, &c);
    x -= c.x1;
    y -= c.y1;
    int32_t tol = v->est.letra_px / 2;   /* margen para el dedo */
    const char *mejor = NULL;
    int32_t dist_mejor = 0x7fffffff;
    for (int i = 1; i < v->n_lineas; i++) {
        Linea *l = &v->lineas[i];
        if (l->pag != v->pagina || y < l->y - tol || y >= l->y + l->alto + tol) continue;
        int32_t dy = y < l->y ? l->y - y : y >= l->y + l->alto ? y - l->y - l->alto + 1 : 0;
        for (int k = l->ini; k < l->fin; k++) {
            Pieza *p = &v->piezas[k];
            if (!p->enlace) continue;
            int32_t dx = x < p->x ? p->x - x : x > p->x + p->w ? x - p->x - p->w : 0;
            if (dx > tol) continue;
            if (dx + dy < dist_mejor) { dist_mejor = dx + dy; mejor = p->enlace; }
        }
    }
    return mejor;
}

void bt_seleccionar(BtVista *v, int num) {
    v->seleccionado = num;
    lv_obj_invalidate(v->obj);
}

/* ------------------------------------------------------------------ */

static void pintar_texto(lv_layer_t *capa, const char *s, int bytes, const lv_font_t *f, int32_t x,
                         int32_t y, int32_t w, int subrayar) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = s;
    d.text_length = (uint32_t)bytes;   /* en bytes, no en letras */
    d.font = f;
    d.color = lv_color_black();
    d.flag = LV_TEXT_FLAG_EXPAND;
    if (subrayar) d.decor = LV_TEXT_DECOR_UNDERLINE;
    lv_area_t a = {x, y, x + w + 8, y + lv_font_get_line_height(f)};
    lv_draw_label(capa, &d, &a);
}

static void al_pintar(lv_event_t *e) {
    BtVista *v = lv_event_get_user_data(e);
    lv_layer_t *capa = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_content_coords(v->obj, &c);
    int32_t W = lv_area_get_width(&c);
    if (v->pagina == 0 && v->titulo && *v->titulo && v->n_lineas) {
        lv_draw_label_dsc_t d;
        lv_draw_label_dsc_init(&d);
        d.text = v->titulo;
        d.font = v->est.titulo;
        d.color = lv_color_black();
        lv_area_t a = {c.x1, c.y1, c.x2, c.y1 + v->lineas[0].alto};
        lv_draw_label(capa, &d, &a);
    }
    for (int i = 1; i < v->n_lineas; i++) {
        Linea *l = &v->lineas[i];
        if (l->pag != v->pagina) continue;
        if (v->seleccionado && l->num == v->seleccionado) {
            lv_draw_rect_dsc_t r;
            lv_draw_rect_dsc_init(&r);
            r.bg_color = lv_color_hex(0xcccccc);
            int32_t m = v->est.letra_px / 4;
            lv_area_t a = {c.x1 - m, c.y1 + l->y, c.x1 + W + m - 1, c.y1 + l->y + l->alto - 1};
            lv_draw_rect(capa, &r, &a);
        }
        for (int k = l->ini; k < l->fin; k++) {
            Pieza *p = &v->piezas[k];
            if (p->salto) continue;
            const lv_font_t *f = v->est.f[p->estilo];
            int32_t yy = c.y1 + l->y + (l->alto - lv_font_get_line_height(f)) / 2;
            pintar_texto(capa, p->s, p->bytes, f, c.x1 + p->x, yy, p->w, p->enlace != NULL);
        }
    }
}

static void al_borrar(lv_event_t *e) {
    BtVista *v = lv_event_get_user_data(e);
    free(v->piezas);
    free(v->lineas);
    free(v->numeros);
    free(v);
}

BtVista *bt_crear(lv_obj_t *padre) {
    BtVista *v = calloc(1, sizeof *v);
    v->paginas = 1;
    v->obj = lv_obj_create(padre);
    lv_obj_remove_style_all(v->obj);
    lv_obj_remove_flag(v->obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(v->obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(v->obj, al_pintar, LV_EVENT_DRAW_MAIN, v);
    lv_obj_add_event_cb(v->obj, al_borrar, LV_EVENT_DELETE, v);
    return v;
}

/* ------------------------------------------------------------------ */
/* HTML de los módulos → bloques                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    BtVerso *b;
    int n, cap;
    char *o, *ini;   /* escritura y comienzo del bloque abierto */
    int espacio;     /* el último byte escrito es un espacio (o el bloque está vacío) */
    int enlace;      /* hay un <a> abierto */
} Html;

static void cerrar_bloque(Html *h, int fin_parrafo) {
    while (h->o > h->ini && h->o[-1] == ' ') h->o--;
    if (h->enlace) { *h->o++ = 8; h->enlace = 0; }
    int vacio = 1;
    for (char *q = h->ini; q < h->o; q++) {
        if (*q == 6) { while (q < h->o && *q != 7) q++; continue; }   /* el href no es texto */
        if ((unsigned char)*q > 8) { vacio = 0; break; }
    }
    if (vacio) { h->o = h->ini; h->espacio = 1; return; }
    *h->o++ = 0;
    if (h->n == h->cap) {
        h->cap = h->cap ? h->cap * 2 : 64;
        h->b = realloc(h->b, (size_t)h->cap * sizeof *h->b);
    }
    h->b[h->n].num = 0;
    h->b[h->n].fin_parrafo = fin_parrafo;
    h->b[h->n].txt = h->ini;   /* (se corrige al final: es un desplazamiento) */
    h->n++;
    h->ini = h->o;
    h->espacio = 1;
}

static void poner(Html *h, char c) {
    *h->o++ = c;
    if ((unsigned char)c > 8) h->espacio = c == ' ';
}

static int utf8_poner(uint32_t c, char *b) {
    if (c < 0x80) { b[0] = (char)c; return 1; }
    if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); return 2; }
    if (c < 0x10000) {
        b[0] = (char)(0xe0 | c >> 12);
        b[1] = (char)(0x80 | ((c >> 6) & 0x3f));
        b[2] = (char)(0x80 | (c & 0x3f));
        return 3;
    }
    b[0] = (char)(0xf0 | c >> 18);
    b[1] = (char)(0x80 | ((c >> 12) & 0x3f));
    b[2] = (char)(0x80 | ((c >> 6) & 0x3f));
    b[3] = (char)(0x80 | (c & 0x3f));
    return 4;
}

static int es(const char *nombre, const char *const *lista) {
    for (; *lista; lista++)
        if (!strcmp(nombre, *lista)) return 1;
    return 0;
}

int bt_html_a_bloques(const char *html, BtVerso **bloques, char **buf) {
    static const char *const BLOQUE[] = {"p", "div", "tr", "table", "blockquote", "ul", "ol", "dd", "dt",
                                         "dl", "center", "pre", "hr", NULL};
    size_t largo = strlen(html);
    Html h = {0};
    char *base = malloc(largo * 2 + 64);   /* (cada marca cabe en el sitio de su etiqueta) */
    h.o = h.ini = base;
    h.espacio = 1;
    const char *s = html;
    while (*s) {
        char c = *s;
        if (c == '<') {
            if (!strncmp(s, "<!--", 4)) {
                const char *f = strstr(s + 4, "-->");
                s = f ? f + 3 : s + strlen(s);
                continue;
            }
            const char *f = s + 1;
            while (*f && *f != '>') f++;
            char nombre[12];
            int n = 0;
            const char *q = s + 1;
            if (*q == '/') nombre[n++] = *q++;
            while (q < f && n < 11 && *q != ' ' && *q != '/' && *q != '\t' && *q != '\n')
                nombre[n++] = (char)(*q >= 'A' && *q <= 'Z' ? *q++ + 32 : *q++);
            nombre[n] = 0;
            const char *tag = nombre[0] == '/' ? nombre + 1 : nombre;
            int cierra = nombre[0] == '/';
            s = *f ? f + 1 : f;
            if (!strcmp(tag, "style") || !strcmp(tag, "script")) {
                if (!cierra) {
                    const char *fin = strstr(s, tag[1] == 't' ? "</style" : "</script");
                    s = fin ? fin : s + strlen(s);
                }
                continue;
            }
            if (!strcmp(tag, "br")) {
                if (h.o > h.ini) { while (h.o > h.ini && h.o[-1] == ' ') h.o--; poner(&h, 5); h.espacio = 1; }
            } else if (tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6' && !tag[2]) {
                if (!cierra) { cerrar_bloque(&h, 0); poner(&h, 3); }
                else { poner(&h, 4); cerrar_bloque(&h, 0); }
            } else if (!strcmp(tag, "li")) {
                cerrar_bloque(&h, 0);
                if (!cierra) { h.o += utf8_poner(0x2022, h.o); poner(&h, ' '); }
            } else if (es(tag, BLOQUE)) {
                cerrar_bloque(&h, 0);
            } else if (!strcmp(tag, "b") || !strcmp(tag, "strong")) {
                poner(&h, cierra ? 4 : 3);
            } else if (!strcmp(tag, "i") || !strcmp(tag, "em")) {
                poner(&h, cierra ? 2 : 1);
            } else if (!strcmp(tag, "a")) {
                if (cierra) {
                    if (h.enlace) { *h.o++ = 8; h.enlace = 0; }
                } else {
                    /* el href entre comillas dobles o simples, sin espacios ni marcas */
                    const char *hr = s - 1, *ini_tag = hr;
                    while (ini_tag > html && *ini_tag != '<') ini_tag--;
                    const char *at = NULL;
                    for (const char *q = ini_tag; q + 5 < hr; q++)
                        if (!strncmp(q, "href=", 5)) { at = q + 5; break; }
                    if (at && (*at == '"' || *at == '\'') && !h.enlace) {
                        char comilla = *at++;
                        const char *fin = at;
                        while (fin < hr && *fin != comilla) fin++;
                        if (fin > at && fin - at < 200) {
                            *h.o++ = 6;
                            for (const char *q = at; q < fin; q++)
                                if ((unsigned char)*q > ' ') *h.o++ = *q;
                            *h.o++ = 7;
                            h.enlace = 1;
                        }
                    }
                }
            } else if ((!strcmp(tag, "td") || !strcmp(tag, "th")) && cierra) {
                if (!h.espacio) poner(&h, ' ');
            }
            continue;
        }
        if (c == '&') {
            const char *f = s + 1;
            while (*f && *f != ';' && f - s < 10) f++;
            if (*f == ';') {
                const char *e = s + 1;
                int n = (int)(f - e);
                uint32_t cp = 0;
                if (*e == '#') cp = (uint32_t)(e[1] == 'x' || e[1] == 'X' ? strtoul(e + 2, NULL, 16) : strtoul(e + 1, NULL, 10));
                else if (n == 3 && !strncmp(e, "amp", 3)) cp = '&';
                else if (n == 2 && !strncmp(e, "lt", 2)) cp = '<';
                else if (n == 2 && !strncmp(e, "gt", 2)) cp = '>';
                else if (n == 4 && !strncmp(e, "quot", 4)) cp = '"';
                else if (n == 4 && !strncmp(e, "apos", 4)) cp = '\'';
                else if (n == 4 && !strncmp(e, "nbsp", 4)) cp = ' ';
                else if (n == 5 && !strncmp(e, "laquo", 5)) cp = 0xab;
                else if (n == 5 && !strncmp(e, "raquo", 5)) cp = 0xbb;
                else if (n == 5 && !strncmp(e, "mdash", 5)) cp = 0x2014;
                else if (n == 5 && !strncmp(e, "ndash", 5)) cp = 0x2013;
                if (cp) {
                    if (cp == ' ' || cp == 0xa0) { if (!h.espacio) poner(&h, ' '); }
                    else if (cp >= 32) { h.o += utf8_poner(cp, h.o); h.espacio = 0; }
                    s = f + 1;
                    continue;
                }
            }
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!h.espacio) poner(&h, ' ');
            s++;
            continue;
        }
        if ((unsigned char)c < 32) { s++; continue; }
        poner(&h, c);
        s++;
    }
    cerrar_bloque(&h, 0);
    /* los txt guardaban punteros a base: siguen valiendo (base no se movió) */
    *bloques = h.b;
    *buf = base;
    return h.n;
}
