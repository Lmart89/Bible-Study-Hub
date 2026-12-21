/* Comentario y Diccionario del boceto de BSH con LVGL, como en BSH táctil. */
#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "bsh_comun.h"
#include "bsh_iconos.h"
#include "teclado_kindle.h"
#include "kindle_pantalla.h"

#define DATOS "/mnt/us/bsh-touch/app/data"
#define APP_ID 0x45424942

typedef struct {
    char archivo[128];
    char nombre[96];
    sqlite3 *db;
    int n;
} Modulo;

static Modulo coms[40], dics[60];
static int n_coms = -1, n_dics = -1;

typedef struct { char *s; size_t n, cap; } Txt;

static void txt_add(Txt *t, const char *s) {
    size_t l = strlen(s);
    if (t->n + l + 1 > t->cap) {
        t->cap = (t->n + l + 1) * 2 + 1024;
        t->s = realloc(t->s, t->cap);
    }
    memcpy(t->s + t->n, s, l + 1);
    t->n += l;
}

static void txt_esc(Txt *t, const char *s) {
    char b[2] = {0, 0};
    for (; *s; s++) {
        if (*s == '&') txt_add(t, "&amp;");
        else if (*s == '<') txt_add(t, "&lt;");
        else if (*s == '>') txt_add(t, "&gt;");
        else { b[0] = *s; txt_add(t, b); }
    }
}

static const char *datos(void) {
    const char *d = getenv("BSH_DATOS");
    return d ? d : DATOS;
}

static int por_nombre(const void *a, const void *b) {
    return strcmp(((const Modulo *)a)->nombre, ((const Modulo *)b)->nombre);
}

static int listar(const char *sub, const char *ext, Modulo *m, int max) {
    char dir[256];
    snprintf(dir, sizeof dir, "%s/%s", datos(), sub);
    DIR *d = opendir(dir);
    if (!d) { perror(dir); return 0; }
    int n = 0;
    struct dirent *e;
    size_t le = strlen(ext);
    while ((e = readdir(d)) && n < max) {
        size_t l = strlen(e->d_name);
        if (l <= le || strcmp(e->d_name + l - le, ext) || l >= sizeof m[n].archivo) continue;
        char uri[512];
        snprintf(uri, sizeof uri, "file:%s/%s?immutable=1", dir, e->d_name);
        sqlite3 *db;
        if (sqlite3_open_v2(uri, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, NULL) != SQLITE_OK) {
            sqlite3_close(db);
            continue;
        }
        sqlite3_stmt *s;
        int ok = 0;
        if (sqlite3_prepare_v2(db, "PRAGMA application_id", -1, &s, NULL) == SQLITE_OK) {
            ok = sqlite3_step(s) == SQLITE_ROW && sqlite3_column_int(s, 0) == APP_ID;
            sqlite3_finalize(s);
        }
        if (!ok) { sqlite3_close(db); continue; }
        snprintf(m[n].archivo, sizeof m[n].archivo, "%s", e->d_name);
        snprintf(m[n].nombre, sizeof m[n].nombre, "%.*s", (int)(l - le), e->d_name);
        if (sqlite3_prepare_v2(db, "SELECT valor FROM meta WHERE clave = 'nombre'", -1, &s, NULL) == SQLITE_OK) {
            if (sqlite3_step(s) == SQLITE_ROW && sqlite3_column_text(s, 0))
                snprintf(m[n].nombre, sizeof m[n].nombre, "%s", (const char *)sqlite3_column_text(s, 0));
            sqlite3_finalize(s);
        }
        m[n].db = db;
        n++;
    }
    closedir(d);
    qsort(m, (size_t)n, sizeof *m, por_nombre);
    fprintf(stderr, "modulos: %d %s en %s\n", n, ext, dir);
    return n;
}

static void leer_eleccion(const char *clave, char *archivo, size_t max) {
    archivo[0] = 0;
    FILE *f = fopen("bsh_lvgl.mod", "r");
    if (!f) return;
    char linea[256];
    size_t lc = strlen(clave);
    while (fgets(linea, sizeof linea, f)) {
        linea[strcspn(linea, "\r\n")] = 0;
        if (!strncmp(linea, clave, lc) && linea[lc] == ' ') snprintf(archivo, max, "%s", linea + lc + 1);
    }
    fclose(f);
}

static int prueba_en_curso;   /* BSH_PRUEBA: no se guardan las elecciones que va cambiando el recorrido */

static void guardar_eleccion(const char *clave, const char *archivo) {
    if (prueba_en_curso) return;
    char com[128], dic[128];
    leer_eleccion("comentario", com, sizeof com);
    leer_eleccion("diccionario", dic, sizeof dic);
    if (!strcmp(clave, "comentario")) snprintf(com, sizeof com, "%s", archivo);
    else snprintf(dic, sizeof dic, "%s", archivo);
    FILE *f = fopen("bsh_lvgl.mod", "w");
    if (!f) return;
    fprintf(f, "comentario %s\ndiccionario %s\n", com, dic);
    fclose(f);
}

static int elegir_inicial(Modulo *m, int n, const char *clave) {
    char elegido[128];
    leer_eleccion(clave, elegido, sizeof elegido);
    int i_elegido = -1, primero = -1;
    for (int i = 0; i < n; i++) {
        if (!strcmp(m[i].archivo, elegido)) i_elegido = i;
        if (primero < 0 && m[i].n > 0) primero = i;
    }
    if (i_elegido >= 0 && (m[i_elegido].n > 0 || primero < 0)) return i_elegido;
    return primero >= 0 ? primero : 0;
}

/* ------------------------------------------------------------------ */
/* Pantalla: barra, texto por paginas y pie                           */
/* ------------------------------------------------------------------ */

typedef struct {
    lv_obj_t *raiz, *nombre_lbl, *puntos, *pie, *lista;
    BtVista *vista;
    lv_point_t toque;
    BtVerso *bloques;
    int n_bloques;
    char *buf;
    char titulo[160];
} Pantalla;

static Pantalla notas;
static int notas_viendo, notas_id, notas_por_ref;
static int notas_n_ref = 0, notas_n_todas = 0;
static char notas_ref_txt[96] = "";
static lv_obj_t *notas_pill_izq, *notas_pill_der, *notas_lbl_izq, *notas_lbl_der;
static lv_obj_t *notas_mas_opciones;
static void notas_mostrar_lista(void);
static void notas_actualizar_pill(void);

static void poner_pie(Pantalla *p) {
    char b[48];
    if (bt_paginas(p->vista) > 1) snprintf(b, sizeof b, "Pagina %d de %d", bt_pagina(p->vista) + 1, bt_paginas(p->vista));
    else b[0] = 0;
    lv_label_set_text(p->pie, b);
}

static void mostrar_html(Pantalla *p, const char *titulo, const char *html) {
    free(p->bloques);
    free(p->buf);
    snprintf(p->titulo, sizeof p->titulo, "%s", titulo);
    int n = bt_html_a_bloques(html, &p->bloques, &p->buf);
    p->n_bloques = n;
    BtEstilo e;
    estilo_texto_mod(&e);
    bt_ir_pagina(p->vista, 0);
    int ms = bt_cargar(p->vista, p->titulo, p->bloques, n, &e);
    bt_ir_pagina(p->vista, 0);
    fprintf(stderr, "modulo: %s %d bloques, %d paginas, maquetado en %d ms\n", titulo, n, bt_paginas(p->vista), ms);
    poner_pie(p);
}

static void abrir_enlace(Pantalla *p, const char *href);
static void preparar_barra(Pantalla *p, int con_puntos);

static void al_deslizar(lv_event_t *e) {
    Pantalla *p = lv_event_get_user_data(e);
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) { p->toque = pt; return; }
    int dx = pt.x - p->toque.x, dy = pt.y - p->toque.y;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx > U(80) && adx > ady) {
        int pag = bt_pagina(p->vista) + (dx < 0 ? 1 : -1);
        if (pag >= 0 && pag < bt_paginas(p->vista)) {
            bt_ir_pagina(p->vista, pag);
            poner_pie(p);
        }
    } else if (adx < U(40) && ady < U(40)) {
        const char *h = bt_enlace_en(p->vista, pt.x, pt.y);
        if (h) abrir_enlace(p, h);
    }
}

static void cerrar_pantalla(Pantalla *p) {
    if (p->raiz) lv_obj_delete(p->raiz);
    free(p->bloques);
    free(p->buf);
    memset(p, 0, sizeof *p);
    restaurar_estado_lector();
}

static void crear_pantalla(Pantalla *p, lv_event_cb_t atras, lv_event_cb_t nombre, lv_event_cb_t puntos) {
    p->raiz = caja(lv_layer_top());
    lv_obj_set_size(p->raiz, ancho, alto);
    lv_obj_set_style_bg_opa(p->raiz, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(p->raiz, BLANCO, 0);
    lv_obj_add_flag(p->raiz, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *barra = caja(p->raiz);
    lv_obj_set_size(barra, ancho, ALTO_BARRA);
    lv_obj_set_style_border_side(barra, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(barra, U(5), 0);
    lv_obj_set_style_border_color(barra, NEGRO, 0);
    lv_obj_t *b = boton_icono(barra, &ic_izq, atras, p);
    lv_obj_set_size(b, U(110), U(104));
    lv_obj_align(b, LV_ALIGN_LEFT_MID, U(8), -U(2));
    p->puntos = boton_icono(barra, &ic_puntos, puntos, p);
    lv_obj_set_size(p->puntos, U(110), U(104));
    lv_obj_align(p->puntos, LV_ALIGN_RIGHT_MID, -U(8), -U(2));
    if (!puntos) lv_obj_add_flag(p->puntos, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *ref = caja(barra);
    lv_obj_set_size(ref, ancho - 2 * U(130), U(80));
    lv_obj_set_style_border_width(ref, U(3), 0);
    lv_obj_set_style_border_color(ref, NEGRO, 0);
    lv_obj_set_style_radius(ref, U(14), 0);
    lv_obj_add_flag(ref, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ref, nombre, LV_EVENT_CLICKED, p);
    lv_obj_align(ref, LV_ALIGN_CENTER, 0, -U(2));
    p->nombre_lbl = texto(ref, f_ref, "");
    lv_label_set_long_mode(p->nombre_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(p->nombre_lbl, ancho - 2 * U(130) - U(40));
    lv_obj_set_style_text_align(p->nombre_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(p->nombre_lbl);

    p->vista = bt_crear(p->raiz);
    colocar_vista(bt_obj(p->vista), U(64));
    lv_obj_add_event_cb(bt_obj(p->vista), al_deslizar, LV_EVENT_PRESSED, p);
    lv_obj_add_event_cb(bt_obj(p->vista), al_deslizar, LV_EVENT_RELEASED, p);
    p->pie = texto(p->raiz, f_peq, "");
    lv_obj_align(p->pie, LV_ALIGN_BOTTOM_MID, 0, -U(14));
}

static void poner_nombre(Pantalla *p, const char *nombre) {
    char b[160];
    snprintf(b, sizeof b, "%s  " LV_SYMBOL_DOWN, nombre);
    lv_label_set_text(p->nombre_lbl, b);
}

/* ------------------------------------------------------------------ */
/* Tarjeta con una lista de opciones                                  */
/* ------------------------------------------------------------------ */

static lv_obj_t *tar_fondo;
static void (*tar_elegida)(int);
static ListaPag tar_lp;

static void tar_cerrar(lv_event_t *e) {
    (void)e;
    if (tar_fondo) lv_obj_delete(tar_fondo);
    tar_fondo = NULL;
}

static void al_tar_opcion(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    void (*cb)(int) = tar_elegida;
    tar_cerrar(NULL);
    if (cb) cb(i);
}

static void tarjeta(const char *titulo, const char *const *opciones, int n, int marcada, void (*elegida)(int)) {
    tar_cerrar(NULL);
    tar_elegida = elegida;
    tar_fondo = caja(lv_layer_top());
    lv_obj_set_size(tar_fondo, ancho, alto);
    lv_obj_add_flag(tar_fondo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tar_fondo, tar_cerrar, LV_EVENT_CLICKED, NULL);

    int card_w = U(900), pad = U(30), max_h = alto - U(240);
    int fila_h = U(84), hueco = U(10), fila_paso = fila_h + hueco;
    int bar_w = U(10), bar_gap = U(14);
    int titulo_h = titulo ? lv_font_get_line_height(f_tit) + U(16) : 0;
    int cuerpo_max = max_h - 2 * pad - titulo_h;
    int filas = cuerpo_max / fila_paso;
    if (filas > 10) filas = 10;   /* maximo 10 elementos por pagina */
    if (filas < 1) filas = 1;
    if (n < 0) n = 0;
    int filas_vis = n < filas ? n : filas;
    int cuerpo_h = filas_vis > 0 ? filas_vis * fila_paso : U(20);
    int card_h = 2 * pad + titulo_h + cuerpo_h;

    lv_obj_t *card = caja(tar_fondo);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, card_w, card_h);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(5), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(28), 0);
    lv_obj_center(card);

    int y = pad;
    if (titulo) {
        lv_obj_t *t = texto(card, f_tit, titulo);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(t, card_w - 2 * pad, lv_font_get_line_height(f_tit));
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(t, pad, y);
        y += titulo_h;
    }

    int vista_w = card_w - 2 * pad;
    int boton_w = vista_w - bar_w - bar_gap;
    lv_obj_t *cont = lista_pag_crear(&tar_lp, card, pad, y, vista_w, cuerpo_h, 0, bar_w);
    lv_obj_set_width(cont, boton_w);
    lv_obj_set_style_pad_row(cont, hueco, 0);
    lv_obj_set_style_pad_bottom(cont, hueco, 0);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    for (int i = 0; i < n; i++) {
        lv_obj_t *b = boton(cont, boton_w, fila_h, "", f_gr_b, i == marcada, al_tar_opcion, (void *)(intptr_t)i);
        lv_obj_t *l = lv_obj_get_child(b, 0);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(l, boton_w - U(36), lv_font_get_line_height(f_gr_b));
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(l, opciones[i]);
        lv_obj_center(l);
    }
    lista_pag_actualizar(&tar_lp);
    if (marcada >= 0 && filas_vis > 0) lista_pag_ir(&tar_lp, marcada / filas_vis);
}

/* ------------------------------------------------------------------ */
/* Comentario                                                         */
/* ------------------------------------------------------------------ */

static Pantalla com;
static int com_i, com_libro, com_cap, com_verso, com_modo;

static void referencia(char *b, size_t n, int libro, int cap, int desde, int hasta) {
    if (desde > 0 && hasta > desde) snprintf(b, n, "%s %d:%d-%d", LIBROS[libro - 1], cap, desde, hasta);
    else if (desde > 0) snprintf(b, n, "%s %d:%d", LIBROS[libro - 1], cap, desde);
    else snprintf(b, n, "%s %d", LIBROS[libro - 1], cap);
}

static int contar(Modulo *m, const char *sql, int libro, int cap, int verso) {
    sqlite3_stmt *s;
    int n = 0;
    if (sqlite3_prepare_v2(m->db, sql, -1, &s, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int(s, 1, libro);
    sqlite3_bind_int(s, 2, cap);
    sqlite3_bind_int(s, 3, verso);
    if (sqlite3_step(s) == SQLITE_ROW) n = sqlite3_column_int(s, 0);
    sqlite3_finalize(s);
    return n;
}

static int com_contar(Modulo *m, int libro, int cap, int verso) {
    int n = 0;
    if (verso)
        n = contar(m, "SELECT count(*) FROM entradas WHERE libro = ?1 AND capitulo = ?2 AND verso_desde IS NOT NULL"
                      " AND ?3 BETWEEN verso_desde AND coalesce(verso_hasta, verso_desde)", libro, cap, verso);
    if (!n)
        n = contar(m, "SELECT count(*) FROM entradas WHERE libro = ?1 AND capitulo = ?2 AND verso_desde IS NULL"
                      " AND ?3 = ?3", libro, cap, verso);
    return n;
}

static int com_filas(Txt *t, const char *sql, int con_ref) {
    Modulo *m = &coms[com_i];
    sqlite3_stmt *s;
    int n = 0;
    if (sqlite3_prepare_v2(m->db, sql, -1, &s, NULL) != SQLITE_OK) {
        fprintf(stderr, "comentario: %s\n", sqlite3_errmsg(m->db));
        return 0;
    }
    sqlite3_bind_int(s, 1, com_libro);
    sqlite3_bind_int(s, 2, com_cap);
    sqlite3_bind_int(s, 3, com_verso);
    while (sqlite3_step(s) == SQLITE_ROW) {
        if (con_ref) {
            char ref[96];
            referencia(ref, sizeof ref, com_libro, com_cap, sqlite3_column_int(s, 0), sqlite3_column_int(s, 1));
            txt_add(t, "<h3>");
            txt_esc(t, ref);
            txt_add(t, "</h3>");
        }
        const char *h = (const char *)sqlite3_column_text(s, 2);
        if (h) txt_add(t, h);
        n++;
    }
    sqlite3_finalize(s);
    return n;
}

static void com_mostrar(void) {
    if (!n_coms) {
        poner_nombre(&com, "Sin comentarios");
        mostrar_html(&com, "Sin comentarios", "<p><i>No hay comentarios .ebc en " DATOS "/comentarios.</i></p>");
        return;
    }
    Modulo *m = &coms[com_i];
    poner_nombre(&com, m->nombre);
    Txt t = {0};
    txt_add(&t, "");
    char titulo[128], aviso[160] = "";
    int n = 0;
    if (com_modo == 2) {
        snprintf(titulo, sizeof titulo, "Introduccion a %s", LIBROS[com_libro - 1]);
        n = com_filas(&t, "SELECT NULL, NULL, html FROM entradas WHERE libro = ?1 AND capitulo = 0 AND ?2 = ?2"
                          " AND ?3 = ?3", 0);
    } else if (com_modo == 1) {
        referencia(titulo, sizeof titulo, com_libro, com_cap, 0, 0);
        strcat(titulo, " (capitulo completo)");
        n = com_filas(&t, "SELECT verso_desde, verso_hasta, html FROM entradas WHERE libro = ?1 AND capitulo = ?2"
                          " AND ?3 = ?3 ORDER BY coalesce(verso_desde, 0)", 1);
    } else {
        referencia(titulo, sizeof titulo, com_libro, com_cap, com_verso, 0);
        if (com_verso)
            n = com_filas(&t, "SELECT verso_desde, verso_hasta, html FROM entradas WHERE libro = ?1 AND capitulo = ?2"
                              " AND verso_desde IS NOT NULL AND ?3 BETWEEN verso_desde AND"
                              " coalesce(verso_hasta, verso_desde) ORDER BY verso_desde", 1);
        if (!n) {
            n = com_filas(&t, "SELECT verso_desde, verso_hasta, html FROM entradas WHERE libro = ?1 AND capitulo = ?2"
                              " AND verso_desde IS NULL AND ?3 = ?3", 1);
            if (com_verso && n)
                snprintf(aviso, sizeof aviso, "No hay entrada para el versiculo %d; se muestra el comentario del capitulo.",
                         com_verso);
        }
    }
    Txt h = {0};
    if (*aviso) { txt_add(&h, "<p><i>"); txt_esc(&h, aviso); txt_add(&h, "</i></p>"); }
    else txt_add(&h, "");
    if (!n) {
        char ref[96];
        referencia(ref, sizeof ref, com_libro, com_cap, com_modo ? 0 : com_verso, 0);
        txt_add(&h, "<p><i>Sin ");
        txt_add(&h, com_modo == 2 ? "introduccion para " : "comentario para ");
        txt_esc(&h, com_modo == 2 ? LIBROS[com_libro - 1] : ref);
        txt_add(&h, " en «");
        txt_esc(&h, m->nombre);
        txt_add(&h, "».</i></p>");
    }
    txt_add(&h, t.s);
    mostrar_html(&com, titulo, h.s);
    free(t.s);
    free(h.s);
}

static void com_cerrar(lv_event_t *e) { (void)e; cerrar_pantalla(&com); }

static void com_elegido(int i) {
    if (i == com_i) return;
    com_i = i;
    guardar_eleccion("comentario", coms[i].archivo);
    com_mostrar();
}

static void com_elegir(lv_event_t *e) {
    (void)e;
    if (!n_coms) return;
    static char textos[40][128];
    const char *op[40];
    for (int i = 0; i < n_coms; i++) {
        snprintf(textos[i], sizeof textos[i], "%s (%d)", coms[i].nombre, coms[i].n);
        op[i] = textos[i];
    }
    tarjeta("Comentario", op, n_coms, com_i, com_elegido);
}

static void com_menu_elegido(int i) {
    int modo = i == 0 ? 1 : 2;
    com_modo = com_modo == modo ? 0 : modo;
    com_mostrar();
}

static void com_menu(lv_event_t *e) {
    (void)e;
    const char *op[2] = {com_modo == 1 ? "Solo la referencia" : "Todo el capitulo",
                         com_modo == 2 ? "Solo la referencia" : "Introduccion al libro"};
    tarjeta(NULL, op, 2, -1, com_menu_elegido);
}

void abrir_comentario(void) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (n_coms < 0) n_coms = listar("comentarios", ".ebc", coms, 40);
    pasaje_actual(&com_libro, &com_cap, &com_verso);
    for (int i = 0; i < n_coms; i++) coms[i].n = com_contar(&coms[i], com_libro, com_cap, com_verso);
    com_i = elegir_inicial(coms, n_coms, "comentario");
    com_modo = 0;
    cerrar_pantalla(&com);
    crear_pantalla(&com, com_cerrar, com_elegir, com_menu);
    preparar_barra(&com, 1);
    com_mostrar();
    clock_gettime(CLOCK_MONOTONIC, &t1);
    fprintf(stderr, "comentario abierto en %ld ms\n",
            (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000));
}

/* ------------------------------------------------------------------ */
/* Diccionario                                                        */
/* ------------------------------------------------------------------ */

typedef struct { char norm[48], orig[64]; } Palabra;
static Palabra *pal;
static int n_pal;
static unsigned char *pal_tiene;
static Pantalla dic;
static ListaPag dic_lp;
static int dic_i, dic_viendo_articulo;
static char dic_ref[96];

static const char *VACIAS =
    " a al algo algun alguna alguno algunos ante aquel aquella aquellos asi aun bajo cada como con conmigo contra"
    " cual cuales cuando de del desde donde dos el ella ellas ello ellos en entre era eran es esa esas ese eso esos"
    " esta estaba estas este esto estos fue fueron ha habia han hasta hay he la las le les lo los mas me mi mis"
    " mucho muy nada ni no nos nosotros o os otra otro otros para pero poco por porque pues que quien se sea segun"
    " ser si sin sino sobre son su sus tal tambien tan tanto te ti tiene todo todos tu tus un una uno unos vosotros"
    " y ya yo dijo dice cosas cosa vuestro vuestra ";

static int normalizar(const char *s, int n, char *o, int max) {
    int k = 0;
    for (int i = 0; i < n && k < max - 1; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        if (c >= 'a' && c <= 'z') { o[k++] = (char)c; continue; }
        if (c == 0xc3 && i + 1 < n) {
            unsigned char d = (unsigned char)s[++i];
            const char *de = "\xa1\x81\xa9\x89\xad\x8d\xb3\x93\xba\x9a\xbc\x9c\xb1\x91";
            const char *a = "aaeeiioouuuunn";
            const char *f = strchr(de, d);
            if (f && d) { o[k++] = a[f - de]; continue; }
        }
        return -1;
    }
    o[k] = 0;
    return k;
}

static void sacar_palabras(const char *t) {
    free(pal);
    n_pal = 0;
    int cap = 64;
    pal = malloc((size_t)cap * sizeof *pal);
    const unsigned char *s = (const unsigned char *)t;
    while (*s) {
        if (*s < 0x80 && !((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))) { s++; continue; }
        if (*s == 0xc2 && (s[1] == 0xa1 || s[1] == 0xbf || s[1] == 0xab || s[1] == 0xbb)) { s += 2; continue; }
        const unsigned char *ini = s;
        while (*s && (*s >= 0x80 || (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))) {
            if (*s == 0xc2 && (s[1] == 0xa1 || s[1] == 0xbf || s[1] == 0xab || s[1] == 0xbb)) break;
            s++;
        }
        int largo = (int)(s - ini);
        char norm[48], clave[52];
        if (largo >= (int)sizeof pal[0].orig || normalizar((const char *)ini, largo, norm, sizeof norm) < 3) continue;
        snprintf(clave, sizeof clave, " %s ", norm);
        if (strstr(VACIAS, clave)) continue;
        int repetida = 0;
        for (int i = 0; i < n_pal && !repetida; i++) repetida = !strcmp(pal[i].norm, norm);
        if (repetida) continue;
        if (n_pal == cap) { cap *= 2; pal = realloc(pal, (size_t)cap * sizeof *pal); }
        snprintf(pal[n_pal].norm, sizeof pal[n_pal].norm, "%s", norm);
        snprintf(pal[n_pal].orig, sizeof pal[n_pal].orig, "%.*s", largo, (const char *)ini);
        n_pal++;
    }
}

static void buscar_palabras(void) {
    free(pal_tiene);
    pal_tiene = calloc((size_t)(n_dics > 0 ? n_dics : 1) * (size_t)(n_pal > 0 ? n_pal : 1), 1);
    for (int d = 0; d < n_dics; d++) {
        dics[d].n = 0;
        for (int i0 = 0; i0 < n_pal; i0 += 200) {
            int n = n_pal - i0 < 200 ? n_pal - i0 : 200;
            Txt sql = {0};
            txt_add(&sql, "SELECT DISTINCT palabra FROM variantes WHERE palabra IN (");
            for (int k = 0; k < n; k++) txt_add(&sql, k ? ",?" : "?");
            txt_add(&sql, ")");
            sqlite3_stmt *s;
            if (sqlite3_prepare_v2(dics[d].db, sql.s, -1, &s, NULL) == SQLITE_OK) {
                for (int k = 0; k < n; k++) sqlite3_bind_text(s, k + 1, pal[i0 + k].norm, -1, SQLITE_STATIC);
                while (sqlite3_step(s) == SQLITE_ROW) {
                    const char *w = (const char *)sqlite3_column_text(s, 0);
                    for (int k = 0; w && k < n; k++)
                        if (!strcmp(pal[i0 + k].norm, w) && !pal_tiene[d * n_pal + i0 + k]) {
                            pal_tiene[d * n_pal + i0 + k] = 1;
                            dics[d].n++;
                        }
                }
                sqlite3_finalize(s);
            }
            free(sql.s);
        }
    }
}

static void dic_ver_lista(void);

#define N_HIST 12
static char hist_norm[N_HIST][64], hist_ver[N_HIST][64];
static int n_hist;
static char act_norm[64], act_ver[64];

static void normalizar_libre(const char *s, char *o, size_t max) {
    size_t k = 0;
    int espacio = 1;
    for (; *s && k + 1 < max; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == ' ' || c == '\t' || c == '\n') {
            if (!espacio) { o[k++] = ' '; espacio = 1; }
            continue;
        }
        espacio = 0;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        if (c == 0xc3 && s[1]) {
            const char *de = "\xa1\x81\xa9\x89\xad\x8d\xb3\x93\xba\x9a\xbc\x9c\xb1\x91";
            const char *a = "aaeeiioouuuunn";
            const char *f = strchr(de, s[1]);
            if (f) { o[k++] = a[f - de]; s++; continue; }
        }
        o[k++] = (char)c;
    }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0;
}

static void ver_termino(const char *norm, const char *ver, int guardar_actual) {
    if (guardar_actual && dic_viendo_articulo && *act_norm) {
        if (n_hist == N_HIST) {
            memmove(hist_norm, hist_norm + 1, sizeof hist_norm[0] * (N_HIST - 1));
            memmove(hist_ver, hist_ver + 1, sizeof hist_ver[0] * (N_HIST - 1));
            n_hist--;
        }
        snprintf(hist_norm[n_hist], sizeof hist_norm[0], "%s", act_norm);
        snprintf(hist_ver[n_hist], sizeof hist_ver[0], "%s", act_ver);
        n_hist++;
    }
    char n2[64], v2[64];
    snprintf(n2, sizeof n2, "%s", norm);
    snprintf(v2, sizeof v2, "%s", ver);
    snprintf(act_norm, sizeof act_norm, "%s", n2);
    snprintf(act_ver, sizeof act_ver, "%s", v2);
    Modulo *m = &dics[dic_i];
    Txt h = {0};
    txt_add(&h, "");
    int total = 0;
    sqlite3_stmt *s;
    if (sqlite3_prepare_v2(m->db, "SELECT e.termino, e.html FROM variantes v JOIN entradas e ON e.id = v.entrada_id"
                                  " WHERE v.palabra = ?1 ORDER BY length(e.termino) LIMIT 8", -1, &s, NULL) == SQLITE_OK) {
        sqlite3_bind_text(s, 1, n2, -1, SQLITE_STATIC);
        char *vistos[8];
        int n_vistos = 0;
        while (sqlite3_step(s) == SQLITE_ROW) {
            const char *term = (const char *)sqlite3_column_text(s, 0);
            const char *art = (const char *)sqlite3_column_text(s, 1);
            if (!art) continue;
            int repetido = 0;
            for (int k = 0; k < n_vistos && !repetido; k++) repetido = !strcmp(vistos[k], art);
            if (repetido) continue;
            if (n_vistos < 8) vistos[n_vistos++] = strdup(art);
            txt_add(&h, "<h4>");
            txt_esc(&h, term ? term : "");
            txt_add(&h, "</h4>");
            txt_add(&h, art);
            total++;
        }
        for (int k = 0; k < n_vistos; k++) free(vistos[k]);
        sqlite3_finalize(s);
    }
    if (!total) {
        txt_add(&h, "<p><i>«");
        txt_esc(&h, m->nombre);
        txt_add(&h, "» no tiene «");
        txt_esc(&h, v2);
        txt_add(&h, "».</i></p>");
    }
    dic_viendo_articulo = 1;
    if (dic_lp.vista) lv_obj_add_flag(dic_lp.vista, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(bt_obj(dic.vista), LV_OBJ_FLAG_HIDDEN);
    mostrar_html(&dic, v2, h.s);
    free(h.s);
}

static void ver_palabra(int i) {
    n_hist = 0;
    ver_termino(pal[i].norm, pal[i].orig, 0);
}

static void al_palabra(lv_event_t *e) { ver_palabra((int)(intptr_t)lv_event_get_user_data(e)); }

static void dic_ver_lista(void) {
    dic_viendo_articulo = 0;
    lv_obj_add_flag(bt_obj(dic.vista), LV_OBJ_FLAG_HIDDEN);
    if (dic_lp.vista) lv_obj_remove_flag(dic_lp.vista, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(dic.pie, "");
    lv_obj_clean(dic.lista);
    if (!n_dics) {
        poner_nombre(&dic, "Sin diccionarios");
        texto(dic.lista, f_ui, "No hay diccionarios .ebd en " DATOS "/diccionarios.");
        lista_pag_actualizar(&dic_lp);
        lista_pag_ir(&dic_lp, 0);
        return;
    }
    Modulo *m = &dics[dic_i];
    poner_nombre(&dic, m->nombre);
    char b[160];
    snprintf(b, sizeof b, m->n ? "Palabras de %s" : "Ninguna palabra de %s tiene articulo en este diccionario.", dic_ref);
    lv_obj_t *cab = texto(dic.lista, f_tit, b);
    lv_obj_set_width(cab, LV_PCT(100));
    lv_label_set_long_mode(cab, LV_LABEL_LONG_MODE_WRAP);
    for (int i = 0; i < n_pal; i++) {
        if (!pal_tiene[dic_i * n_pal + i]) continue;
        lv_obj_t *c = boton(dic.lista, LV_SIZE_CONTENT, U(90), pal[i].orig, f_ui_b, 0, al_palabra, (void *)(intptr_t)i);
        lv_obj_set_style_pad_hor(c, U(28), 0);
    }
    lista_pag_actualizar(&dic_lp);
    lista_pag_ir(&dic_lp, 0);
}

static void dic_atras(lv_event_t *e) {
    (void)e;
    if (dic_viendo_articulo && n_hist > 0) {
        n_hist--;
        ver_termino(hist_norm[n_hist], hist_ver[n_hist], 0);
    } else if (dic_viendo_articulo) {
        dic_ver_lista();
    } else {
        cerrar_pantalla(&dic);
    }
}

static void dic_elegido(int i) {
    if (i == dic_i) return;
    dic_i = i;
    n_hist = 0;
    guardar_eleccion("diccionario", dics[i].archivo);
    dic_ver_lista();
}

static void dic_elegir(lv_event_t *e) {
    (void)e;
    if (!n_dics) return;
    static char textos[60][128];
    const char *op[60];
    for (int i = 0; i < n_dics; i++) {
        snprintf(textos[i], sizeof textos[i], "%s (%d)", dics[i].nombre, dics[i].n);
        op[i] = textos[i];
    }
    tarjeta("Diccionario", op, n_dics, dic_i, dic_elegido);
}

void abrir_diccionario(void) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (n_dics < 0) n_dics = listar("diccionarios", ".ebd", dics, 60);
    int libro, cap, verso;
    pasaje_actual(&libro, &cap, &verso);
    referencia(dic_ref, sizeof dic_ref, libro, cap, verso, 0);
    char *t = texto_pasaje();
    sacar_palabras(t);
    free(t);
    buscar_palabras();
    dic_i = elegir_inicial(dics, n_dics, "diccionario");

    cerrar_pantalla(&dic);
    crear_pantalla(&dic, dic_atras, dic_elegir, NULL);
    preparar_barra(&dic, 0);
    dic.lista = lista_pag_crear(&dic_lp, dic.raiz, 0, ALTO_BARRA, ancho, alto - ALTO_BARRA, U(4), U(10));
    lv_obj_set_flex_flow(dic.lista, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(dic.lista, U(32), 0);
    lv_obj_set_style_pad_row(dic.lista, U(18), 0);
    lv_obj_set_style_pad_column(dic.lista, U(16), 0);
    dic_ver_lista();
    clock_gettime(CLOCK_MONOTONIC, &t1);
    fprintf(stderr, "diccionario: %d palabras de %s, abierto en %ld ms\n", n_pal, dic_ref,
            (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000));
}

/* ------------------------------------------------------------------ */
/* Busqueda en la Biblia (FTS5)                                       */
/* ------------------------------------------------------------------ */

#define BUS_POR_PAGINA 8
static Pantalla bus;
static char bus_consulta[128];
static int bus_total, bus_pagina, bus_paginas;
static lv_obj_t *bus_capa, *bus_teclado, *bus_campo, *bus_btn, *bus_btn_lbl;
/* dónde y cómo buscar, como en BSH Touch; se recuerda entre sesiones en bsh_lvgl.bus */
static int bus_rango = 0, bus_modo = 0, bus_desde = 1, bus_hasta = 66;
static char bus_texto[128];   /* lo escrito al abrir las listas de Dónde y Cómo */

static const char *BUS_RANGOS[16] = {
    "Toda la Biblia", "Antiguo Testamento", "Nuevo Testamento", "Pentateuco", "Libros históricos",
    "Libros poéticos", "Profetas", "Profetas mayores", "Profetas menores", "Evangelios", "Hechos",
    "Cartas de Pablo", "Cartas generales", "Apocalipsis", "Libro actual", "Elegir libros…",
};
static const int BUS_RANGO_LIM[14][2] = {
    {1, 66}, {1, 39}, {40, 66}, {1, 5}, {6, 17}, {18, 22}, {23, 39}, {23, 27}, {28, 39}, {40, 43},
    {44, 44}, {45, 57}, {58, 65}, {66, 66},
};
static const char *BUS_MODOS[5] = {"Todas las palabras", "Cualquier palabra", "Frase exacta",
                                    "Palabras parciales", "Avanzada (FTS5)"};
static const char *BUS_AYUDAS[5] = {
    "Versículos con todas las palabras, en cualquier orden.",
    "Versículos con al menos una de las palabras.",
    "Las palabras juntas y en ese orden.",
    "Palabras que empiezan así: «amo» encuentra amor, amó, amonestar.",
    "Sintaxis FTS5: \"frase\", pref*, a AND b, a OR b, a NOT b, NEAR(a b, 5).",
};

static void bus_mostrar(void);

static void bus_leer_ajuste(void) {
    static int leido = 0;
    if (leido) return;
    leido = 1;
    FILE *f = fopen("bsh_lvgl.bus", "r");
    if (!f) return;
    int r, m, d, h;
    if (fscanf(f, "%d %d %d %d", &r, &m, &d, &h) == 4 && r >= 0 && r < 16 && m >= 0 && m < 5) {
        bus_rango = r;
        bus_modo = m;
        bus_desde = LV_CLAMP(1, d, 66);
        bus_hasta = LV_CLAMP(bus_desde, h, 66);
    }
    fclose(f);
}

static void bus_guardar_ajuste(void) {
    FILE *f = fopen("bsh_lvgl.bus", "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d\n", bus_rango, bus_modo, bus_desde, bus_hasta);
    fclose(f);
}

static void bus_limites(int *d, int *h) {
    if (bus_rango == 15) { *d = bus_desde; *h = bus_hasta; }
    else if (bus_rango == 14) {
        int l, c, v;
        pasaje_actual(&l, &c, &v);
        *d = *h = l;
    } else { *d = BUS_RANGO_LIM[bus_rango][0]; *h = BUS_RANGO_LIM[bus_rango][1]; }
}

static void bus_rango_nombre(char *b, size_t n) {
    if (bus_rango == 15) {
        if (bus_desde == bus_hasta) snprintf(b, n, "%s", LIBROS[bus_desde - 1]);
        else snprintf(b, n, "%s a %s", LIBROS[bus_desde - 1], LIBROS[bus_hasta - 1]);
    } else if (bus_rango == 14) {
        int l, c, v;
        pasaje_actual(&l, &c, &v);
        snprintf(b, n, "Libro actual: %s", LIBROS[l - 1]);
    } else snprintf(b, n, "%s", BUS_RANGOS[bus_rango]);
}

/* la consulta FTS5 según el modo elegido */
static void bus_consulta_fts(const char *texto, char *q, size_t max) {
    q[0] = 0;
    while (*texto == ' ' || *texto == '\t') texto++;
    size_t lt = strlen(texto);
    while (lt && (texto[lt - 1] == ' ' || texto[lt - 1] == '\t')) lt--;
    if (!lt) return;
    if (bus_modo == 4) {   /* Avanzada: tal cual, con sintaxis FTS5 */
        if (lt >= max) lt = max - 1;
        memcpy(q, texto, lt);
        q[lt] = 0;
        return;
    }
    if (bus_modo == 2) {   /* Frase exacta: todo junto y entre comillas */
        char w[256];
        size_t n = 0;
        for (const char *c = texto; c < texto + lt && n + 1 < sizeof w; c++)
            if (*c != '"' && *c != '*') w[n++] = *c;
        w[n] = 0;
        snprintf(q, max, "\"%s\"", w);
        return;
    }
    size_t k = 0;
    const char *s = texto, *fin = texto + lt;
    while (s < fin) {
        while (s < fin && (*s == ' ' || *s == '\t')) s++;
        if (s >= fin) break;
        const char *ini = s;
        while (s < fin && *s != ' ' && *s != '\t') s++;
        char w[96];
        size_t n = 0;
        for (const char *c = ini; c < s && n + 1 < sizeof w; c++)
            if (*c != '"' && *c != '*') w[n++] = *c;
        w[n] = 0;
        if (!n) continue;
        if (bus_modo == 3) {   /* Palabras parciales: prefijo */
            if (k && k + n + 8 >= max) continue;
            if (k) { memcpy(q + k, " OR ", 4); k += 4; }
            memcpy(q + k, w, n); k += n;
            q[k++] = '*';
            q[k] = 0;
        } else {
            if (k + n + 8 >= max) continue;
            if (k) {
                if (bus_modo == 1) { memcpy(q + k, " OR ", 4); k += 4; }
                else q[k++] = ' ';
            }
            q[k++] = '"';
            memcpy(q + k, w, n); k += n;
            q[k++] = '"';
            q[k] = 0;
        }
    }
}

static void txt_extracto(Txt *t, const char *s) {
    char b[2] = {0, 0};
    for (; *s; s++) {
        if (*s == 1) txt_add(t, "<b>");
        else if (*s == 2) txt_add(t, "</b>");
        else if (*s == '&') txt_add(t, "&amp;");
        else if (*s == '<') txt_add(t, "&lt;");
        else if (*s == '>') txt_add(t, "&gt;");
        else if (*s == '\n' || *s == '\r') txt_add(t, " ");
        else { b[0] = *s; txt_add(t, b); }
    }
}

static void bus_cerrar_capa(void) {
    if (bus_teclado) { kt_cerrar_globo(); bus_teclado = NULL; }
    if (bus_capa) lv_obj_delete_async(bus_capa);
    bus_capa = NULL;
    bus_campo = NULL;
    kp_limpiar();
}

static void bus_atras(lv_event_t *e) { (void)e; cerrar_pantalla(&bus); }

static void bus_mostrar(void) {
    static BusFila filas[BUS_POR_PAGINA];
    int n = 0;
    char err[128] = "";
    char q[700];
    int libro_d = 1, libro_h = 66;
    bus_consulta_fts(bus_consulta, q, sizeof q);
    bus_limites(&libro_d, &libro_h);
    if (!*q) {
        avisar("Escribe una palabra para buscar");
        return;
    }
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    bus_total = biblia_buscar(q, libro_d, libro_h, bus_pagina, BUS_POR_PAGINA, filas, &n, err, sizeof err);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;

    Txt h = {0};
    char b[256];
    if (bus_total < 0) {
        txt_add(&h, "<h2>Error en la busqueda</h2><p><i>");
        txt_esc(&h, err);
        txt_add(&h, "</i></p><p><a href=\"bus://nueva\">Nueva busqueda</a></p>");
        mostrar_html(&bus, "Buscar", h.s);
        free(h.s);
        fprintf(stderr, "busqueda «%s»: error: %s\n", bus_consulta, err);
        return;
    }
    bus_paginas = (bus_total + BUS_POR_PAGINA - 1) / BUS_POR_PAGINA;
    if (bus_paginas < 1) bus_paginas = 1;

    txt_add(&h, "<h2>«");
    txt_esc(&h, bus_consulta);
    snprintf(b, sizeof b, "» · %d %s</h2>", bus_total, bus_total == 1 ? "resultado" : "resultados");
    txt_add(&h, b);
    char nomr[160];
    bus_rango_nombre(nomr, sizeof nomr);
    snprintf(b, sizeof b, "<p><i>Dónde: ");
    txt_add(&h, b);
    txt_esc(&h, nomr);
    txt_add(&h, " · Cómo: ");
    txt_esc(&h, BUS_MODOS[bus_modo]);
    txt_add(&h, "</i></p>");
    snprintf(b, sizeof b, "<p>Pagina %d de %d  ·  <a href=\"bus://nueva\">Nueva busqueda</a></p>",
             bus_pagina + 1, bus_paginas);
    txt_add(&h, b);
    if (bus_pagina > 0)
        txt_add(&h, "<p><a href=\"bus://anterior\">‹ Resultados anteriores</a></p>");
    for (int i = 0; i < n; i++) {
        char ref[96];
        referencia(ref, sizeof ref, filas[i].libro, filas[i].cap, filas[i].verso, 0);
        snprintf(b, sizeof b, "<p><a href=\"verso://%d-%d-%d\">%s</a> ", filas[i].libro, filas[i].cap,
                 filas[i].verso, ref);
        txt_add(&h, b);
        txt_extracto(&h, filas[i].extracto);
        txt_add(&h, "</p>");
    }
    if (!bus_total) txt_add(&h, "<p>Sin resultados.</p>");
    if (bus_pagina + 1 < bus_paginas)
        txt_add(&h, "<p><a href=\"bus://siguiente\">Mas resultados ›</a></p>");
    mostrar_html(&bus, bus_consulta, h.s);
    free(h.s);
    fprintf(stderr, "busqueda «%s»: %d resultados, pagina %d de %d, %d en %ld ms\n", bus_consulta,
            bus_total, bus_pagina + 1, bus_paginas, n, ms);
}

static void bus_cancelar(lv_event_t *e);

static void bus_buscar_ahora(lv_event_t *e) {
    (void)e;
    const char *t = bus_campo ? lv_textarea_get_text(bus_campo) : "";
    char q[128];
    snprintf(q, sizeof q, "%s", t);
    char *ini = q;
    while (*ini == ' ') ini++;
    size_t l = strlen(ini);
    while (l && ini[l - 1] == ' ') ini[--l] = 0;
    if (!*ini) return;
    snprintf(bus_consulta, sizeof bus_consulta, "%s", ini);
    bus_cerrar_capa();
    bus_pagina = 0;
    if (!bus.raiz) crear_pantalla(&bus, bus_atras, NULL, NULL);
    poner_nombre(&bus, "Buscar");
    bus_mostrar();
}

static void bus_cancelar(lv_event_t *e) {
    (void)e;
    bus_cerrar_capa();
    if (!bus.raiz) kp_limpiar();
}

/* el botón Buscar se ve apagado mientras el campo está vacío */
static int bus_btn_apagado = -1;
static void bus_valor_cambiado(lv_event_t *e) {
    (void)e;
    int vacio = !bus_campo || !*lv_textarea_get_text(bus_campo);
    if (vacio == bus_btn_apagado) return;   /* solo se repinta si cambia */
    bus_btn_apagado = vacio;
    if (bus_btn) lv_obj_set_style_opa(bus_btn, vacio ? LV_OPA_30 : LV_OPA_COVER, 0);
}

static void bus_borrar(lv_event_t *e) {
    (void)e;
    if (bus_campo) lv_textarea_set_text(bus_campo, "");
    bus_valor_cambiado(NULL);
}

/* --- listas de Dónde y Cómo (el cuadro se cierra y vuelve con lo escrito) --- */
static void bus_abrir(const char *texto_inicial);
static int bus_tmp_desde = 1;

static void bus_modo_elegido(int i) {
    bus_modo = i;
    bus_guardar_ajuste();
    bus_abrir(bus_texto);
}

static void bus_abrir_modos(lv_event_t *e) {
    (void)e;
    snprintf(bus_texto, sizeof bus_texto, "%s", bus_campo ? lv_textarea_get_text(bus_campo) : "");
    bus_cerrar_capa();
    tarjeta("Cómo buscar", BUS_MODOS, 5, bus_modo, bus_modo_elegido);
}

static void bus_libros_hasta(int i) {
    bus_rango = 15;
    bus_desde = bus_tmp_desde;
    bus_hasta = i + 1;
    bus_guardar_ajuste();
    bus_abrir(bus_texto);
}

static void bus_libros_desde(int i) {
    int desde = i + 1;
    bus_tmp_desde = desde;
    static char textos[66][96];
    const char *op[66];
    for (int l = desde; l <= 66; l++) {
        snprintf(textos[l - 1], sizeof textos[0], "%s", LIBROS[l - 1]);
        op[l - desde] = textos[l - 1];
    }
    char tit[160];
    snprintf(tit, sizeof tit, "…hasta el libro (%s o uno posterior)", LIBROS[desde - 1]);
    tarjeta(tit, op, 66 - desde + 1, -1, bus_libros_hasta);
}

static void bus_rango_elegido(int i) {
    if (i == 15) {
        static char textos[66][96];
        const char *op[66];
        for (int l = 1; l <= 66; l++) {
            snprintf(textos[l - 1], sizeof textos[0], "%s", LIBROS[l - 1]);
            op[l - 1] = textos[l - 1];
        }
        tarjeta("Buscar desde el libro…", op, 66, -1, bus_libros_desde);
        return;
    }
    bus_rango = i;
    bus_guardar_ajuste();
    bus_abrir(bus_texto);
}

static void bus_abrir_rangos(lv_event_t *e) {
    (void)e;
    snprintf(bus_texto, sizeof bus_texto, "%s", bus_campo ? lv_textarea_get_text(bus_campo) : "");
    bus_cerrar_capa();
    static char textos[16][160];
    const char *op[16];
    for (int i = 0; i < 16; i++) {
        if (i == 14) {
            int l, c, v;
            pasaje_actual(&l, &c, &v);
            snprintf(textos[i], sizeof textos[0], "Libro actual: %s", LIBROS[l - 1]);
        } else if (i == 15 && bus_rango == 15) {
            char nom[160];
            bus_rango_nombre(nom, sizeof nom);
            snprintf(textos[i], sizeof textos[0], "%s…", nom);
        } else snprintf(textos[i], sizeof textos[0], "%s", BUS_RANGOS[i]);
        op[i] = textos[i];
    }
    tarjeta("Dónde buscar", op, 16, bus_rango, bus_rango_elegido);
}

static void bus_abrir(const char *texto_inicial) {
    if (bus_capa) return;
    bus_capa = caja(lv_layer_top());
    lv_obj_set_size(bus_capa, ancho, alto);
    lv_obj_add_flag(bus_capa, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bus_capa, bus_cancelar, LV_EVENT_CLICKED, NULL);

    /* tarjeta blanca arriba, encima del teclado (como en BSH Touch) */
    int cw = U(916), ch = U(668), x0 = (ancho - cw) / 2;
    lv_obj_t *card = caja(bus_capa);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(card, x0, U(170));
    lv_obj_set_size(card, cw, ch);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(4), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(18), 0);

    lv_obj_t *t = texto(card, f_tit, "Buscar en la Biblia");
    lv_obj_set_width(t, cw);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(t, 0, U(20));

    /* ayuda del modo, que cambia al elegir Cómo */
    char ayuda[320];
    snprintf(ayuda, sizeof ayuda, "%s\nLas tildes y mayúsculas no importan.", BUS_AYUDAS[bus_modo]);
    lv_obj_t *ay = texto(card, f_gr, ayuda);
    lv_obj_set_width(ay, cw - U(72));
    lv_label_set_long_mode(ay, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(ay, U(36), U(92));
    lv_obj_set_style_text_line_space(ay, U(6), 0);

    lv_obj_t *etq = texto(card, f_gr_b, "¿Qué buscas?");
    lv_obj_set_pos(etq, U(38), U(212));

    lv_obj_t *ta = lv_textarea_create(card);
    bus_campo = ta;
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, "Ej.: amor, paz, vida eterna");
    if (texto_inicial && *texto_inicial) lv_textarea_set_text(ta, texto_inicial);
    lv_obj_set_pos(ta, U(36), U(248));
    lv_obj_set_size(ta, cw - U(72) - U(136), U(92));
    lv_obj_set_style_text_font(ta, f_ui, 0);
    lv_obj_set_style_text_color(ta, NEGRO, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(0x888888), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(ta, BLANCO, 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ta, U(14), 0);
    lv_obj_set_style_border_width(ta, U(3), 0);
    lv_obj_set_style_border_color(ta, NEGRO, 0);
    lv_obj_set_style_pad_hor(ta, U(20), 0);
    lv_obj_set_style_pad_ver(ta, U(22), 0);
    lv_obj_set_style_anim_duration(ta, 0, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(ta, 0, 0);   /* el texto no se desliza con animación */
    lv_textarea_set_cursor_pos(ta, lv_textarea_get_cursor_pos(ta)); /* para que el parpadeo use 0 */
    lv_obj_add_state(ta, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(ta, bus_valor_cambiado, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *borrar = boton(card, U(120), U(92), "Borrar", f_gr_b, 0, bus_borrar, NULL);
    lv_obj_set_style_radius(borrar, U(14), 0);
    lv_obj_set_pos(borrar, cw - U(36) - U(120), U(248));

    /* filas Dónde y Cómo */
    char nomr[160], b[220];
    bus_rango_nombre(nomr, sizeof nomr);
    snprintf(b, sizeof b, "Dónde: %s  " LV_SYMBOL_DOWN, nomr);
    const char *filas[2];
    char b2[160];
    snprintf(b2, sizeof b2, "Cómo: %s  " LV_SYMBOL_DOWN, BUS_MODOS[bus_modo]);
    filas[0] = b;
    filas[1] = b2;
    lv_event_cb_t cbs[2] = {bus_abrir_rangos, bus_abrir_modos};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *fila = caja(card);
        lv_obj_set_pos(fila, 0, U(360) + i * U(80));
        lv_obj_set_size(fila, cw, U(80));
        lv_obj_set_style_border_side(fila, LV_BORDER_SIDE_BOTTOM | (i ? LV_BORDER_SIDE_TOP : 0), 0);
        lv_obj_set_style_border_width(fila, U(2), 0);
        lv_obj_set_style_border_color(fila, NEGRO, 0);
        lv_obj_add_flag(fila, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(fila, cbs[i], LV_EVENT_CLICKED, NULL);
        lv_obj_t *l = texto(fila, f_ref, filas[i]);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(l, cw - U(40));
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
    }

    /* pie: Cancelar | Buscar */
    int yf = ch - U(96);
    lv_obj_t *pie = caja(card);
    lv_obj_set_pos(pie, 0, yf);
    lv_obj_set_size(pie, cw, U(96));
    lv_obj_t *izq = caja(pie);
    lv_obj_set_size(izq, cw / 2, U(96));
    lv_obj_add_flag(izq, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(izq, bus_cancelar, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lc = texto(izq, f_ui_b, "Cancelar");
    lv_obj_center(lc);
    lv_obj_t *sep = caja(pie);
    lv_obj_set_pos(sep, cw / 2, U(14));
    lv_obj_set_size(sep, U(2), U(68));
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sep, NEGRO, 0);
    bus_btn = caja(pie);
    lv_obj_set_pos(bus_btn, cw / 2 + U(2), 0);
    lv_obj_set_size(bus_btn, cw / 2 - U(2), U(96));
    lv_obj_add_flag(bus_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bus_btn, bus_buscar_ahora, LV_EVENT_CLICKED, NULL);
    bus_btn_lbl = texto(bus_btn, f_ui_b, "Buscar");
    lv_obj_center(bus_btn_lbl);
    bus_valor_cambiado(NULL);

    lv_font_t *let = (lv_font_t *)f_ui_b, *esp = (lv_font_t *)f_ui;
    if (!let->fallback) let->fallback = &lv_font_montserrat_28;
    if (!esp->fallback) esp->fallback = &lv_font_montserrat_28;
    bus_teclado = kt_crear(bus_capa, let, esp);
    lv_obj_set_size(bus_teclado, ancho, U(400));
    lv_obj_set_pos(bus_teclado, 0, alto - U(400));
    lv_obj_add_event_cb(bus_teclado, bus_buscar_ahora, LV_EVENT_READY, NULL);
    kt_set_campo(bus_teclado, ta);
}

void abrir_busqueda(void) {
    bus_leer_ajuste();
    bus_abrir(*bus_consulta ? bus_consulta : "");
}

/* ------------------------------------------------------------------ */
/* Enlaces: vista previa de un pasaje y terminos (dic://)              */
/* ------------------------------------------------------------------ */

static lv_obj_t *pre_fondo, *pre_pie;
static BtVista *pre_vista;
static BtVerso *pre_v;
static char *pre_buf;
static int pre_libro, pre_cap, pre_verso;
static lv_point_t pre_toque;

static void pre_cerrar(lv_event_t *e) {
    (void)e;
    if (pre_fondo) lv_obj_delete(pre_fondo);
    pre_fondo = NULL;
    pre_vista = NULL;
    free(pre_v);
    free(pre_buf);
    pre_v = NULL;
    pre_buf = NULL;
}

static void cerrar_modulos(void);
static void notas_ver_nota(int id);
static void dev_abrir_fuente(int i);
static void conf_comando(const char *cmd);

static void pre_abrir_lector(lv_event_t *e) {
    int l = pre_libro, c = pre_cap, v = pre_verso;
    pre_cerrar(e);
    cerrar_modulos();
    ir_a_verso(l, c, v);
}

static void pre_poner_pie(void) {
    char b[32] = "";
    if (bt_paginas(pre_vista) > 1) snprintf(b, sizeof b, "%d / %d", bt_pagina(pre_vista) + 1, bt_paginas(pre_vista));
    lv_label_set_text(pre_pie, b);
}

static void pre_deslizar(lv_event_t *e) {
    lv_indev_t *in = lv_indev_active();
    if (!in || !pre_vista) return;
    lv_point_t pt;
    lv_indev_get_point(in, &pt);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) { pre_toque = pt; return; }
    int dx = pt.x - pre_toque.x, dy = pt.y - pre_toque.y;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx > U(80) && adx > ady) {
        int pag = bt_pagina(pre_vista) + (dx < 0 ? 1 : -1);
        if (pag >= 0 && pag < bt_paginas(pre_vista)) {
            bt_ir_pagina(pre_vista, pag);
            pre_poner_pie();
        }
    }
}

static void vista_previa(int libro, int cap, int desde, int hasta) {
    pre_cerrar(NULL);
    pre_libro = libro;
    pre_cap = cap;
    pre_verso = desde;
    char ref[96];
    if (desde <= 0) snprintf(ref, sizeof ref, "%s %d", LIBROS[libro - 1], cap);
    else if (hasta > desde) snprintf(ref, sizeof ref, "%s %d:%d-%d", LIBROS[libro - 1], cap, desde, hasta);
    else snprintf(ref, sizeof ref, "%s %d:%d", LIBROS[libro - 1], cap, desde);
    int n = versos_pasaje(libro, cap, desde, hasta, &pre_v, &pre_buf);
    fprintf(stderr, "cita: %s, %d versiculos\n", ref, n);

    pre_fondo = caja(lv_layer_top());
    lv_obj_set_size(pre_fondo, ancho, alto);
    lv_obj_add_flag(pre_fondo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pre_fondo, pre_cerrar, LV_EVENT_CLICKED, NULL);

    int cw = U(916), ch = alto * 58 / 100, pad = U(38);
    lv_obj_t *card = caja(pre_fondo);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, cw, ch);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(4), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(20), 0);
    lv_obj_center(card);

    /* título centrado, con la página a la derecha si el pasaje tiene varias */
    lv_obj_t *tit = texto(card, f_tit, ref);
    lv_label_set_long_mode(tit, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(tit, cw - 2 * pad - U(110));
    lv_obj_set_style_text_align(tit, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(tit, LV_ALIGN_TOP_MID, 0, U(24));
    pre_pie = texto(card, f_peq, "");
    lv_obj_align(pre_pie, LV_ALIGN_TOP_RIGHT, -pad, U(38));
    lv_obj_t *raya = caja(card);
    lv_obj_set_size(raya, cw, U(3));
    lv_obj_set_style_bg_opa(raya, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(raya, NEGRO, 0);
    lv_obj_set_pos(raya, 0, U(104));

    int alto_botones = U(86), abajo = U(18), alto_pista = U(38);
    int y_txt = U(126), y_sep = ch - abajo - alto_pista - alto_botones - U(16);
    int alto_txt = y_sep - y_txt - U(14);
    if (n > 0) {
        pre_vista = bt_crear(card);
        lv_obj_t *o = bt_obj(pre_vista);
        lv_obj_set_pos(o, pad - U(5), y_txt);
        lv_obj_set_size(o, cw - 2 * pad + U(10), alto_txt);
        lv_obj_add_event_cb(o, pre_deslizar, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(o, pre_deslizar, LV_EVENT_RELEASED, NULL);
        BtEstilo e;
        estilo_texto(&e);
        e.justificar = 0;
        bt_cargar(pre_vista, NULL, pre_v, n, &e);
        pre_poner_pie();
    } else {
        char b[160];
        snprintf(b, sizeof b, "%s no esta en esta Biblia.", ref);
        lv_obj_t *l = texto(card, f_ui, b);
        lv_obj_set_pos(l, pad, y_txt);
    }
    lv_obj_t *raya2 = caja(card);
    lv_obj_set_size(raya2, cw, U(3));
    lv_obj_set_style_bg_opa(raya2, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(raya2, NEGRO, 0);
    lv_obj_set_pos(raya2, 0, y_sep);

    /* pie: Cerrar (píldora negra) y Abrir en el lector (píldora con borde) */
    int bw1 = U(300), bw2 = U(370), hueco = U(28);
    int x0 = n > 0 ? (cw - bw1 - bw2 - hueco) / 2 : (cw - bw1) / 2;
    int yb = y_sep + U(16);
    lv_obj_t *b1 = boton(card, bw1, alto_botones, "Cerrar", f_ui_b, 1, pre_cerrar, NULL);
    lv_obj_set_style_radius(b1, alto_botones / 2, 0);
    lv_obj_set_pos(b1, x0, yb);
    if (n > 0) {
        lv_obj_t *b2 = boton(card, bw2, alto_botones, "Abrir en el lector", f_ui_b, 0, pre_abrir_lector, NULL);
        lv_obj_set_style_radius(b2, alto_botones / 2, 0);
        lv_obj_set_pos(b2, x0 + bw1 + hueco, yb);
    }
    lv_obj_t *pista = texto(card, f_peq, "Toca fuera para cerrar");
    lv_obj_set_style_text_align(pista, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(pista, cw);
    lv_obj_set_pos(pista, 0, ch - abajo - alto_pista + U(4));
}

static int numero_atras(const char **p, const char *ini) {
    const char *q = *p;
    while (q > ini && q[-1] >= '0' && q[-1] <= '9') q--;
    if (q == *p) return -1;
    int n = atoi(q);
    *p = q;
    return n;
}

static int fin_de_rango(const char *t) {
    const char *fin = t + strlen(t);
    while (fin > t && fin[-1] == ' ') fin--;
    const char *q = fin;
    int hasta = numero_atras(&q, t);
    if (hasta < 0) return 0;
    while (q > t && q[-1] == ' ') q--;
    if (q > t && q[-1] == '-') q--;
    else if (q - t >= 3 && !memcmp(q - 3, "\xe2\x80\x93", 3)) q -= 3;
    else return 0;
    while (q > t && q[-1] == ' ') q--;
    int desde = numero_atras(&q, t);
    if (desde < 0 || q == t || (q[-1] != ':' && q[-1] != '.')) return 0;
    return hasta > desde ? hasta : 0;
}

static void abrir_enlace(Pantalla *p, const char *href) {
    char h[200], txt[200];
    size_t k = 0;
    const char *s = href;
    while (*s && *s != 7 && k + 1 < sizeof h) h[k++] = *s++;
    h[k] = 0;
    if (*s == 7) s++;
    k = 0;
    for (; *s && *s != 8 && *s != 6 && k + 1 < sizeof txt; s++)
        if ((unsigned char)*s > 8) txt[k++] = *s;
    txt[k] = 0;
    fprintf(stderr, "enlace: %s «%s»\n", h, txt);
    if (!strncmp(h, "bus://", 6)) {
        if (!strcmp(h + 6, "nueva")) {
            bus_leer_ajuste();
            bus_abrir(bus_consulta);
        } else if (!strcmp(h + 6, "siguiente") && bus_pagina + 1 < bus_paginas) {
            bus_pagina++;
            bus_mostrar();
        } else if (!strcmp(h + 6, "anterior") && bus_pagina > 0) {
            bus_pagina--;
            bus_mostrar();
        }
    } else if (!strncmp(h, "nota://", 7)) {
        int id = atoi(h + 7);
        if (id > 0) notas_ver_nota(id);
    } else if (!strncmp(h, "notas://todas", 13)) {
        notas_por_ref = 0;
        notas_mostrar_lista();
    } else if (!strncmp(h, "dev://", 6)) {
        dev_abrir_fuente(atoi(h + 6));
    } else if (!strncmp(h, "conf://", 7)) {
        conf_comando(h + 7);
    } else if (!strncmp(h, "verso://capitulo-", 17)) {
        int l = 0, c = 0;
        if (sscanf(h + 17, "%d-%d", &l, &c) == 2 && l >= 1 && l <= 66 && c >= 1) {
            cerrar_modulos();
            ir_a_verso(l, c, 1);
        }
    } else if (!strncmp(h, "verso://", 8)) {
        int v[4] = {0, 0, 0, 0}, n = 0;
        for (const char *q = h + 8; *q && n < 4;) {
            if (*q >= '0' && *q <= '9') {
                v[n++] = atoi(q);
                while (*q >= '0' && *q <= '9') q++;
            } else {
                q++;
            }
        }
        if (n < 3 || v[0] < 1 || v[0] > 66 || v[1] < 1) { avisar("Cita no valida"); return; }
        int desde = v[2], hasta = n >= 4 ? v[3] : 0;
        if (desde > 0 && hasta <= desde) hasta = fin_de_rango(txt);
        if (hasta < desde) hasta = desde;
        if (desde > 0 && hasta > desde + 30) hasta = desde + 30;
        vista_previa(v[0], v[1], desde, hasta);
    } else if (!strncmp(h, "dic://", 6)) {
        if (p != &dic || !n_dics) return;
        char t[96];
        size_t j = 0;
        for (const char *q = h + 6; *q && j + 1 < sizeof t; q++) {
            if (*q == '%' && q[1] && q[2]) {
                char hx[3] = {q[1], q[2], 0};
                t[j++] = (char)strtol(hx, NULL, 16);
                q += 2;
            } else {
                t[j++] = *q;
            }
        }
        t[j] = 0;
        char norm[64];
        normalizar_libre(t, norm, sizeof norm);
        ver_termino(norm, *txt ? txt : t, 1);
    } else {
        avisar("Enlace no compatible");
    }
}

static void probar_enlaces(Pantalla *p) {
    static const char *const TIPOS[] = {"verso://", "dic://"};
    for (int t = 0; t < 2; t++) {
        const char *hallado = NULL;
        for (int b = 0; b < p->n_bloques && !hallado; b++)
            for (const char *q = p->bloques[b].txt; *q && !hallado; q++)
                if (*q == 6 && !strncmp(q + 1, TIPOS[t], strlen(TIPOS[t]))) hallado = q + 1;
        if (!hallado) continue;
        abrir_enlace(p, hallado);
        lv_refr_now(NULL);
        pre_cerrar(NULL);
    }
}

void prueba_modulos(void) {
    prueba_en_curso = 1;
    abrir_comentario();
    for (int i = 0; i < n_coms; i++) { com_elegido(i); lv_refr_now(NULL); if (i == 1) probar_enlaces(&com); fprintf(stderr, "  %s: %d entradas\n", coms[i].nombre, coms[i].n); }
    com_menu_elegido(0);
    com_menu_elegido(1);
    cerrar_pantalla(&com);
    abrir_diccionario();
    for (int i = 0; i < n_dics; i++) {
        dic_elegido(i);
        fprintf(stderr, "  %s: %d palabras\n", dics[i].nombre, dics[i].n);
        for (int k = 0; k < n_pal; k++)
            if (pal_tiene[i * n_pal + k]) {
                ver_palabra(k);
                lv_refr_now(NULL);
                probar_enlaces(&dic);
                if (n_hist) dic_atras(NULL);
                dic_ver_lista();
                break;
            }
    }
    cerrar_pantalla(&dic);
    prueba_en_curso = 0;
}

/* ------------------------------------------------------------------ */
/* Favoritos (listas del usuario)                                     */
/* ------------------------------------------------------------------ */

static sqlite3 *usr_db = NULL;

static int abrir_usuario_db(void) {
    if (usr_db) return 1;
    const char *ruta = getenv("BSH_USUARIO");
    if (!ruta) ruta = "/mnt/us/bsh-touch/settings/bsh_usuario.sqlite";
    char uri[512];
    snprintf(uri, sizeof uri, "file:%s?immutable=1", ruta);
    if (sqlite3_open_v2(uri, &usr_db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, NULL) != SQLITE_OK) {
        fprintf(stderr, "favoritos: %s\n", sqlite3_errmsg(usr_db));
        sqlite3_close(usr_db);
        usr_db = NULL;
        return 0;
    }
    return 1;
}

/* texto plano de un versiculo (malloc: liberar), o NULL si no existe */
static char *texto_verso(int libro, int cap, int verso) {
    BtVerso *v = NULL;
    char *buf = NULL;
    int n = versos_pasaje(libro, cap, verso, verso, &v, &buf);
    char *out = NULL;
    if (n > 0 && v && buf && v[0].txt) {
        size_t capb = 256, k = 0;
        out = malloc(capb);
        const char *t = v[0].txt;
        int espacio = 1;
        for (; *t; t++) {
            unsigned char c = (unsigned char)*t;
            if (c <= 5) {
                if (!espacio) {
                    if (k + 2 >= capb) { capb *= 2; out = realloc(out, capb); }
                    out[k++] = ' ';
                    espacio = 1;
                }
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                if (!espacio) {
                    if (k + 2 >= capb) { capb *= 2; out = realloc(out, capb); }
                    out[k++] = ' ';
                    espacio = 1;
                }
                continue;
            }
            if (k + 2 >= capb) { capb *= 2; out = realloc(out, capb); }
            out[k++] = (char)c;
            espacio = 0;
        }
        while (k && out[k - 1] == ' ') k--;
        out[k] = 0;
    }
    free(v);
    free(buf);
    if (out && !*out) { free(out); out = NULL; }
    return out;
}

static Pantalla fav;

static void fav_atras(lv_event_t *e) { (void)e; cerrar_pantalla(&fav); }

void abrir_favoritos(void) {
    if (!abrir_usuario_db()) { avisar("No se pudo abrir los favoritos"); return; }
    cerrar_pantalla(&fav);
    crear_pantalla(&fav, fav_atras, NULL, NULL);
    poner_nombre(&fav, "Favoritos");

    sqlite3_stmt *s;
    const char *sql = "SELECT l.nombre, f.libro, f.capitulo, f.verso "
                      "FROM listas l LEFT JOIN favoritos f ON f.lista_id = l.id "
                      "ORDER BY l.nombre, f.libro, f.capitulo, f.verso";
    Txt h = {0};
    txt_add(&h, "");
    char cur_list[128] = "";
    int en_lista = 0;
    int any_list = 0;
    if (sqlite3_prepare_v2(usr_db, sql, -1, &s, NULL) == SQLITE_OK) {
        while (sqlite3_step(s) == SQLITE_ROW) {
            const char *nombre = (const char *)sqlite3_column_text(s, 0);
            if (!nombre) nombre = "";
            int libro = (sqlite3_column_type(s, 1) == SQLITE_NULL) ? 0 : sqlite3_column_int(s, 1);
            int cap = (sqlite3_column_type(s, 2) == SQLITE_NULL) ? 0 : sqlite3_column_int(s, 2);
            int verso = (sqlite3_column_type(s, 3) == SQLITE_NULL) ? 0 : sqlite3_column_int(s, 3);
            if (strcmp(nombre, cur_list)) {
                if (cur_list[0] && !en_lista) txt_add(&h, "<p><i>Lista vacia.</i></p>");
                snprintf(cur_list, sizeof cur_list, "%s", nombre);
                en_lista = 0;
                any_list = 1;
                txt_add(&h, "<h2>");
                txt_esc(&h, nombre);
                txt_add(&h, "</h2>");
            }
            if (libro > 0) {
                en_lista++;
                char ref[96];
                referencia(ref, sizeof ref, libro, cap, verso, 0);
                char *txt = texto_verso(libro, cap, verso);
                char href[96];
                snprintf(href, sizeof href, "verso://%d-%d-%d", libro, cap, verso);
                txt_add(&h, "<p><a href=\"");
                txt_add(&h, href);
                txt_add(&h, "\">");
                txt_esc(&h, ref);
                txt_add(&h, "</a>");
                if (txt) { txt_add(&h, " "); txt_esc(&h, txt); free(txt); }
                txt_add(&h, "</p>");
            }
        }
        sqlite3_finalize(s);
    }
    if (cur_list[0] && !en_lista) txt_add(&h, "<p><i>Lista vacia.</i></p>");
    if (!any_list) txt_add(&h, "<p><i>Todavia no hay listas de favoritos.</i></p>");
    mostrar_html(&fav, "Favoritos", h.s);
    free(h.s);
}

/* ------------------------------------------------------------------ */
/* Guardar en favoritos: el cuadro de la estrella de BSH táctil        */
/* ------------------------------------------------------------------ */

#define FAV_MAX 60
typedef struct { int id; char nombre[80]; int total, contiene; } FavLista;
static FavLista fav_ls[FAV_MAX];
static int fav_n;
static char fav_opts[FAV_MAX + 2][128];
static const char *fav_op[FAV_MAX + 2];
static int fav_libro, fav_cap, fav_verso;

/* La base del usuario para escribir (la de solo leer es abrir_usuario_db / usuario_fresco).
   Sin «immutable»: SQLite tiene que poder bloquear y crear su diario. Una operación por vez. */
static sqlite3 *fav_rw(void) {
    const char *ruta = getenv("BSH_USUARIO");
    if (!ruta) ruta = "/mnt/us/bsh-touch/settings/bsh_usuario.sqlite";
    sqlite3 *db = NULL;
    if (sqlite3_open_v2(ruta, &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) {
        fprintf(stderr, "favoritos: %s\n", db ? sqlite3_errmsg(db) : "sin memoria");
        if (db) sqlite3_close(db);
        return NULL;
    }
    sqlite3_busy_timeout(db, 3000);
    return db;
}

/* las listas con su total y si ya tienen el versículo elegido (como Usuario:listas de BSH) */
static int fav_cargar(sqlite3 *db) {
    sqlite3_stmt *s;
    const char *sql =
        "SELECT l.id, l.nombre, count(f.id), "
        "sum(CASE WHEN f.libro = ?1 AND f.capitulo = ?2 AND f.verso = ?3 THEN 1 ELSE 0 END) "
        "FROM listas l LEFT JOIN favoritos f ON f.lista_id = l.id "
        "GROUP BY l.id ORDER BY l.nombre";
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) {
        fprintf(stderr, "favoritos: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    sqlite3_bind_int(s, 1, fav_libro);
    sqlite3_bind_int(s, 2, fav_cap);
    sqlite3_bind_int(s, 3, fav_verso);
    int n = 0;
    while (n < FAV_MAX && sqlite3_step(s) == SQLITE_ROW) {
        fav_ls[n].id = sqlite3_column_int(s, 0);
        snprintf(fav_ls[n].nombre, sizeof fav_ls[n].nombre, "%s",
                 sqlite3_column_text(s, 1) ? (const char *)sqlite3_column_text(s, 1) : "");
        fav_ls[n].total = sqlite3_column_int(s, 2);
        fav_ls[n].contiene = sqlite3_column_int(s, 3) > 0;
        n++;
    }
    sqlite3_finalize(s);
    return n;
}

static void fav_dialogo_mostrar(void);
static void fav_nueva_lista(void);

static void fav_elegida(int i) {
    if (i == fav_n) { fav_nueva_lista(); return; }
    if (i < 0 || i >= fav_n) return;   /* Cerrar */
    int id = fav_ls[i].id, contiene = fav_ls[i].contiene;
    char nombre[80];
    snprintf(nombre, sizeof nombre, "%s", fav_ls[i].nombre);
    sqlite3 *db = fav_rw();
    if (!db) { avisar("No se pudo abrir la base de favoritos"); return; }
    sqlite3_stmt *s;
    int ok = 0;
    if (contiene)
        ok = sqlite3_prepare_v2(db, "DELETE FROM favoritos WHERE lista_id = ?1 AND libro = ?2"
                                    " AND capitulo = ?3 AND verso = ?4", -1, &s, NULL) == SQLITE_OK;
    else
        ok = sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO favoritos(lista_id, libro, capitulo, verso)"
                                    " VALUES (?1, ?2, ?3, ?4)", -1, &s, NULL) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_int(s, 1, id);
        sqlite3_bind_int(s, 2, fav_libro);
        sqlite3_bind_int(s, 3, fav_cap);
        sqlite3_bind_int(s, 4, fav_verso);
        ok = sqlite3_step(s) == SQLITE_DONE;
        sqlite3_finalize(s);
    }
    if (!ok) fprintf(stderr, "favoritos: %s\n", sqlite3_errmsg(db));
    sqlite3_close(db);
    if (!ok) { avisar("No se pudo guardar el favorito"); return; }
    /* la pantalla «Favoritos» lee con otra conexión «immutable»: que la rehaga */
    if (usr_db) { sqlite3_close(usr_db); usr_db = NULL; }
    char m[160];
    snprintf(m, sizeof m, contiene ? "Quitado de «%s»" : "Añadido a «%s»", nombre);
    avisar(m);
    fprintf(stderr, "favoritos: %s %d:%d %s la lista %d\n", LIBROS[fav_libro - 1], fav_cap, fav_verso,
            contiene ? "quitado de" : "anadido a", id);
    fav_dialogo_mostrar();
}

static void fav_dialogo_mostrar(void) {
    sqlite3 *db = fav_rw();
    if (!db) { avisar("No se pudo abrir la base de favoritos"); return; }
    fav_n = fav_cargar(db);
    sqlite3_close(db);
    for (int i = 0; i < fav_n; i++) {
        /* la marca es U+F00C (nerdfonts), que no está en Noto Sans: la dibuja el respaldo symbols.ttf */
        snprintf(fav_opts[i], sizeof fav_opts[i], "%s%s (%d)", fav_ls[i].contiene ? "\xEF\x80\x8C " : "",
                 fav_ls[i].nombre, fav_ls[i].total);
        fav_op[i] = fav_opts[i];
    }
    snprintf(fav_opts[fav_n], sizeof fav_opts[fav_n], "Nueva lista…");
    fav_op[fav_n] = fav_opts[fav_n];
    snprintf(fav_opts[fav_n + 1], sizeof fav_opts[fav_n + 1], "Cerrar");
    fav_op[fav_n + 1] = fav_opts[fav_n + 1];
    char ref[96], tit[160];
    referencia(ref, sizeof ref, fav_libro, fav_cap, fav_verso, 0);
    snprintf(tit, sizeof tit, "Guardar %s en…", ref);
    tarjeta(tit, fav_op, fav_n + 2, -1, fav_elegida);
}

/* Nueva lista: tarjeta con un campo y el teclado de Folio (como la búsqueda) */
static lv_obj_t *fnl_capa, *fnl_campo;

static void fnl_cerrar(void) {
    if (!fnl_capa) return;
    kt_cerrar_globo();
    lv_obj_delete_async(fnl_capa);
    fnl_capa = NULL;
    fnl_campo = NULL;
    kp_limpiar();
}

static void fnl_cancelar(lv_event_t *e) {
    (void)e;
    fnl_cerrar();
    fav_dialogo_mostrar();
}

static void fnl_aceptar(lv_event_t *e) {
    (void)e;
    if (!fnl_campo) return;
    char nombre[120];
    snprintf(nombre, sizeof nombre, "%s", lv_textarea_get_text(fnl_campo));
    char *ini = nombre;
    while (*ini == ' ' || *ini == '\t') ini++;
    size_t l = strlen(ini);
    while (l && (ini[l - 1] == ' ' || ini[l - 1] == '\t')) ini[--l] = 0;
    if (!*ini) { avisar("Escribe un nombre para la lista"); return; }
    sqlite3 *db = fav_rw();
    if (!db) { avisar("No se pudo abrir la base de favoritos"); return; }
    sqlite3_stmt *s;
    int id = 0, ok = 0;
    if (sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO listas(nombre) VALUES (?1)", -1, &s, NULL) == SQLITE_OK) {
        sqlite3_bind_text(s, 1, ini, -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(s) == SQLITE_DONE;
        sqlite3_finalize(s);
    }
    if (ok && sqlite3_prepare_v2(db, "SELECT id FROM listas WHERE nombre = ?1", -1, &s, NULL) == SQLITE_OK) {
        sqlite3_bind_text(s, 1, ini, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(s) == SQLITE_ROW) id = sqlite3_column_int(s, 0);
        sqlite3_finalize(s);
    }
    ok = ok && id > 0;
    if (ok && sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO favoritos(lista_id, libro, capitulo, verso)"
                                    " VALUES (?1, ?2, ?3, ?4)", -1, &s, NULL) == SQLITE_OK) {
        sqlite3_bind_int(s, 1, id);
        sqlite3_bind_int(s, 2, fav_libro);
        sqlite3_bind_int(s, 3, fav_cap);
        sqlite3_bind_int(s, 4, fav_verso);
        ok = sqlite3_step(s) == SQLITE_DONE;
        sqlite3_finalize(s);
    } else ok = 0;
    if (!ok) fprintf(stderr, "favoritos: %s\n", sqlite3_errmsg(db));
    sqlite3_close(db);
    if (!ok) { avisar("No se pudo crear la lista"); return; }
    if (usr_db) { sqlite3_close(usr_db); usr_db = NULL; }
    fnl_cerrar();
    char m[160];
    snprintf(m, sizeof m, "Añadido a «%s»", ini);
    avisar(m);
    fprintf(stderr, "favoritos: lista nueva «%s» (%d) con %s %d:%d\n", ini, id, LIBROS[fav_libro - 1],
            fav_cap, fav_verso);
    fav_dialogo_mostrar();
}

static void fnl_abrir(void) {
    fnl_cerrar();
    fnl_capa = caja(lv_layer_top());
    lv_obj_set_size(fnl_capa, ancho, alto);
    lv_obj_add_flag(fnl_capa, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(fnl_capa, fnl_cancelar, LV_EVENT_CLICKED, NULL);

    int cw = U(916), x0 = (ancho - cw) / 2;
    lv_obj_t *card = caja(fnl_capa);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(card, x0, U(170));
    lv_obj_set_size(card, cw, U(430));
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, BLANCO, 0);
    lv_obj_set_style_border_width(card, U(4), 0);
    lv_obj_set_style_border_color(card, NEGRO, 0);
    lv_obj_set_style_radius(card, U(18), 0);

    lv_obj_t *t = texto(card, f_tit, "Nueva lista");
    lv_obj_set_width(t, cw);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(t, 0, U(20));
    lv_obj_t *ay = texto(card, f_gr, "Escribe el nombre de la lista. El versículo se guarda en ella.");
    lv_obj_set_width(ay, cw - U(72));
    lv_label_set_long_mode(ay, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(ay, U(36), U(96));
    lv_obj_set_style_text_line_space(ay, U(6), 0);

    lv_obj_t *ta = lv_textarea_create(card);
    fnl_campo = ta;
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, 60);
    lv_textarea_set_placeholder_text(ta, "Promesas");
    lv_obj_set_pos(ta, U(36), U(206));
    lv_obj_set_size(ta, cw - U(72), U(92));
    lv_obj_set_style_text_font(ta, f_ui, 0);
    lv_obj_set_style_text_color(ta, NEGRO, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(0x888888), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(ta, BLANCO, 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ta, U(14), 0);
    lv_obj_set_style_border_width(ta, U(3), 0);
    lv_obj_set_style_border_color(ta, NEGRO, 0);
    lv_obj_set_style_pad_hor(ta, U(20), 0);
    lv_obj_set_style_pad_ver(ta, U(22), 0);
    lv_obj_set_style_anim_duration(ta, 0, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(ta, 0, 0);
    lv_obj_add_state(ta, LV_STATE_FOCUSED);

    int yf = 430 - 96;
    lv_obj_t *pie = caja(card);
    lv_obj_set_pos(pie, 0, U(yf));
    lv_obj_set_size(pie, cw, U(96));
    lv_obj_t *izq = caja(pie);
    lv_obj_set_size(izq, cw / 2, U(96));
    lv_obj_add_flag(izq, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(izq, fnl_cancelar, LV_EVENT_CLICKED, NULL);
    lv_obj_center(texto(izq, f_ui_b, "Cancelar"));
    lv_obj_t *sep = caja(pie);
    lv_obj_set_pos(sep, cw / 2, U(14));
    lv_obj_set_size(sep, U(2), U(68));
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sep, NEGRO, 0);
    lv_obj_t *der = caja(pie);
    lv_obj_set_pos(der, cw / 2 + U(2), 0);
    lv_obj_set_size(der, cw / 2 - U(2), U(96));
    lv_obj_add_flag(der, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(der, fnl_aceptar, LV_EVENT_CLICKED, NULL);
    lv_obj_center(texto(der, f_ui_b, "Crear y añadir"));

    lv_font_t *let = (lv_font_t *)f_ui_b, *esp = (lv_font_t *)f_ui;
    if (!let->fallback) let->fallback = &lv_font_montserrat_28;
    if (!esp->fallback) esp->fallback = &lv_font_montserrat_28;
    lv_obj_t *kb = kt_crear(fnl_capa, let, esp);
    lv_obj_set_size(kb, ancho, U(400));
    lv_obj_set_pos(kb, 0, alto - U(400));
    lv_obj_add_event_cb(kb, fnl_aceptar, LV_EVENT_READY, NULL);
    kt_set_campo(kb, ta);
    fprintf(stderr, "favoritos: nueva lista (teclado %dx%d)\n", ancho, alto);
}

static void fav_nueva_lista(void) { fnl_abrir(); }

/* «Guardar en favoritos…» del panel lateral (con un versículo resaltado) */
void abrir_favoritos_estrella(void) {
    int l, c, v;
    pasaje_actual(&l, &c, &v);
    if (l < 1 || c < 1 || v < 1) { avisar("Toca un versículo para guardarlo en favoritos"); return; }
    fav_libro = l;
    fav_cap = c;
    fav_verso = v;
    fav_dialogo_mostrar();
}

/* ------------------------------------------------------------------ */
/* Notas (BSH Notes: .md indexados en la base del usuario)            */
/* ------------------------------------------------------------------ */

static void poner_titulo(Pantalla *p, const char *t) {
    lv_label_set_text(p->nombre_lbl, t);
}

static sqlite3 *usuario_fresco(void) {
    const char *ruta = getenv("BSH_USUARIO");
    if (!ruta) ruta = "/mnt/us/bsh-touch/settings/bsh_usuario.sqlite";
    char uri[512];
    snprintf(uri, sizeof uri, "file:%s?immutable=1", ruta);
    sqlite3 *db = NULL;
    if (sqlite3_open_v2(uri, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, NULL) != SQLITE_OK) {
        if (db) { fprintf(stderr, "notas: %s\n", sqlite3_errmsg(db)); sqlite3_close(db); }
        return NULL;
    }
    return db;
}

static void fecha_hora(long long seg, char *b, size_t n) {
    if (seg <= 0) { b[0] = 0; return; }
    time_t t = (time_t)seg;
    struct tm tm;
    localtime_r(&t, &tm);
    snprintf(b, n, "%02d/%02d/%04d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900,
             tm.tm_hour, tm.tm_min);
}

static void txt_esc_n(Txt *t, const char *s, size_t n) {
    char b[2] = {0, 0};
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c == '&') txt_add(t, "&amp;");
        else if (c == '<') txt_add(t, "&lt;");
        else if (c == '>') txt_add(t, "&gt;");
        else { b[0] = c; txt_add(t, b); }
    }
}

static void notas_inline(Txt *h, const char *s, size_t n) {
    int neg = 0, cur = 0;
    for (size_t i = 0; i < n;) {
        if (i + 1 < n && s[i] == '*' && s[i + 1] == '*') {
            txt_add(h, neg ? "</b>" : "<b>"); neg = !neg; i += 2; continue;
        }
        if (i + 1 < n && s[i] == '=' && s[i + 1] == '=') { i += 2; continue; }
        if (s[i] == '*') { txt_add(h, cur ? "</i>" : "<i>"); cur = !cur; i++; continue; }
        char c = s[i++];
        if (c == '&') txt_add(h, "&amp;");
        else if (c == '<') txt_add(h, "&lt;");
        else if (c == '>') txt_add(h, "&gt;");
        else { char b[2] = {c, 0}; txt_add(h, b); }
    }
    if (cur) txt_add(h, "</i>");
    if (neg) txt_add(h, "</b>");
}

static void notas_cuerpo_html(Txt *h, const char *cuerpo) {
    int en_p = 0, en_lista = 0, en_cita = 0;
    const char *p = cuerpo ? cuerpo : "";
    for (;;) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        const char *t = p;
        size_t tl = len;
        while (tl && (t[tl - 1] == ' ' || t[tl - 1] == '\t' || t[tl - 1] == '\r')) tl--;
        while (tl && (*t == ' ' || *t == '\t')) { t++; tl--; }
        if (tl == 0) {
            if (en_p) { txt_add(h, "</p>"); en_p = 0; }
            if (en_lista) { txt_add(h, "</ul>"); en_lista = 0; }
            if (en_cita) { txt_add(h, "</i></blockquote>"); en_cita = 0; }
        } else if (*t == '#') {
            if (en_p) { txt_add(h, "</p>"); en_p = 0; }
            if (en_lista) { txt_add(h, "</ul>"); en_lista = 0; }
            if (en_cita) { txt_add(h, "</i></blockquote>"); en_cita = 0; }
            while (tl && *t == '#') { t++; tl--; }
            while (tl && *t == ' ') { t++; tl--; }
            txt_add(h, "<h3>"); notas_inline(h, t, tl); txt_add(h, "</h3>");
        } else if ((*t == '-' || !strncmp(t, "\xe2\x80\xa2", 3)) && tl > 1 && (t[1] == ' ' || *t == '\xe2')) {
            if (en_p) { txt_add(h, "</p>"); en_p = 0; }
            if (en_cita) { txt_add(h, "</i></blockquote>"); en_cita = 0; }
            if (!en_lista) { txt_add(h, "<ul>"); en_lista = 1; }
            if (*t == '-') { t++; tl--; } else { t += 3; tl -= 3; }
            while (tl && *t == ' ') { t++; tl--; }
            txt_add(h, "<li>"); notas_inline(h, t, tl); txt_add(h, "</li>");
        } else if (*t == '>') {
            if (en_p) { txt_add(h, "</p>"); en_p = 0; }
            if (en_lista) { txt_add(h, "</ul>"); en_lista = 0; }
            if (!en_cita) { txt_add(h, "<blockquote><i>"); en_cita = 1; } else txt_add(h, "<br/>");
            t++; tl--;
            if (tl && *t == ' ') { t++; tl--; }
            notas_inline(h, t, tl);
        } else {
            if (en_lista) { txt_add(h, "</ul>"); en_lista = 0; }
            if (en_cita) { txt_add(h, "</i></blockquote>"); en_cita = 0; }
            if (!en_p) { txt_add(h, "<p>"); en_p = 1; } else txt_add(h, "<br/>");
            notas_inline(h, t, tl);
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (en_p) txt_add(h, "</p>");
    if (en_lista) txt_add(h, "</ul>");
    if (en_cita) txt_add(h, "</i></blockquote>");
}

static void notas_extracto(const char *cuerpo, char *out, size_t max) {
    size_t k = 0;
    if (!cuerpo || max < 2) { if (max) out[0] = 0; return; }
    const char *p = strchr(cuerpo, '\n');
    p = p ? p + 1 : "";
    int espacio = 1;
    while (*p && k + 2 < max) {
        unsigned char c = (unsigned char)*p;
        if (c == '*' || c == '=') { p++; continue; }
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            if (!espacio) { out[k++] = ' '; espacio = 1; }
            p++; continue;
        }
        int len = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        if (k + (size_t)len + 1 >= max) break;
        for (int i = 0; i < len && *p; i++) out[k++] = *p++;
        espacio = 0;
    }
    while (k && out[k - 1] == ' ') k--;
    if (k + 4 < max) { out[k++] = (char)0xe2; out[k++] = (char)0x80; out[k++] = (char)0xa6; }
    out[k] = 0;
}

static void notas_mostrar_lista(void) {
    notas_viendo = 0;
    int libro = 0, cap = 0, verso = 0;
    pasaje_actual(&libro, &cap, &verso);
    char titulo[128];
    if (notas_por_ref) referencia(titulo, sizeof titulo, libro, cap, verso, 0);
    else snprintf(titulo, sizeof titulo, "Todas las notas");
    if (libro > 0) referencia(notas_ref_txt, sizeof notas_ref_txt, libro, cap, verso, 0);
    else snprintf(notas_ref_txt, sizeof notas_ref_txt, "Pasaje");

    Txt h = {0};
    txt_add(&h, "<h2>");
    txt_esc(&h, titulo);
    txt_add(&h, "</h2>");
    sqlite3 *db = usuario_fresco();
    int total = 0;
    if (!db) {
        txt_add(&h, "<p><i>No se pudo abrir la base de notas.</i></p>");
    } else {
        /* contar todas y las del pasaje, para la píldora */
        sqlite3_stmt *sc;
        if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM notas_idx", -1, &sc, NULL) == SQLITE_OK) {
            if (sqlite3_step(sc) == SQLITE_ROW) notas_n_todas = sqlite3_column_int(sc, 0);
            sqlite3_finalize(sc);
        }
        if (libro > 0) {
            char sqlc[256];
            if (verso > 0)
                snprintf(sqlc, sizeof sqlc, "SELECT COUNT(*) FROM notas_idx WHERE libro = ?1 AND capitulo = ?2 AND verso_desde IS NOT NULL AND ?3 BETWEEN verso_desde AND coalesce(verso_hasta, verso_desde)");
            else
                snprintf(sqlc, sizeof sqlc, "SELECT COUNT(*) FROM notas_idx WHERE libro = ?1 AND capitulo = ?2");
            if (sqlite3_prepare_v2(db, sqlc, -1, &sc, NULL) == SQLITE_OK) {
                sqlite3_bind_int(sc, 1, libro);
                sqlite3_bind_int(sc, 2, cap);
                if (verso > 0) sqlite3_bind_int(sc, 3, verso);
                if (sqlite3_step(sc) == SQLITE_ROW) notas_n_ref = sqlite3_column_int(sc, 0);
                sqlite3_finalize(sc);
            }
        } else notas_n_ref = 0;
        const char *sql;
        if (notas_por_ref && verso > 0)
            sql = "SELECT id, titulo, cuerpo, libro, capitulo, verso_desde, verso_hasta, editada "
                  "FROM notas_idx WHERE libro = ?1 AND capitulo = ?2 AND verso_desde IS NOT NULL "
                  "AND ?3 BETWEEN verso_desde AND coalesce(verso_hasta, verso_desde) ORDER BY editada DESC";
        else if (notas_por_ref)
            sql = "SELECT id, titulo, cuerpo, libro, capitulo, verso_desde, verso_hasta, editada "
                  "FROM notas_idx WHERE libro = ?1 AND capitulo = ?2 "
                  "ORDER BY coalesce(verso_desde, 0), editada DESC";
        else
            sql = "SELECT id, titulo, cuerpo, libro, capitulo, verso_desde, verso_hasta, editada "
                  "FROM notas_idx ORDER BY editada DESC";
        sqlite3_stmt *s;
        if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK) {
            if (notas_por_ref) {
                sqlite3_bind_int(s, 1, libro);
                sqlite3_bind_int(s, 2, cap);
                if (verso > 0) sqlite3_bind_int(s, 3, verso);
            }
            while (sqlite3_step(s) == SQLITE_ROW) {
                int id = sqlite3_column_int(s, 0);
                const char *nt = (const char *)sqlite3_column_text(s, 1);
                const char *cuerpo = (const char *)sqlite3_column_text(s, 2);
                int ln = sqlite3_column_type(s, 3) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 3);
                int cn = sqlite3_column_type(s, 4) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 4);
                int vn = sqlite3_column_type(s, 5) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 5);
                long long editada = sqlite3_column_int64(s, 7);
                char ref[96];
                if (ln > 0) referencia(ref, sizeof ref, ln, cn, vn, 0);
                else snprintf(ref, sizeof ref, "Nota libre");
                char fb[32];
                fecha_hora(editada, fb, sizeof fb);
                char b[128];
                snprintf(b, sizeof b, "<p><a href=\"nota://%d\"><b>", id);
                txt_add(&h, b);
                txt_esc(&h, nt ? nt : "Nota sin título");
                txt_add(&h, "</b></a><br/><i>");
                txt_esc(&h, ref);
                if (fb[0]) { txt_add(&h, " · "); txt_esc(&h, fb); }
                txt_add(&h, "</i>");
                char ex[256];
                notas_extracto(cuerpo ? cuerpo : "", ex, sizeof ex);
                /* el extracto puede venir vacío si la nota sólo tiene título */
                size_t le = strlen(ex);
                if (le > 3 && !strncmp(ex + le - 3, "\xe2\x80\xa6", 3)) ex[le - 3] = 0;
                if (ex[0]) { txt_add(&h, "<br/>"); txt_esc(&h, ex); }
                txt_add(&h, "</p>");
                total++;
            }
            sqlite3_finalize(s);
        }
        sqlite3_close(db);
    }
    if (!total) {
        if (notas_por_ref) {
            txt_add(&h, "<p><i>Aún no hay notas para ");
            txt_esc(&h, notas_ref_txt);
            txt_add(&h, ".</i></p>");
        } else {
            txt_add(&h, "<p><i>Aún no hay notas.</i></p>");
        }
        if (notas_n_todas > 0) {
            char nb[64];
            snprintf(nb, sizeof nb, "<p><a href=\"notas://todas\"><b>Ver todas tus notas (%d)</b></a></p>", notas_n_todas);
            txt_add(&h, nb);
        }
    }
    mostrar_html(&notas, "", h.s);
    free(h.s);
    char pb[64];
    if (bt_paginas(notas.vista) > 1) snprintf(pb, sizeof pb, "Pág. %d de %d · desliza", bt_pagina(notas.vista) + 1, bt_paginas(notas.vista));
    else pb[0] = 0;
    lv_label_set_text(notas.pie, pb);
    lv_obj_align(notas.pie, LV_ALIGN_BOTTOM_LEFT, U(14), -U(14));
    notas_actualizar_pill();
}

static void notas_mostrar_nota(int id) {
    sqlite3 *db = usuario_fresco();
    int ok = 0;
    Txt h = {0};
    if (db) {
        sqlite3_stmt *s;
        if (sqlite3_prepare_v2(db, "SELECT titulo, cuerpo, libro, capitulo, verso_desde, verso_hasta, editada "
                                   "FROM notas_idx WHERE id = ?1", -1, &s, NULL) == SQLITE_OK) {
            sqlite3_bind_int(s, 1, id);
            if (sqlite3_step(s) == SQLITE_ROW) {
                const char *cuerpo = (const char *)sqlite3_column_text(s, 1);
                int ln = sqlite3_column_type(s, 2) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 2);
                int cn = sqlite3_column_type(s, 3) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 3);
                int vn = sqlite3_column_type(s, 4) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 4);
                int vh = sqlite3_column_type(s, 5) == SQLITE_NULL ? 0 : sqlite3_column_int(s, 5);
                long long editada = sqlite3_column_int64(s, 6);
                char fb[32];
                fecha_hora(editada, fb, sizeof fb);
                txt_add(&h, "<p><i>");
                if (ln > 0) {
                    char ref[96], href[64];
                    referencia(ref, sizeof ref, ln, cn, vn, vh);
                    snprintf(href, sizeof href, "verso://%d-%d-%d", ln, cn, vn > 0 ? vn : 1);
                    txt_add(&h, "<a href=\"");
                    txt_add(&h, href);
                    txt_add(&h, "\">");
                    txt_esc(&h, ref);
                    txt_add(&h, "</a>");
                } else {
                    txt_add(&h, "Nota libre");
                }
                if (fb[0]) { txt_add(&h, " · editada "); txt_esc(&h, fb); }
                txt_add(&h, "</i></p>");
                if (ln > 0 && vn > 0) {
                    char *tv = texto_verso(ln, cn, vn);
                    if (tv) {
                        txt_add(&h, "<blockquote><i>");
                        txt_esc(&h, tv);
                        txt_add(&h, "</i></blockquote>");
                        free(tv);
                    }
                }
                notas_cuerpo_html(&h, cuerpo ? cuerpo : "");
                ok = 1;
            }
            sqlite3_finalize(s);
        }
        sqlite3_close(db);
    }
    if (!ok) {
        free(h.s);
        avisar("No se pudo abrir la nota");
        notas_mostrar_lista();
        return;
    }
    notas_id = id;
    notas_viendo = 1;
    mostrar_html(&notas, "", h.s);
    free(h.s);
}

static void notas_ver_nota(int id) { notas_mostrar_nota(id); }

static void notas_atras(lv_event_t *e) {
    (void)e;
    if (notas_viendo) notas_mostrar_lista();
    else cerrar_pantalla(&notas);
}

static void notas_nombre(lv_event_t *e) {
    (void)e;
    notas_por_ref = !notas_por_ref;
    notas_mostrar_lista();
}

static void notas_actualizar_pill(void) {
    if (!notas_pill_izq) return;
    char b[96];
    snprintf(b, sizeof b, "Pasaje · %d", notas_n_ref);
    lv_label_set_text(notas_lbl_izq, b);
    snprintf(b, sizeof b, "Todas · %d", notas_n_todas);
    lv_label_set_text(notas_lbl_der, b);
    if (notas_por_ref) {
        lv_obj_set_style_bg_color(notas_pill_izq, NEGRO, 0);
        lv_obj_set_style_bg_opa(notas_pill_izq, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(notas_lbl_izq, BLANCO, 0);
        lv_obj_set_style_bg_color(notas_pill_der, BLANCO, 0);
        lv_obj_set_style_bg_opa(notas_pill_der, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(notas_lbl_der, NEGRO, 0);
    } else {
        lv_obj_set_style_bg_color(notas_pill_izq, BLANCO, 0);
        lv_obj_set_style_bg_opa(notas_pill_izq, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(notas_lbl_izq, NEGRO, 0);
        lv_obj_set_style_bg_color(notas_pill_der, NEGRO, 0);
        lv_obj_set_style_bg_opa(notas_pill_der, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(notas_lbl_der, BLANCO, 0);
    }
}

static void preparar_barra(Pantalla *p, int con_puntos) {
    lv_obj_t *ref = lv_obj_get_parent(p->nombre_lbl);
    int ref_w = con_puntos ? ancho - U(560) : ancho - U(480);
    lv_obj_set_width(ref, ref_w);
    lv_obj_align(ref, LV_ALIGN_LEFT_MID, U(130), -U(2));
    lv_obj_t *barra = lv_obj_get_child(p->raiz, 0);
    crear_estado(barra);
    if (con_puntos) {
        lv_obj_set_size(p->puntos, U(80), U(104));
        lv_obj_align(p->puntos, LV_ALIGN_RIGHT_MID, -(U(20) + U(300) + U(8)), -U(2));
    }
    lv_obj_set_width(p->nombre_lbl, ref_w - U(40));
}

static void notas_cerrar_modulo(lv_event_t *e) { (void)e; cerrar_pantalla(&notas); }

void abrir_notas(void) {
    sqlite3 *db = usuario_fresco();
    if (!db) { avisar("No se pudo abrir la base de notas"); return; }
    sqlite3_close(db);
    notas_por_ref = 0;
    notas_viendo = 0;
    cerrar_pantalla(&notas);
    crear_pantalla(&notas, notas_atras, notas_nombre, NULL);
    /* título del módulo en la barra superior */
    lv_label_set_text(notas.nombre_lbl, "Notas");
    lv_obj_t *ref = lv_obj_get_parent(notas.nombre_lbl);
    lv_obj_remove_event_cb(ref, notas_nombre);
    preparar_barra(&notas, 0);
    /* título sin borde (como la referencia) */
    lv_obj_set_style_border_width(ref, 0, 0);
    lv_obj_set_style_bg_opa(ref, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(ref, 0, 0);
    /* dos botones píldora separados, debajo de la barra superior */
    int pill_h = U(56);
    int pill_w = (ancho - 2 * U(150) - U(16)) / 2;
    int pill_y = ALTO_BARRA + U(10);
    notas_pill_izq = caja(notas.raiz);
    lv_obj_remove_style_all(notas_pill_izq);
    lv_obj_set_size(notas_pill_izq, pill_w, pill_h);
    lv_obj_set_pos(notas_pill_izq, U(150), pill_y);
    lv_obj_set_style_radius(notas_pill_izq, pill_h / 2, 0);
    lv_obj_set_style_border_width(notas_pill_izq, U(4), 0);
    lv_obj_set_style_border_color(notas_pill_izq, NEGRO, 0);
    lv_obj_add_flag(notas_pill_izq, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(notas_pill_izq, notas_nombre, LV_EVENT_CLICKED, &notas);
    notas_lbl_izq = texto(notas_pill_izq, f_sec, "");
    lv_obj_center(notas_lbl_izq);
    notas_pill_der = caja(notas.raiz);
    lv_obj_remove_style_all(notas_pill_der);
    lv_obj_set_size(notas_pill_der, pill_w, pill_h);
    lv_obj_set_pos(notas_pill_der, U(150) + pill_w + U(16), pill_y);
    lv_obj_set_style_radius(notas_pill_der, pill_h / 2, 0);
    lv_obj_set_style_border_width(notas_pill_der, U(4), 0);
    lv_obj_set_style_border_color(notas_pill_der, NEGRO, 0);
    lv_obj_add_flag(notas_pill_der, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(notas_pill_der, notas_nombre, LV_EVENT_CLICKED, &notas);
    notas_lbl_der = texto(notas_pill_der, f_sec, "");
    lv_obj_center(notas_lbl_der);
    /* el texto empieza debajo de los botones */
    colocar_vista(bt_obj(notas.vista), U(64));
    lv_obj_set_y(bt_obj(notas.vista), pill_y + pill_h + U(10));
    lv_obj_set_height(bt_obj(notas.vista), alto - (pill_y + pill_h + U(10)) - U(64));
    /* pie a la izquierda */
    lv_obj_align(notas.pie, LV_ALIGN_BOTTOM_LEFT, U(14), -U(14));
    /* botón Más opciones abajo a la derecha */
    notas_mas_opciones = boton(notas.raiz, U(240), U(44), "Volver a la Biblia", f_sec, 0, notas_cerrar_modulo, NULL);
    lv_obj_align(notas_mas_opciones, LV_ALIGN_BOTTOM_RIGHT, -U(14), -U(14));
    notas_mostrar_lista();
}

/* ------------------------------------------------------------------ */
/* Devocional de hoy (días guardados por BSH táctil)                  */
/* ------------------------------------------------------------------ */

#define DIR_DEV "/mnt/us/bsh-touch/settings/devocionales"

typedef struct {
    char dir[128], nombre[160];
    char dias[60][16];
    int n_dias;
} DevFuente;
static DevFuente dev_fuentes[16];
static int n_fuentes;
static Pantalla dev;
static lv_obj_t *dev_lista;
static ListaPag dev_lp;
static int dev_modo, dev_i, dev_ocultar_lecturas;
static char dev_clave[16];

typedef struct {
    char *html;
    char titulo[200];
    char tipo[32];
} DevSeccion;

typedef struct {
    int libro, cap;
    char texto[160];
} DevLectura;

typedef struct {
    char clave[16], titulo[300], fuente[200], enlace[400], etiqueta_lecturas[80];
    int dia, mes, anio;
    char semana[32];
    DevSeccion sec[32];
    int n_sec;
    DevLectura lec[40];
    int n_lec;
} DevDia;

static const char *dev_dir(void) {
    const char *d = getenv("BSH_DEVOCIONALES");
    return d ? d : DIR_DEV;
}

static char *leer_texto(const char *ruta) {
    FILE *f = fopen(ruta, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *d = malloc((size_t)n + 1);
    if (!d) { fclose(f); return NULL; }
    size_t le = fread(d, 1, (size_t)n, f);
    fclose(f);
    d[le] = 0;
    return d;
}

static const char *lua_ws(const char *p, const char *fin) {
    while (p < fin && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static const char *lua_fin_cadena(const char *p, const char *fin) {
    if (p >= fin || *p != '"') return p;
    p++;
    while (p < fin) {
        if (*p == '\\') { p += 2; continue; }
        if (*p == '"') return p + 1;
        p++;
    }
    return fin;
}

static char *lua_decodificar(const char **pp, const char *fin) {
    const char *p = *pp;
    if (p >= fin || *p != '"') return NULL;
    p++;
    size_t cap = 256, n = 0;
    char *o = malloc(cap);
    if (!o) return NULL;
    while (p < fin && *p != '"') {
        if (n + 8 >= cap) { cap *= 2; o = realloc(o, cap); }
        if (*p == '\\') {
            p++;
            if (p >= fin) break;
            char c = *p++;
            if (c == 'n') o[n++] = '\n';
            else if (c == 'r') o[n++] = '\r';
            else if (c == 't') o[n++] = '\t';
            else if (c == '\n') o[n++] = '\n';
            else if (c == '\r') { if (p < fin && *p == '\n') p++; o[n++] = '\n'; }
            else if (c >= '0' && c <= '9') {
                int val = c - '0', k = 1;
                while (p < fin && k < 3 && *p >= '0' && *p <= '9') { val = val * 10 + (*p++ - '0'); k++; }
                o[n++] = (char)val;
            } else o[n++] = c;
        } else o[n++] = *p++;
    }
    if (p < fin && *p == '"') p++;
    o[n] = 0;
    *pp = p;
    return o;
}

static const char *lua_fin_tabla(const char *p, const char *fin) {
    if (p >= fin || *p != '{') return p;
    int depth = 0;
    while (p < fin) {
        if (*p == '"') { p = lua_fin_cadena(p, fin); continue; }
        if (*p == '{') depth++;
        else if (*p == '}') { depth--; p++; if (!depth) return p; }
        p++;
    }
    return fin;
}

static const char *lua_saltar_valor(const char *p, const char *fin) {
    p = lua_ws(p, fin);
    if (p >= fin) return fin;
    if (*p == '"') return lua_fin_cadena(p, fin);
    if (*p == '{') return lua_fin_tabla(p, fin);
    while (p < fin && *p != ',' && *p != '}' && *p != '\n' && *p != '\r') p++;
    return p;
}

/* busca ["clave"] = "..." dentro de un rango y devuelve el texto decodificado (malloc) */
static char *lua_campo_str(const char *ini, const char *fin, const char *clave) {
    char pat[64];
    snprintf(pat, sizeof pat, "[\"%s\"]", clave);
    size_t lp = strlen(pat);
    for (const char *q = ini; q + lp <= fin; q++) {
        if (memcmp(q, pat, lp)) continue;
        const char *v = lua_ws(q + lp, fin);
        if (v >= fin || *v != '=') continue;
        v = lua_ws(v + 1, fin);
        if (v < fin && *v == '"') return lua_decodificar(&v, fin);
        return NULL;
    }
    return NULL;
}

static int lua_campo_int(const char *ini, const char *fin, const char *clave) {
    char pat[64];
    snprintf(pat, sizeof pat, "[\"%s\"]", clave);
    size_t lp = strlen(pat);
    for (const char *q = ini; q + lp <= fin; q++) {
        if (memcmp(q, pat, lp)) continue;
        const char *v = lua_ws(q + lp, fin);
        if (v >= fin || *v != '=') continue;
        v = lua_ws(v + 1, fin);
        if (v < fin && (*v == '-' || (*v >= '0' && *v <= '9'))) return (int)strtol(v, NULL, 10);
        return 0;
    }
    return 0;
}

static void dev_liberar_dia(DevDia *d) {
    for (int i = 0; i < d->n_sec; i++) free(d->sec[i].html);
    memset(d, 0, sizeof *d);
}

static int dev_leer_dia(const char *ruta, DevDia *d) {
    memset(d, 0, sizeof *d);
    char *txt = leer_texto(ruta);
    if (!txt) return 0;
    const char *fin = txt + strlen(txt);
    const char *p = strchr(txt, '{');
    if (!p) { free(txt); return 0; }
    p++;
    while (p < fin) {
        p = lua_ws(p, fin);
        if (p >= fin) break;
        if (*p == ',') { p++; continue; }
        if (*p == '}') break;
        char clave[64] = "";
        if (*p == '[') {
            p++;
            p = lua_ws(p, fin);
            if (p < fin && *p == '"') {
                char *k = lua_decodificar(&p, fin);
                if (k) { snprintf(clave, sizeof clave, "%s", k); free(k); }
            } else {
                while (p < fin && *p != ']') p++;
            }
            p = lua_ws(p, fin);
            if (p < fin && *p == ']') p++;
        } else {
            const char *q = p;
            while (q < fin && ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '_')) q++;
            size_t l = (size_t)(q - p);
            if (l >= sizeof clave) l = sizeof clave - 1;
            memcpy(clave, p, l);
            clave[l] = 0;
            p = q;
        }
        p = lua_ws(p, fin);
        if (p >= fin || *p != '=') break;
        p++;
        p = lua_ws(p, fin);
        if (!strcmp(clave, "titulo")) {
            if (p < fin && *p == '"') { char *v = lua_decodificar(&p, fin); snprintf(d->titulo, sizeof d->titulo, "%s", v ? v : ""); free(v); }
            else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "fuente")) {
            if (p < fin && *p == '"') { char *v = lua_decodificar(&p, fin); snprintf(d->fuente, sizeof d->fuente, "%s", v ? v : ""); free(v); }
            else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "clave")) {
            if (p < fin && *p == '"') { char *v = lua_decodificar(&p, fin); snprintf(d->clave, sizeof d->clave, "%s", v ? v : ""); free(v); }
            else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "enlace")) {
            if (p < fin && *p == '"') { char *v = lua_decodificar(&p, fin); snprintf(d->enlace, sizeof d->enlace, "%s", v ? v : ""); free(v); }
            else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "etiqueta_lecturas")) {
            if (p < fin && *p == '"') { char *v = lua_decodificar(&p, fin); snprintf(d->etiqueta_lecturas, sizeof d->etiqueta_lecturas, "%s", v ? v : ""); free(v); }
            else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "fecha")) {
            if (p < fin && *p == '{') {
                const char *e = lua_fin_tabla(p, fin);
                const char *ifin = e > p + 1 ? e - 1 : p + 1;
                d->dia = lua_campo_int(p + 1, ifin, "dia");
                d->mes = lua_campo_int(p + 1, ifin, "mes");
                d->anio = lua_campo_int(p + 1, ifin, "anio");
                char *v = lua_campo_str(p + 1, ifin, "semana");
                if (v) { snprintf(d->semana, sizeof d->semana, "%s", v); free(v); }
                p = e;
            } else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "secciones")) {
            if (p < fin && *p == '{') {
                const char *e = lua_fin_tabla(p, fin);
                const char *ifin = e > p + 1 ? e - 1 : p + 1;
                const char *q = p + 1;
                while (q < ifin) {
                    const char *ll = memchr(q, '{', (size_t)(ifin - q));
                    if (!ll) break;
                    const char *el = lua_fin_tabla(ll, fin);
                    const char *il = ll + 1, *ifl = el > ll + 1 ? el - 1 : ll + 1;
                    if (d->n_sec < 32) {
                        DevSeccion *s = &d->sec[d->n_sec];
                        memset(s, 0, sizeof *s);
                        char *v;
                        if ((v = lua_campo_str(il, ifl, "titulo"))) { snprintf(s->titulo, sizeof s->titulo, "%s", v); free(v); }
                        if ((v = lua_campo_str(il, ifl, "tipo"))) { snprintf(s->tipo, sizeof s->tipo, "%s", v); free(v); }
                        s->html = lua_campo_str(il, ifl, "html");
                        if (s->html || s->titulo[0]) d->n_sec++;
                    }
                    q = el > q ? el : q + 1;
                }
                p = e;
            } else p = lua_saltar_valor(p, fin);
        } else if (!strcmp(clave, "lecturas")) {
            if (p < fin && *p == '{') {
                const char *e = lua_fin_tabla(p, fin);
                const char *ifin = e > p + 1 ? e - 1 : p + 1;
                const char *q = p + 1;
                while (q < ifin) {
                    const char *ll = memchr(q, '{', (size_t)(ifin - q));
                    if (!ll) break;
                    const char *el = lua_fin_tabla(ll, fin);
                    const char *il = ll + 1, *ifl = el > ll + 1 ? el - 1 : ll + 1;
                    if (d->n_lec < 40) {
                        DevLectura *lc = &d->lec[d->n_lec];
                        memset(lc, 0, sizeof *lc);
                        char *v;
                        if ((v = lua_campo_str(il, ifl, "texto"))) { snprintf(lc->texto, sizeof lc->texto, "%s", v); free(v); }
                        lc->libro = lua_campo_int(il, ifl, "libro");
                        lc->cap = lua_campo_int(il, ifl, "cap");
                        if (lc->texto[0] || lc->libro) d->n_lec++;
                    }
                    q = el > q ? el : q + 1;
                }
                p = e;
            } else p = lua_saltar_valor(p, fin);
        } else {
            p = lua_saltar_valor(p, fin);
        }
    }
    free(txt);
    return d->titulo[0] || d->n_sec > 0;
}

static void hoy_clave(char *b, size_t n) {
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    snprintf(b, n, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

static void dev_scan(void) {
    n_fuentes = 0;
    DIR *d = opendir(dev_dir());
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && n_fuentes < 16) {
        if (e->d_name[0] == '.') continue;
        char carpeta[512];
        snprintf(carpeta, sizeof carpeta, "%s/%s", dev_dir(), e->d_name);
        struct stat st;
        if (stat(carpeta, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        DevFuente *f = &dev_fuentes[n_fuentes];
        memset(f, 0, sizeof *f);
        snprintf(f->dir, sizeof f->dir, "%s", e->d_name);
        DIR *dd = opendir(carpeta);
        if (!dd) continue;
        struct dirent *fe;
        while ((fe = readdir(dd))) {
            const char *n = fe->d_name;
            if (strlen(n) != 14 || strcmp(n + 10, ".lua")) continue;
            int ok = 1;
            for (int i = 0; i < 10; i++) {
                if (i == 4 || i == 7) { if (n[i] != '-') ok = 0; }
                else if (n[i] < '0' || n[i] > '9') ok = 0;
            }
            if (!ok) continue;
            if (f->n_dias < 60) snprintf(f->dias[f->n_dias++], 16, "%.10s", n);
        }
        closedir(dd);
        for (int i = 0; i < f->n_dias; i++)
            for (int j = i + 1; j < f->n_dias; j++)
                if (strcmp(f->dias[i], f->dias[j]) < 0) {
                    char t[16];
                    memcpy(t, f->dias[i], 16);
                    memcpy(f->dias[i], f->dias[j], 16);
                    memcpy(f->dias[j], t, 16);
                }
        if (f->n_dias) {
            char ruta[600];
            snprintf(ruta, sizeof ruta, "%s/%s/%.10s.lua", dev_dir(), f->dir, f->dias[0]);
            char *txt = leer_texto(ruta);
            if (txt) {
                const char *v = strstr(txt, "[\"fuente\"]");
                if (v) {
                    v = lua_ws(v + 10, txt + strlen(txt));
                    if (v < txt + strlen(txt) && *v == '=') {
                        v = lua_ws(v + 1, txt + strlen(txt));
                        if (v < txt + strlen(txt) && *v == '"') {
                            char *s = lua_decodificar(&v, txt + strlen(txt));
                            if (s && *s) snprintf(f->nombre, sizeof f->nombre, "%s", s);
                            free(s);
                        }
                    }
                }
                free(txt);
            }
        }
        if (!f->nombre[0]) snprintf(f->nombre, sizeof f->nombre, "%s", f->dir);
        n_fuentes++;
    }
    closedir(d);
}

static const char *MESES[] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto",
                              "septiembre", "octubre", "noviembre", "diciembre"};
static const char *MESES_CORTOS[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep",
                                      "oct", "nov", "dic"};

static void dev_mostrar_dia(const char *clave) {
    if (dev_i < 0 || dev_i >= n_fuentes) return;
    DevFuente *f = &dev_fuentes[dev_i];
    char ruta[600];
    snprintf(ruta, sizeof ruta, "%s/%s/%s.lua", dev_dir(), f->dir, clave);
    DevDia d;
    if (!dev_leer_dia(ruta, &d)) { avisar("No se pudo leer el devocional"); return; }
    snprintf(dev_clave, sizeof dev_clave, "%s", clave);
    dev_modo = 1;
    char tit[64];
    if (d.dia > 0 && d.mes >= 1 && d.mes <= 12) {
        char sem[8] = "";
        if (d.semana[0]) snprintf(sem, sizeof sem, "%.3s ", d.semana);
        snprintf(tit, sizeof tit, "%s%d %s", sem, d.dia, MESES_CORTOS[d.mes - 1]);
    } else snprintf(tit, sizeof tit, "%s", clave);
    poner_nombre(&dev, tit);
    if (dev_lp.vista) lv_obj_add_flag(dev_lp.vista, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(bt_obj(dev.vista), LV_OBJ_FLAG_HIDDEN);

    Txt h = {0};
    txt_add(&h, "<h2>");
    txt_esc(&h, d.titulo[0] ? d.titulo : clave);
    txt_add(&h, "</h2>");
    if (d.dia > 0 && d.mes >= 1 && d.mes <= 12) {
        char b[160];
        if (d.semana[0]) snprintf(b, sizeof b, "%s %d de %s de %d", d.semana, d.dia, MESES[d.mes - 1], d.anio);
        else snprintf(b, sizeof b, "%d de %s de %d", d.dia, MESES[d.mes - 1], d.anio);
        txt_add(&h, "<p><i>");
        txt_esc(&h, b);
        txt_add(&h, "</i></p>");
    }
    if (d.n_lec > 0) {
        txt_add(&h, "<p><b>");
        txt_esc(&h, d.etiqueta_lecturas[0] ? d.etiqueta_lecturas : "Lecturas");
        txt_add(&h, ":</b> ");
        for (int i = 0; i < d.n_lec; i++) {
            DevLectura *lc = &d.lec[i];
            if (i) txt_add(&h, " · ");
            if (lc->libro >= 1 && lc->libro <= 66 && lc->cap >= 1) {
                char b[64];
                snprintf(b, sizeof b, "<a href=\"verso://capitulo-%d-%d\">", lc->libro, lc->cap);
                txt_add(&h, b);
                txt_esc(&h, lc->texto[0] ? lc->texto : "Lectura");
                txt_add(&h, "</a>");
            } else {
                txt_esc(&h, lc->texto);
            }
        }
        txt_add(&h, "</p>");
    }
    for (int i = 0; i < d.n_sec; i++) {
        DevSeccion *s = &d.sec[i];
        if (dev_ocultar_lecturas && strcmp(s->tipo, "devocional") != 0) continue;
        int unico = d.n_sec == 1 && !strcmp(s->tipo, "devocional") &&
                    (!s->titulo[0] || !strcmp(s->titulo, "Devocional") || !strcmp(s->titulo, d.titulo));
        if (!unico) {
            txt_add(&h, "<h3><i>");
            txt_add(&h, strcmp(s->tipo, "devocional") == 0 ? "Devocional:" : "Lectura:");
            txt_add(&h, "</i> ");
            txt_esc(&h, s->titulo);
            txt_add(&h, "</h3>");
        }
        if (s->html) txt_add(&h, s->html);
    }
    if (d.n_sec == 0) txt_add(&h, "<p><i>El texto de este día no está descargado.</i></p>");
    dev_modo = 1;
    mostrar_html(&dev, "", h.s);
    free(h.s);
    dev_liberar_dia(&d);
}

static void wifi_leer(int *encendido, char *estado, size_t n);

/* Deja el Wi-Fi listo para bajar: si está apagado lo enciende y espera a que conecte. */
static int dev_preparar_wifi(void) {
    int en = -1;
    char estado[32] = "";
    wifi_leer(&en, estado, sizeof estado);
    if (en == 0) {
        system("lipc-set-prop com.lab126.wifid enable 1 >/dev/null 2>&1");
        for (int i = 0; i < 30; i++) {          /* hasta ~15 s */
            struct timespec ts = {0, 500000000L};
            nanosleep(&ts, NULL);
            wifi_leer(&en, estado, sizeof estado);
            if (!strcmp(estado, "CONNECTED")) break;
        }
    }
    return !strcmp(estado, "CONNECTED");
}

/* Descarga (o vuelve a descargar) un día con bsh-devdescargar.lua: usa el LuaJIT y los módulos
   de KOReader y el código de BSH táctil. Devuelve 1 si ok (título en tit), o 0 y el error. */
static int dev_descargar(const char *carpeta, const char *clave, int forzar,
                         char *tit, size_t tn, char *err, size_t en) {
    char cmd[1024];
    if (tit && tn) tit[0] = 0;
    if (err && en) err[0] = 0;
    if (!dev_preparar_wifi()) {
        if (err && en) snprintf(err, en, "sin Wi-Fi");
        return 0;
    }
    snprintf(cmd, sizeof cmd,
             "cd /mnt/us/lvglprueba 2>/dev/null; /mnt/us/koreader/luajit bsh-devdescargar.lua '%s' '%s' %d 2>&1 | tail -n 1",
             carpeta, clave && clave[0] ? clave : "-", forzar ? 1 : 0);
    FILE *p = popen(cmd, "r");
    if (!p) {
        if (err && en) snprintf(err, en, "no se pudo lanzar la descarga");
        return 0;
    }
    char lin[700] = "";
    int ok = 0;
    if (fgets(lin, sizeof lin, p)) {
        size_t l = strlen(lin);
        while (l && (lin[l - 1] == '\n' || lin[l - 1] == '\r')) lin[--l] = 0;
        if (!strncmp(lin, "OK\t", 3)) {
            char *c1 = strchr(lin + 3, '\t');
            if (c1) *c1++ = 0;
            char *c2 = c1 ? strchr(c1, '\t') : NULL;
            if (c2) *c2 = 0;
            if (tit && tn) snprintf(tit, tn, "%s", c1 ? c1 : "");
            ok = 1;
        } else if (!strncmp(lin, "ERR\t", 4)) {
            if (err && en) snprintf(err, en, "%s", lin + 4);
        } else if (err && en) {
            snprintf(err, en, "%s", lin[0] ? lin : "sin respuesta de la descarga");
        }
    } else if (err && en) {
        snprintf(err, en, "sin respuesta de la descarga");
    }
    pclose(p);
    return ok;
}

static void dev_fuente_tocada(lv_event_t *e) { dev_abrir_fuente((int)(intptr_t)lv_event_get_user_data(e)); }

static void dev_mostrar_lista(void) {
    dev_modo = 0;
    poner_titulo(&dev, "Devocional de hoy");
    lv_obj_add_flag(bt_obj(dev.vista), LV_OBJ_FLAG_HIDDEN);
    if (dev_lp.vista) lv_obj_remove_flag(dev_lp.vista, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clean(dev_lista);

    /* sección «Fuentes», como en BSH táctil */
    lv_obj_t *cab = texto(dev_lista, f_sec, "Fuentes");
    lv_obj_set_style_text_color(cab, lv_color_hex(0x555555), 0);
    lv_obj_set_style_pad_left(cab, U(40), 0);
    lv_obj_set_style_pad_top(cab, U(30), 0);
    lv_obj_set_style_pad_bottom(cab, U(10), 0);
    if (n_fuentes == 0) {
        lv_obj_t *av = texto(dev_lista, f_ui, "No hay fuentes de devocionales guardadas. Abre BSH táctil para añadir una fuente o descargar el devocional del día.");
        lv_obj_set_width(av, ancho - U(80));
        lv_label_set_long_mode(av, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_pad_left(av, U(40), 0);
        lv_obj_set_style_pad_top(av, U(20), 0);
        lista_pag_actualizar(&dev_lp);
        lista_pag_ir(&dev_lp, 0);
        return;
    }
    for (int i = 0; i < n_fuentes; i++) {
        lv_obj_t *f = caja(dev_lista);
        lv_obj_set_size(f, ancho, U(118));
        lv_obj_set_style_border_side(f, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(f, U(2), 0);
        lv_obj_set_style_border_color(f, NEGRO, 0);
        lv_obj_add_flag(f, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(f, dev_fuente_tocada, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        /* icono RSS delante, como en BSH táctil */
        lv_obj_t *ic = texto(f, f_ico, "\uf09e");
        lv_obj_set_width(ic, U(52));
        lv_obj_set_style_text_align(ic, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(ic, LV_ALIGN_LEFT_MID, U(38), 0);
        lv_obj_t *n = texto(f, f_ref, dev_fuentes[i].nombre);
        lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(n, ancho - U(190));
        lv_obj_align(n, LV_ALIGN_LEFT_MID, U(38) + U(52) + U(22), 0);
        lv_obj_t *ch = texto(f, f_ref, "›");
        lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -U(40), 0);
    }
    lv_obj_t *pista = texto(dev_lista, f_gr_b, "Toca una fuente para leer su devocional de hoy.\nLo descargado se puede leer sin conexión.");
    lv_obj_set_style_text_color(pista, lv_color_hex(0x555555), 0);
    lv_obj_set_width(pista, ancho - U(80));
    lv_label_set_long_mode(pista, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_pad_left(pista, U(40), 0);
    lv_obj_set_style_pad_top(pista, U(24), 0);
    lv_obj_set_style_text_line_space(pista, U(8), 0);
    lista_pag_actualizar(&dev_lp);
    lista_pag_ir(&dev_lp, 0);
}

static void dev_abrir_fuente(int i) {
    if (i < 0 || i >= n_fuentes) return;
    dev_i = i;
    char hoy[16];
    hoy_clave(hoy, sizeof hoy);
    DevFuente *f = &dev_fuentes[i];
    int hay = 0;
    for (int j = 0; j < f->n_dias; j++) if (!strcmp(f->dias[j], hoy)) { hay = 1; break; }
    if (hay) { dev_mostrar_dia(hoy); return; }
    /* El día de hoy no está guardado: se descarga (lo que hacía BSH táctil, ahora también aquí). */
    char carpeta[128], tit[300] = "", err[300] = "";
    snprintf(carpeta, sizeof carpeta, "%s", f->dir);
    avisar("Descargando el devocional de hoy…");
    lv_refr_now(NULL);
    int ok = dev_descargar(carpeta, hoy, 0, tit, sizeof tit, err, sizeof err);
    dev_scan();
    for (int j = 0; j < n_fuentes; j++) if (!strcmp(dev_fuentes[j].dir, carpeta)) { dev_i = j; break; }
    if (!ok) {
        fprintf(stderr, "devocional: no se pudo descargar el de %s: %s\n", hoy, err);
        avisar("No se pudo descargar el devocional de hoy");
        return;
    }
    fprintf(stderr, "devocional: %s descargado (%s)\n", hoy, tit);
    dev_mostrar_dia(hoy);
    avisar("Devocional de hoy descargado");
}

static void dev_dia_elegido(int i) {
    if (dev_i < 0 || dev_i >= n_fuentes) return;
    if (i < 0 || i >= dev_fuentes[dev_i].n_dias) return;
    dev_mostrar_dia(dev_fuentes[dev_i].dias[i]);
}

static void dev_nombre(lv_event_t *e) {
    (void)e;
    if (dev_modo != 1 || dev_i < 0 || dev_i >= n_fuentes) return;
    DevFuente *f = &dev_fuentes[dev_i];
    static char textos[60][128];
    const char *op[60];
    int n = f->n_dias < 60 ? f->n_dias : 60;
    for (int i = 0; i < n; i++) {
        snprintf(textos[i], sizeof textos[i], "%s%s", !strcmp(f->dias[i], dev_clave) ? "› " : "", f->dias[i]);
        op[i] = textos[i];
    }
    int marcada = -1;
    for (int i = 0; i < n; i++) if (!strcmp(f->dias[i], dev_clave)) marcada = i;
    tarjeta("Elegir día", op, n, marcada, dev_dia_elegido);
}

static void dev_atras(lv_event_t *e) {
    (void)e;
    if (dev_modo == 1) dev_mostrar_lista();
    else cerrar_pantalla(&dev);
}

static void dev_menu_elegido(int i) {
    if (dev_i < 0 || dev_i >= n_fuentes) return;
    DevFuente *f = &dev_fuentes[dev_i];
    int idx = -1;
    for (int j = 0; j < f->n_dias; j++) if (!strcmp(f->dias[j], dev_clave)) idx = j;
    if (i == 0) {
        if (idx >= 0 && idx + 1 < f->n_dias) dev_mostrar_dia(f->dias[idx + 1]);
    } else if (i == 1) {
        if (idx > 0) dev_mostrar_dia(f->dias[idx - 1]);
    } else if (i == 2) {
        /* «Volver a descargar este día»: baja otra vez ese día (no solo lo relee). */
        if (dev_clave[0] && dev_i >= 0 && dev_i < n_fuentes) {
            char carpeta[128], tit[300] = "", err[300] = "";
            snprintf(carpeta, sizeof carpeta, "%s", dev_fuentes[dev_i].dir);
            avisar("Descargando el devocional…");
            lv_refr_now(NULL);
            if (dev_descargar(carpeta, dev_clave, 1, tit, sizeof tit, err, sizeof err)) {
                fprintf(stderr, "devocional: %s descargado (%s)\n", dev_clave, tit);
                dev_scan();
                for (int j = 0; j < n_fuentes; j++) if (!strcmp(dev_fuentes[j].dir, carpeta)) { dev_i = j; break; }
                dev_mostrar_dia(dev_clave);
                avisar("Devocional descargado");
            } else {
                fprintf(stderr, "devocional: no se pudo descargar %s: %s\n", dev_clave, err);
                avisar("No se pudo descargar el devocional");
            }
        }
    } else if (i == 3) {
        dev_ocultar_lecturas = !dev_ocultar_lecturas;
        if (dev_clave[0]) dev_mostrar_dia(dev_clave);
    } else if (i == 4) {
        abrir_ajustes_lectura(1);     /* ficha de lectura, sección «Otros módulos» */
    }
}

static void dev_abrir_menu(lv_event_t *e) {
    (void)e;
    static char op3[64];
    snprintf(op3, sizeof op3, dev_ocultar_lecturas ? "Mostrar el texto de las lecturas" : "Ocultar el texto de las lecturas");
    const char *ops[5] = {"Día anterior", "Día siguiente", "Volver a descargar este día", op3,
                          "Ajustes de lectura..."};
    tarjeta("Devocional", ops, 5, -1, dev_menu_elegido);
}

void abrir_devocional(void) {
    dev_scan();
    cerrar_pantalla(&dev);
    dev_modo = 0;
    dev_i = -1;
    crear_pantalla(&dev, dev_atras, dev_nombre, dev_abrir_menu);
    /* título del módulo en la barra superior */
    lv_label_set_text(dev.nombre_lbl, "Devocional de hoy");
    lv_obj_t *ref = lv_obj_get_parent(dev.nombre_lbl);
    lv_obj_remove_event_cb(ref, dev_nombre);
    preparar_barra(&dev, 1);
    dev_lista = lista_pag_crear(&dev_lp, dev.raiz, 0, ALTO_BARRA, ancho, alto - ALTO_BARRA, U(4), U(10));
    lv_obj_set_flex_flow(dev_lista, LV_FLEX_FLOW_COLUMN);
    dev_mostrar_lista();
}

/* ------------------------------------------------------------------ */
/* Ajustes avanzados                                                  */
/* ------------------------------------------------------------------ */

static Pantalla conf;
static lv_obj_t *conf_lista;
static ListaPag conf_lp;
static int conf_vista;   /* 0 principal, 1 módulos, 2 red, 3 acerca de, 4 pantalla */
static void conf_mostrar(void);

/* ------------------------------------------------------------------ */
/* Opciones de pantalla (ficha)                                       */
/* ------------------------------------------------------------------ */

static int pant_leido = 0;
static int pant_contraste = 0;
static int pant_brillo = 2;
static int pant_atenuacion = 0;
static int pant_reposo = 4;
static int pant_reposo_img = 0;

static const char *PANT_CONTRASTES[] = { "Normal", "Medio", "Alto", "Máximo" };
static const int PANT_BRILLO_VAL[] = { 0, 6, 12, 18, 24 };
static const char *PANT_BRILLO_LBL[] = { "Apagada", "Baja", "Media", "Alta", "Máxima" };
static const int PANT_ATEN_VAL[] = { 0, 2, 4, 6, 8 };
static const int PANT_REPOSOS_MIN[] = { 5, 10, 15, 30, 0 };
static const char *PANT_REPOSOS_LBL[] = { "5 min", "10 min", "15 min", "30 min", "Nunca" };
static const char *PANT_REPOSO_IMG[] = { "Portada del libro", "Un texto", "Imagen de la carpeta de reposo" };

static void pant_leer(void) {
    if (pant_leido) return;
    pant_leido = 1;
    FILE *f = fopen("bsh_lvgl.pantalla", "r");
    if (!f) return;
    if (fscanf(f, "%d %d %d %d %d", &pant_contraste, &pant_brillo, &pant_atenuacion, &pant_reposo, &pant_reposo_img) == 5) {
        if (pant_contraste < 0 || pant_contraste > 3) pant_contraste = 0;
        if (pant_brillo < 0 || pant_brillo > 4) pant_brillo = 2;
        if (pant_atenuacion < 0 || pant_atenuacion > 4) pant_atenuacion = 0;
        if (pant_reposo < 0 || pant_reposo > 4) pant_reposo = 4;
        if (pant_reposo_img < 0 || pant_reposo_img > 2) pant_reposo_img = 0;
    }
    fclose(f);
}

static void pant_guardar(void) {
    FILE *f = fopen("bsh_lvgl.pantalla", "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d %d\n", pant_contraste, pant_brillo, pant_atenuacion, pant_reposo, pant_reposo_img);
    fclose(f);
}

static void pant_aplicar_brillo(void) {
    char com[96];
    snprintf(com, sizeof com, "lipc-set-prop com.lab126.powerd flIntensity %d >/dev/null 2>&1", PANT_BRILLO_VAL[pant_brillo]);
    system(com);
}

static void pant_aplicar_reposo(void) {
    if (pant_reposo == 4) system("lipc-set-prop com.lab126.powerd preventScreenSaver 1 >/dev/null 2>&1");
    else system("lipc-set-prop com.lab126.powerd preventScreenSaver 0 >/dev/null 2>&1");
}

static void pant_contraste_elegido(int i) {
    pant_contraste = i;
    pant_guardar();
    kp_limpiar();
    conf_mostrar();
}

static void pant_brillo_elegido(int i) {
    pant_brillo = i;
    pant_guardar();
    pant_aplicar_brillo();
    conf_mostrar();
}

static void pant_atenuacion_elegido(int i) {
    pant_atenuacion = i;
    pant_guardar();
    char com[96];
    snprintf(com, sizeof com, "lipc-set-prop com.lab126.powerd flMinIntensity %d >/dev/null 2>&1", PANT_ATEN_VAL[pant_atenuacion]);
    system(com);
    conf_mostrar();
}

static void pant_reposo_elegido(int i) {
    pant_reposo = i;
    pant_guardar();
    pant_aplicar_reposo();
    conf_mostrar();
}

static void pant_reposo_img_elegido(int i) {
    pant_reposo_img = i;
    pant_guardar();
    conf_mostrar();
}

static void wifi_leer(int *encendido, char *estado, size_t n) {
    *encendido = -1;
    estado[0] = 0;
    FILE *p = popen("lipc-get-prop com.lab126.wifid enable; lipc-get-prop com.lab126.wifid cmState", "r");
    if (p) {
        int en = -1;
        char st[32] = "";
        if (fscanf(p, "%d %31s", &en, st) >= 1) *encendido = en;
        if (st[0]) snprintf(estado, n, "%s", st);
        pclose(p);
    }
}

static void wifi_texto(int en, const char *estado, char *b, size_t n) {
    if (en == 0) snprintf(b, n, "Apagado");
    else if (en < 0) snprintf(b, n, "Desconocido");
    else if (!strcmp(estado, "CONNECTED")) snprintf(b, n, "Conectado");
    else if (estado[0]) snprintf(b, n, "%s", estado);
    else snprintf(b, n, "Encendido");
}

static int contar_archivos(const char *sub, const char *ext) {
    char dir[300];
    snprintf(dir, sizeof dir, "%s/%s", datos(), sub);
    DIR *d = opendir(dir);
    if (!d) return 0;
    size_t le = strlen(ext);
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l > le && !strcmp(e->d_name + l - le, ext)) n++;
    }
    closedir(d);
    return n;
}

static void conf_listar_archivos(Txt *h, const char *sub, const char *ext) {
    char dir[300];
    snprintf(dir, sizeof dir, "%s/%s", datos(), sub);
    DIR *d = opendir(dir);
    if (!d) {
        txt_add(h, "<p><i>No hay carpeta de módulos.</i></p>");
        return;
    }
    char nombres[80][96];
    int n = 0;
    size_t le = strlen(ext);
    struct dirent *e;
    while ((e = readdir(d)) && n < 80) {
        size_t l = strlen(e->d_name);
        if (l <= le || strcmp(e->d_name + l - le, ext)) continue;
        snprintf(nombres[n], sizeof nombres[n], "%.*s", (int)(l - le), e->d_name);
        n++;
    }
    closedir(d);
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (strcmp(nombres[i], nombres[j]) > 0) {
                char t[96];
                memcpy(t, nombres[i], sizeof t);
                memcpy(nombres[i], nombres[j], sizeof t);
                memcpy(nombres[j], t, sizeof t);
            }
    if (!n) txt_add(h, "<p><i>Ninguno.</i></p>");
    for (int i = 0; i < n; i++) {
        txt_add(h, "<p>");
        txt_esc(h, nombres[i]);
        txt_add(h, "</p>");
    }
}

static void red_ssid(char *b, size_t n) {
    b[0] = 0;
    FILE *p = popen("wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^ssid=//p' | head -1", "r");
    if (p) {
        if (fgets(b, (int)n, p)) b[strcspn(b, "\r\n")] = 0;
        pclose(p);
    }
}

static void red_ip(char *b, size_t n) {
    b[0] = 0;
    FILE *p = popen("ip -4 addr show wlan0 2>/dev/null | sed -n 's/.*inet \\([0-9.]*\\).*/\\1/p' | head -1", "r");
    if (p) {
        if (fgets(b, (int)n, p)) b[strcspn(b, "\r\n")] = 0;
        pclose(p);
    }
}

static void conf_cmd_cb(lv_event_t *e) { conf_comando((const char *)lv_event_get_user_data(e)); }

static void conf_seccion(const char *t) {
    lv_obj_t *l = texto(conf_lista, f_sec, t);
    lv_obj_set_style_text_color(l, lv_color_hex(0x555555), 0);
    lv_obj_set_style_pad_left(l, U(40), 0);
    lv_obj_set_style_pad_top(l, U(26), 0);
    lv_obj_set_style_pad_bottom(l, U(10), 0);
}

/* fila a todo el ancho: icono, texto, valor a la derecha (opcional) y flecha ›.
   Devuelve la etiqueta del valor (NULL si no hay) para poder cambiarla después. */
static lv_obj_t *conf_fila(const char *ico, const char *t, const char *valor, int flecha, const char *cmd) {
    lv_obj_t *v = NULL;
    lv_obj_t *f = caja(conf_lista);
    lv_obj_set_size(f, ancho, U(106));
    lv_obj_set_style_border_side(f, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(f, U(2), 0);
    lv_obj_set_style_border_color(f, NEGRO, 0);
    if (cmd) {
        lv_obj_add_flag(f, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(f, conf_cmd_cb, LV_EVENT_CLICKED, (void *)cmd);
    }
    /* el icono en una columna fija, como en el panel lateral */
    lv_obj_t *ic = texto(f, f_ico, ico);
    lv_obj_set_width(ic, U(52));
    lv_obj_set_style_text_align(ic, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, U(38), 0);
    int x = U(38) + U(52) + U(22);
    lv_obj_t *l = texto(f, f_ref, t);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(l, ancho - x - U(130));
    lv_obj_align(l, LV_ALIGN_LEFT_MID, x, 0);
    int xder = -U(40);
    if (flecha) {
        lv_obj_t *ch = texto(f, f_ref, "›");
        lv_obj_align(ch, LV_ALIGN_RIGHT_MID, xder, 0);
        xder -= U(34);
    }
    if (valor) {
        v = texto(f, f_ref, valor);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(v, U(360));
        lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(v, LV_ALIGN_RIGHT_MID, xder, 0);
    }
    return v;
}

/* ------------------------------------------------------------------ */
/* Comprobar actualizaciones (bsh-actualizar.sh, en segundo plano)     */
/* ------------------------------------------------------------------ */

#define ACT_SH "/mnt/us/lvglprueba/bsh-actualizar.sh"
#define ACT_RC "/var/tmp/bsh-act.rc"
#define ACT_LOG "/mnt/us/lvglprueba/actualizar.log"
/* 0 nada · 1 buscando · 2 hay una nueva · 3 instalando · 4 al día · 5 sin internet · 6 falló */
static int act_estado;
static char act_nueva[32];
static lv_obj_t *act_lbl;
static lv_timer_t *act_timer;

static const char *act_texto(void) {
    static char b[96];
    switch (act_estado) {
    case 1: return "Buscando…";
    case 2: snprintf(b, sizeof b, "Nueva %s", act_nueva); return b;
    case 3: return "Instalando…";
    case 4: return "Al día";
    case 5: return "Sin internet";
    case 6: return "No se pudo";
    default: return "";
    }
}

static void act_pintar(void) {
    if (act_lbl) lv_label_set_text(act_lbl, act_texto());
}

static void act_leer_nueva(void) {
    act_nueva[0] = 0;
    FILE *p = popen("sed -n 's/^  latest: *//p' " ACT_LOG " | tail -1", "r");
    if (p) {
        if (fgets(act_nueva, sizeof act_nueva, p)) act_nueva[strcspn(act_nueva, "\r\n")] = 0;
        pclose(p);
    }
    if (!act_nueva[0]) snprintf(act_nueva, sizeof act_nueva, "?");
}

static void act_vigilar(lv_timer_t *tm) {
    FILE *f = fopen(ACT_RC, "r");
    if (!f) return;               /* todavía corre */
    int rc = -1;
    if (fscanf(f, "%d", &rc) != 1) rc = -1;
    fclose(f);
    unlink(ACT_RC);
    lv_timer_delete(tm);
    act_timer = NULL;
    if (act_estado == 1) {
        act_estado = rc == 11 ? 2 : rc == 10 ? 4 : rc == 20 ? 5 : 6;
        if (rc == 11) act_leer_nueva();
    } else if (rc == 0) {
        act_estado = 0;
        bsh_reiniciar();          /* el binario nuevo ya está en su sitio */
        return;
    } else {
        act_estado = rc == 20 ? 5 : 6;
    }
    act_pintar();
    if (act_estado == 2) avisar("Hay una versión nueva: toca otra vez para instalarla");
    else if (act_estado == 4) avisar("Ya tienes la última versión");
    else if (act_estado == 5) avisar("Sin internet: enciende el Wi-Fi");
    else if (act_estado == 6) avisar("No se pudo comprobar la actualización");
}

static void act_correr(const char *opcion) {
    char com[320];
    unlink(ACT_RC);
    snprintf(com, sizeof com,
             "(sh " ACT_SH " %s >/dev/null 2>&1; echo $? >" ACT_RC ".tmp; mv " ACT_RC ".tmp " ACT_RC
             ") </dev/null >/dev/null 2>&1 &", opcion);
    if (system(com) != 0) { act_estado = 6; act_pintar(); return; }
    act_timer = lv_timer_create(act_vigilar, 700, NULL);
}

static void conf_actualizar(void) {
    if (act_estado == 1 || act_estado == 3) return;   /* ya corre */
    if (access(ACT_SH, R_OK) != 0) {
        avisar("Falta el archivo bsh-actualizar.sh");
        return;
    }
    if (act_estado == 2) {
        act_estado = 3;
        act_correr("");
    } else {
        int en = -1;
        char estado[32];
        wifi_leer(&en, estado, sizeof estado);
        if (en == 0) system("lipc-set-prop com.lab126.wifid enable 1 >/dev/null 2>&1");
        act_estado = 1;
        act_correr("--check");
    }
    act_pintar();
}

static void act_olvidar(lv_event_t *e) { (void)e; act_lbl = NULL; }

/* Fila centrada con un logotipo a la izquierda y su texto (para «Acerca de»). Va en conf_lista. */
static lv_obj_t *fila_con_logo(const lv_image_dsc_t *ic, const char *t, const lv_font_t *f) {
    lv_obj_t *fila = caja(conf_lista);
    lv_obj_set_size(fila, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fila, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fila, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fila, U(18), 0);
    imagen(fila, ic, NEGRO);
    texto(fila, f, t);
    return fila;
}

static void conf_nativa(const char *resumen) {
    lv_obj_clean(conf_lista);
    lv_obj_set_height(conf_lista, LV_SIZE_CONTENT);   /* «Acerca de» la pone a pantalla completa */
    lv_obj_set_style_pad_all(conf_lista, 0, 0);
    lv_obj_set_style_pad_row(conf_lista, 0, 0);
    if (conf_vista == 0) {
        lv_obj_set_flex_flow(conf_lista, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(conf_lista, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        char ssid[96];
        red_ssid(ssid, sizeof ssid);
        conf_seccion("Módulos");
        conf_fila("\uf1c0", "Administrar módulos", NULL, 1, "modulos");
        conf_seccion("Red");
        conf_fila("\uf1eb", "Opciones de red", ssid, 1, "red");
        conf_seccion("Pantalla");
        conf_fila("\uf108", "Opciones de pantalla", NULL, 1, "pantalla");
        conf_seccion("Aplicación");
        act_lbl = conf_fila("\uf019", "Comprobar actualizaciones", act_texto(), 0, "actualizar");
        if (act_lbl) lv_obj_add_event_cb(act_lbl, act_olvidar, LV_EVENT_DELETE, NULL);
        conf_fila("\uf021", "Reiniciar", NULL, 0, "reiniciar");
        conf_fila("\uf05a", "Acerca de", NULL, 1, "acerca");
        conf_fila("\uf011", "Salir", NULL, 0, "salir");
    } else if (conf_vista == 2) {
        lv_obj_set_flex_flow(conf_lista, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(conf_lista, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        int en = -1;
        char estado[32], ssid[96], ip[64];
        wifi_leer(&en, estado, sizeof estado);
        red_ssid(ssid, sizeof ssid);
        red_ip(ip, sizeof ip);
        conf_seccion("Wi-Fi");
        conf_fila("\uf1eb", en == 1 ? "Apagar el Wi-Fi" : "Encender el Wi-Fi", ssid, 0, "wifi");
        lv_obj_t *pista = texto(conf_lista, f_gr_b, "El Wi-Fi gasta batería: apágalo cuando no lo uses.");
        lv_obj_set_width(pista, ancho - U(80));
        lv_label_set_long_mode(pista, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_color(pista, lv_color_hex(0x555555), 0);
        lv_obj_set_style_pad_left(pista, U(40), 0);
        lv_obj_set_style_pad_top(pista, U(24), 0);
        lv_obj_set_style_pad_bottom(pista, U(20), 0);
        conf_fila("\uf05a", "Información de la red", NULL, 0, NULL);
        lv_obj_t *card = caja(conf_lista);
        lv_obj_set_size(card, ancho - U(160), U(184));
        lv_obj_set_style_border_width(card, U(3), 0);
        lv_obj_set_style_border_color(card, NEGRO, 0);
        lv_obj_set_style_radius(card, U(14), 0);
        lv_obj_set_style_pad_left(card, U(56), 0);
        lv_obj_set_style_pad_top(card, U(20), 0);
        lv_obj_set_style_margin_top(card, U(24), 0);
        lv_obj_set_style_margin_left(card, U(80), 0);
        lv_obj_set_style_pad_row(card, U(8), 0);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        char b[128];
        snprintf(b, sizeof b, "Wi-Fi: %s", en == 1 ? "encendido" : (en == 0 ? "apagado" : "desconocido"));
        texto(card, f_gr, b);
        snprintf(b, sizeof b, "Red: %s", ssid[0] ? ssid : (en == 1 ? "(sin conexión)" : "—"));
        texto(card, f_gr, b);
        snprintf(b, sizeof b, "Dirección IP: %s", ip[0] ? ip : "—");
        texto(card, f_gr, b);
    } else if (conf_vista == 4) {
        lv_obj_set_flex_flow(conf_lista, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(conf_lista, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        pant_leer();
        conf_seccion("Texto");
        char pv[96];
        snprintf(pv, sizeof pv, "%s", PANT_CONTRASTES[pant_contraste]);
        conf_fila("\uf042", "Contraste", pv, 1, "pant_contraste");
        conf_seccion("Iluminación");
        snprintf(pv, sizeof pv, "%s", PANT_BRILLO_LBL[pant_brillo]);
        conf_fila("\uf185", "Brillo de la luz frontal", pv, 1, "pant_brillo");
        snprintf(pv, sizeof pv, "%d", PANT_ATEN_VAL[pant_atenuacion]);
        conf_fila("\uf185", "Atenuación (intensidad mínima)", pv, 1, "pant_atenuacion");
        conf_seccion("Reposo");
        snprintf(pv, sizeof pv, "%s", PANT_REPOSOS_LBL[pant_reposo]);
        conf_fila("\uf017", "Tiempo para activar el reposo", pv, 1, "pant_reposo");
        snprintf(pv, sizeof pv, "%s", PANT_REPOSO_IMG[pant_reposo_img]);
        conf_fila("\uf108", "Personalizar pantalla de reposo", pv, 1, "pant_reposo_img");
    } else {
        /* «Acerca de»: letra más grande, logo de BSH centrado y créditos con sus logotipos */
        static const lv_font_t *a_tit, *a_sub, *a_txt, *a_peq;
        if (!a_txt) {
            a_tit = fuente_sans(57, 1);
            a_sub = fuente_sans(35, 0);
            a_txt = fuente_sans(33, 0);
            a_peq = fuente_sans(29, 0);
            if (!a_tit) a_tit = f_tit_s;
            if (!a_sub) a_sub = f_ui;
            if (!a_txt) a_txt = f_ui;
            if (!a_peq) a_peq = f_sec;
        }
        lv_obj_set_flex_flow(conf_lista, LV_FLEX_FLOW_COLUMN);
        /* centrado horizontal y vertical: el contenido ocupa toda el área bajo la barra */
        lv_obj_set_height(conf_lista, LV_PCT(100));
        lv_obj_set_flex_align(conf_lista, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_bottom(conf_lista, U(34), 0);

        /* el logo de BSH, centrado y grande */
        lv_obj_t *logo = imagen(conf_lista, &ic_logo_med, NEGRO);
        lv_obj_set_style_margin_bottom(logo, U(6), 0);
        texto(conf_lista, a_tit, "Bible Study Hub");
        lv_obj_t *ver = texto(conf_lista, a_sub, "Versión " BSH_VERSION " alfa");
        lv_obj_set_style_margin_top(ver, U(2), 0);
        lv_obj_t *lema = texto(conf_lista, a_txt,
                               "Estudio bíblico sin conexión para Kindle.\nHecho en C con LVGL, sin KOReader.");
        lv_obj_set_width(lema, U(960));
        lv_label_set_long_mode(lema, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(lema, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_line_space(lema, U(8), 0);
        lv_obj_set_style_margin_top(lema, U(16), 0);

        /* GitHub: su logotipo delante del enlace */
        lv_obj_t *gh = fila_con_logo(&ic_github, "github.com/Lmart89/Bible-Study-Hub", a_txt);
        lv_obj_set_style_margin_top(gh, U(22), 0);

        /* créditos a Zig Team, con su logotipo */
        lv_obj_t *z = fila_con_logo(&ic_zig, "Hecho con Zig · gracias al Zig Team", a_txt);
        lv_obj_set_style_margin_top(z, U(20), 0);
        lv_obj_t *zl = texto(conf_lista, a_peq, "ziglang.org · logotipo CC BY-SA 4.0");
        lv_obj_set_style_margin_top(zl, U(4), 0);

        /* separador y detalles técnicos */
        lv_obj_t *sep = caja(conf_lista);
        lv_obj_set_size(sep, U(700), U(3));
        lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(sep, NEGRO, 0);
        lv_obj_set_style_margin_top(sep, U(24), 0);
        lv_obj_set_style_margin_bottom(sep, U(16), 0);

        char b[256];
        snprintf(b, sizeof b, "Módulos: %s", resumen);
        texto(conf_lista, a_peq, b);
        texto(conf_lista, a_peq, "Carpeta de módulos: " DATOS);
        texto(conf_lista, a_peq, "Formato de módulos: 1");
        snprintf(b, sizeof b, "SQLite: %s", sqlite3_libversion());
        texto(conf_lista, a_peq, b);
        snprintf(b, sizeof b, "LVGL: %d.%d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
        texto(conf_lista, a_peq, b);
        lv_obj_t *k = texto(conf_lista, a_txt, "Apoya el proyecto en ko-fi.com/lmart89");
        lv_obj_set_style_margin_top(k, U(20), 0);
    }
    lista_pag_actualizar(&conf_lp);
    lista_pag_ir(&conf_lp, 0);
}

static void conf_mostrar(void) {
    Txt h = {0};
    if (n_coms < 0) n_coms = listar("comentarios", ".ebc", coms, 40);
    if (n_dics < 0) n_dics = listar("diccionarios", ".ebd", dics, 60);
    int n_bib = contar_archivos("biblias", ".ebb");
    char resumen[256];
    snprintf(resumen, sizeof resumen, "%d %s · %d %s · %d %s", n_bib, n_bib == 1 ? "Biblia" : "Biblias",
             n_coms, n_coms == 1 ? "comentario" : "comentarios",
             n_dics, n_dics == 1 ? "diccionario" : "diccionarios");
    if (conf_vista == 0 || conf_vista == 2 || conf_vista == 3 || conf_vista == 4) {
        poner_titulo(&conf, conf_vista == 0 ? "Ajustes avanzados" : (conf_vista == 2 ? "Opciones de red" : (conf_vista == 4 ? "Opciones de pantalla" : "Acerca de")));
        lv_obj_add_flag(bt_obj(conf.vista), LV_OBJ_FLAG_HIDDEN);
        if (conf_lp.vista) lv_obj_remove_flag(conf_lp.vista, LV_OBJ_FLAG_HIDDEN);
        conf_nativa(resumen);
        return;
    } else if (conf_vista == 1) {
        if (conf_lp.vista) lv_obj_add_flag(conf_lp.vista, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(bt_obj(conf.vista), LV_OBJ_FLAG_HIDDEN);
        poner_titulo(&conf, "Administrar módulos");
        txt_add(&h, "<h2>Administrar módulos</h2>");
        txt_add(&h, "<p><i>");
        txt_esc(&h, resumen);
        txt_add(&h, "</i></p>");
        txt_add(&h, "<h3>Biblias</h3>");
        conf_listar_archivos(&h, "biblias", ".ebb");
        txt_add(&h, "<h3>Comentarios</h3>");
        if (n_coms == 0) txt_add(&h, "<p><i>Ninguno.</i></p>");
        for (int i = 0; i < n_coms; i++) {
            txt_add(&h, "<p>");
            txt_esc(&h, coms[i].nombre);
            txt_add(&h, "</p>");
        }
        txt_add(&h, "<h3>Diccionarios</h3>");
        if (n_dics == 0) txt_add(&h, "<p><i>Ninguno.</i></p>");
        for (int i = 0; i < n_dics; i++) {
            txt_add(&h, "<p>");
            txt_esc(&h, dics[i].nombre);
            txt_add(&h, "</p>");
        }
        txt_add(&h, "<p><i>Carpeta de módulos: " DATOS "</i></p>");
    } else if (conf_vista == 2) {
        poner_titulo(&conf, "Opciones de red");
        int en = -1;
        char estado[32], wt[64];
        wifi_leer(&en, estado, sizeof estado);
        wifi_texto(en, estado, wt, sizeof wt);
        txt_add(&h, "<h2>Opciones de red</h2>");
        txt_add(&h, "<p>Wi-Fi: <b>");
        txt_esc(&h, wt);
        txt_add(&h, "</b></p>");
        txt_add(&h, en == 1 ? "<p><a href=\"conf://wifi\">Apagar el Wi-Fi</a></p>"
                            : "<p><a href=\"conf://wifi\">Encender el Wi-Fi</a></p>");
        txt_add(&h, "<p><i>El Wi-Fi gasta batería: apágalo cuando no lo uses.</i></p>");
        char ssid[96], ip[64];
        red_ssid(ssid, sizeof ssid);
        red_ip(ip, sizeof ip);
        txt_add(&h, "<h3>Información de la red</h3>");
        txt_add(&h, "<p>Wi-Fi: <b>");
        txt_esc(&h, en == 1 ? "encendido" : (en == 0 ? "apagado" : "desconocido"));
        txt_add(&h, "</b></p><p>Red: <b>");
        txt_esc(&h, ssid[0] ? ssid : (en == 1 ? "(sin conexión)" : "—"));
        txt_add(&h, "</b></p><p>Dirección IP: <b>");
        txt_esc(&h, ip[0] ? ip : "—");
        txt_add(&h, "</b></p>");
    } else {
        poner_titulo(&conf, "Acerca de");
        txt_add(&h, "<h2>Bible Study Hub</h2>");
        txt_add(&h, "<p>BSH-LVGL · Versión " BSH_VERSION " alfa</p>");
        txt_add(&h, "<p><i>Estudio bíblico sin conexión para Kindle. Hecho en C con LVGL, sin KOReader.</i></p>");
        txt_add(&h, "<p>github.com/Lmart89/Bible-Study-Hub</p>");
        txt_add(&h, "<p>Módulos: ");
        txt_esc(&h, resumen);
        txt_add(&h, "<br/>Carpeta de módulos: " DATOS "<br/>Formato de módulos: 1</p>");
        char lv[128];
        snprintf(lv, sizeof lv, "<p>SQLite: %s<br/>LVGL: %d.%d.%d</p>", sqlite3_libversion(), LVGL_VERSION_MAJOR,
                 LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
        txt_add(&h, lv);
        txt_add(&h, "<p>Hecho con Zig · <i>ziglang.org</i></p>");
        txt_add(&h, "<p>Apoya el proyecto en <i>ko-fi.com/lmart89</i></p>");
    }
    mostrar_html(&conf, "", h.s);
    free(h.s);
}

static void conf_comando(const char *cmd) {
    if (!strcmp(cmd, "modulos")) { conf_vista = 1; conf_mostrar(); }
    else if (!strcmp(cmd, "red")) { conf_vista = 2; conf_mostrar(); }
    else if (!strcmp(cmd, "acerca")) { conf_vista = 3; conf_mostrar(); }
    else if (!strcmp(cmd, "pantalla")) { conf_vista = 4; conf_mostrar(); }
    else if (!strcmp(cmd, "inicio")) { conf_vista = 0; conf_mostrar(); }
    else if (!strcmp(cmd, "pant_contraste")) {
        static char textos[4][32];
        const char *op[4];
        for (int i = 0; i < 4; i++) { snprintf(textos[i], sizeof textos[i], "%s", PANT_CONTRASTES[i]); op[i] = textos[i]; }
        pant_leer();
        tarjeta("Contraste", op, 4, pant_contraste, pant_contraste_elegido);
    } else if (!strcmp(cmd, "pant_brillo")) {
        static char textos[5][32];
        const char *op[5];
        for (int i = 0; i < 5; i++) { snprintf(textos[i], sizeof textos[i], "%s", PANT_BRILLO_LBL[i]); op[i] = textos[i]; }
        pant_leer();
        tarjeta("Brillo de la luz frontal", op, 5, pant_brillo, pant_brillo_elegido);
    } else if (!strcmp(cmd, "pant_atenuacion")) {
        static char textos[5][32];
        const char *op[5];
        for (int i = 0; i < 5; i++) { snprintf(textos[i], sizeof textos[i], "%d", PANT_ATEN_VAL[i]); op[i] = textos[i]; }
        pant_leer();
        tarjeta("Atenuación (intensidad mínima)", op, 5, pant_atenuacion, pant_atenuacion_elegido);
    } else if (!strcmp(cmd, "pant_reposo")) {
        static char textos[5][32];
        const char *op[5];
        for (int i = 0; i < 5; i++) { snprintf(textos[i], sizeof textos[i], "%s", PANT_REPOSOS_LBL[i]); op[i] = textos[i]; }
        pant_leer();
        tarjeta("Tiempo para activar el reposo", op, 5, pant_reposo, pant_reposo_elegido);
    } else if (!strcmp(cmd, "pant_reposo_img")) {
        static char textos[3][64];
        const char *op[3];
        for (int i = 0; i < 3; i++) { snprintf(textos[i], sizeof textos[i], "%s", PANT_REPOSO_IMG[i]); op[i] = textos[i]; }
        pant_leer();
        tarjeta("Personalizar pantalla de reposo", op, 3, pant_reposo_img, pant_reposo_img_elegido);
    }
    else if (!strcmp(cmd, "wifi")) {
        int en = -1;
        char estado[32];
        wifi_leer(&en, estado, sizeof estado);
        char com[96];
        snprintf(com, sizeof com, "lipc-set-prop com.lab126.wifid enable %d", en == 1 ? 0 : 1);
        int r = system(com);
        avisar(r == 0 ? (en == 1 ? "Wi-Fi apagado" : "Wi-Fi encendido") : "No se pudo cambiar el Wi-Fi");
        conf_mostrar();
    } else if (!strcmp(cmd, "actualizar")) {
        conf_actualizar();
    } else if (!strcmp(cmd, "reiniciar")) {
        bsh_reiniciar();
    } else if (!strcmp(cmd, "salir")) {
        cerrar_pantalla(&conf);
        salir_app();
    }
}

static void conf_atras(lv_event_t *e) {
    (void)e;
    if (conf_vista != 0) { conf_vista = 0; conf_mostrar(); }
    else cerrar_pantalla(&conf);
}

static void conf_nombre(lv_event_t *e) {
    (void)e;
    if (conf_vista != 0) { conf_vista = 0; conf_mostrar(); }
}

void abrir_ajustes_avanzados(void) {
    cerrar_pantalla(&conf);
    conf_vista = 0;
    crear_pantalla(&conf, conf_atras, conf_nombre, NULL);
    preparar_barra(&conf, 0);
    /* píldora del título más corta: no debe tapar la hora de la barra */
    lv_obj_t *conf_pill = lv_obj_get_parent(conf.nombre_lbl);
    lv_obj_set_width(conf_pill, U(520));
    lv_obj_set_width(conf.nombre_lbl, U(480));
    conf_lista = lista_pag_crear(&conf_lp, conf.raiz, 0, ALTO_BARRA, ancho, alto - ALTO_BARRA, U(4), U(10));
    conf_mostrar();
}

static void cerrar_modulos(void) {
    cerrar_pantalla(&com);
    cerrar_pantalla(&dic);
    cerrar_pantalla(&bus);
    cerrar_pantalla(&fav);
    cerrar_pantalla(&notas);
    cerrar_pantalla(&dev);
    dev_lista = NULL;
    dev_lp.vista = NULL;
    cerrar_pantalla(&conf);
    conf_lista = NULL;
    conf_lp.vista = NULL;
}
