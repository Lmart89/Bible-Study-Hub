/* Interfaz de inicio de BSH-LVGL, inspirada en los lanzadores tipo tableta
   (tarjetas grandes, tipografía clara, acciones redondas y barra inferior).
   Todo se dibuja en blanco y negro con LVGL: sin sombras, sin animaciones
   continuas y con áreas táctiles de al menos 100 px. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lvgl.h"
#include "bsh_comun.h"
#include "bsh_iconos.h"
#include "inicio.h"
#include "kindle_pantalla.h"

#define TINTA       lv_color_hex(0x111111)
#define TINTA_SUAVE lv_color_hex(0x555555)
#define GRIS        lv_color_hex(0x6A6A6A)
#define GRIS_CLARO  lv_color_hex(0x9A9A9A)
#define LINEA       lv_color_hex(0xD8D8D8)
#define NUBE        lv_color_hex(0xF1F1F1)
#define PULSO       lv_color_hex(0xE8E8E8)

static const lv_font_t *f_saludo, *f_fecha, *f_marca, *f_hora, *f_buscar, *f_buscar_btn;
static const lv_font_t *f_seccion, *f_tile, *f_desc, *f_quick, *f_nav;
static const lv_font_t *f_hero_tag, *f_hero, *f_hero_sub, *f_hero_pill, *f_cap, *f_num2, *f_num3;
static const lv_font_t *f_heading, *f_sub, *f_tip, *f_tip_t;

static lv_obj_t *raiz, *contenido, *barra_nav;
static lv_obj_t *nav_item[4], *nav_circulo[4], *nav_icono[4], *nav_texto[4];
static lv_obj_t *lbl_hora, *lbl_wifi, *lbl_bat;
static int pagina_actual;
static char estado_previo[96];

static int U_(int v) { return (int)((int64_t)v * ancho / 1072); }

/* LVGL hace clicable hasta un lv_obj vacío; los recuadros decorativos de dentro de
   una tarjeta deben ser pasivos o se comen el toque antes de que llegue a la tarjeta. */
static lv_obj_t *nodo(lv_obj_t *padre) {
    lv_obj_t *o = caja(padre);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void usar_fuente(const lv_font_t **dst, const lv_font_t *f) {
    *dst = f ? f : LV_FONT_DEFAULT;
}

static void cargar_fuentes(void) {
    usar_fuente(&f_saludo, fuente_inter(46, 1));
    usar_fuente(&f_fecha, fuente_inter(25, 0));
    usar_fuente(&f_marca, fuente_inter(25, 1));
    usar_fuente(&f_hora, fuente_inter(29, 1));
    usar_fuente(&f_buscar, fuente_inter(28, 0));
    usar_fuente(&f_buscar_btn, fuente_inter(24, 1));
    usar_fuente(&f_seccion, fuente_inter(25, 1));
    usar_fuente(&f_tile, fuente_inter(30, 1));
    usar_fuente(&f_desc, fuente_inter(22, 0));
    usar_fuente(&f_quick, fuente_inter(25, 1));
    usar_fuente(&f_nav, fuente_inter(22, 1));
    usar_fuente(&f_hero_tag, fuente_inter(20, 1));
    usar_fuente(&f_hero, fuente_serif(58, 1));
    usar_fuente(&f_hero_sub, fuente_inter(24, 0));
    usar_fuente(&f_hero_pill, fuente_inter(27, 1));
    usar_fuente(&f_cap, fuente_inter(18, 1));
    usar_fuente(&f_num2, fuente_serif(180, 1));
    usar_fuente(&f_num3, fuente_serif(130, 1));
    usar_fuente(&f_heading, fuente_inter(50, 1));
    usar_fuente(&f_sub, fuente_inter(26, 0));
    usar_fuente(&f_tip, fuente_inter(23, 0));
    usar_fuente(&f_tip_t, fuente_inter(27, 1));
}

/* ------------------------------------------------------------------ */
/* Símbolos de estado (la fuente de iconos es la de nerdfonts de BSH)  */
/* ------------------------------------------------------------------ */

static int utf8(uint32_t c, char *b) {
    if (c < 0x80) { b[0] = (char)c; return 1; }
    if (c < 0x800) {
        b[0] = (char)(0xc0 | (c >> 6));
        b[1] = (char)(0x80 | (c & 0x3f));
        return 2;
    }
    b[0] = (char)(0xe0 | (c >> 12));
    b[1] = (char)(0x80 | ((c >> 6) & 0x3f));
    b[2] = (char)(0x80 | (c & 0x3f));
    return 3;
}

static uint32_t simbolo_bateria(int nivel, int cargando) {
    static const uint32_t NIVELES[] = {0xe782, 0xe779, 0xe77a, 0xe77b, 0xe77c, 0xe77d, 0xe77e, 0xe77f,
                                       0xe780, 0xe781, 0xe778};
    if (cargando) return 0xe783;
    if (nivel < 0) nivel = 0;
    if (nivel > 100) nivel = 100;
    return NIVELES[nivel / 10];
}

static void estado_pintar(void) {
    int hh = 0, mm = 0, bat = -1, cargando = 0, wifi = 0;
    const char *demo = getenv("BSH_DEMO_ESTADO");
    if (demo) {
        if (sscanf(demo, "%d:%d %d %d %d", &hh, &mm, &bat, &cargando, &wifi) < 2) {
            hh = 20; mm = 41; bat = 82; wifi = 1;
        }
    } else {
        time_t s = time(NULL);
        struct tm *tm = localtime(&s);
        if (tm) { hh = tm->tm_hour; mm = tm->tm_min; }
        FILE *p = popen("lipc-get-prop com.lab126.powerd battLevel; lipc-get-prop com.lab126.powerd isCharging;"
                        " lipc-get-prop com.lab126.wifid cmState", "r");
        if (p) {
            char estado[32] = "";
            if (fscanf(p, "%d %d %31s", &bat, &cargando, estado) < 1) bat = -1;
            wifi = strcmp(estado, "CONNECTED") == 0;
            pclose(p);
        }
    }
    char clave[96];
    snprintf(clave, sizeof clave, "%02d:%02d|%d|%d|%d", hh, mm, bat, cargando, wifi);
    if (!strcmp(clave, estado_previo)) return;
    snprintf(estado_previo, sizeof estado_previo, "%s", clave);

    if (lbl_hora) {
        char b[16];
        snprintf(b, sizeof b, "%02d:%02d", hh, mm);
        lv_label_set_text(lbl_hora, b);
    }
    if (lbl_wifi) {
        char b[8] = {0};
        int n = utf8(0xf1eb, b);
        b[n] = 0;
        lv_label_set_text(lbl_wifi, b);
        lv_obj_set_style_text_color(lbl_wifi, wifi ? TINTA : GRIS_CLARO, 0);
    }
    if (lbl_bat) {
        char b[32];
        if (bat >= 0) {
            int n = utf8(simbolo_bateria(bat, cargando), b);
            snprintf(b + n, sizeof b - (size_t)n, " %d%%", bat);
        } else {
            snprintf(b, sizeof b, "—");
        }
        lv_label_set_text(lbl_bat, b);
    }
}

/* ------------------------------------------------------------------ */
/* Ayudas de dibujo                                                    */
/* ------------------------------------------------------------------ */

static lv_obj_t *texto_en(lv_obj_t *padre, const lv_font_t *f, const char *t, int x, int y,
                          lv_color_t color) {
    lv_obj_t *l = texto(padre, f, t);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_pos(l, x, y);
    return l;
}

static void hacer_pulsable(lv_obj_t *o, lv_event_cb_t cb, void *dato) {
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, cb, LV_EVENT_CLICKED, dato);
}

static void al_leer(lv_event_t *e) { (void)e; inicio_ocultar(); }
static void al_abrir_busqueda(lv_event_t *e) { (void)e; abrir_busqueda(); }
static void al_abrir_devocional(lv_event_t *e) { (void)e; abrir_devocional(); }
static void al_abrir_notas(lv_event_t *e) { (void)e; abrir_notas(); }
static void al_abrir_favoritos(lv_event_t *e) { (void)e; abrir_favoritos(); }
static void al_abrir_comentario(lv_event_t *e) { (void)e; abrir_comentario(); }
static void al_abrir_diccionario(lv_event_t *e) { (void)e; abrir_diccionario(); }
static void al_abrir_sistema(lv_event_t *e) { (void)e; abrir_ajustes_avanzados(); }
static void al_abrir_lectura(lv_event_t *e) { (void)e; abrir_ajustes_lectura(0); }

/* Barra de búsqueda global: toda la píldora abre la búsqueda FTS de la Biblia. */
static lv_obj_t *barra_buscar(lv_obj_t *padre, int y) {
    lv_obj_t *b = caja(padre);
    lv_obj_set_pos(b, U_(48), U_(y));
    lv_obj_set_size(b, U_(976), U_(80));
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, NUBE, 0);
    lv_obj_set_style_bg_color(b, PULSO, LV_STATE_PRESSED);
    lv_obj_set_style_radius(b, U_(24), 0);
    hacer_pulsable(b, al_abrir_busqueda, NULL);

    lv_obj_t *ic = imagen(b, &ic_ui_search, TINTA);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, U_(24), 0);
    texto_en(b, f_buscar, "Buscar en la Biblia", U_(96), 0, TINTA_SUAVE);
    lv_obj_t *txt = lv_obj_get_child(b, -1);
    lv_obj_align(txt, LV_ALIGN_LEFT_MID, U_(96), 0);

    lv_obj_t *btn = nodo(b);
    lv_obj_set_size(btn, U_(118), U_(54));
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -U_(14), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, TINTA, 0);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_t *bl = texto(btn, f_buscar_btn, "Buscar");
    lv_obj_set_style_text_color(bl, BLANCO, 0);
    lv_obj_center(bl);
    return b;
}

/* Tarjeta de herramienta: icono en recuadro, título, descripción y flecha. */
static lv_obj_t *tarjeta_herramienta(lv_obj_t *padre, int x, int y, int w, int h,
                                     const lv_image_dsc_t *icono, const char *titulo,
                                     const char *desc, lv_event_cb_t cb) {
    lv_obj_t *c = caja(padre);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, BLANCO, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(0xF0F0F0), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(c, U_(2), 0);
    lv_obj_set_style_border_color(c, LINEA, 0);
    lv_obj_set_style_radius(c, U_(26), 0);
    hacer_pulsable(c, cb, NULL);

    lv_obj_t *cuadro = nodo(c);
    lv_obj_set_size(cuadro, U_(82), U_(82));
    lv_obj_align(cuadro, LV_ALIGN_LEFT_MID, U_(22), 0);
    lv_obj_set_style_bg_opa(cuadro, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cuadro, NUBE, 0);
    lv_obj_set_style_radius(cuadro, U_(22), 0);
    lv_obj_t *ic = imagen(cuadro, icono, TINTA);
    lv_obj_center(ic);

    int y_titulo = h / 2 - U_(48);
    lv_obj_t *t = texto_en(c, f_tile, titulo, U_(122), y_titulo, TINTA);
    lv_obj_set_width(t, w - U_(184));
    lv_obj_set_height(t, lv_font_get_line_height(f_tile));
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_t *d = texto_en(c, f_desc, desc, U_(122), y_titulo + U_(46), GRIS);
    lv_obj_set_width(d, w - U_(184));
    lv_obj_set_height(d, lv_font_get_line_height(f_desc));
    lv_label_set_long_mode(d, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *flecha = imagen(c, &ic_ui_arrow, lv_color_hex(0x777777));
    lv_image_set_scale(flecha, 130);
    lv_obj_align(flecha, LV_ALIGN_RIGHT_MID, -U_(22), 0);
    return c;
}

/* Botón redondo con etiqueta debajo, como los accesos de ZenOS. */
static void acceso_rapido(lv_obj_t *padre, int cx, int y, const lv_image_dsc_t *icono,
                          const char *titulo, lv_event_cb_t cb) {
    lv_obj_t *c = caja(padre);
    lv_obj_set_size(c, U_(104), U_(104));
    lv_obj_set_pos(c, cx - U_(52), y);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, BLANCO, 0);
    lv_obj_set_style_bg_color(c, PULSO, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(c, U_(3), 0);
    lv_obj_set_style_border_color(c, TINTA, 0);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    hacer_pulsable(c, cb, NULL);
    lv_obj_t *ic = imagen(c, icono, TINTA);
    lv_obj_center(ic);

    lv_obj_t *l = texto(padre, f_quick, titulo);
    lv_obj_set_width(l, U_(226));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, cx - U_(113), y + U_(112));
}

/* ------------------------------------------------------------------ */
/* Cabecera y barra inferior                                           */
/* ------------------------------------------------------------------ */

static void cabecera(lv_obj_t *padre) {
    lv_obj_t *logo_caja = nodo(padre);
    lv_obj_set_size(logo_caja, U_(84), U_(84));
    lv_obj_set_pos(logo_caja, U_(34), U_(4));
    lv_obj_t *logo = imagen(logo_caja, &ic_logo, TINTA);
    lv_image_set_scale(logo, 118);
    lv_obj_center(logo);

    lv_obj_t *marca = texto_en(padre, f_marca, "Bible Study Hub", U_(116), U_(27), TINTA);
    (void)marca;

    lv_obj_t *estado = nodo(padre);
    lv_obj_set_size(estado, U_(360), U_(80));
    lv_obj_set_pos(estado, ancho - U_(360) - U_(36), U_(4));
    lv_obj_set_flex_flow(estado, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(estado, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(estado, U_(14), 0);
    lbl_hora = texto(estado, f_hora, "");
    lbl_wifi = texto(estado, f_est, "");
    lbl_bat = texto(estado, f_est, "");
}

static void nav_cb(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (getenv("BSH_DEBUG_TOQUE")) fprintf(stderr, "inicio: nav_cb %d\n", i);
    if (i == 0) inicio_pagina(0);
    else if (i == 1) inicio_ocultar();
    else if (i == 2) inicio_pagina(1);
    else abrir_ajustes_avanzados();
}

static void nav_marcar(int sel) {
    for (int i = 0; i < 4; i++) {
        int activo = i == sel;
        lv_obj_set_style_bg_opa(nav_circulo[i], activo ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_image_recolor(nav_icono[i], activo ? BLANCO : TINTA, 0);
        lv_obj_set_style_text_color(nav_texto[i], activo ? TINTA : GRIS, 0);
    }
}

static void estado_timer_cb(lv_timer_t *t) {
    (void)t;
    estado_pintar();
}

static void crear_nav(void) {
    static const lv_image_dsc_t *ICONOS[4];
    static const char *TEXTOS[4] = {"Inicio", "Biblia", "Estudiar", "Ajustes"};
    ICONOS[0] = &ic_ui_home;
    ICONOS[1] = &ic_ui_book;
    ICONOS[2] = &ic_ui_apps;
    ICONOS[3] = &ic_ui_settings;

    barra_nav = nodo(raiz);
    lv_obj_set_size(barra_nav, ancho, U_(136));
    lv_obj_align(barra_nav, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(barra_nav, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(barra_nav, BLANCO, 0);
    lv_obj_set_style_border_side(barra_nav, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(barra_nav, U_(2), 0);
    lv_obj_set_style_border_color(barra_nav, LINEA, 0);

    int w = ancho / 4;
    for (int i = 0; i < 4; i++) {
        lv_obj_t *it = caja(barra_nav);
        lv_obj_set_pos(it, i * w, 0);
        lv_obj_set_size(it, w, U_(136));
        lv_obj_set_style_bg_color(it, lv_color_hex(0xF2F2F2), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(it, LV_OPA_COVER, LV_STATE_PRESSED);
        hacer_pulsable(it, nav_cb, (void *)(intptr_t)i);
        nav_item[i] = it;

        lv_obj_t *cir = nodo(it);
        lv_obj_set_size(cir, U_(64), U_(64));
        lv_obj_align(cir, LV_ALIGN_TOP_MID, 0, U_(10));
        lv_obj_set_style_radius(cir, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(cir, TINTA, 0);
        lv_obj_set_style_bg_opa(cir, LV_OPA_TRANSP, 0);
        nav_circulo[i] = cir;

        lv_obj_t *ic = imagen(cir, ICONOS[i], TINTA);
        lv_image_set_scale(ic, 190);
        lv_obj_center(ic);
        nav_icono[i] = ic;

        lv_obj_t *l = texto(it, f_nav, TEXTOS[i]);
        lv_obj_set_style_text_color(l, GRIS, 0);
        lv_obj_align(l, LV_ALIGN_TOP_MID, 0, U_(84));
        nav_texto[i] = l;
    }
}

/* ------------------------------------------------------------------ */
/* Página Inicio                                                       */
/* ------------------------------------------------------------------ */

static void fecha_es(char *b, size_t n) {
    static const char *DIAS[] = {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"};
    static const char *MESES[] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio",
                                  "agosto", "septiembre", "octubre", "noviembre", "diciembre"};
    time_t s = time(NULL);
    struct tm *tm = localtime(&s);
    if (!tm) { snprintf(b, n, "Hoy"); return; }
    snprintf(b, n, "%s, %d de %s", DIAS[tm->tm_wday], tm->tm_mday, MESES[tm->tm_mon]);
}

static void pintar_inicio(lv_obj_t *p) {
    time_t s = time(NULL);
    struct tm *tm = localtime(&s);
    int hora = tm ? tm->tm_hour : 12;
    const char *saludo = hora < 12 ? "Buenos días" : hora < 19 ? "Buenas tardes" : "Buenas noches";
    texto_en(p, f_saludo, saludo, U_(48), U_(104), TINTA);
    char fecha[96];
    fecha_es(fecha, sizeof fecha);
    texto_en(p, f_fecha, fecha, U_(48), U_(166), GRIS);

    barra_buscar(p, 214);

    /* Tarjeta oscura «Continuar leyendo»: el único bloque de tinta llena de la pantalla. */
    int libro = 43, cap = 1, verso = 0;
    pasaje_actual(&libro, &cap, &verso);
    if (libro < 1 || libro > 66) { libro = 43; cap = 1; verso = 0; }
    char ref[96];
    if (verso > 0) snprintf(ref, sizeof ref, "%s %d:%d", LIBROS[libro - 1], cap, verso);
    else snprintf(ref, sizeof ref, "%s %d", LIBROS[libro - 1], cap);
    int pag = 1, pags = 1;
    lector_pagina_info(&pag, &pags);
    char sub[128];
    snprintf(sub, sizeof sub, "Reina-Valera 1960  ·  Página %d de %d", pag, pags);
    char num[16];
    snprintf(num, sizeof num, "%d", cap);

    lv_obj_t *hero = caja(p);
    lv_obj_set_pos(hero, U_(48), U_(314));
    lv_obj_set_size(hero, U_(976), U_(280));
    lv_obj_set_style_bg_opa(hero, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(hero, TINTA, 0);
    lv_obj_set_style_bg_color(hero, lv_color_hex(0x2B2B2B), LV_STATE_PRESSED);
    lv_obj_set_style_radius(hero, U_(30), 0);
    hacer_pulsable(hero, al_leer, NULL);

    lv_obj_t *etq = texto_en(hero, f_hero_tag, "CONTINUAR LEYENDO", U_(32), U_(28),
                             lv_color_hex(0xC4C4C4));
    lv_obj_set_style_text_letter_space(etq, U_(2), 0);
    lv_obj_t *ref_l = texto_en(hero, f_hero, ref, U_(32), U_(58), BLANCO);
    lv_obj_set_width(ref_l, U_(640));
    lv_obj_set_height(ref_l, lv_font_get_line_height(f_hero));
    lv_label_set_long_mode(ref_l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_t *sub_l = texto_en(hero, f_hero_sub, sub, U_(32), U_(140), lv_color_hex(0xBDBDBD));
    lv_obj_set_width(sub_l, U_(640));
    lv_obj_set_height(sub_l, lv_font_get_line_height(f_hero_sub));
    lv_label_set_long_mode(sub_l, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *pill = nodo(hero);
    lv_obj_set_pos(pill, U_(32), U_(190));
    lv_obj_set_size(pill, U_(320), U_(62));
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pill, BLANCO, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_t *pl = texto(pill, f_hero_pill, "Seguir leyendo");
    lv_obj_set_style_text_color(pl, TINTA, 0);
    lv_obj_align(pl, LV_ALIGN_LEFT_MID, U_(26), 0);
    lv_obj_t *pa = imagen(pill, &ic_ui_arrow, TINTA);
    lv_image_set_scale(pa, 135);
    lv_obj_align(pa, LV_ALIGN_RIGHT_MID, -U_(18), 0);

    lv_obj_t *cap_lbl = texto_en(hero, f_cap, "CAPÍTULO", 0, U_(30), lv_color_hex(0x8E8E8E));
    lv_obj_set_style_text_letter_space(cap_lbl, U_(2), 0);
    lv_obj_align(cap_lbl, LV_ALIGN_TOP_RIGHT, -U_(30), U_(30));
    lv_obj_t *num_lbl = texto_en(hero, cap < 100 ? f_num2 : f_num3, num, 0, 0,
                                 lv_color_hex(0x5E5E5E));
    lv_obj_align(num_lbl, LV_ALIGN_RIGHT_MID, -U_(26), U_(14));

    /* Accesos rápidos: cuatro botones redondos con etiqueta. */
    texto_en(p, f_seccion, "Accesos rápidos", U_(48), U_(620), TINTA);
    int ancho_col = (ancho - 2 * U_(48)) / 4;
    int cx = U_(48) + ancho_col / 2;
    acceso_rapido(p, cx, U_(664), &ic_ui_search, "Buscar", al_abrir_busqueda);
    acceso_rapido(p, cx + ancho_col, U_(664), &ic_ui_calendar, "Devocional", al_abrir_devocional);
    acceso_rapido(p, cx + 2 * ancho_col, U_(664), &ic_ui_notes, "Notas", al_abrir_notas);
    acceso_rapido(p, cx + 3 * ancho_col, U_(664), &ic_ui_heart, "Favoritos", al_abrir_favoritos);

    /* Más herramientas: rejilla 2×2 de tarjetas. */
    texto_en(p, f_seccion, "Más herramientas", U_(48), U_(832), TINTA);
    int w = U_(480), h = U_(184), gap = U_(16);
    int x1 = U_(48), x2 = x1 + w + gap;
    int y1 = U_(876), y2 = y1 + h + gap;
    tarjeta_herramienta(p, x1, y1, w, h, &ic_ui_comment, "Comentario", "Notas de estudio",
                        al_abrir_comentario);
    tarjeta_herramienta(p, x2, y1, w, h, &ic_ui_book, "Diccionario", "Significados y referencias",
                        al_abrir_diccionario);
    tarjeta_herramienta(p, x1, y2, w, h, &ic_ui_sliders, "Ajustes de lectura",
                        "Letra, márgenes y fuente", al_abrir_lectura);
    tarjeta_herramienta(p, x2, y2, w, h, &ic_ui_settings, "Ajustes del sistema",
                        "Red, pantalla y sistema", al_abrir_sistema);
}

/* ------------------------------------------------------------------ */
/* Página Estudiar                                                     */
/* ------------------------------------------------------------------ */

static void pintar_estudiar(lv_obj_t *p) {
    texto_en(p, f_heading, "Estudiar", U_(48), U_(104), TINTA);
    texto_en(p, f_sub, "Lee, entiende y guarda lo que descubres.", U_(48), U_(170), GRIS);
    barra_buscar(p, 220);
    texto_en(p, f_seccion, "Herramientas", U_(48), U_(322), TINTA);

    int w = U_(480), h = U_(204), gapx = U_(16), gapy = U_(18);
    int x1 = U_(48), x2 = x1 + w + gapx;
    int y[3] = {U_(368), U_(368) + h + gapy, U_(368) + 2 * (h + gapy)};
    tarjeta_herramienta(p, x1, y[0], w, h, &ic_ui_search, "Búsqueda bíblica",
                        "Encuentra palabras o frases", al_abrir_busqueda);
    tarjeta_herramienta(p, x2, y[0], w, h, &ic_ui_comment, "Comentario",
                        "Notas de estudio por pasaje", al_abrir_comentario);
    tarjeta_herramienta(p, x1, y[1], w, h, &ic_ui_book, "Diccionario",
                        "Significados y referencias", al_abrir_diccionario);
    tarjeta_herramienta(p, x2, y[1], w, h, &ic_ui_calendar, "Devocional",
                        "Una lectura para hoy", al_abrir_devocional);
    tarjeta_herramienta(p, x1, y[2], w, h, &ic_ui_notes, "Notas",
                        "Tus apuntes personales", al_abrir_notas);
    tarjeta_herramienta(p, x2, y[2], w, h, &ic_ui_heart, "Favoritos",
                        "Versículos que guardaste", al_abrir_favoritos);

    /* Consejo al pie: una tarjeta suave que cierra la página sin otro botón. */
    lv_obj_t *tip = nodo(p);
    lv_obj_set_pos(tip, U_(48), U_(1050));
    lv_obj_set_size(tip, U_(976), U_(190));
    lv_obj_set_style_bg_opa(tip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tip, NUBE, 0);
    lv_obj_set_style_radius(tip, U_(26), 0);
    lv_obj_t *ti = imagen(tip, &ic_ui_info, TINTA);
    lv_obj_align(ti, LV_ALIGN_LEFT_MID, U_(30), 0);
    texto_en(tip, f_tip_t, "Un flujo sencillo", U_(118), U_(28), TINTA);
    lv_obj_t *tt = texto_en(tip, f_tip,
                            "Empieza por el devocional de hoy, guarda los versículos que te hablen "
                            "y encuéntralos después en Favoritos.",
                            U_(118), U_(80), TINTA_SUAVE);
    lv_obj_set_width(tt, U_(810));
    lv_label_set_long_mode(tt, LV_LABEL_LONG_MODE_WRAP);
}

/* ------------------------------------------------------------------ */
/* Montaje y navegación                                                */
/* ------------------------------------------------------------------ */

static void pintar_pagina(void) {
    lbl_hora = lbl_wifi = lbl_bat = NULL;
    if (contenido) { lv_obj_delete(contenido); contenido = NULL; }
    contenido = nodo(raiz);
    lv_obj_set_size(contenido, ancho, alto - U_(136));
    lv_obj_set_pos(contenido, 0, 0);
    cabecera(contenido);
    if (pagina_actual == 1) pintar_estudiar(contenido);
    else pintar_inicio(contenido);
    estado_previo[0] = 0;
    estado_pintar();
}

void inicio_pagina(int pagina) {
    pagina_actual = pagina ? 1 : 0;
    if (!raiz || lv_obj_has_flag(raiz, LV_OBJ_FLAG_HIDDEN)) return;
    pintar_pagina();
    nav_marcar(pagina_actual == 1 ? 2 : 0);
}

void inicio_mostrar(void) {
    if (!raiz) return;
    if (!lv_obj_has_flag(raiz, LV_OBJ_FLAG_HIDDEN)) {
        if (pagina_actual != 0) inicio_pagina(0);
        return;
    }
    lv_obj_remove_flag(raiz, LV_OBJ_FLAG_HIDDEN);
    pagina_actual = 0;
    pintar_pagina();
    nav_marcar(0);
    kp_limpiar();
}

void inicio_ocultar(void) {
    if (!raiz || lv_obj_has_flag(raiz, LV_OBJ_FLAG_HIDDEN)) return;
    lv_obj_add_flag(raiz, LV_OBJ_FLAG_HIDDEN);
    kp_limpiar();
}

int inicio_es_visible(void) {
    return raiz && !lv_obj_has_flag(raiz, LV_OBJ_FLAG_HIDDEN);
}

void inicio_crear(int abrir) {
    if (raiz) return;
    cargar_fuentes();
    raiz = caja(lv_layer_top());
    lv_obj_set_size(raiz, ancho, alto);
    lv_obj_set_style_bg_opa(raiz, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(raiz, BLANCO, 0);
    lv_obj_add_flag(raiz, LV_OBJ_FLAG_CLICKABLE);
    crear_nav();
    lv_timer_create(estado_timer_cb, 20000, NULL);
    if (abrir) {
        pagina_actual = 0;
        pintar_pagina();
        nav_marcar(0);
        if (getenv("BSH_DEBUG_TOQUE")) {
            lv_obj_update_layout(lv_layer_top());
            lv_point_t pt = {670, 1345};
            lv_obj_t *hit = lv_indev_search_obj(lv_layer_top(), &pt);
            fprintf(stderr, "inicio debug: raiz %d,%d %dx%d contenido %d,%d %dx%d nav %d,%d %dx%d item2 %d,%d %dx%d hit=%p item2=%p\n",
                    (int)lv_obj_get_x(raiz), (int)lv_obj_get_y(raiz),
                    (int)lv_obj_get_width(raiz), (int)lv_obj_get_height(raiz),
                    (int)lv_obj_get_x(contenido), (int)lv_obj_get_y(contenido),
                    (int)lv_obj_get_width(contenido), (int)lv_obj_get_height(contenido),
                    (int)lv_obj_get_x(barra_nav), (int)lv_obj_get_y(barra_nav),
                    (int)lv_obj_get_width(barra_nav), (int)lv_obj_get_height(barra_nav),
                    (int)lv_obj_get_x(nav_item[2]), (int)lv_obj_get_y(nav_item[2]),
                    (int)lv_obj_get_width(nav_item[2]), (int)lv_obj_get_height(nav_item[2]),
                    (void *)hit, (void *)nav_item[2]);
        }
    } else {
        lv_obj_add_flag(raiz, LV_OBJ_FLAG_HIDDEN);
    }
}
