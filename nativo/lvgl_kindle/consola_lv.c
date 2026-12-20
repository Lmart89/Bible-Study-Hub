/*
 * Consola con LVGL: la Consola de nativo/consola rehecha con los elementos
 * visuales de LVGL. Lee el sistema con sistema.c.
 *
 * - Resumen: datos del Kindle, barras de batería, memoria y disco, gráficas
 *   de CPU y memoria, consumo y reloj.
 * - Procesos: administrador de tareas por páginas (Anterior / Siguiente),
 *   ordenado por CPU, memoria o nombre, agrupado por categorías.
 * - Detalle: todo sobre un proceso, con pausar, reanudar y terminar, y
 *   confirmación en un diálogo para lo delicado.
 *
 * Tinta electrónica: los datos se refrescan cada 2 s y solo se toca lo que
 * cambia (las etiquetas se reescriben solo si su texto es otro). Sin
 * animaciones ni desplazamientos de lado.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <time.h>

#include "lvgl.h"
#include "kindle_pantalla.h"
#include "sistema.h"
#include "consola_lv.h"

#define NEGRO lv_color_black()
#define BLANCO lv_color_white()
#define GRIS lv_color_hex(0x707070)
#define GRIS_GRUPO lv_color_hex(0xC8C8C8)

static const lv_font_t *f_normal, *f_titulo, *f_grande;
static lv_event_cb_t cb_salir;

enum { P_RESUMEN, P_PROCESOS, P_DETALLE };
static int pantalla = P_RESUMEN;
static lv_obj_t *pag[3];
static lv_obj_t *tab_resumen, *tab_procesos;

/* ------------------------------------------------------------------ */
/* Piezas comunes                                                      */
/* ------------------------------------------------------------------ */

/* Cambia el texto solo si es otro: cada cambio es un refresco de tinta */
static void poner(lv_obj_t *l, const char *t) {
    const char *a = lv_label_get_text(l);
    if (!a || strcmp(a, t) != 0) lv_label_set_text(l, t);
}

static void color(lv_obj_t *l, lv_color_t c) {
    if (!lv_color_eq(lv_obj_get_style_text_color(l, 0), c)) lv_obj_set_style_text_color(l, c, 0);
}

/* Contenedor sin estilo, a todo el ancho */
static lv_obj_t *caja(lv_obj_t *padre, lv_flex_flow_t flujo) {
    lv_obj_t *c = lv_obj_create(padre);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, flujo);
    lv_obj_set_scrollable(c, false);
    if (flujo == LV_FLEX_FLOW_ROW)
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return c;
}

static lv_obj_t *etq(lv_obj_t *padre, const char *t, const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(padre);
    lv_label_set_text(l, t);
    if (f != f_normal) lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    return l;
}

/* Botón de contorno, como en la Consola original: blanco con borde gris y
   negro cuando está activo (estado CHECKED) */
static void estilo_boton(lv_obj_t *b) {
    lv_obj_set_style_bg_color(b, BLANCO, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0x808080), 0);
    lv_obj_set_style_text_color(b, NEGRO, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_radius(b, lv_dpx(4), 0);
    lv_obj_set_style_pad_hor(b, lv_dpx(10), 0);
    lv_obj_set_style_pad_ver(b, lv_dpx(10), 0);
    lv_obj_set_style_bg_color(b, NEGRO, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(b, BLANCO, LV_STATE_CHECKED);
    lv_obj_set_style_border_color(b, NEGRO, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(b, lv_color_hex(0xD8D8D8), LV_STATE_PRESSED);
}

static lv_obj_t *boton(lv_obj_t *padre, const char *texto, lv_event_cb_t cb, void *ud) {
    lv_obj_t *b = lv_button_create(padre);
    estilo_boton(b);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, texto);
    lv_obj_center(l);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    return b;
}

static void activo(lv_obj_t *b, int si) {
    if (lv_obj_has_state(b, LV_STATE_CHECKED) != (si != 0)) lv_obj_set_state(b, LV_STATE_CHECKED, si != 0);
}

/* Columna de una página */
static void columna(lv_obj_t *p, int desplazable) {
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(p, lv_dpx(10), 0);
    lv_obj_set_style_pad_row(p, lv_dpx(8), 0);
    if (desplazable) {
        lv_obj_set_scroll_dir(p, LV_DIR_VER);  /* nunca de lado */
        /* sin rebote ni inercia: en tinta solo dejan cuadros intermedios y
           la página corrida si el rebote no termina */
        lv_obj_set_scroll_elastic(p, false);
        lv_obj_set_scroll_momentum(p, false);
    } else lv_obj_set_scrollable(p, false);
}

/* Tarjeta a todo el ancho; devuelve la columna de dentro */
static lv_obj_t *tarjeta(lv_obj_t *padre, const char *titulo) {
    lv_obj_t *t = lv_obj_create(padre);
    lv_obj_set_size(t, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(t, lv_dpx(10), 0);
    lv_obj_set_style_pad_row(t, lv_dpx(4), 0);
    lv_obj_set_scrollable(t, false);
    if (titulo) etq(t, titulo, f_titulo, NEGRO);
    return t;
}

/* Fila «clave  valor»; devuelve la etiqueta del valor */
static lv_obj_t *clave_valor(lv_obj_t *padre, const char *clave, const char *valor, int envolver) {
    lv_obj_t *f = caja(padre, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *k = etq(f, clave, f_normal, GRIS);
    lv_obj_set_width(k, lv_dpx(110));
    lv_obj_t *v = etq(f, valor, f_normal, NEGRO);
    lv_obj_set_flex_grow(v, 1);
    lv_label_set_long_mode(v, envolver ? LV_LABEL_LONG_MODE_WRAP : LV_LABEL_LONG_MODE_DOTS);
    return v;
}

/* ------------------------------------------------------------------ */
/* Resumen                                                             */
/* ------------------------------------------------------------------ */

#define PUNTOS 60   /* 2 minutos de historia a una muestra cada 2 s */

static lv_obj_t *r_wifi, *r_enc, *r_proc, *r_carga, *r_mem;
static lv_obj_t *r_barra[3], *r_pct[3], *r_bateria, *r_consumo, *r_reloj;
static lv_obj_t *g_cpu, *g_mem, *r_tit_cpu, *r_tit_mem;
static lv_chart_series_t *s_cpu, *s_mem;

static lv_obj_t *grafica(lv_obj_t *padre, lv_obj_t **titulo, lv_chart_series_t **serie) {
    lv_obj_t *c = lv_obj_create(padre);
    lv_obj_remove_style_all(c);
    lv_obj_set_height(c, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(c, 1);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(c, false);
    *titulo = etq(c, "", f_normal, NEGRO);
    lv_obj_t *g = lv_chart_create(c);
    lv_obj_set_size(g, LV_PCT(100), lv_dpx(90));
    lv_chart_set_type(g, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(g, PUNTOS);
    lv_chart_set_axis_range(g, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(g, 3, 0);
    lv_obj_set_style_size(g, 0, 0, LV_PART_INDICATOR);  /* sin puntos, solo la línea */
    lv_obj_set_style_line_width(g, 3, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(g, lv_dpx(4), 0);
    lv_obj_set_style_radius(g, 0, 0);
    *serie = lv_chart_add_series(g, NEGRO, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(g, *serie, LV_CHART_POINT_NONE);
    return g;
}

static void barra(lv_obj_t *padre, const char *nombre, int i) {
    lv_obj_t *f = caja(padre, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(f, lv_dpx(8), 0);
    lv_obj_set_style_pad_ver(f, lv_dpx(3), 0);
    lv_obj_t *k = etq(f, nombre, f_normal, GRIS);
    lv_obj_set_width(k, lv_dpx(110));
    r_barra[i] = lv_bar_create(f);
    lv_obj_set_flex_grow(r_barra[i], 1);
    lv_obj_set_height(r_barra[i], lv_dpx(18));
    lv_bar_set_range(r_barra[i], 0, 100);
    lv_obj_set_style_radius(r_barra[i], 0, 0);
    lv_obj_set_style_radius(r_barra[i], 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(r_barra[i], BLANCO, 0);
    lv_obj_set_style_bg_opa(r_barra[i], LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(r_barra[i], 2, 0);
    lv_obj_set_style_border_color(r_barra[i], NEGRO, 0);
    lv_obj_set_style_pad_all(r_barra[i], 3, 0);
    lv_obj_set_style_bg_color(r_barra[i], lv_color_hex(0x202020), LV_PART_INDICATOR);
    r_pct[i] = etq(f, "", f_normal, NEGRO);
    lv_obj_set_width(r_pct[i], lv_dpx(56));
    lv_obj_set_style_text_align(r_pct[i], LV_TEXT_ALIGN_RIGHT, 0);
}

static void valor_barra(int i, int pct) {
    char t[16];
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (lv_bar_get_value(r_barra[i]) != pct) lv_bar_set_value(r_barra[i], pct, LV_ANIM_OFF);
    snprintf(t, sizeof t, "%d %%", pct);
    poner(r_pct[i], t);
}

static void crear_resumen(lv_obj_t *p) {
    const SisFijos *fj = sis_fijos();
    columna(p, 1);

    lv_obj_t *cab = caja(p, LV_FLEX_FLOW_COLUMN);
    etq(cab, "root@kindle", f_grande, NEGRO);
    etq(cab, fj->so, f_normal, GRIS);

    lv_obj_t *t = tarjeta(p, NULL);
    clave_valor(t, "Modelo", fj->modelo, 0);
    clave_valor(t, "Kernel", fj->kernel, 0);
    clave_valor(t, "CPU", fj->cpu, 0);
    r_mem = clave_valor(t, "Memoria", "", 0);
    clave_valor(t, "Almacén", fj->disco, 0);
    clave_valor(t, "Pantalla", fj->pantalla, 0);
    clave_valor(t, "Táctil", fj->tactil, 0);
    r_wifi = clave_valor(t, "Wi-Fi", "", 0);
    r_enc = clave_valor(t, "Encendido", "", 0);
    r_proc = clave_valor(t, "Procesos", "", 0);
    r_carga = clave_valor(t, "Carga", "", 0);

    t = tarjeta(p, NULL);
    barra(t, "Batería", 0);
    barra(t, "Memoria", 1);
    barra(t, "Disco", 2);
    r_bateria = etq(t, "", f_normal, GRIS);
    r_consumo = etq(t, "", f_normal, GRIS);

    t = tarjeta(p, NULL);
    lv_obj_t *f = caja(t, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(f, lv_dpx(12), 0);
    g_cpu = grafica(f, &r_tit_cpu, &s_cpu);
    g_mem = grafica(f, &r_tit_mem, &s_mem);

    r_reloj = etq(p, "", f_titulo, NEGRO);
    lv_obj_set_width(r_reloj, LV_PCT(100));
    lv_obj_set_style_text_align(r_reloj, LV_TEXT_ALIGN_CENTER, 0);

    valor_barra(2, fj->disco_pct);
}

static void actualizar_resumen(void) {
    char t[160], u[48], v[48];
    sis_ip_wifi(t, sizeof t);
    poner(r_wifi, t);
    sis_duracion((long)sis_encendido(), t, sizeof t);
    poner(r_enc, t);
    int n = 0, nk = 0;
    for (int i = 0; i < sis_n_procs(); i++) {
        if (sis_proc(i)->nucleo) nk++;
        else n++;
    }
    snprintf(t, sizeof t, "%d (+%d del núcleo)", n, nk);
    poner(r_proc, t);
    sis_carga(t, sizeof t);
    poner(r_carga, t);

    long usada, total;
    sis_memoria(&usada, &total);
    int mem_pct = (int)(usada * 100 / total);
    snprintf(t, sizeof t, "%ld / %ld MB", usada / 1024, total / 1024);
    poner(r_mem, t);
    valor_barra(1, mem_pct);

    int temp;
    int cap = sis_bateria(u, sizeof u, &temp);
    valor_barra(0, cap);
    if (temp > -999) snprintf(v, sizeof v, " · %d °C", temp);
    else v[0] = 0;
    snprintf(t, sizeof t, "Batería %s%s", u[0] ? u : "sin dato", v);
    poner(r_bateria, t);
    sis_consumo(t, sizeof t);
    t[0] = (char)(t[0] >= 'a' && t[0] <= 'z' ? t[0] - 32 : t[0]);  /* «Consumo...» */
    poner(r_consumo, t);

    int cpu = (int)(sis_cpu_total() + 0.5);
    lv_chart_set_next_value(g_cpu, s_cpu, cpu);
    lv_chart_set_next_value(g_mem, s_mem, mem_pct);
    snprintf(t, sizeof t, "CPU  %d %%", cpu);
    poner(r_tit_cpu, t);
    snprintf(t, sizeof t, "Memoria  %d %%", mem_pct);
    poner(r_tit_mem, t);
}

static void actualizar_reloj(void) {
    static const char *DIAS[] = {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"};
    static const char *MESES[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                  "jul", "ago", "sep", "oct", "nov", "dic"};
    time_t ahora = time(NULL) + sis_desfase();
    struct tm tm;
    gmtime_r(&ahora, &tm);
    char t[64];
    snprintf(t, sizeof t, "%02d:%02d:%02d   %s %d %s %d", tm.tm_hour, tm.tm_min, tm.tm_sec,
             DIAS[tm.tm_wday], tm.tm_mday, MESES[tm.tm_mon], tm.tm_year + 1900);
    poner(r_reloj, t);
}

/* ------------------------------------------------------------------ */
/* Procesos                                                            */
/* ------------------------------------------------------------------ */

enum { O_CPU, O_MEM, O_NOMBRE };
enum { CH_CPU, CH_MEM, CH_NOMBRE, CH_GRUPOS, CH_NUCLEO, N_CHIPS };
static int orden = O_CPU, agrupar = 1, ver_nucleo = 0, pagina = 0;

#define MAX_FILAS 40
#define MAX_LISTA 800
enum { F_VACIA, F_GRUPO, F_PROC };
static struct { lv_obj_t *obj, *nom, *c2, *cpu, *mem, *est; int tipo, pid; } fila[MAX_FILAS];
static int n_filas_pag = 1;
static int lista[MAX_LISTA], n_lista = 0;   /* índice en sis_proc, o -1-categoría */
static int grupo_n[32];
static double grupo_cpu[32];
static long grupo_mem[32];

static lv_obj_t *p_resumen, *p_cab_c2, *p_pagina, *b_ant, *b_sig, *chip[N_CHIPS];

static void abrir_detalle(int pid);
static void actualizar_procesos(void);

static int cmp_proc(const void *a, const void *b) {
    const Proc *p = sis_proc(*(const int *)a), *q = sis_proc(*(const int *)b);
    if (agrupar && p->cat != q->cat) return p->cat - q->cat;
    if (orden == O_CPU) {
        /* a la décima que se ve: 0.04 y 0.01 son «0.0» y no deben bailar */
        int a1 = (int)(p->cpu * 10 + 0.5), b1 = (int)(q->cpu * 10 + 0.5);
        if (a1 != b1) return a1 < b1 ? 1 : -1;
        if (p->rss_kb != q->rss_kb) return p->rss_kb < q->rss_kb ? 1 : -1;
    } else if (orden == O_MEM) {
        if (p->rss_kb != q->rss_kb) return p->rss_kb < q->rss_kb ? 1 : -1;
    }
    return strcasecmp(p->nombre, q->nombre);
}

static void armar_lista(void) {
    static int idx[MAX_LISTA];
    int n = 0;
    memset(grupo_n, 0, sizeof grupo_n);
    memset(grupo_cpu, 0, sizeof grupo_cpu);
    memset(grupo_mem, 0, sizeof grupo_mem);
    for (int i = 0; i < sis_n_procs() && n < MAX_LISTA - 32; i++) {
        Proc *p = sis_proc(i);
        if (!ver_nucleo && p->nucleo) continue;
        idx[n++] = i;
        if (p->cat >= 0 && p->cat < 32) {
            grupo_n[p->cat]++;
            grupo_cpu[p->cat] += p->cpu;
            grupo_mem[p->cat] += p->rss_kb;
        }
    }
    qsort(idx, n, sizeof idx[0], cmp_proc);
    n_lista = 0;
    int cat_ant = -1;
    for (int i = 0; i < n; i++) {
        int cat = sis_proc(idx[i])->cat;
        if (agrupar && cat != cat_ant) {
            cat_ant = cat;
            lista[n_lista++] = -1 - cat;
        }
        lista[n_lista++] = idx[i];
    }
}

static void tipo_fila(int i, int tipo) {
    if (fila[i].tipo == tipo) return;
    fila[i].tipo = tipo;
    lv_obj_set_style_bg_opa(fila[i].obj, tipo == F_GRUPO ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

static void llenar_fila(int i, int l) {
    char t[96], m[32];
    if (l >= n_lista) {
        tipo_fila(i, F_VACIA);
        poner(fila[i].nom, ""); poner(fila[i].c2, ""); poner(fila[i].cpu, "");
        poner(fila[i].mem, ""); poner(fila[i].est, "");
        fila[i].pid = 0;
        return;
    }
    if (lista[l] < 0) {
        int cat = -1 - lista[l];
        tipo_fila(i, F_GRUPO);
        snprintf(t, sizeof t, "%s · %d", sis_cat_nombre(cat), grupo_n[cat]);
        poner(fila[i].nom, t);
        poner(fila[i].c2, "");
        snprintf(t, sizeof t, "%.1f", grupo_cpu[cat]);
        poner(fila[i].cpu, t);
        color(fila[i].cpu, NEGRO);
        sis_mem_txt(grupo_mem[cat], m, sizeof m);
        poner(fila[i].mem, m);
        poner(fila[i].est, "");
        fila[i].pid = 0;
        return;
    }
    Proc *p = sis_proc(lista[l]);
    tipo_fila(i, F_PROC);
    poner(fila[i].nom, p->nombre);
    if (agrupar) snprintf(t, sizeof t, "%d", p->pid);
    else snprintf(t, sizeof t, "%s", sis_cat_corto(p->cat));
    poner(fila[i].c2, t);
    snprintf(t, sizeof t, "%.1f", p->cpu);
    poner(fila[i].cpu, t);
    color(fila[i].cpu, p->cpu < 0.05 ? GRIS : NEGRO);
    sis_mem_txt(p->rss_kb, m, sizeof m);
    poner(fila[i].mem, m);
    poner(fila[i].est, sis_estado_corto(p->estado));
    fila[i].pid = p->pid;
}

static int total_paginas(void) {
    int n = (n_lista + n_filas_pag - 1) / n_filas_pag;
    return n < 1 ? 1 : n;
}

static void actualizar_procesos(void) {
    char t[160];
    armar_lista();
    int tp = total_paginas();
    if (pagina >= tp) pagina = tp - 1;
    int n = 0, nk = 0;
    for (int i = 0; i < sis_n_procs(); i++) {
        if (sis_proc(i)->nucleo) nk++;
        else n++;
    }
    long usada, total;
    sis_memoria(&usada, &total);
    snprintf(t, sizeof t, "%d procesos (+%d del núcleo) · CPU %d %% · mem %d %%", n, nk,
             (int)(sis_cpu_total() + 0.5), (int)(usada * 100 / total));
    poner(p_resumen, t);
    for (int i = 0; i < n_filas_pag; i++) llenar_fila(i, pagina * n_filas_pag + i);
    snprintf(t, sizeof t, "Página %d de %d", pagina + 1, tp);
    poner(p_pagina, t);
    poner(p_cab_c2, agrupar ? "PID" : "Tipo");
    activo(chip[CH_CPU], orden == O_CPU);
    activo(chip[CH_MEM], orden == O_MEM);
    activo(chip[CH_NOMBRE], orden == O_NOMBRE);
    activo(chip[CH_GRUPOS], agrupar);
    activo(chip[CH_NUCLEO], ver_nucleo);
    if (pagina > 0) lv_obj_remove_state(b_ant, LV_STATE_DISABLED);
    else lv_obj_add_state(b_ant, LV_STATE_DISABLED);
    if (pagina < tp - 1) lv_obj_remove_state(b_sig, LV_STATE_DISABLED);
    else lv_obj_add_state(b_sig, LV_STATE_DISABLED);
}

static void al_chip(lv_event_t *e) {
    int c = (int)(intptr_t)lv_event_get_user_data(e);
    if (c == CH_CPU) orden = O_CPU;
    else if (c == CH_MEM) orden = O_MEM;
    else if (c == CH_NOMBRE) orden = O_NOMBRE;
    else if (c == CH_GRUPOS) agrupar = !agrupar;
    else if (c == CH_NUCLEO) ver_nucleo = !ver_nucleo;
    pagina = 0;
    actualizar_procesos();
}

static void al_pagina(lv_event_t *e) {
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    int tp = total_paginas();
    if (pagina + d < 0 || pagina + d >= tp) return;
    pagina += d;
    actualizar_procesos();
}

static void al_fila(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (fila[i].tipo == F_PROC && fila[i].pid > 0) abrir_detalle(fila[i].pid);
}

/* Etiqueta de una columna: ancho en % de la fila */
static lv_obj_t *celda(lv_obj_t *f, int pct, int derecha, lv_color_t c) {
    lv_obj_t *l = etq(f, "", f_normal, c);
    lv_obj_set_width(l, LV_PCT(pct));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    if (derecha) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    return l;
}

/* Las cinco columnas: nombre, PID/tipo, CPU, memoria, estado */
static void columnas(lv_obj_t *f, lv_obj_t **c, lv_color_t col) {
    lv_obj_set_style_pad_column(f, lv_dpx(4), 0);
    c[0] = celda(f, 41, 0, col);
    c[1] = celda(f, 17, 0, col);
    c[2] = celda(f, 12, 1, col);
    c[3] = celda(f, 20, 1, col);
    c[4] = celda(f, 6, 1, col);
}

static lv_obj_t *p_lista;

static void crear_procesos(lv_obj_t *p) {
    columna(p, 0);
    etq(p, "Procesos", f_grande, NEGRO);
    p_resumen = etq(p, "", f_normal, GRIS);
    lv_obj_set_width(p_resumen, LV_PCT(100));
    lv_label_set_long_mode(p_resumen, LV_LABEL_LONG_MODE_DOTS);

    static const char *CHIPS[N_CHIPS] = {"CPU", "Memoria", "Nombre", "Grupos", "Núcleo"};
    lv_obj_t *f = caja(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(f, lv_dpx(6), 0);
    for (int i = 0; i < N_CHIPS; i++) {
        chip[i] = boton(f, CHIPS[i], al_chip, (void *)(intptr_t)i);
        lv_obj_set_flex_grow(chip[i], 1);
    }

    lv_obj_t *c[5];
    f = caja(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_top(f, lv_dpx(6), 0);
    lv_obj_set_style_border_side(f, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(f, 2, 0);
    lv_obj_set_style_border_color(f, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_style_pad_bottom(f, lv_dpx(4), 0);
    columnas(f, c, GRIS);
    lv_label_set_text(c[0], "Nombre");
    p_cab_c2 = c[1];
    lv_label_set_text(c[2], "CPU%");
    lv_label_set_text(c[3], "Memoria");
    lv_label_set_text(c[4], "E");

    /* la lista llena el espacio que queda; las filas se crean al conocerlo */
    p_lista = lv_obj_create(p);
    lv_obj_remove_style_all(p_lista);
    lv_obj_set_width(p_lista, LV_PCT(100));
    lv_obj_set_flex_grow(p_lista, 1);
    lv_obj_set_flex_flow(p_lista, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(p_lista, false);

    f = caja(p, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    b_ant = boton(f, LV_SYMBOL_LEFT " Anterior", al_pagina, (void *)(intptr_t)-1);
    p_pagina = etq(f, "", f_normal, NEGRO);
    b_sig = boton(f, "Siguiente " LV_SYMBOL_RIGHT, al_pagina, (void *)(intptr_t)1);
    lv_obj_set_style_text_color(b_ant, lv_color_hex(0xB0B0B0), LV_STATE_DISABLED);
    lv_obj_set_style_text_color(b_sig, lv_color_hex(0xB0B0B0), LV_STATE_DISABLED);
}

/* Con la página ya maquetada: tantas filas como quepan */
static void crear_filas(void) {
    int fila_h = lv_font_get_line_height(f_normal) + lv_dpx(6);
    int h = lv_obj_get_content_height(p_lista);
    n_filas_pag = h / fila_h;
    if (n_filas_pag < 1) n_filas_pag = 1;
    if (n_filas_pag > MAX_FILAS) n_filas_pag = MAX_FILAS;
    for (int i = 0; i < n_filas_pag; i++) {
        lv_obj_t *f = caja(p_lista, LV_FLEX_FLOW_ROW);
        lv_obj_set_height(f, fila_h);
        lv_obj_set_style_bg_color(f, GRIS_GRUPO, 0);
        lv_obj_set_style_bg_opa(f, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(f, lv_color_hex(0xE0E0E0), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(f, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_add_event_cb(f, al_fila, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *c[5];
        columnas(f, c, NEGRO);
        fila[i].obj = f;
        fila[i].nom = c[0];
        fila[i].c2 = c[1];
        fila[i].cpu = c[2];
        fila[i].mem = c[3];
        fila[i].est = c[4];
        lv_obj_set_style_text_color(c[1], GRIS, 0);
        fila[i].tipo = F_VACIA;
    }
}

/* ------------------------------------------------------------------ */
/* Detalle                                                             */
/* ------------------------------------------------------------------ */

static int pid_detalle = -1;
static unsigned long long inicio_detalle;
static lv_obj_t *d_cuerpo, *d_estado, *d_cpu, *d_mem, *d_tcpu, *d_hilos, *d_marcha;
static lv_obj_t *d_aviso, *d_botones, *d_b1, *d_b2, *d_motivo;
static char aviso[200];
static int term_pid = 0, term_avisado = 0;
static uint32_t term_t = 0;
static void actualizar_detalle(void);
static void mostrar(int p);

static Proc *proc_detalle(void) {
    Proc *p = sis_proc_por_pid(pid_detalle);
    return p && p->inicio == inicio_detalle ? p : NULL;
}

/* Confirmación pendiente */
static struct { int accion, pid; unsigned long long inicio; lv_obj_t *caja; } pedido;

static void al_quitar_capa(lv_event_t *e) {
    (void)e;
    pedido.caja = NULL;
    kp_limpiar();  /* el fondo gris del diálogo deja velo en la tinta */
}

static void al_cancelar(lv_event_t *e) {
    (void)e;
    if (pedido.caja) lv_msgbox_close_async(pedido.caja);
}

static void al_confirmar(lv_event_t *e) {
    (void)e;
    if (sis_accion(pedido.accion, pedido.pid, pedido.inicio, aviso, sizeof aviso) == 0 &&
        pedido.accion == SIS_TERMINAR) {
        term_pid = pedido.pid;
        term_t = lv_tick_get();
        term_avisado = 0;
    }
    if (pedido.caja) lv_msgbox_close_async(pedido.caja);
    actualizar_detalle();
}

static void confirmar(int accion, const Proc *p) {
    const char *motivo;
    int nivel = sis_proteccion(p, &motivo);
    char tit[160], txt[600];
    const char *si = "Terminar";
    switch (accion) {
    case SIS_PAUSAR:
        snprintf(tit, sizeof tit, "¿Pausar %s?", p->nombre);
        snprintf(txt, sizeof txt, "Se detiene sin cerrarse y se puede reanudar. Al salir de la consola se reanuda solo.");
        si = "Pausar";
        break;
    case SIS_FORZAR:
        snprintf(tit, sizeof tit, "¿Forzar el cierre de %s?", p->nombre);
        snprintf(txt, sizeof txt, "Se cierra al instante, sin dejarle guardar nada.");
        si = "Forzar";
        break;
    default:
        snprintf(tit, sizeof tit, "¿Terminar %s?", p->nombre);
        snprintf(txt, sizeof txt, "Se le pide que se cierre ordenadamente (PID %d).", p->pid);
        break;
    }
    if (nivel == SIS_DELICADO) {
        size_t n = strlen(txt);
        snprintf(txt + n, sizeof txt - n, "\n\nCuidado: %s", motivo);
    }
    pedido.accion = accion;
    pedido.pid = p->pid;
    pedido.inicio = p->inicio;

    lv_obj_t *m = lv_msgbox_create(NULL);
    pedido.caja = m;
    lv_obj_set_width(m, LV_PCT(88));
    lv_obj_add_event_cb(m, al_quitar_capa, LV_EVENT_DELETE, NULL);
    lv_obj_t *t = lv_msgbox_add_title(m, tit);
    lv_obj_set_style_text_font(t, f_titulo, 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t *cab = lv_msgbox_get_header(m);
    lv_obj_set_height(cab, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(cab, lv_dpx(16), 0);
    lv_msgbox_add_text(m, txt);
    lv_obj_set_style_pad_all(lv_msgbox_get_content(m), lv_dpx(16), 0);

    /* El pie no existe hasta el primer botón: lv_msgbox_get_footer da NULL
       antes, y lo creado con padre NULL queda como pantalla aparte */
    lv_obj_t *no = lv_msgbox_add_footer_button(m, "Cancelar");
    lv_obj_t *b = lv_msgbox_add_footer_button(m, si);
    lv_obj_t *pie = lv_msgbox_get_footer(m);
    lv_obj_set_height(pie, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(pie, lv_dpx(12), 0);
    lv_obj_set_style_pad_column(pie, lv_dpx(12), 0);
    lv_obj_set_flex_align(pie, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *dos[2] = {no, b};
    for (int i = 0; i < 2; i++) {
        estilo_boton(dos[i]);
        lv_obj_set_size(dos[i], LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(dos[i], lv_dpx(24), 0);
    }
    lv_obj_add_event_cb(no, al_cancelar, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(b, al_confirmar, LV_EVENT_CLICKED, NULL);
    lv_obj_add_state(b, LV_STATE_CHECKED);  /* negro: la acción */
}

static void al_accion(lv_event_t *e) {
    int cual = (int)(intptr_t)lv_event_get_user_data(e);
    Proc *p = proc_detalle();
    if (!p) return;
    const char *motivo;
    int nivel = sis_proteccion(p, &motivo);
    if (nivel == SIS_PROTEGIDO) return;
    aviso[0] = 0;
    if (cual == 1) {
        int accion = p->estado == 'T' ? SIS_REANUDAR : SIS_PAUSAR;
        /* reanudar o pausar algo nuestro se puede deshacer: sin preguntar */
        if (accion == SIS_REANUDAR || nivel == SIS_LIBRE) {
            sis_accion(accion, p->pid, p->inicio, aviso, sizeof aviso);
            actualizar_detalle();
        } else {
            confirmar(accion, p);
        }
    } else {
        int forzar = term_pid == p->pid && lv_tick_elaps(term_t) >= 3000;
        confirmar(forzar ? SIS_FORZAR : SIS_TERMINAR, p);
    }
}

static void al_volver(lv_event_t *e) {
    (void)e;
    pid_detalle = -1;
    mostrar(P_PROCESOS);
}

static void crear_detalle(lv_obj_t *p) {
    columna(p, 0);
    lv_obj_t *f = caja(p, LV_FLEX_FLOW_ROW);
    boton(f, LV_SYMBOL_LEFT " Volver", al_volver, NULL);

    d_cuerpo = lv_obj_create(p);
    lv_obj_remove_style_all(d_cuerpo);
    lv_obj_set_width(d_cuerpo, LV_PCT(100));
    lv_obj_set_flex_grow(d_cuerpo, 1);
    lv_obj_set_flex_flow(d_cuerpo, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(d_cuerpo, lv_dpx(4), 0);
    lv_obj_set_scroll_dir(d_cuerpo, LV_DIR_VER);
    lv_obj_set_scroll_elastic(d_cuerpo, false);
    lv_obj_set_scroll_momentum(d_cuerpo, false);

    /* abajo, fijo: aviso y botones de acción (o el motivo de la protección) */
    lv_obj_t *a = caja(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(a, lv_dpx(6), 0);
    lv_obj_set_style_border_side(a, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(a, 2, 0);
    lv_obj_set_style_border_color(a, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_style_pad_top(a, lv_dpx(8), 0);
    d_aviso = etq(a, "", f_normal, NEGRO);
    lv_obj_set_width(d_aviso, LV_PCT(100));
    lv_label_set_long_mode(d_aviso, LV_LABEL_LONG_MODE_WRAP);
    d_motivo = etq(a, "", f_normal, GRIS);
    lv_obj_set_width(d_motivo, LV_PCT(100));
    lv_label_set_long_mode(d_motivo, LV_LABEL_LONG_MODE_WRAP);
    d_botones = caja(a, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(d_botones, lv_dpx(12), 0);
    d_b1 = boton(d_botones, "Pausar", al_accion, (void *)(intptr_t)1);
    lv_obj_set_flex_grow(d_b1, 1);
    d_b2 = boton(d_botones, "Terminar", al_accion, (void *)(intptr_t)2);
    lv_obj_set_flex_grow(d_b2, 1);
}

static void llenar_detalle(Proc *p) {
    char t[256], u[64], prt[200];
    lv_obj_clean(d_cuerpo);
    lv_obj_scroll_to_y(d_cuerpo, 0, LV_ANIM_OFF);
    lv_obj_t *l = etq(d_cuerpo, p->nombre, f_grande, NEGRO);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    etq(d_cuerpo, sis_cat_nombre(p->cat), f_normal, GRIS);
    l = etq(d_cuerpo, p->desc ? p->desc : "", f_normal, NEGRO);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);

    lv_obj_t *raya = lv_obj_create(d_cuerpo);
    lv_obj_remove_style_all(raya);
    lv_obj_set_size(raya, LV_PCT(100), 2);
    lv_obj_set_style_bg_color(raya, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_style_bg_opa(raya, LV_OPA_COVER, 0);
    lv_obj_set_style_margin_ver(raya, lv_dpx(6), 0);

    snprintf(t, sizeof t, "%d", p->pid);
    clave_valor(d_cuerpo, "PID", t, 0);
    Proc *pp = sis_proc_por_pid(p->ppid);
    if (p->ppid == 0) snprintf(t, sizeof t, "0 (el núcleo)");
    else snprintf(t, sizeof t, "%d %s", p->ppid, pp ? pp->nombre : "");
    clave_valor(d_cuerpo, "Padre", t, 0);
    d_estado = clave_valor(d_cuerpo, "Estado", "", 0);
    sis_usuario(p->pid, u, sizeof u);
    clave_valor(d_cuerpo, "Usuario", u, 0);
    d_cpu = clave_valor(d_cuerpo, "CPU", "", 0);
    d_mem = clave_valor(d_cuerpo, "Memoria", "", 0);
    sis_mem_txt((long)(p->vsz / 1024), t, sizeof t);
    clave_valor(d_cuerpo, "Virtual", t, 0);
    d_tcpu = clave_valor(d_cuerpo, "Tiempo CPU", "", 0);
    d_hilos = clave_valor(d_cuerpo, "Hilos", "", 0);
    sis_duracion((long)(sis_encendido() - (double)p->inicio / sis_hz()), t, sizeof t);
    d_marcha = clave_valor(d_cuerpo, "En marcha", t, 0);
    int n_fd;
    sis_puertos(p->pid, prt, sizeof prt, &n_fd);
    if (n_fd >= 0) snprintf(t, sizeof t, "%d", n_fd);
    else snprintf(t, sizeof t, "sin permiso");
    clave_valor(d_cuerpo, "Archivos", t, 0);
    clave_valor(d_cuerpo, "Puertos", prt, 1);

    etq(d_cuerpo, "Orden:", f_normal, GRIS);
    l = etq(d_cuerpo, p->cmd[0] ? p->cmd : "(sin orden: es un hilo del núcleo)", f_normal, NEGRO);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);

    int n_hijos = 0;
    size_t usado = 0;
    char hijos[1200] = "";
    for (int i = 0; i < sis_n_procs(); i++) {
        Proc *h = sis_proc(i);
        if (h->ppid != p->pid) continue;
        if (n_hijos < 20)
            usado += snprintf(hijos + usado, usado < sizeof hijos ? sizeof hijos - usado : 0,
                              "%s%d  %s", n_hijos ? "\n" : "", h->pid, h->nombre);
        n_hijos++;
    }
    snprintf(t, sizeof t, "Hijos: %d", n_hijos);
    etq(d_cuerpo, t, f_normal, GRIS);
    if (n_hijos) {
        l = etq(d_cuerpo, hijos, f_normal, NEGRO);
        lv_obj_set_style_pad_left(l, lv_dpx(16), 0);
    }
}

static void actualizar_detalle(void) {
    char t[160], m[32];
    Proc *p = proc_detalle();
    if (!p) {
        poner(d_estado, "terminó");
        if (term_pid == pid_detalle && pid_detalle > 0) snprintf(aviso, sizeof aviso, "Se cerró.");
        poner(d_aviso, aviso);
        poner(d_motivo, "");
        lv_obj_set_hidden(d_botones, true);
        return;
    }
    poner(d_estado, sis_estado_largo(p->estado));
    snprintf(t, sizeof t, "%.1f %%", p->cpu);
    poner(d_cpu, t);
    long usada, total;
    sis_memoria(&usada, &total);
    sis_mem_txt(p->rss_kb, m, sizeof m);
    snprintf(t, sizeof t, "%s (%.1f %% del total)", m, p->rss_kb * 100.0 / total);
    poner(d_mem, t);
    long s = (long)(p->tcpu / sis_hz());
    snprintf(t, sizeof t, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    poner(d_tcpu, t);
    snprintf(t, sizeof t, "%d", p->hilos);
    poner(d_hilos, t);
    sis_duracion((long)(sis_encendido() - (double)p->inicio / sis_hz()), t, sizeof t);
    poner(d_marcha, t);

    const char *motivo;
    int nivel = sis_proteccion(p, &motivo);
    int forzar = term_pid == p->pid && lv_tick_elaps(term_t) >= 3000;
    if (forzar && !term_avisado) {
        term_avisado = 1;
        snprintf(aviso, sizeof aviso, "Sigue en marcha: puedes forzar el cierre.");
    }
    if (nivel == SIS_PROTEGIDO) {
        snprintf(t, sizeof t, "Protegido: %s", motivo);
        poner(d_motivo, t);
        poner(d_aviso, "");
        lv_obj_set_hidden(d_botones, true);
        return;
    }
    poner(d_motivo, "");
    poner(d_aviso, aviso);
    lv_obj_set_hidden(d_botones, false);
    lv_obj_set_hidden(d_b1, p->estado == 't');
    poner(lv_obj_get_child(d_b1, 0), p->estado == 'T' ? "Reanudar" : "Pausar");
    poner(lv_obj_get_child(d_b2, 0), forzar ? "Forzar cierre" : "Terminar");
}

static void abrir_detalle(int pid) {
    Proc *p = sis_proc_por_pid(pid);
    if (!p) return;
    pid_detalle = pid;
    inicio_detalle = p->inicio;
    aviso[0] = 0;
    term_pid = 0;
    llenar_detalle(p);
    mostrar(P_DETALLE);
}

/* ------------------------------------------------------------------ */
/* Pantallas y reloj                                                   */
/* ------------------------------------------------------------------ */

static void mostrar(int p) {
    pantalla = p;
    for (int i = 0; i < 3; i++) lv_obj_set_hidden(pag[i], i != p);
    activo(tab_resumen, p == P_RESUMEN);
    activo(tab_procesos, p != P_RESUMEN);
    if (p == P_RESUMEN) actualizar_resumen();
    else if (p == P_PROCESOS) actualizar_procesos();
    else actualizar_detalle();
}

static void al_tab(lv_event_t *e) {
    int p = (int)(intptr_t)lv_event_get_user_data(e);
    if (p == P_PROCESOS && pantalla == P_DETALLE) pid_detalle = -1;
    if (p != pantalla) mostrar(p);
}

static void al_segundo(lv_timer_t *t) {
    (void)t;
    static int n = 0;
    actualizar_reloj();
    if (++n % 2) return;
    sis_muestrear();
    /* las gráficas guardan historia aunque no se vean */
    if (pantalla == P_RESUMEN) actualizar_resumen();
    else {
        long usada, total;
        sis_memoria(&usada, &total);
        lv_chart_set_next_value(g_cpu, s_cpu, (int)(sis_cpu_total() + 0.5));
        lv_chart_set_next_value(g_mem, s_mem, (int)(usada * 100 / total));
        if (pantalla == P_PROCESOS) actualizar_procesos();
        else actualizar_detalle();
    }
}

static void repintar_una_vez(lv_timer_t *t) {
    (void)t;
    kp_limpiar();
}

void consola_crear(const lv_font_t *normal, const lv_font_t *titulo, const lv_font_t *grande,
                   lv_event_cb_t al_salir) {
    f_normal = normal;
    f_titulo = titulo;
    f_grande = grande;
    cb_salir = al_salir;
    sis_iniciar(kp_ancho(), kp_alto());

    lv_display_t *disp = lv_display_get_default();
    lv_display_set_theme(disp, lv_theme_default_init(disp, lv_color_hex(0x303030),
                                                     lv_color_hex(0x808080), false, normal));
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_text_font(scr, normal, 0);
    lv_obj_set_style_text_font(lv_layer_top(), normal, 0);  /* el diálogo va ahí */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_set_scrollable(scr, false);

    /* zona de páginas: las tres una encima de otra, se ve una */
    lv_obj_t *zona = lv_obj_create(scr);
    lv_obj_remove_style_all(zona);
    lv_obj_set_width(zona, LV_PCT(100));
    lv_obj_set_flex_grow(zona, 1);
    lv_obj_set_scrollable(zona, false);
    for (int i = 0; i < 3; i++) {
        pag[i] = lv_obj_create(zona);
        lv_obj_remove_style_all(pag[i]);
        lv_obj_set_size(pag[i], LV_PCT(100), LV_PCT(100));
    }

    /* barra de abajo */
    lv_obj_t *barra_tabs = caja(scr, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_all(barra_tabs, lv_dpx(8), 0);
    lv_obj_set_style_pad_column(barra_tabs, lv_dpx(10), 0);
    lv_obj_set_style_border_side(barra_tabs, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(barra_tabs, 2, 0);
    lv_obj_set_style_border_color(barra_tabs, lv_color_hex(0xA0A0A0), 0);
    tab_resumen = boton(barra_tabs, "Resumen", al_tab, (void *)(intptr_t)P_RESUMEN);
    tab_procesos = boton(barra_tabs, "Procesos", al_tab, (void *)(intptr_t)P_PROCESOS);
    lv_obj_t *salir = boton(barra_tabs, LV_SYMBOL_CLOSE " Salir", al_salir, NULL);
    lv_obj_set_flex_grow(tab_resumen, 1);
    lv_obj_set_flex_grow(tab_procesos, 1);
    lv_obj_set_flex_grow(salir, 1);

    crear_resumen(pag[P_RESUMEN]);
    crear_procesos(pag[P_PROCESOS]);
    crear_detalle(pag[P_DETALLE]);
    lv_obj_update_layout(scr);  /* con las páginas visibles, para medir la lista */
    crear_filas();

    actualizar_reloj();
    actualizar_resumen();
    mostrar(P_RESUMEN);
    lv_timer_create(al_segundo, 1000, NULL);
    /* La interfaz del Kindle termina de pintar algo abajo después de nuestro
       primer cuadro (se lo come la barra de botones): repintar todo una vez */
    lv_timer_t *t = lv_timer_create(repintar_una_vez, 2500, NULL);
    lv_timer_set_repeat_count(t, 1);
}

void consola_salir(void) {
    sis_reanudar_pausados();
}
