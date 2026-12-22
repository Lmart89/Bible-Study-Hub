/* Boceto de Bible Study Hub nativo con LVGL (BSH-LVGL), versión táctil (PW3).

   Lo que hay:
     * el lector: la RV1960 entera (bsh_biblia.txt, exportada de rv1960.ebb por bsh_datos.py),
       maquetada por bsh_texto.c, justificada y por páginas. Deslizar a la izquierda o a la
       derecha pasa página (y de capítulo al llegar al final); tocar un versículo lo selecciona;
     * la barra de arriba como la de BSH táctil: el panel (☰), la referencia (abre el selector),
       la hora y la batería;
     * el panel lateral con las opciones de BSH (pasaje, búsqueda, comentario, diccionario,
       notas, devocional, favoritos, ajustes de lectura, ajustes avanzados) y Salir;
     * el selector de pasaje: Antiguo/Nuevo Testamento, libros y capítulos;
     * la búsqueda en la Biblia (FTS5, todas las palabras) con el teclado en pantalla: los
       resultados van por páginas y tocar una referencia abre la vista previa del pasaje;
     * la ficha de Ajustes de lectura (tamaño, interlineado, márgenes, alineación), con los
       iconos SVG de BSH convertidos por bsh_datos.py (bsh_iconos.c).
   Recuerda el pasaje, la página y los ajustes en bsh_lvgl.pos.

   Medidas en píxeles de la pantalla de 1072 de ancho (PW3, PW4), escaladas con U(). Los iconos
   están hechos a ese tamaño. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lvgl.h"
#include "bsh_boceto.h"
#include "bsh_iconos.h"
#include "bsh_comun.h"
#include "kindle_pantalla.h"
#ifdef BSH_CASA
#include "inicio.h"
#endif

int ancho, alto;
static BtVista *lector;

const char *LIBROS[66] = {
    "Génesis", "Éxodo", "Levítico", "Números", "Deuteronomio", "Josué", "Jueces", "Rut",
    "1 Samuel", "2 Samuel", "1 Reyes", "2 Reyes", "1 Crónicas", "2 Crónicas", "Esdras", "Nehemías",
    "Ester", "Job", "Salmos", "Proverbios", "Eclesiastés", "Cantares", "Isaías", "Jeremías",
    "Lamentaciones", "Ezequiel", "Daniel", "Oseas", "Joel", "Amós", "Abdías", "Jonás",
    "Miqueas", "Nahúm", "Habacuc", "Sofonías", "Hageo", "Zacarías", "Malaquías",
    "Mateo", "Marcos", "Lucas", "Juan", "Hechos", "Romanos", "1 Corintios", "2 Corintios",
    "Gálatas", "Efesios", "Filipenses", "Colosenses", "1 Tesalonicenses", "2 Tesalonicenses",
    "1 Timoteo", "2 Timoteo", "Tito", "Filemón", "Hebreos", "Santiago", "1 Pedro", "2 Pedro",
    "1 Juan", "2 Juan", "3 Juan", "Judas", "Apocalipsis",
};

/* ------------------------------------------------------------------ */
/* La Biblia                                                           */
/* ------------------------------------------------------------------ */

/* La Biblia es la base de la app BSH (rv1960.ebb, SQLite), abierta en solo lectura e
   «inmutable» (sin bloqueos: BSH puede usarla a la vez). Se lee un capítulo cada vez. */
#define RUTA_BIBLIA "/mnt/us/bsh-touch/app/data/biblias/rv1960.ebb"
static sqlite3 *db;
static sqlite3_stmt *st_cap;
static int n_caps[67];

static void *leer_archivo(const char *ruta, size_t *n) {
    FILE *f = fopen(ruta, "rb");
    if (!f) { perror(ruta); return NULL; }
    fseek(f, 0, SEEK_END);
    long t = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *d = malloc((size_t)t + 1);
    if (d && fread(d, 1, (size_t)t, f) != (size_t)t) { free(d); d = NULL; }
    fclose(f);
    if (d) d[t] = 0;
    *n = (size_t)t;
    return d;   /* vive mientras viva la app */
}

static int abrir_biblia(void) {
    const char *ruta = getenv("BSH_BIBLIA");
    char uri[512];
    snprintf(uri, sizeof uri, "file:%s?immutable=1", ruta ? ruta : RUTA_BIBLIA);
    if (sqlite3_open_v2(uri, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, NULL) != SQLITE_OK) {
        fprintf(stderr, "biblia: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(db, "SELECT book, max(chapter) FROM verses GROUP BY book", -1, &s, NULL) != SQLITE_OK) {
        fprintf(stderr, "biblia: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    int libros = 0;
    while (sqlite3_step(s) == SQLITE_ROW) {
        int l = sqlite3_column_int(s, 0);
        if (l >= 1 && l <= 66) { n_caps[l] = sqlite3_column_int(s, 1); libros++; }
    }
    sqlite3_finalize(s);
    if (sqlite3_prepare_v2(db, "SELECT verse, html, fin_parrafo FROM verses WHERE book = ?1 AND chapter = ?2"
                           " ORDER BY verse", -1, &st_cap, NULL) != SQLITE_OK) {
        fprintf(stderr, "biblia: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    fprintf(stderr, "biblia: %d libros (SQLite %s)\n", libros, sqlite3_libversion());
    return libros > 0;
}

/* HTML del versículo → marcas de bsh_texto.h. Escribe en «o» (que tiene sitio de sobra: el
   resultado nunca es más largo que la entrada) y devuelve el final. */
static char *html_a_marcas(const char *h, char *o) {
    int espacio = 0;
    while (*h) {
        char c = *h;
        if (c == '<') {
            const char *f = h + 1;
            while (*f && *f != '>') f++;
            char nombre[8] = "";
            int n = 0;
            for (const char *q = h + 1; q < f && n < 7 && *q != ' ' && !(*q == '/' && n > 0); q++)
                nombre[n++] = (char)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q);
            nombre[n] = 0;
            if (!strcmp(nombre, "br")) { *o++ = 5; espacio = 0; }
            else if (!strcmp(nombre, "i") || !strcmp(nombre, "em")) *o++ = 1;
            else if (!strcmp(nombre, "/i") || !strcmp(nombre, "/em")) *o++ = 2;
            else if (!strcmp(nombre, "b") || !strcmp(nombre, "strong")) *o++ = 3;
            else if (!strcmp(nombre, "/b") || !strcmp(nombre, "/strong")) *o++ = 4;
            h = *f ? f + 1 : f;
            continue;
        }
        if (c == '&') {
            const char *f = h + 1;
            while (*f && *f != ';' && f - h < 10) f++;
            if (*f == ';') {
                int n = (int)(f - h - 1);
                const char *e = h + 1;
                char rep = 0;
                if (n == 3 && !strncmp(e, "amp", 3)) rep = '&';
                else if (n == 2 && !strncmp(e, "lt", 2)) rep = '<';
                else if (n == 2 && !strncmp(e, "gt", 2)) rep = '>';
                else if (n == 4 && !strncmp(e, "quot", 4)) rep = '"';
                else if (n == 4 && !strncmp(e, "nbsp", 4)) rep = ' ';
                if (rep) {
                    if (rep == ' ') { if (!espacio) *o++ = ' '; espacio = 1; }
                    else { *o++ = rep; espacio = 0; }
                    h = f + 1;
                    continue;
                }
            }
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!espacio) *o++ = ' ';
            espacio = 1;
            h++;
            continue;
        }
        *o++ = c;
        espacio = 0;
        h++;
    }
    *o++ = 0;
    return o;
}

/* ------------------------------------------------------------------ */
/* Letras                                                              */
/* ------------------------------------------------------------------ */

typedef struct { void *d; size_t n; } Ttf;
static Ttf serif[4], serif_b, sans_r, sans_b, inter_r, inter_sb, inter_b, free_serif;
/* las letras del texto de cada sección (cambian con el tamaño y el tipo de letra) */
typedef struct { lv_font_t *f[4], *tit; int letra, fuente; } Juego;
static Juego juegos[2];
const lv_font_t *f_ui, *f_ui_b, *f_ref, *f_peq, *f_tit;
const lv_font_t *f_sec, *f_gr, *f_gr_b, *f_tit_s;
const lv_font_t *f_est;
static const lv_font_t *f_reposo, *f_reposo_msg;

static void cargar_ttf(Ttf *t, const char *ruta) { t->d = leer_archivo(ruta, &t->n); }

static lv_font_t *letra(Ttf *t, int px) {
    if (!t->d) return NULL;
    return lv_tiny_ttf_create_data(t->d, t->n, px);
}

static const lv_font_t *letra_ui(Ttf *t, int px_1072) {
    lv_font_t *f = letra(t, U(px_1072));
    return f ? f : LV_FONT_DEFAULT;
}

/* Letra Noto Sans propia para una pantalla concreta (p. ej. «Acerca de»), en px de 1072.
   Crea un lv_font nuevo (tiny_ttf) o NULL si la letra no está cargada. */
const lv_font_t *fuente_sans(int px_1072, int negrita) {
    return letra(negrita ? &sans_b : &sans_r, U(px_1072));
}

/* Noto Serif (lectura, títulos editoriales) e Inter (interfaz) con el mismo tamaño
   en px de la pantalla de 1072. Inter solo se usa en la interfaz de inicio. */
const lv_font_t *fuente_serif(int px_1072, int negrita) {
    return letra(negrita ? &serif_b : &serif[0], U(px_1072));
}

const lv_font_t *fuente_inter(int px_1072, int peso) {
    Ttf *t = peso == 2 ? &inter_b : peso == 1 ? &inter_sb : &inter_r;
    if (!t->d) t = peso == 0 ? &sans_r : &sans_b;
    return letra(t, U(px_1072));
}

/* ------------------------------------------------------------------ */
/* Estado y ajustes                                                    */
/* ------------------------------------------------------------------ */

static const int INTERL[] = {120, 130, 145, 160, 180, 200};
#define N_INTERL 6
static struct { int libro, cap, pag, letra, interl, margen, justificar, superior, inferior, fuente; }
    aj = {43, 1, 0, 20, 2, 10, 1, 10, 0, 0};
/* ajustes de «Otros módulos» (comentarios, diccionarios y notas), separados de los de la Biblia */
static struct { int letra, interl, lateral, superior, inferior, fuente, justificar; }
    ajm = {20, 2, 10, 10, 0, 0, 1};

/* tamaños de BSH (unidades de Screen:scaleBySize de KOReader) a píxeles del PW3: × 300/160 */
static int px_bsh(int v) { return U(v * 15 / 8); }

static int en_prueba;
static void guardar(void) {
    if (en_prueba) return;
    aj.pag = bt_pagina(lector);
    FILE *f = fopen("bsh_lvgl.pos", "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d %d %d %d\n", aj.libro, aj.cap, aj.pag, aj.letra, aj.interl, aj.margen,
            aj.justificar);
    fprintf(f, "bib %d %d %d\n", aj.superior, aj.inferior, aj.fuente);
    fprintf(f, "mod %d %d %d %d %d %d %d\n", ajm.letra, ajm.interl, ajm.lateral, ajm.superior,
            ajm.inferior, ajm.fuente, ajm.justificar);
    fclose(f);
}

static void leer_posicion(void) {
    FILE *f = fopen("bsh_lvgl.pos", "r");
    if (!f) return;
    int v[7];
    if (fscanf(f, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7 &&
        v[0] >= 1 && v[0] <= 66 && v[3] >= 14 && v[3] <= 32 && v[4] >= 0 && v[4] < N_INTERL) {
        aj.libro = v[0]; aj.cap = v[1]; aj.pag = v[2]; aj.letra = v[3];
        aj.interl = v[4]; aj.margen = LV_CLAMP(0, v[5], 60); aj.justificar = v[6] != 0;
    }
    char linea[256];
    while (fgets(linea, sizeof linea, f)) {
        int a1, a2, a3, a4, a5, a6, a7;
        if (sscanf(linea, "bib %d %d %d", &a1, &a2, &a3) == 3) {
            aj.superior = LV_CLAMP(0, a1, 60);
            aj.inferior = LV_CLAMP(0, a2, 60);
            aj.fuente = LV_CLAMP(0, a3, 3);
        } else if (sscanf(linea, "mod %d %d %d %d %d %d %d", &a1, &a2, &a3, &a4, &a5, &a6, &a7) == 7 &&
                   a1 >= 14 && a1 <= 32 && a2 >= 0 && a2 < N_INTERL) {
            ajm.letra = a1; ajm.interl = a2; ajm.lateral = LV_CLAMP(0, a3, 60);
            ajm.superior = LV_CLAMP(0, a4, 60); ajm.inferior = LV_CLAMP(0, a5, 60);
            ajm.fuente = LV_CLAMP(0, a6, 3); ajm.justificar = a7 != 0;
        }
    }
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* Piezas de interfaz                                                  */
/* ------------------------------------------------------------------ */

static void (*cb_salir)(lv_event_t *);
static lv_obj_t *barra, *ref_lbl, *estado_lbl, *texto_obj, *pie_lbl;

lv_obj_t *caja(lv_obj_t *padre) {
    lv_obj_t *o = lv_obj_create(padre);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *texto(lv_obj_t *padre, const lv_font_t *f, const char *t) {
    lv_obj_t *l = lv_label_create(padre);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, NEGRO, 0);
    lv_label_set_text(l, t);
    return l;
}

lv_obj_t *imagen(lv_obj_t *padre, const lv_image_dsc_t *d, lv_color_t color) {
    lv_obj_t *i = lv_image_create(padre);
    lv_image_set_src(i, d);
    lv_obj_set_style_image_recolor(i, color, 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    return i;
}

/* botón con borde redondeado y su texto en medio; lleno = negro con letra blanca */
lv_obj_t *boton(lv_obj_t *padre, int w, int h, const char *t, const lv_font_t *f, int lleno,
                       lv_event_cb_t cb, void *dato) {
    lv_obj_t *b = caja(padre);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, U(14), 0);
    lv_obj_set_style_border_width(b, U(3), 0);
    lv_obj_set_style_border_color(b, NEGRO, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lleno ? NEGRO : BLANCO, 0);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, dato);
    lv_obj_t *l = texto(b, f, t);
    lv_obj_set_style_text_color(l, lleno ? BLANCO : NEGRO, 0);
    lv_obj_center(l);
    return b;
}

/* ------------------------------------------------------------------ */
/* Listas con paginas                                                  */
/* ------------------------------------------------------------------ */

static ListaPag *lp_registro;
static ListaPag *lp_activo;
static lv_point_t lp_ini;
static int lp_swipe;

static void lp_al_borrar(lv_event_t *e) {
    ListaPag *l = lv_event_get_user_data(e);
    ListaPag **p = &lp_registro;
    while (*p) {
        if (*p == l) { *p = l->sig; break; }
        p = &(*p)->sig;
    }
    if (lp_activo == l) lp_activo = NULL;
    l->vista = NULL;
}

static void lp_colocar(ListaPag *l) {
    if (!l->vista || !l->contenido) return;
    lv_obj_set_pos(l->contenido, 0, -l->pag * l->paso);
    if (l->pista && l->pulgar) {
        int pista_h = lv_obj_get_height(l->pista);
        int th = l->paginas > 1 ? pista_h / l->paginas : pista_h;
        if (th < U(36)) th = U(36);
        if (th > pista_h) th = pista_h;
        int ty = l->paginas > 1 ? (pista_h - th) * l->pag / (l->paginas - 1) : 0;
        lv_obj_set_size(l->pulgar, lv_obj_get_width(l->pista), th);
        lv_obj_set_pos(l->pulgar, 0, ty);
    }
    lv_obj_invalidate(l->vista);
}

void lista_pag_actualizar(ListaPag *l) {
    if (!l || !l->vista || !l->contenido) return;
    lv_obj_update_layout(l->vista);
    int alto_v = lv_obj_get_height(l->vista);
    int alto_c = lv_obj_get_height(l->contenido);
    if (alto_v < 1) alto_v = 1;
    l->paso = alto_v;
    l->paginas = alto_c <= alto_v ? 1 : (alto_c + alto_v - 1) / alto_v;
    if (l->paginas < 1) l->paginas = 1;
    if (l->pag < 0) l->pag = 0;
    if (l->pag >= l->paginas) l->pag = l->paginas - 1;
    if (l->pista) {
        if (l->paginas > 1) lv_obj_remove_flag(l->pista, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(l->pista, LV_OBJ_FLAG_HIDDEN);
    }
    lp_colocar(l);
}

void lista_pag_ir(ListaPag *l, int pag) {
    if (!l || !l->vista) return;
    if (pag < 0) pag = 0;
    if (pag >= l->paginas) pag = l->paginas - 1;
    if (pag < 0) pag = 0;
    l->pag = pag;
    lp_colocar(l);
}

/* un deslizamiento vertical dentro de una lista visible pasa de pagina */
static void lp_indev_cb(lv_event_t *e) {
    lv_event_code_t c = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if (c == LV_EVENT_PRESSED) {
        lp_activo = NULL;
        lp_swipe = 0;
        lv_obj_t *act = lv_indev_get_active_obj();
        if (!act) return;
        for (ListaPag *l = lp_registro; l; l = l->sig) {
            if (!l->vista || !lv_obj_is_visible(l->vista)) continue;
            for (lv_obj_t *o = act; o; o = lv_obj_get_parent(o)) {
                if (o == l->vista) { lp_activo = l; lp_ini = p; break; }
            }
            if (lp_activo) break;
        }
    } else if (c == LV_EVENT_RELEASED) {
        if (lp_activo && lp_activo->vista) {
            int dx = p.x - lp_ini.x, dy = p.y - lp_ini.y;
            int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
            if (ady >= U(70) && ady > adx) {
                lp_swipe = 1;
                lista_pag_ir(lp_activo, lp_activo->pag + (dy < 0 ? 1 : -1));
            }
        }
        lp_activo = NULL;
    } else if (c == LV_EVENT_CLICKED) {
        /* el deslizamiento no debe activar el boton que quedo debajo */
        if (lp_swipe) {
            lp_swipe = 0;
            lv_indev_stop_processing(in);
        }
    }
}

lv_obj_t *lista_pag_crear(ListaPag *l, lv_obj_t *padre, int x, int y, int w, int h,
                          int barra_der, int barra_ancho) {
    static int indev_listo;
    if (!indev_listo) {
        lv_indev_t *in = lv_indev_get_next(NULL);
        while (in && lv_indev_get_type(in) != LV_INDEV_TYPE_POINTER) in = lv_indev_get_next(in);
        if (in) {
            lv_indev_add_event_cb(in, lp_indev_cb, LV_EVENT_ALL, NULL);
            indev_listo = 1;
        }
    }
    memset(l, 0, sizeof *l);
    l->vista = caja(padre);
    lv_obj_set_pos(l->vista, x, y);
    lv_obj_set_size(l->vista, w, h);
    lv_obj_add_flag(l->vista, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(l->vista, lp_al_borrar, LV_EVENT_DELETE, l);
    l->contenido = caja(l->vista);
    lv_obj_set_pos(l->contenido, 0, 0);
    lv_obj_set_width(l->contenido, w);
    lv_obj_set_height(l->contenido, LV_SIZE_CONTENT);
    if (barra_ancho > 0) {
        l->pista = caja(l->vista);
        lv_obj_set_size(l->pista, barra_ancho, h - 2 * U(6));
        lv_obj_set_pos(l->pista, w - barra_der - barra_ancho, U(6));
        lv_obj_set_style_radius(l->pista, barra_ancho / 2, 0);
        lv_obj_set_style_bg_opa(l->pista, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(l->pista, lv_color_hex(0xBBBBBB), 0);
        l->pulgar = caja(l->pista);
        lv_obj_set_size(l->pulgar, barra_ancho, U(36));
        lv_obj_set_style_radius(l->pulgar, barra_ancho / 2, 0);
        lv_obj_set_style_bg_opa(l->pulgar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(l->pulgar, NEGRO, 0);
        lv_obj_add_flag(l->pista, LV_OBJ_FLAG_HIDDEN);
    }
    l->sig = lp_registro;
    lp_registro = l;
    return l->contenido;
}

/* el aviso de abajo, 2 s */
static lv_obj_t *aviso_obj;
static void quitar_aviso(lv_timer_t *t) {
    lv_timer_delete(t);
    if (aviso_obj) lv_obj_delete(aviso_obj);
    aviso_obj = NULL;
}

void avisar(const char *txt) {
    if (aviso_obj) lv_obj_delete(aviso_obj);
    aviso_obj = caja(lv_layer_top());
    lv_obj_set_size(aviso_obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(aviso_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(aviso_obj, NEGRO, 0);
    lv_obj_set_style_radius(aviso_obj, U(16), 0);
    lv_obj_set_style_pad_hor(aviso_obj, U(32), 0);
    lv_obj_set_style_pad_ver(aviso_obj, U(18), 0);
    lv_obj_t *l = texto(aviso_obj, f_ui, txt);
    lv_obj_set_style_text_color(l, BLANCO, 0);
    lv_obj_align(aviso_obj, LV_ALIGN_BOTTOM_MID, 0, -U(110));
    lv_timer_create(quitar_aviso, 2000, NULL);
}

/* ------------------------------------------------------------------ */
/* El lector                                                           */
/* ------------------------------------------------------------------ */

static BtVerso *versos;
static int n_versos;
static char titulo[64];

static void poner_ref(void) {
    char b[96];
    int sel = bt_seleccionado(lector);
    if (sel) snprintf(b, sizeof b, "%s %d:%d  " LV_SYMBOL_DOWN, LIBROS[aj.libro - 1], aj.cap, sel);
    else snprintf(b, sizeof b, "%s %d  " LV_SYMBOL_DOWN, LIBROS[aj.libro - 1], aj.cap);
    lv_label_set_text(ref_lbl, b);
}

static void poner_pie(void) {
    char b[96];
    snprintf(b, sizeof b, "%s %d  ·  Página %d de %d", LIBROS[aj.libro - 1], aj.cap, bt_pagina(lector) + 1,
             bt_paginas(lector));
    lv_label_set_text(pie_lbl, b);
}

/* las letras de una sección en su tamaño y tipo de letra (se rehacen si cambian) */
static void preparar_juego(int idx, int fuente, int tam) {
    Juego *j = &juegos[idx];
    if (j->letra == tam && j->fuente == fuente && j->f[0]) return;
    lv_font_t *viejas[5] = {j->f[0], j->f[1], j->f[2], j->f[3], j->tit};
    Ttf *reg = &serif[0], *neg = &serif[1], *cur = &serif[2], *nc = &serif[3];
    if (fuente == 2) { reg = &sans_r; neg = &sans_b; cur = &sans_r; nc = &sans_b; }
    else if (fuente == 3 && free_serif.d) { reg = neg = cur = nc = &free_serif; }
    Ttf *fs[4] = {reg, neg, cur, nc};
    int px = px_bsh(tam);
    for (int i = 0; i < 4; i++) {
        j->f[i] = letra(fs[i], px);
        if (!j->f[i]) j->f[i] = j->f[0] ? j->f[0] : (lv_font_t *)LV_FONT_DEFAULT;
    }
    j->tit = letra(neg, px * 11 / 10);
    if (!j->tit) j->tit = j->f[1];
    j->letra = tam;
    j->fuente = fuente;
    for (int i = 0; i < 5; i++) {
        int repetida = 0;
        for (int k = 0; k < i; k++) repetida |= viejas[k] == viejas[i];
        if (viejas[i] && !repetida && viejas[i] != LV_FONT_DEFAULT) lv_tiny_ttf_destroy(viejas[i]);
    }
}

static void preparar_letras(void) { preparar_juego(0, aj.fuente, aj.letra); }

/* coloca el objeto del texto según los márgenes */
static void colocar_texto(void) {
    int lado = px_bsh(aj.margen), arriba = px_bsh(aj.superior), abajo = px_bsh(aj.inferior);
    int pad = px_bsh(aj.letra) / 4;   /* sitio para el fondo gris del versículo elegido */
    int alto_barra = ALTO_BARRA, alto_pie = U(64);   /* (lv_obj_get_height da 0 antes de la maquetación) */
    lv_obj_set_pos(texto_obj, lado - pad, alto_barra + arriba);
    lv_obj_set_size(texto_obj, ancho - 2 * lado + 2 * pad, alto - alto_barra - arriba - abajo - alto_pie);
    lv_obj_set_style_pad_hor(texto_obj, pad, 0);
}

void estilo_texto(BtEstilo *e) {
    Juego *j = &juegos[0];
    BtEstilo x = {{j->f[0], j->f[1], j->f[2], j->f[3]}, j->tit, px_bsh(aj.letra),
                  INTERL[aj.interl], aj.justificar};
    *e = x;
}

void estilo_texto_mod(BtEstilo *e) {
    preparar_juego(1, ajm.fuente, ajm.letra);
    Juego *j = &juegos[1];
    BtEstilo x = {{j->f[0], j->f[1], j->f[2], j->f[3]}, j->tit, px_bsh(ajm.letra),
                  INTERL[ajm.interl], ajm.justificar};
    *e = x;
}

/* una vista de texto (comentario, diccionario, notas…) con los ajustes de «Otros módulos» */
void colocar_vista(lv_obj_t *o, int alto_pie) {
    int lado = px_bsh(ajm.lateral), arriba = px_bsh(ajm.superior), abajo = px_bsh(ajm.inferior);
    int pad = px_bsh(ajm.letra) / 4;
    lv_obj_set_pos(o, lado - pad, ALTO_BARRA + arriba);
    lv_obj_set_size(o, ancho - 2 * lado + 2 * pad, alto - ALTO_BARRA - arriba - abajo - alto_pie);
    lv_obj_set_style_pad_hor(o, pad, 0);
}

void pasaje_actual(int *libro, int *cap, int *verso) {
    *libro = aj.libro;
    *cap = aj.cap;
    *verso = bt_seleccionado(lector);
}

void lector_pagina_info(int *pagina, int *paginas) {
    if (pagina) *pagina = lector ? bt_pagina(lector) + 1 : 1;
    if (paginas) *paginas = lector ? bt_paginas(lector) : 1;
}

char *texto_pasaje(void) {
    int sel = bt_seleccionado(lector);
    size_t n = 1;
    for (int i = 0; i < n_versos; i++) n += strlen(versos[i].txt) + 1;
    char *t = malloc(n), *o = t;
    for (int i = 0; i < n_versos; i++) {
        if (sel && versos[i].num != sel) continue;
        for (const char *s = versos[i].txt; *s; s++) *o++ = (unsigned char)*s <= 5 ? ' ' : *s;
        *o++ = ' ';
    }
    *o = 0;
    return t;
}

static void maquetar(void) {
    preparar_letras();
    colocar_texto();
    BtEstilo e;
    estilo_texto(&e);
    int ms = bt_cargar(lector, titulo, versos, n_versos, &e);
    fprintf(stderr, "%s: %d versículos, %d páginas, maquetado en %d ms\n", titulo, n_versos, bt_paginas(lector), ms);
}

/* pagina: la que se abre (-1 = la última) */
static void abrir_capitulo(int libro, int cap, int pagina) {
    if (!db || libro < 1 || libro > 66 || cap < 1 || cap > n_caps[libro]) return;
    /* el capítulo entero en un búfer propio (los punteros de SQLite caducan en cada paso) */
    static char *buf_actual;   /* el del capítulo que se ve: se libera al cambiar */
    char *buf = NULL;
    size_t cap_buf = 0, usado = 0;
    int n = 0, cap_v = 0;
    int *nums = NULL, *fines = NULL;
    size_t *pos = NULL;
    sqlite3_reset(st_cap);
    sqlite3_bind_int(st_cap, 1, libro);
    sqlite3_bind_int(st_cap, 2, cap);
    while (sqlite3_step(st_cap) == SQLITE_ROW) {
        const char *h = (const char *)sqlite3_column_text(st_cap, 1);
        size_t largo = h ? strlen(h) + 1 : 1;
        if (usado + largo > cap_buf) {
            cap_buf = (usado + largo) * 2 + 4096;
            buf = realloc(buf, cap_buf);
        }
        if (n == cap_v) {
            cap_v = cap_v ? cap_v * 2 : 64;
            nums = realloc(nums, (size_t)cap_v * sizeof *nums);
            fines = realloc(fines, (size_t)cap_v * sizeof *fines);
            pos = realloc(pos, (size_t)cap_v * sizeof *pos);
        }
        nums[n] = sqlite3_column_int(st_cap, 0);
        fines[n] = sqlite3_column_int(st_cap, 2);
        pos[n] = usado;
        usado = (size_t)(html_a_marcas(h ? h : "", buf + usado) - buf);
        n++;
    }
    if (!n) { free(nums); free(fines); free(pos); free(buf); return; }
    free(buf_actual);   /* (el texto viejo se deja de usar en maquetar(), más abajo) */
    buf_actual = buf;
    aj.libro = libro;
    aj.cap = cap;
    free(versos);
    versos = calloc((size_t)n, sizeof *versos);
    for (int i = 0; i < n; i++) {
        versos[i].num = nums[i];
        versos[i].fin_parrafo = fines[i];
        versos[i].txt = buf + pos[i];
    }
    free(nums); free(fines); free(pos);
    n_versos = n;
    snprintf(titulo, sizeof titulo, "%s %d", LIBROS[libro - 1], cap);
    bt_seleccionar(lector, 0);
    maquetar();
    bt_ir_pagina(lector, pagina < 0 ? bt_paginas(lector) - 1 : pagina);
    poner_ref();
    poner_pie();
    guardar();
}

/* los versículos desde..hasta de un capítulo (desde 0: el capítulo entero), para la vista previa
   de las citas. Los textos quedan en *buf; liberar *v y *buf. Devuelve cuántos. */
int versos_pasaje(int libro, int cap, int desde, int hasta, BtVerso **v, char **buf) {
    *v = NULL;
    *buf = NULL;
    if (!db || libro < 1 || libro > 66 || cap < 1 || cap > n_caps[libro]) return 0;
    size_t cap_buf = 0, usado = 0;
    int n = 0, cap_v = 0;
    size_t *pos = NULL;
    BtVerso *r = NULL;
    sqlite3_reset(st_cap);
    sqlite3_bind_int(st_cap, 1, libro);
    sqlite3_bind_int(st_cap, 2, cap);
    while (sqlite3_step(st_cap) == SQLITE_ROW) {
        int num = sqlite3_column_int(st_cap, 0);
        if (desde > 0 && (num < desde || num > hasta)) continue;
        const char *h = (const char *)sqlite3_column_text(st_cap, 1);
        size_t largo = h ? strlen(h) + 1 : 1;
        if (usado + largo > cap_buf) {
            cap_buf = (usado + largo) * 2 + 1024;
            *buf = realloc(*buf, cap_buf);
        }
        if (n == cap_v) {
            cap_v = cap_v ? cap_v * 2 : 32;
            r = realloc(r, (size_t)cap_v * sizeof *r);
            pos = realloc(pos, (size_t)cap_v * sizeof *pos);
        }
        r[n].num = num;
        r[n].fin_parrafo = 0;
        pos[n] = usado;
        usado = (size_t)(html_a_marcas(h ? h : "", *buf + usado) - *buf);
        n++;
    }
    for (int i = 0; i < n; i++) r[i].txt = *buf + pos[i];
    free(pos);
    *v = r;
    return n;
}

/* Búsqueda FTS5 en la RV1960 (ver bsh_comun.h). El índice verses_fts ya quita tildes y
   mayúsculas. El recuento y la página van en la misma llamada. */
int biblia_buscar(const char *q, int libro_desde, int libro_hasta, int pagina, int max, BusFila *filas,
                  int *n_filas, char *err, size_t nerr) {
    *n_filas = 0;
    if (err && nerr) err[0] = 0;
    if (!db) { if (err) snprintf(err, nerr, "sin Biblia"); return -1; }
    if (libro_desde < 1) libro_desde = 1;
    if (libro_hasta > 66 || libro_hasta < libro_desde) libro_hasta = 66;
    sqlite3_stmt *s;
    int total = 0;
    if (sqlite3_prepare_v2(db, "SELECT count(*) FROM verses_fts JOIN verses v ON v.id = verses_fts.rowid"
                               " WHERE verses_fts MATCH ?1 AND v.book BETWEEN ?2 AND ?3", -1, &s, NULL) != SQLITE_OK) {
        if (err) snprintf(err, nerr, "%s", sqlite3_errmsg(db));
        return -1;
    }
    sqlite3_bind_text(s, 1, q, -1, SQLITE_STATIC);
    sqlite3_bind_int(s, 2, libro_desde);
    sqlite3_bind_int(s, 3, libro_hasta);
    int paso = sqlite3_step(s);
    if (paso == SQLITE_ROW) total = sqlite3_column_int(s, 0);
    else if (paso != SQLITE_DONE) {
        if (err) snprintf(err, nerr, "%s", sqlite3_errmsg(db));
        sqlite3_finalize(s);
        return -1;
    }
    sqlite3_finalize(s);
    if (total <= 0) return 0;
    const char *sql =
        "SELECT v.book, v.chapter, v.verse, snippet(verses_fts, 0, char(1), char(2), '…', 20) "
        "FROM verses_fts JOIN verses v ON v.id = verses_fts.rowid "
        "WHERE verses_fts MATCH ?1 AND v.book BETWEEN ?4 AND ?5 ORDER BY v.id LIMIT ?2 OFFSET ?3";
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) {
        if (err) snprintf(err, nerr, "%s", sqlite3_errmsg(db));
        return -1;
    }
    sqlite3_bind_text(s, 1, q, -1, SQLITE_STATIC);
    sqlite3_bind_int(s, 2, max);
    sqlite3_bind_int(s, 3, pagina * max);
    sqlite3_bind_int(s, 4, libro_desde);
    sqlite3_bind_int(s, 5, libro_hasta);
    int n = 0;
    while (n < max && sqlite3_step(s) == SQLITE_ROW) {
        filas[n].libro = sqlite3_column_int(s, 0);
        filas[n].cap = sqlite3_column_int(s, 1);
        filas[n].verso = sqlite3_column_int(s, 2);
        const unsigned char *e = sqlite3_column_text(s, 3);
        snprintf(filas[n].extracto, sizeof filas[n].extracto, "%s", e ? (const char *)e : "");
        n++;
    }
    sqlite3_finalize(s);
    *n_filas = n;
    return total;
}

/* «Abrir en el lector» desde una cita: el capítulo en la página del versículo, marcado */
void ir_a_verso(int libro, int cap, int verso) {
    abrir_capitulo(libro, cap, 0);
    if (verso > 0 && aj.libro == libro && aj.cap == cap) {
        bt_seleccionar(lector, verso);
        bt_ir_pagina(lector, bt_pagina_de_verso(lector, verso));
        poner_ref();
        poner_pie();
        guardar();
    }
}

static void pasar(int s) {
    int p = bt_pagina(lector) + s;
    if (p >= 0 && p < bt_paginas(lector)) {
        bt_ir_pagina(lector, p);
        poner_pie();
        guardar();
        return;
    }
    if (s > 0) {
        if (aj.cap < n_caps[aj.libro]) abrir_capitulo(aj.libro, aj.cap + 1, 0);
        else if (aj.libro < 66) abrir_capitulo(aj.libro + 1, 1, 0);
        else avisar("Fin de la Biblia");
    } else {
        if (aj.cap > 1) abrir_capitulo(aj.libro, aj.cap - 1, -1);
        else if (aj.libro > 1) abrir_capitulo(aj.libro - 1, n_caps[aj.libro - 1], -1);
    }
}

/* toques en el texto: deslizar pasa página, tocar elige el versículo */
static lv_point_t toque_ini;
static void al_tocar_texto(lv_event_t *e) {
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        toque_ini = p;
        return;
    }
    int dx = p.x - toque_ini.x, dy = p.y - toque_ini.y;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx > U(80) && adx > ady) {
        pasar(dx < 0 ? 1 : -1);
    } else if (adx < U(30) && ady < U(30)) {
        int v = bt_verso_en(lector, p.x, p.y);
        bt_seleccionar(lector, v && v == bt_seleccionado(lector) ? 0 : v);
        poner_ref();
    }
}

/* ------------------------------------------------------------------ */
/* Selector de pasaje                                                  */
/* ------------------------------------------------------------------ */

static lv_obj_t *sel_obj, *sel_titulo, *sel_sub, *sel_rejilla;
static lv_obj_t *sel_pie, *sel_pag_lbl, *sel_ant, *sel_sig;
static int sel_libro;   /* sel_libro 0 = eligiendo libro */
static int sel_pag, sel_paginas;   /* la rejilla va por páginas: nada se desplaza en vertical */
static int sel_pag_libros;         /* la página de libros mientras se ven los capítulos */
#define ALTO_PIE_SEL U(110)

/* abreviaturas de los libros, como en BSH táctil: caben 6 por fila */
static const char *ABREV[66] = {
    "Gn", "Éx", "Lv", "Nm", "Dt", "Jos", "Jue", "Rt", "1 S", "2 S", "1 R", "2 R",
    "1 Cr", "2 Cr", "Esd", "Neh", "Est", "Job", "Sal", "Pr", "Ec", "Cnt", "Is", "Jer",
    "Lm", "Ez", "Dn", "Os", "Jl", "Am", "Abd", "Jon", "Mi", "Nah", "Hab", "Sof",
    "Hag", "Zac", "Mal", "Mt", "Mr", "Lc", "Jn", "Hch", "Ro", "1 Co", "2 Co", "Gá",
    "Ef", "Fil", "Col", "1 Ts", "2 Ts", "1 Ti", "2 Ti", "Tit", "Flm", "He", "Stg", "1 P",
    "2 P", "1 Jn", "2 Jn", "3 Jn", "Jud", "Ap",
};

static void sel_mostrar(void);

static void sel_cerrar(void) {
    if (sel_obj) lv_obj_delete(sel_obj);
    sel_obj = NULL;
}

static void al_sel_atras(lv_event_t *e) {
    (void)e;
    if (sel_libro) {
        sel_libro = 0;
        sel_pag = sel_pag_libros;   /* vuelve a la página de libros de donde se vino */
        sel_mostrar();
    } else {
        sel_cerrar();
    }
}

static void al_sel_libro(lv_event_t *e) {
    sel_libro = (int)(intptr_t)lv_event_get_user_data(e);
    sel_pag_libros = sel_pag;
    sel_pag = -1;
    sel_mostrar();
}

static void sel_pasar(int d) {
    int p = sel_pag + d;
    if (p < 0 || p >= sel_paginas) return;
    sel_pag = p;
    sel_mostrar();
}

static void al_sel_ant(lv_event_t *e) { (void)e; sel_pasar(-1); }
static void al_sel_sig(lv_event_t *e) { (void)e; sel_pasar(1); }

/* deslizar sobre la rejilla (también empezando sobre un botón): la página se cambia después,
   fuera del evento, porque rehacer la rejilla borra el botón que se está tocando */
static void sel_pasar_luego(void *d) { if (sel_obj) sel_pasar((int)(intptr_t)d); }

static void al_sel_gesto(lv_event_t *e) {
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
    lv_indev_wait_release(in);   /* sin clic al soltar */
    lv_async_call(sel_pasar_luego, (void *)(intptr_t)(dir == LV_DIR_LEFT ? 1 : -1));
}

static void al_sel_capitulo(lv_event_t *e) {
    int cap = (int)(intptr_t)lv_event_get_user_data(e);
    int libro = sel_libro;
    sel_cerrar();
    abrir_capitulo(libro, cap, 0);
}

/* una celda de la rejilla: líneas finas, texto centrado; la actual va en negro */
static void celda(lv_obj_t *p, int x, int y, int w, int h, const char *t, int activa,
                  lv_event_cb_t cb, void *dato) {
    lv_obj_t *c = caja(p);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, activa ? NEGRO : BLANCO, 0);
    lv_obj_set_style_border_side(c, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(c, U(2), 0);
    lv_obj_set_style_border_color(c, NEGRO, 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, dato);
    lv_obj_t *l = texto(c, f_ui_b, t);
    lv_obj_set_style_text_color(l, activa ? BLANCO : NEGRO, 0);
    lv_obj_center(l);
}

static void sel_mostrar(void) {
    lv_obj_clean(sel_rejilla);
    int pad = U(16), util = ancho - 2 * pad;
    int y = U(104) + U(92);
    int alto_rej = alto - y - ALTO_PIE_SEL - U(10);
    const int cols = 6;
    int primero = sel_libro ? 1 : 1;
    int ultimo = sel_libro ? n_caps[sel_libro] : 66;
    int total = ultimo - primero + 1;
    /* filas según la altura real: caben todas si se puede; si no, se pagina */
    int filas_max = alto_rej / U(92);
    if (filas_max < 1) filas_max = 1;
    int filas_necesarias = (total + cols - 1) / cols;
    int filas_pag = filas_max;
    if (filas_necesarias <= filas_max) filas_pag = filas_necesarias;
    int por_pag = filas_pag * cols;
    sel_paginas = (total + por_pag - 1) / por_pag;
    if (sel_pag < 0) {   /* abrir en la página del libro o capítulo actual */
        int actual = sel_libro ? (sel_libro == aj.libro ? aj.cap : 1) : aj.libro;
        sel_pag = (actual - primero) / por_pag;
    }
    if (sel_pag < 0) sel_pag = 0;
    if (sel_pag >= sel_paginas) sel_pag = sel_paginas - 1;
    int desde = primero + sel_pag * por_pag, hasta = desde + por_pag - 1;
    if (hasta > ultimo) hasta = ultimo;

    char sub[64];
    if (sel_libro) {
        lv_label_set_text(sel_titulo, LIBROS[sel_libro - 1]);
        snprintf(sub, sizeof sub, "%d %s", ultimo, ultimo == 1 ? "capítulo" : "capítulos");
    } else {
        lv_label_set_text(sel_titulo, "Elegir libro");
        snprintf(sub, sizeof sub, "Antiguo y Nuevo Testamento · %d libros", total);
    }
    lv_label_set_text(sel_sub, sub);
    lv_obj_set_pos(sel_rejilla, pad, y);
    lv_obj_set_size(sel_rejilla, util, alto_rej);
    int ancho_c = util / cols, alto_c = alto_rej / filas_pag;
    char b[8];
    for (int n = desde; n <= hasta; n++) {
        int k = n - desde;
        int cx = pad + (k % cols) * ancho_c, cy = y + (k / cols) * alto_c;
        if (sel_libro) {
            snprintf(b, sizeof b, "%d", n);
            celda(sel_rejilla, cx - pad, cy - y, ancho_c, alto_c, b, sel_libro == aj.libro && n == aj.cap,
                  al_sel_capitulo, (void *)(intptr_t)n);
        } else {
            celda(sel_rejilla, cx - pad, cy - y, ancho_c, alto_c, ABREV[n - 1], n == aj.libro,
                  al_sel_libro, (void *)(intptr_t)n);
        }
    }
    /* el pie: ‹ X / N › (solo si hay más de una página) */
    if (sel_paginas > 1) {
        char b2[32];
        snprintf(b2, sizeof b2, "%d / %d", sel_pag + 1, sel_paginas);
        lv_label_set_text(sel_pag_lbl, b2);
        lv_obj_remove_flag(sel_pie, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(sel_ant, sel_pag > 0 ? LV_OPA_COVER : LV_OPA_20, 0);
        lv_obj_set_style_opa(sel_sig, sel_pag < sel_paginas - 1 ? LV_OPA_COVER : LV_OPA_20, 0);
    } else {
        lv_obj_add_flag(sel_pie, LV_OBJ_FLAG_HIDDEN);
    }
}

static void abrir_selector(void) {
    sel_cerrar();
    sel_obj = caja(lv_layer_top());
    lv_obj_set_size(sel_obj, ancho, alto);
    lv_obj_set_style_bg_opa(sel_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sel_obj, BLANCO, 0);
    lv_obj_add_flag(sel_obj, LV_OBJ_FLAG_CLICKABLE);

    /* cabecera: ‹ y el título */
    lv_obj_t *cab = caja(sel_obj);
    lv_obj_set_size(cab, ancho, U(104));
    lv_obj_set_style_border_side(cab, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(cab, U(4), 0);
    lv_obj_set_style_border_color(cab, NEGRO, 0);
    lv_obj_t *atras = caja(cab);
    lv_obj_set_size(atras, U(120), U(100));
    lv_obj_add_flag(atras, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(atras, al_sel_atras, LV_EVENT_CLICKED, NULL);
    lv_obj_center(imagen(atras, &ic_izq, NEGRO));
    sel_titulo = texto(cab, f_ref, "");
    lv_obj_align(sel_titulo, LV_ALIGN_CENTER, 0, 0);

    /* subtítulo centrado: cuántos libros o capítulos */
    sel_sub = texto(sel_obj, f_ui_b, "");
    lv_obj_set_pos(sel_sub, 0, U(104) + U(24));
    lv_obj_set_width(sel_sub, ancho);
    lv_obj_set_style_text_align(sel_sub, LV_TEXT_ALIGN_CENTER, 0);

    /* la rejilla de libros o capítulos: por páginas, sin desplazarse (deslizar a los lados pasa
       de página, como en el lector) */
    sel_rejilla = caja(sel_obj);
    lv_obj_add_flag(sel_rejilla, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sel_rejilla, al_sel_gesto, LV_EVENT_GESTURE, NULL);

    /* el pie con ‹ X / N › */
    sel_pie = caja(sel_obj);
    lv_obj_set_size(sel_pie, ancho, ALTO_PIE_SEL);
    lv_obj_align(sel_pie, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_border_side(sel_pie, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(sel_pie, U(3), 0);
    lv_obj_set_style_border_color(sel_pie, NEGRO, 0);
    sel_ant = boton_icono(sel_pie, &ic_izq, al_sel_ant, NULL);
    lv_obj_set_size(sel_ant, U(140), ALTO_PIE_SEL - U(10));
    lv_obj_align(sel_ant, LV_ALIGN_LEFT_MID, U(20), 0);
    sel_sig = boton_icono(sel_pie, &ic_der, al_sel_sig, NULL);
    lv_obj_set_size(sel_sig, U(140), ALTO_PIE_SEL - U(10));
    lv_obj_align(sel_sig, LV_ALIGN_RIGHT_MID, -U(20), 0);
    sel_pag_lbl = texto(sel_pie, f_ui_b, "");
    lv_obj_align(sel_pag_lbl, LV_ALIGN_CENTER, 0, 0);

    sel_libro = 0;
    sel_pag = -1;
    sel_mostrar();
}

/* ------------------------------------------------------------------ */
/* Ficha de Ajustes de lectura                                         */
/* ------------------------------------------------------------------ */

/* Ficha flotante de Ajustes de lectura, como en BSH Touch: la sección Biblia u Otros módulos,
   filas con su valor y flechas, Márgenes a medida y el pie con Restablecer y Listo. */
static lv_obj_t *fic_fondo, *fic_fuentes_fondo;
static int fic_sec;    /* 0 = Biblia, 1 = Otros módulos */
static int fic_vista;  /* 0 = principal, 1 = márgenes a medida */

static int *fic_letra(void) { return fic_sec ? &ajm.letra : &aj.letra; }
static int *fic_interl(void) { return fic_sec ? &ajm.interl : &aj.interl; }
static int *fic_lateral(void) { return fic_sec ? &ajm.lateral : &aj.margen; }
static int *fic_superior(void) { return fic_sec ? &ajm.superior : &aj.superior; }
static int *fic_inferior(void) { return fic_sec ? &ajm.inferior : &aj.inferior; }
static int *fic_justificar(void) { return fic_sec ? &ajm.justificar : &aj.justificar; }
static int *fic_fuente(void) { return fic_sec ? &ajm.fuente : &aj.fuente; }

static const int MARG_PRESETS[4][3] = {{0, 0, 0}, {5, 5, 0}, {10, 10, 0}, {30, 20, 15}};
static const char *MARG_NOMBRES[4] = {"Sin márgenes", "Estrechos", "Normales", "Amplios"};

static int fic_preset(void) {
    for (int i = 0; i < 4; i++)
        if (*fic_lateral() == MARG_PRESETS[i][0] && *fic_superior() == MARG_PRESETS[i][1] &&
            *fic_inferior() == MARG_PRESETS[i][2]) return i;
    return -1;
}

static const char *fic_fuente_nombre(int f) {
    if (f == 1) return "Noto Serif";
    if (f == 2) return "Noto Sans";
    if (f == 3) return "FreeSerif";
    return "Predeterminada";
}

static void fic_texto_interl(char *b, size_t n) {
    snprintf(b, n, "%d.%02d", INTERL[*fic_interl()] / 100, INTERL[*fic_interl()] % 100);
    size_t l = strlen(b);
    if (l && b[l - 1] == '0') b[l - 1] = 0;
}

/* vuelve a maquetar sin perder el sitio (Biblia) o guarda (Otros módulos) y rehace la ficha */
static void fic_reabrir(void);
static void fic_aplicar(void) {
    if (fic_sec == 0) {
        int pag = bt_pagina(lector), primero = 0;
        for (int v = 1; v <= n_versos && !primero; v++)
            if (bt_pagina_de_verso(lector, v) == pag) primero = v;
        maquetar();
        bt_ir_pagina(lector, primero ? bt_pagina_de_verso(lector, primero) : 0);
        poner_pie();
    }
    guardar();
    fic_reabrir();
}

static void fic_cerrar(lv_event_t *e) {
    (void)e;
    if (fic_fondo) lv_obj_delete(fic_fondo);
    fic_fondo = NULL;
    if (fic_fuentes_fondo) lv_obj_delete(fic_fuentes_fondo);
    fic_fuentes_fondo = NULL;
}

static void fic_fuera(lv_event_t *e) {
    (void)e;
    if (fic_vista == 1) { fic_vista = 0; fic_reabrir(); }
    else fic_cerrar(NULL);
}

lv_obj_t *boton_icono(lv_obj_t *padre, const lv_image_dsc_t *ic, lv_event_cb_t cb, void *dato) {
    lv_obj_t *b = caja(padre);
    lv_obj_set_size(b, U(88), U(88));
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, dato);
    lv_obj_center(imagen(b, ic, NEGRO));
    return b;
}

static lv_obj_t *raya(lv_obj_t *padre) {
    lv_obj_t *r = caja(padre);
    lv_obj_set_size(r, LV_PCT(100), U(3));
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, NEGRO, 0);
    return r;
}

/* cambia un valor: que = campo * 2 + (1 = subir) */
static void fic_paso(lv_event_t *e) {
    int que = (int)(intptr_t)lv_event_get_user_data(e);
    int s = que & 1 ? 1 : -1;
    switch (que >> 1) {
    case 0: *fic_letra() = LV_CLAMP(14, *fic_letra() + 2 * s, 32); break;
    case 1: *fic_interl() = LV_CLAMP(0, *fic_interl() + s, N_INTERL - 1); break;
    case 2: *fic_lateral() = LV_CLAMP(0, *fic_lateral() + 5 * s, 60); break;
    case 3: *fic_superior() = LV_CLAMP(0, *fic_superior() + 5 * s, 60); break;
    case 4: *fic_inferior() = LV_CLAMP(0, *fic_inferior() + 5 * s, 60); break;
    }
    fic_aplicar();
}

static void fic_lista(lv_event_t *e) {
    int que = (int)(intptr_t)lv_event_get_user_data(e);   /* 0 márgenes, 1 alineación */
    if (que == 0) {
        int p = fic_preset();
        int sig;
        if (p < 0) sig = 0;
        else sig = (p + 1) % 4;
        *fic_lateral() = MARG_PRESETS[sig][0];
        *fic_superior() = MARG_PRESETS[sig][1];
        *fic_inferior() = MARG_PRESETS[sig][2];
    } else {
        *fic_justificar() = !*fic_justificar();
    }
    fic_aplicar();
}

static void fic_seccion(lv_event_t *e) {
    int s = (int)(intptr_t)lv_event_get_user_data(e);
    if (s == fic_sec) return;
    fic_sec = s;
    fic_vista = 0;
    fic_reabrir();
}

static void fic_restablecer(lv_event_t *e) {
    (void)e;
    *fic_letra() = 20;
    *fic_interl() = 2;
    *fic_lateral() = 10;
    *fic_superior() = 10;
    *fic_inferior() = 0;
    *fic_fuente() = 0;
    *fic_justificar() = 1;
    fic_aplicar();
}

static void fic_margenes_a_medida(lv_event_t *e) {
    (void)e;
    fic_vista = 1;
    fic_reabrir();
}

static void fic_volver(lv_event_t *e) {
    (void)e;
    fic_vista = 0;
    fic_reabrir();
}

/* --- cuadro de Tipo de letra --- */
static void fic_fuente_elegida(lv_event_t *e) {
    int f = (int)(intptr_t)lv_event_get_user_data(e);
    *fic_fuente() = f;
    if (fic_fuentes_fondo) lv_obj_delete(fic_fuentes_fondo);
    fic_fuentes_fondo = NULL;
    fic_aplicar();
}

static void fic_fuentes_cerrar(lv_event_t *e) {
    (void)e;
    if (fic_fuentes_fondo) lv_obj_delete(fic_fuentes_fondo);
    fic_fuentes_fondo = NULL;
}

static void fic_abrir_tipo(lv_event_t *e) {
    (void)e;
    if (fic_fuentes_fondo) return;
    fic_fuentes_fondo = caja(lv_layer_top());
    lv_obj_set_size(fic_fuentes_fondo, ancho, alto);
    lv_obj_add_flag(fic_fuentes_fondo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fic_fuentes_fondo, fic_fuentes_cerrar, LV_EVENT_CLICKED, NULL);
    lv_obj_t *card = caja(fic_fuentes_fondo);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, U(760), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(4), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(18), 0);
    lv_obj_set_style_pad_all(card, U(24), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(card);
    char tit[96];
    snprintf(tit, sizeof tit, "Ajustes de fuentes · %s", fic_sec ? "Otros módulos" : "Biblia");
    lv_obj_t *t = texto(card, f_tit_s, tit);
    lv_obj_set_style_pad_bottom(t, U(12), 0);
    int nf = free_serif.d ? 4 : 3;
    for (int f = 0; f < nf; f++) {
        int activa = *fic_fuente() == f;
        lv_obj_t *fila = caja(card);
        lv_obj_set_size(fila, LV_PCT(100), U(84));
        lv_obj_set_style_bg_opa(fila, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(fila, activa ? NEGRO : BLANCO, 0);
        lv_obj_set_style_border_side(fila, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(fila, U(2), 0);
        lv_obj_set_style_border_color(fila, NEGRO, 0);
        lv_obj_add_flag(fila, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(fila, fic_fuente_elegida, LV_EVENT_CLICKED, (void *)(intptr_t)f);
        lv_obj_t *l = texto(fila, f_ui_b, fic_fuente_nombre(f));
        lv_obj_set_style_text_color(l, activa ? BLANCO : NEGRO, 0);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, U(24), 0);
        lv_obj_t *ch = texto(fila, f_ref, "›");
        lv_obj_set_style_text_color(ch, activa ? BLANCO : NEGRO, 0);
        lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -U(20), 0);
    }
    lv_obj_t *volver = boton(card, U(300), U(76), "Cerrar", f_ui_b, 0, fic_fuentes_cerrar, NULL);
    lv_obj_set_style_radius(volver, U(38), 0);
    lv_obj_set_style_margin_top(volver, U(20), 0);
}

/* --- piezas de la ficha --- */
#define FIC_CTRL_W U(420)
static lv_obj_t *fic_fila(const char *nombre, lv_event_cb_t cb, void *dato) {
    lv_obj_t *f = caja(fic_fondo ? lv_obj_get_child(fic_fondo, 0) : NULL);
    lv_obj_set_size(f, LV_PCT(100), U(80));
    lv_obj_set_style_pad_hor(f, U(40), 0);
    if (cb) {
        lv_obj_add_flag(f, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(f, cb, LV_EVENT_CLICKED, dato);
    }
    lv_obj_t *l = texto(f, f_ui_b, nombre);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(l, U(860) - U(80) - FIC_CTRL_W - U(16));
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *c = caja(f);
    lv_obj_set_size(c, FIC_CTRL_W, U(76));
    lv_obj_align(c, LV_ALIGN_RIGHT_MID, 0, 0);
    return c;
}

static void fic_valor_centro(lv_obj_t *c, const char *t, int w) {
    lv_obj_t *v = texto(c, f_ui_b, t);
    lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(v, w);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(v, LV_ALIGN_CENTER, 0, 0);
}

/* fila con − valor + */
static void fic_fila_paso(lv_obj_t *card, const char *nombre, int campo, const char *valor, int puede_bajar,
                          int puede_subir) {
    (void)card;
    lv_obj_t *c = fic_fila(nombre, NULL, NULL);
    lv_obj_t *b1 = boton_icono(c, &ic_menos, fic_paso, (void *)(intptr_t)(campo * 2));
    lv_obj_align(b1, LV_ALIGN_LEFT_MID, 0, 0);
    if (!puede_bajar) lv_obj_set_style_opa(b1, LV_OPA_20, 0);
    lv_obj_t *b2 = boton_icono(c, &ic_mas, fic_paso, (void *)(intptr_t)(campo * 2 + 1));
    lv_obj_align(b2, LV_ALIGN_RIGHT_MID, 0, 0);
    if (!puede_subir) lv_obj_set_style_opa(b2, LV_OPA_20, 0);
    fic_valor_centro(c, valor, FIC_CTRL_W - 2 * U(88));
}

/* fila con ‹ valor › (listas: márgenes y alineación) */
static void fic_fila_lista(lv_obj_t *card, const char *nombre, int campo, const char *valor) {
    (void)card;
    lv_obj_t *c = fic_fila(nombre, fic_lista, (void *)(intptr_t)campo);
    lv_obj_t *b1 = boton_icono(c, &ic_izq, fic_lista, (void *)(intptr_t)campo);
    lv_obj_align(b1, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *b2 = boton_icono(c, &ic_der, fic_lista, (void *)(intptr_t)campo);
    lv_obj_align(b2, LV_ALIGN_RIGHT_MID, 0, 0);
    fic_valor_centro(c, valor, FIC_CTRL_W - 2 * U(88));
}

/* fila con valor › (Tipo de letra, Márgenes a medida) */
static void fic_fila_abrir(lv_obj_t *card, const char *nombre, const char *valor, lv_event_cb_t cb) {
    (void)card;
    lv_obj_t *c = fic_fila(nombre, cb, NULL);
    lv_obj_t *b = boton_icono(c, &ic_der, cb, NULL);
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *v = texto(c, f_ui_b, valor);
    lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(v, FIC_CTRL_W - U(92));
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -U(92), 0);
}

static void fic_dibujar(void) {
    if (fic_fondo) lv_obj_delete(fic_fondo);
    fic_fondo = caja(lv_layer_top());
    lv_obj_set_size(fic_fondo, ancho, alto);
    lv_obj_add_flag(fic_fondo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fic_fondo, fic_fuera, LV_EVENT_CLICKED, NULL);

    lv_obj_t *card = caja(fic_fondo);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, U(860), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(4), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(18), 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_pad_row(card, 0, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(card);

    /* cabecera: título, píldora de secciones (o el subtítulo en márgenes a medida) */
    lv_obj_t *cab = caja(card);
    lv_obj_set_size(cab, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(cab, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(cab, U(22), 0);
    lv_obj_set_style_pad_bottom(cab, U(16), 0);
    lv_obj_set_style_pad_row(cab, U(12), 0);
    lv_obj_t *tit = texto(cab, f_tit, fic_vista ? "Márgenes a medida" : "Ajustes de lectura");
    if (fic_vista) {
        lv_obj_t *sub = texto(cab, f_gr, fic_sec ? "Otros módulos" : "Biblia");
        (void)sub;
    } else {
        lv_obj_t *pill = caja(cab);
        lv_obj_set_size(pill, U(470), U(62));
        lv_obj_set_style_border_width(pill, U(3), 0);
        lv_obj_set_style_border_color(pill, NEGRO, 0);
        lv_obj_set_style_radius(pill, U(31), 0);
        const char *nombres[2] = {"Biblia", "Otros módulos"};
        for (int i = 0; i < 2; i++) {
            lv_obj_t *seg = caja(pill);
            lv_obj_set_size(seg, U(234), U(56));
            lv_obj_set_pos(seg, U(2) + i * U(234), U(1));
            lv_obj_set_style_radius(seg, U(28), 0);
            lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(seg, i == fic_sec ? NEGRO : BLANCO, 0);
            lv_obj_add_flag(seg, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(seg, fic_seccion, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            lv_obj_t *l = texto(seg, f_gr_b, nombres[i]);
            lv_obj_set_style_text_color(l, i == fic_sec ? BLANCO : NEGRO, 0);
            lv_obj_center(l);
        }
        if (fic_sec == 1) {
            lv_obj_t *aviso = texto(cab, f_gr, "Se verá en comentarios, diccionarios y notas");
            lv_obj_set_style_text_color(aviso, lv_color_hex(0x555555), 0);
        }
    }
    lv_obj_t *r = raya(card);
    (void)r;

    char b[24];
    if (fic_vista == 1) {
        /* Márgenes a medida: Laterales, Arriba y Abajo de 0 a 60, paso 5 */
        snprintf(b, sizeof b, "%d", *fic_lateral());
        fic_fila_paso(card, "Laterales", 2, b, *fic_lateral() > 0, *fic_lateral() < 60);
        raya(card);
        snprintf(b, sizeof b, "%d", *fic_superior());
        fic_fila_paso(card, "Arriba", 3, b, *fic_superior() > 0, *fic_superior() < 60);
        raya(card);
        snprintf(b, sizeof b, "%d", *fic_inferior());
        fic_fila_paso(card, "Abajo", 4, b, *fic_inferior() > 0, *fic_inferior() < 60);
        raya(card);
        lv_obj_t *pie = caja(card);
        lv_obj_set_size(pie, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(pie, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(pie, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_top(pie, U(20), 0);
        lv_obj_set_style_pad_bottom(pie, U(16), 0);
        lv_obj_set_style_pad_row(pie, U(14), 0);
        lv_obj_t *volver = boton(pie, U(290), U(70), "‹ Volver", f_ui_b, 0, fic_volver, NULL);
        lv_obj_set_style_radius(volver, U(35), 0);
        lv_obj_t *ayuda = texto(pie, f_peq, "Toca - o + para cambiar · fuera para volver");
        (void)ayuda;
        return;
    }

    /* vista principal */
    snprintf(b, sizeof b, "%d", *fic_letra());
    fic_fila_paso(card, "Tamaño de letra", 0, b, *fic_letra() > 14, *fic_letra() < 32);
    raya(card);
    fic_fila_abrir(card, "Tipo de letra", fic_fuente_nombre(*fic_fuente()), fic_abrir_tipo);
    raya(card);
    fic_texto_interl(b, sizeof b);
    fic_fila_paso(card, "Interlineado", 1, b, *fic_interl() > 0, *fic_interl() < N_INTERL - 1);
    raya(card);
    fic_fila_lista(card, "Márgenes", 0, fic_preset() >= 0 ? MARG_NOMBRES[fic_preset()] : "Personalizados");
    raya(card);
    fic_fila_lista(card, "Alineación", 1, *fic_justificar() ? "Justificado" : "A la izquierda");
    raya(card);
    fic_fila_abrir(card, "Márgenes a medida", "", fic_margenes_a_medida);
    raya(card);

    /* pie: Restablecer y Listo, y la pista */
    lv_obj_t *pie = caja(card);
    lv_obj_set_size(pie, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(pie, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(pie, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(pie, U(20), 0);
    lv_obj_set_style_pad_bottom(pie, U(16), 0);
    lv_obj_set_style_pad_row(pie, U(14), 0);
    lv_obj_t *fila = caja(pie);
    lv_obj_set_size(fila, LV_SIZE_CONTENT, U(70));
    lv_obj_set_flex_flow(fila, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fila, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fila, U(24), 0);
    lv_obj_t *b1 = boton(fila, U(290), U(70), "Restablecer", f_ui_b, 0, fic_restablecer, NULL);
    lv_obj_set_style_radius(b1, U(35), 0);
    lv_obj_t *b2 = boton(fila, U(290), U(70), "Listo", f_ui_b, 1, fic_cerrar, NULL);
    lv_obj_set_style_radius(b2, U(35), 0);
    lv_obj_t *ayuda = texto(pie, f_peq, "Toca - + o ‹ › para cambiar · fuera para cerrar");
    (void)ayuda;
}

static void fic_reabrir(void) { fic_dibujar(); }

static void abrir_ficha(void) {
    fic_sec = 0;
    fic_vista = 0;
    fic_dibujar();
}

/* Abre la ficha de Ajustes de lectura en una sección concreta (0 = Biblia, 1 = Otros módulos).
   La usa la opción «Ajustes de lectura...» del menú ⋮ del devocional (bsh_modulos.c). */
void abrir_ajustes_lectura(int seccion) {
    fic_sec = seccion ? 1 : 0;
    fic_vista = 0;
    fic_dibujar();
}

/* ------------------------------------------------------------------ */
/* Panel lateral                                                       */
/* ------------------------------------------------------------------ */

static lv_obj_t *pan_fondo;
/* las opciones del panel: el valor de cada una es el que recibe al_opcion */
enum { OP_PASAJE, OP_BUSCAR, OP_COMENTARIO, OP_DICCIONARIO, OP_NOTAS, OP_DEVOCIONAL, OP_FAVORITOS,
       OP_GUARDAR_FAV, OP_LECTURA, OP_AVANZADOS, OP_SALIR, N_OPCIONES };
static const char *OPCIONES[] = {"Ir a pasaje", "Búsqueda", "Comentario", "Diccionario", "Notas",
                                 "Devocional de hoy", "Favoritos", "Guardar en favoritos…",
                                 "Ajustes de lectura", "Ajustes avanzados", "Salir"};
/* los símbolos de nerdfonts del panel de BSH táctil (ICONOS de bsh_lector.lua): pasaje, buscar,
   comentario, diccionario, notas, devocional, favoritos, lectura, engranaje y salir */
static const char *ICONOS_PANEL[] = {"", "", "", "", "",
                                     "", "", "", "", ""};
#define N_OPCIONES 11
/* la estrella de «Guardar en favoritos…»: U+F005 de nerdfonts, en UTF-8 */
static const char *ICONO_FAV = "\xEF\x80\x85";
const lv_font_t *f_ico;

static void pan_cerrar(lv_event_t *e) {
    (void)e;
    if (pan_fondo) lv_obj_delete(pan_fondo);
    pan_fondo = NULL;
}

static void al_opcion(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    pan_cerrar(NULL);
    switch (i) {
    case OP_PASAJE: abrir_selector(); break;
    case OP_BUSCAR: abrir_busqueda(); break;
    case OP_COMENTARIO: abrir_comentario(); break;
    case OP_DICCIONARIO: abrir_diccionario(); break;
    case OP_NOTAS: abrir_notas(); break;
    case OP_DEVOCIONAL: abrir_devocional(); break;
    case OP_FAVORITOS: abrir_favoritos(); break;
    case OP_GUARDAR_FAV: abrir_favoritos_estrella(); break;
    case OP_LECTURA: abrir_ficha(); break;
    case OP_AVANZADOS: abrir_ajustes_avanzados(); break;
    case OP_SALIR: cb_salir(e); break;
    }
}

static void abrir_panel(lv_event_t *e) {
    (void)e;
    pan_cerrar(NULL);
    pan_fondo = caja(lv_layer_top());
    lv_obj_set_size(pan_fondo, ancho, alto);
    lv_obj_add_flag(pan_fondo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pan_fondo, pan_cerrar, LV_EVENT_CLICKED, NULL);

    lv_obj_t *p = caja(pan_fondo);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(p, U(760), alto);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(p, BLANCO, 0);
    lv_obj_set_style_border_side(p, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_width(p, U(5), 0);
    lv_obj_set_style_border_color(p, NEGRO, 0);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);

    /* cabecera: el logo y el nombre */
    lv_obj_t *cab = caja(p);
    lv_obj_set_size(cab, LV_PCT(100), U(170));
    lv_obj_set_style_border_side(cab, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(cab, U(4), 0);
    lv_obj_set_style_border_color(cab, NEGRO, 0);
    lv_obj_t *logo = imagen(cab, &ic_logo, NEGRO);
    lv_obj_align(logo, LV_ALIGN_LEFT_MID, U(36), 0);
    lv_obj_t *nom = texto(cab, f_tit, "Bible Study Hub");
    lv_obj_align(nom, LV_ALIGN_LEFT_MID, U(36) + U(140), 0);

    int hay_sel = bt_seleccionado(lector) > 0;
    for (int i = 0; i < N_OPCIONES; i++) {
        if (i == OP_GUARDAR_FAV && !hay_sel) continue;   /* solo con un versículo resaltado */
        lv_obj_t *f = caja(p);
        lv_obj_set_size(f, LV_PCT(100), U(104));
        lv_obj_add_flag(f, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(f, al_opcion, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_set_style_border_side(f, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(f, U(i == OP_AVANZADOS ? 4 : 2), 0);
        lv_obj_set_style_border_color(f, NEGRO, 0);
        /* el icono centrado en una columna fija, para que los textos queden alineados */
        lv_obj_t *ic = texto(f, f_ico,
                             i == OP_GUARDAR_FAV ? ICONO_FAV
                             : ICONOS_PANEL[i < OP_GUARDAR_FAV ? i : i - 1]);
        lv_obj_set_width(ic, U(64));
        lv_obj_set_style_text_align(ic, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(ic, LV_ALIGN_LEFT_MID, U(40), 0);
        lv_obj_t *l = texto(f, f_ui_b, OPCIONES[i]);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, U(40) + U(64) + U(30), 0);
    }
}

/* ------------------------------------------------------------------ */
/* Barra de arriba                                                     */
/* ------------------------------------------------------------------ */

static void al_ref(lv_event_t *e) { (void)e; abrir_selector(); }

#ifdef BSH_CASA
static void al_inicio(lv_event_t *e) {
    (void)e;
    guardar();
    inicio_mostrar();
}
#endif

/* símbolos de la letra de iconos de KOReader (nerdfonts), los mismos que usa BSH táctil */
static int utf8(uint32_t c, char *b) {
    if (c < 0x80) { b[0] = (char)c; return 1; }
    if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); return 2; }
    b[0] = (char)(0xe0 | c >> 12);
    b[1] = (char)(0x80 | ((c >> 6) & 0x3f));
    b[2] = (char)(0x80 | (c & 0x3f));
    return 3;
}

/* el icono de la batería según el nivel, como powerd:getBatterySymbol() de KOReader */
static uint32_t simbolo_bateria(int nivel, int cargando) {
    static const uint32_t NIVELES[] = {0xe782, 0xe779, 0xe77a, 0xe77b, 0xe77c, 0xe77d, 0xe77e, 0xe77f,
                                       0xe780, 0xe781, 0xe778};
    if (cargando) return 0xe783;
    if (nivel < 0) nivel = 0;
    if (nivel > 100) nivel = 100;
    return NIVELES[nivel / 10];
}

static lv_obj_t *hora_lbl, *wifi_lbl, *bat_lbl;
static lv_obj_t *hora_lbl_lector, *wifi_lbl_lector, *bat_lbl_lector;
static char estado_antes[64];

/* la hora, el Wi-Fi (negro si está conectado, gris si no) y la batería; repinta solo si cambió */
void pintar_estado(lv_timer_t *t) {
    (void)t;
    time_t s = time(NULL);
    struct tm tm;
    localtime_r(&s, &tm);
    int bat = -1, cargando = 0, wifi = 0;
    FILE *p = popen("lipc-get-prop com.lab126.powerd battLevel; lipc-get-prop com.lab126.powerd isCharging;"
                    " lipc-get-prop com.lab126.wifid cmState", "r");
    if (p) {
        char estado[32] = "";
        if (fscanf(p, "%d %d %31s", &bat, &cargando, estado) < 1) bat = -1;
        wifi = strcmp(estado, "CONNECTED") == 0;
        pclose(p);
    }
    char clave[64];
    snprintf(clave, sizeof clave, "%d:%02d|%d|%d|%d", tm.tm_hour, tm.tm_min, bat, cargando, wifi);
    if (!strcmp(clave, estado_antes)) return;
    snprintf(estado_antes, sizeof estado_antes, "%s", clave);

    char b[32];
    snprintf(b, sizeof b, "%d:%02d", tm.tm_hour, tm.tm_min);
    lv_label_set_text(hora_lbl, b);
    int n = utf8(0xf1eb, b);
    b[n] = 0;
    lv_label_set_text(wifi_lbl, b);
    lv_obj_set_style_text_color(wifi_lbl, wifi ? NEGRO : lv_color_hex(0xaaaaaa), 0);
    if (bat >= 0) {
        n = utf8(simbolo_bateria(bat, cargando), b);
        snprintf(b + n, sizeof b - (size_t)n, " %d%%", bat);
        lv_label_set_text(bat_lbl, b);
    } else {
        lv_label_set_text(bat_lbl, "");
    }
}

static void crear_barra(lv_obj_t *scr) {
    barra = caja(scr);
    lv_obj_set_size(barra, ancho, ALTO_BARRA);
    lv_obj_set_style_border_side(barra, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(barra, U(5), 0);
    lv_obj_set_style_border_color(barra, NEGRO, 0);

    lv_obj_t *menu = caja(barra);
    lv_obj_set_size(menu, U(110), U(104));
    lv_obj_add_flag(menu, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(menu, abrir_panel, LV_EVENT_CLICKED, NULL);
    lv_obj_align(menu, LV_ALIGN_LEFT_MID, U(8), -U(2));
    lv_obj_center(imagen(menu, &ic_menu, NEGRO));

    /* hora · Wi-Fi · batería, alineados a la derecha en un ancho fijo (si cambia la hora no se
       mueve nada) */
    int ancho_estado = U(300);
    estado_lbl = caja(barra);
    lv_obj_set_size(estado_lbl, ancho_estado, U(80));
    lv_obj_set_flex_flow(estado_lbl, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(estado_lbl, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(estado_lbl, U(16), 0);
    lv_obj_align(estado_lbl, LV_ALIGN_RIGHT_MID, -U(20), -U(2));
    hora_lbl = texto(estado_lbl, f_est, "");
    wifi_lbl = texto(estado_lbl, f_est, "");
    bat_lbl = texto(estado_lbl, f_est, "");
    hora_lbl_lector = hora_lbl;
    wifi_lbl_lector = wifi_lbl;
    bat_lbl_lector = bat_lbl;

    int w_ref = ancho - U(8) - U(110) - ancho_estado - U(24) - U(40);
#ifdef BSH_CASA
    w_ref -= U(104);
#endif
    lv_obj_t *ref = caja(barra);
    lv_obj_set_size(ref, w_ref, U(80));
    lv_obj_set_style_border_width(ref, U(3), 0);
    lv_obj_set_style_border_color(ref, NEGRO, 0);
    lv_obj_set_style_radius(ref, U(14), 0);
    lv_obj_add_flag(ref, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ref, al_ref, LV_EVENT_CLICKED, NULL);
    lv_obj_align(ref, LV_ALIGN_LEFT_MID, U(8) + U(110) + U(10), -U(2));
    ref_lbl = texto(ref, f_ref, "");
    lv_obj_center(ref_lbl);

#ifdef BSH_CASA
    lv_obj_t *bi = boton_icono(barra, &ic_ui_home, al_inicio, NULL);
    lv_obj_set_size(bi, U(96), U(92));
    lv_obj_align(bi, LV_ALIGN_RIGHT_MID, -(ancho_estado + U(20) + U(8)), -U(2));
#endif

    pintar_estado(NULL);
    lv_timer_create(pintar_estado, 20000, NULL);
}

/* ------------------------------------------------------------------ */

void crear_estado(lv_obj_t *barra) {
    int ancho_estado = U(300);
    lv_obj_t *estado_lbl = caja(barra);
    lv_obj_set_size(estado_lbl, ancho_estado, U(80));
    lv_obj_set_flex_flow(estado_lbl, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(estado_lbl, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(estado_lbl, U(16), 0);
    lv_obj_align(estado_lbl, LV_ALIGN_RIGHT_MID, -U(20), -U(2));
    hora_lbl = texto(estado_lbl, f_est, "");
    wifi_lbl = texto(estado_lbl, f_est, "");
    bat_lbl = texto(estado_lbl, f_est, "");
    estado_antes[0] = 0;
    pintar_estado(NULL);
}

void restaurar_estado_lector(void) {
    hora_lbl = hora_lbl_lector;
    wifi_lbl = wifi_lbl_lector;
    bat_lbl = bat_lbl_lector;
}

void bshb_salir(void) {
    if (texto_obj) guardar();
}

void salir_app(void) {
    if (cb_salir) cb_salir(NULL);
}

/* ------------------------------------------------------------------ */
/* Pantalla de suspension (diseno de BSH)                              */
/* ------------------------------------------------------------------ */

static lv_obj_t *reposo;

static void repintar_todo(lv_timer_t *t) {
    (void)t;
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    kp_limpiar();
}

void bshb_dormir(int si) {
    if (si) {
        if (reposo) return;
        reposo = caja(lv_layer_sys());
        lv_obj_set_size(reposo, ancho, alto);
        lv_obj_set_style_bg_opa(reposo, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(reposo, BLANCO, 0);

        lv_obj_t *logo = imagen(reposo, &ic_logo_grande, NEGRO);
        lv_image_set_scale(logo, (uint32_t)(256 * ancho / 1072));
        lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, U(220));

        lv_obj_t *tit = texto(reposo, f_reposo, "Bible Study Hub");
        lv_obj_align(tit, LV_ALIGN_TOP_MID, 0, U(670));

        lv_obj_t *box = caja(reposo);
        lv_obj_set_size(box, LV_SIZE_CONTENT, U(118));
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(box, BLANCO, 0);
        lv_obj_set_style_border_width(box, U(5), 0);
        lv_obj_set_style_border_color(box, NEGRO, 0);
        lv_obj_set_style_radius(box, U(14), 0);
        lv_obj_set_style_pad_hor(box, U(40), 0);
        lv_obj_set_style_pad_column(box, U(25), 0);
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_align(box, LV_ALIGN_TOP_MID, 0, U(851));
        lv_obj_t *circ = caja(box);
        lv_obj_set_size(circ, U(60), U(60));
        lv_obj_set_style_radius(circ, U(30), 0);
        lv_obj_set_style_bg_opa(circ, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(circ, NEGRO, 0);
        lv_obj_t *ii = texto(circ, f_tit, "i");
        lv_obj_set_style_text_color(ii, BLANCO, 0);
        lv_obj_center(ii);
        texto(box, f_reposo_msg, "Kindle en suspensión");
        kp_limpiar();
    } else {
        if (!reposo) return;
        lv_obj_delete(reposo);
        reposo = NULL;
        repintar_todo(NULL);
        /* otra vez al rato, por si algo del Kindle pintó encima al despertar */
        lv_timer_t *t = lv_timer_create(repintar_todo, 1500, NULL);
        lv_timer_set_repeat_count(t, 1);
    }
}

static long ms_desde(struct timespec *t0) {
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (t1.tv_sec - t0->tv_sec) * 1000 + (t1.tv_nsec - t0->tv_nsec) / 1000000;
}

int bshb_prueba(void) {
    struct timespec t0;
    en_prueba = 1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    fprintf(stderr, "prueba: primer cuadro...\n");
    lv_refr_now(NULL);
    fprintf(stderr, "prueba: primer cuadro en %ld ms\n", ms_desde(&t0));
    for (int i = 0; i < 12; i++) {
        clock_gettime(CLOCK_MONOTONIC, &t0);
        pasar(1);
        lv_refr_now(NULL);
        fprintf(stderr, "prueba: %s pág %d/%d en %ld ms\n", titulo, bt_pagina(lector) + 1, bt_paginas(lector), ms_desde(&t0));
    }
    clock_gettime(CLOCK_MONOTONIC, &t0);
    abrir_capitulo(19, 119, 0);
    lv_refr_now(NULL);
    fprintf(stderr, "prueba: Salmos 119 (%d págs) en %ld ms\n", bt_paginas(lector), ms_desde(&t0));
    /* el selector por páginas: AT, NT y los capítulos de Salmos */
    abrir_selector();
    lv_refr_now(NULL);
    fprintf(stderr, "prueba: selector NT, página %d de %d\n", sel_pag + 1, sel_paginas);
    sel_pag = -1;
    sel_mostrar();
    sel_pasar(1);
    lv_refr_now(NULL);
    fprintf(stderr, "prueba: selector AT, página %d de %d (%u botones)\n", sel_pag + 1, sel_paginas,
            (unsigned)lv_obj_get_child_count(sel_rejilla));
    sel_libro = 19;
    sel_pag = -1;
    sel_mostrar();
    sel_pasar(1);
    sel_pasar(1);
    lv_refr_now(NULL);
    fprintf(stderr, "prueba: Salmos, página %d de %d (%u botones)\n", sel_pag + 1, sel_paginas,
            (unsigned)lv_obj_get_child_count(sel_rejilla));
    sel_cerrar();
    /* comentario y diccionario de Juan 3:16 y de Juan 3 entero */
    abrir_capitulo(43, 3, 0);
    bt_seleccionar(lector, 16);
    prueba_modulos();
    bt_seleccionar(lector, 0);
    prueba_modulos();
    lv_refr_now(NULL);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Pantalla de inicio con barra de carga                               */
/* ------------------------------------------------------------------ */

static lv_obj_t *carga;                 /* capa de arranque, encima de todo */
static lv_obj_t *carga_bar, *carga_fase, *carga_pct;
static uint32_t t_carga;                /* lv_tick al quedar visible la pantalla de inicio */

/* La pinta ya. Se llama cuando las letras TTF ya están leídas. */
static void carga_mostrar(void) {
    if (carga) return;
    carga = caja(lv_layer_sys());
    lv_obj_set_size(carga, ancho, alto);
    lv_obj_set_style_bg_opa(carga, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(carga, BLANCO, 0);
    lv_obj_add_flag(carga, LV_OBJ_FLAG_CLICKABLE);   /* que un toque no traspase al lector */

    lv_obj_t *logo = imagen(carga, &ic_logo_med, NEGRO);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, U(270));

    const lv_font_t *ft = letra(&serif_b, U(64));
    const lv_font_t *fs = letra(&sans_r, U(28));    /* propias: f_gr aún no existe aquí */
    const lv_font_t *fp = letra(&sans_r, U(26));
    if (!ft) ft = LV_FONT_DEFAULT;
    if (!fs) fs = LV_FONT_DEFAULT;
    if (!fp) fp = LV_FONT_DEFAULT;
    lv_obj_t *tit = texto(carga, ft, "Bible Study Hub");
    lv_obj_align(tit, LV_ALIGN_TOP_MID, 0, U(575));

    lv_obj_t *sub = texto(carga, fs, "Herramienta de Estudio Bíblico offline para e-Readers");
    lv_obj_set_style_text_color(sub, lv_color_hex(0x666666), 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, U(690));

    /* La barra de carga: una píldora. Pista gris muy clara y, dentro, un relleno negro con
       un degradado suave; las puntas redondeadas las pone LV_RADIUS_CIRCLE. */
    carga_bar = lv_bar_create(carga);
    lv_obj_remove_style_all(carga_bar);
    lv_obj_set_size(carga_bar, U(620), U(20));
    lv_bar_set_range(carga_bar, 0, 100);
    lv_bar_set_value(carga_bar, 0, LV_ANIM_OFF);
    lv_obj_align(carga_bar, LV_ALIGN_TOP_MID, 0, U(840));
    lv_obj_set_style_radius(carga_bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(carga_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(carga_bar, lv_color_hex(0xE3E3E3), LV_PART_MAIN);
    lv_obj_set_style_anim_duration(carga_bar, 350, LV_PART_MAIN);
    lv_obj_set_style_radius(carga_bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(carga_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(carga_bar, NEGRO, LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(carga_bar, lv_color_hex(0x555555), LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(carga_bar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);

    carga_fase = texto(carga, fp, "Iniciando…");
    lv_obj_set_style_text_color(carga_fase, lv_color_hex(0x555555), 0);
    lv_obj_align(carga_fase, LV_ALIGN_TOP_LEFT, U(226), U(880));

    carga_pct = texto(carga, fp, "0 %");
    lv_obj_set_style_text_color(carga_pct, lv_color_hex(0x555555), 0);
    lv_obj_align(carga_pct, LV_ALIGN_TOP_RIGHT, -U(226), U(880));

    lv_obj_t *ver = texto(carga, fp, "BSH-LVGL " BSH_VERSION);
    lv_obj_set_style_text_color(ver, lv_color_hex(0x888888), 0);
    lv_obj_align(ver, LV_ALIGN_BOTTOM_MID, 0, -U(70));

    lv_refr_now(NULL);          /* que se vea la pantalla de inicio cuanto antes */
    t_carga = lv_tick_get();    /* desde aquí cuentan los ~4 s de la carga */
}

/* Deja correr LVGL (animación de la barra) hasta que pasen «hasta_ms» desde t_carga. */
static void carga_esperar(uint32_t hasta_ms) {
    while (lv_tick_elaps(t_carga) < hasta_ms) {
        lv_timer_handler();
        struct timespec ts = {0, 10000000L};
        nanosleep(&ts, NULL);
    }
}

/* Cambia la fase y avanza la barra; el porcentaje marca el tiempo: 100 % = 4000 ms. */
static void carga_paso(int pct, const char *fase) {
    if (!carga) return;
    if (fase) lv_label_set_text(carga_fase, fase);
    char b[16];
    snprintf(b, sizeof b, "%d %%", pct);
    lv_label_set_text(carga_pct, b);
    lv_bar_set_value(carga_bar, pct, LV_ANIM_ON);
    carga_esperar((uint32_t)pct * 40);
    if (pct >= 100) carga_esperar(4350);      /* que se vea «Listo» un momento antes de salir */
    lv_refr_now(NULL);
}

static void carga_quitar(void) {
    if (!carga) return;
    lv_obj_delete(carga);
    carga = NULL;
    carga_bar = carga_fase = carga_pct = NULL;
    kp_limpiar();               /* el primer cuadro del lector: completo */
}

void bshb_crear(void (*al_salir)(lv_event_t *)) {
    cb_salir = al_salir;
    lv_display_t *disp = lv_display_get_default();
    ancho = lv_display_get_horizontal_resolution(disp);
    alto = lv_display_get_vertical_resolution(disp);

    cargar_ttf(&serif[0], "NotoSerif-Regular.ttf");
    cargar_ttf(&serif[1], "NotoSerif-Bold.ttf");
    cargar_ttf(&serif[2], "NotoSerif-Italic.ttf");
    cargar_ttf(&serif[3], "NotoSerif-BoldItalic.ttf");
    serif_b = serif[1];
    cargar_ttf(&sans_r, "NotoSans-Regular.ttf");
    cargar_ttf(&sans_b, "NotoSans-Bold.ttf");
#ifdef BSH_CASA
    cargar_ttf(&inter_r, "Inter-Regular.ttf");
    cargar_ttf(&inter_sb, "Inter-SemiBold.ttf");
    cargar_ttf(&inter_b, "Inter-Bold.ttf");
    if (!inter_r.d) inter_r = sans_r;
    if (!inter_sb.d) inter_sb = sans_b;
    if (!inter_b.d) inter_b = sans_b;
#endif
    cargar_ttf(&free_serif, "/mnt/us/koreader/fonts/freefont/FreeSerif.ttf");
    if (!sans_b.d) sans_b = sans_r;
    carga_mostrar();
    carga_paso(15, "Leyendo los índices…");
    f_ui = letra_ui(&sans_r, 32);
    f_ui_b = letra_ui(&sans_b, 32);
    f_peq = letra_ui(&sans_r, 26);
    f_tit = letra_ui(&serif_b, 40);
    f_sec = letra_ui(&sans_b, 26);
    f_gr = letra_ui(&sans_r, 28);
    f_gr_b = letra_ui(&sans_b, 28);
    f_tit_s = letra_ui(&sans_b, 40);
    f_reposo = letra_ui(&sans_b, 84);
    f_reposo_msg = letra_ui(&sans_r, 40);
    lv_font_t *r = letra(&sans_b, U(34));
    if (r) r->fallback = &lv_font_montserrat_28;   /* la flecha ▾ (LV_SYMBOL_DOWN) */
    f_ref = r ? r : LV_FONT_DEFAULT;
    /* la barra de estado: Noto Sans negrita con los iconos de nerdfonts de respaldo */
    static Ttf simbolos;
    cargar_ttf(&simbolos, "symbols.ttf");
    lv_font_t *est = letra(&sans_b, U(30));
    lv_font_t *sim = letra(&simbolos, U(34));
    if (est && sim) est->fallback = sim;
    f_est = est ? est : f_ui_b;
    lv_font_t *ico = letra(&simbolos, U(44));   /* los iconos del panel lateral */
    f_ico = ico ? ico : f_ui_b;
    /* Noto Sans no trae ✓ ni ★: las filas de opciones (f_gr, f_gr_b) usan symbols.ttf de respaldo */
    lv_font_t *sim_chica = letra(&simbolos, U(28));
    if (sim_chica) {
        ((lv_font_t *)f_gr)->fallback = sim_chica;
        ((lv_font_t *)f_gr_b)->fallback = sim_chica;
    }
    fprintf(stderr, "bsh: letras listas\n");
    carga_paso(32, "Verificando el contenido de la app…");

    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(scr, BLANCO, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    crear_barra(scr);
    lector = bt_crear(scr);
    texto_obj = bt_obj(lector);
    lv_obj_add_event_cb(texto_obj, al_tocar_texto, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(texto_obj, al_tocar_texto, LV_EVENT_RELEASED, NULL);
    pie_lbl = texto(scr, f_peq, "");
    lv_obj_align(pie_lbl, LV_ALIGN_BOTTOM_MID, 0, -U(14));

    fprintf(stderr, "bsh: pantalla armada\n");
    carga_paso(50, "Revisando las fuentes internas…");
    if (!abrir_biblia()) {
        lv_label_set_text(ref_lbl, "Sin Biblia");
        lv_label_set_text(pie_lbl, "No encuentro la Biblia de BSH (bsh-touch)");
        carga_quitar();
        return;
    }
    carga_paso(72, "Comprobando los módulos disponibles…");
    leer_posicion();
    if (aj.libro < 1 || aj.libro > 66) aj.libro = 43;
    if (aj.cap < 1 || aj.cap > n_caps[aj.libro]) aj.cap = 1;
    int pag = aj.pag;
    carga_paso(88, "Preparando la lectura…");
    abrir_capitulo(aj.libro, aj.cap, 0);
    bt_ir_pagina(lector, pag);
    poner_pie();
    carga_paso(100, "Listo");
    carga_quitar();
#ifdef BSH_CASA
    if (!getenv("BSH_PRUEBA")) inicio_crear(1);
#endif
}
