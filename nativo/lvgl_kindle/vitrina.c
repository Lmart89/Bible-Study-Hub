/*
 * Vitrina de widgets de LVGL pensada para la pantalla vertical del Kindle
 * (1072x1448 a 300 ppp en PW3/PW4). Sustituye a la demo oficial, que está
 * diseñada para pantallas horizontales.
 *
 * - Cabecera con el título y «Salir».
 * - Cuatro pestañas abajo, al alcance del pulgar: Controles, Medidores,
 *   Entrada y Listas. Cada una es una columna de tarjetas a todo el ancho.
 * - Las medidas van con lv_dpx() (escala con los ppp) y la letra es Noto Sans
 *   con Montserrat de respaldo para los iconos.
 * - Sin animaciones continuas (como el spinner): en tinta electrónica
 *   refrescarían la pantalla sin parar.
 */
#include <stdio.h>
#include <time.h>

#include "lvgl.h"
#include "kindle_pantalla.h"
#include "teclado_kindle.h"
#include "vitrina.h"

static const lv_font_t *f_normal, *f_titulo;
static lv_obj_t *teclado;
static void al_quitar_capa(lv_event_t *e);

/* Esconde el teclado; si estaba a la vista, limpia la pantalla con un refresco completo */
static void ocultar_teclado(void) {
    if (!teclado || lv_obj_is_hidden(teclado)) return;
    kt_cerrar_globo();
    lv_obj_set_hidden(teclado, true);
    kp_limpiar();
}

/* ------------------------------------------------------------------ */
/* Piezas comunes                                                      */
/* ------------------------------------------------------------------ */

/* Columna desplazable que llena una pestaña */
static void columna(lv_obj_t *pagina) {
    lv_obj_set_flex_flow(pagina, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(pagina, LV_DIR_VER);  /* nunca de lado */
    lv_obj_set_style_pad_all(pagina, lv_dpx(10), 0);
    lv_obj_set_style_pad_row(pagina, lv_dpx(12), 0);
}

/* Tarjeta a todo el ancho con un título; devuelve el contenedor de dentro */
static lv_obj_t *tarjeta(lv_obj_t *padre, const char *titulo, lv_flex_flow_t flujo) {
    lv_obj_t *t = lv_obj_create(padre);
    lv_obj_set_size(t, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(t, lv_dpx(12), 0);
    lv_obj_set_style_pad_row(t, lv_dpx(10), 0);
    lv_obj_set_scrollable(t, false);

    lv_obj_t *l = lv_label_create(t);
    lv_label_set_text(l, titulo);
    lv_obj_set_style_text_font(l, f_titulo, 0);

    lv_obj_t *c = lv_obj_create(t);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, flujo);
    /* filas: centradas en vertical; columnas: pegadas a la izquierda */
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START,
                          flujo == LV_FLEX_FLOW_COLUMN ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(c, lv_dpx(10), 0);
    lv_obj_set_style_pad_column(c, lv_dpx(14), 0);
    return c;
}

static lv_obj_t *boton(lv_obj_t *padre, const char *texto) {
    lv_obj_t *b = lv_button_create(padre);
    lv_obj_set_style_pad_hor(b, lv_dpx(16), 0);
    lv_obj_set_style_pad_ver(b, lv_dpx(10), 0);
    lv_label_set_text(lv_label_create(b), texto);
    return b;
}

static lv_obj_t *etiqueta(lv_obj_t *padre, const char *texto) {
    lv_obj_t *l = lv_label_create(padre);
    lv_label_set_text(l, texto);
    return l;
}

/* Fila: control a la izquierda y texto a la derecha */
static lv_obj_t *fila(lv_obj_t *padre) {
    lv_obj_t *f = lv_obj_create(padre);
    lv_obj_remove_style_all(f);
    lv_obj_set_size(f, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(f, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(f, lv_dpx(14), 0);
    return f;
}

/* ------------------------------------------------------------------ */
/* Pestaña 1: Controles                                                */
/* ------------------------------------------------------------------ */

static lv_obj_t *etq_pulsado, *etq_desliz, *led;
static int pulsado = 0;

static void al_pulsar(lv_event_t *e) {
    (void)e;
    pulsado++;
    lv_label_set_text_fmt(etq_pulsado, "Pulsado %d %s", pulsado, pulsado == 1 ? "vez" : "veces");
}

static void al_deslizar(lv_event_t *e) {
    lv_label_set_text_fmt(etq_desliz, "%d %%", (int)lv_slider_get_value(lv_event_get_target(e)));
}

static void al_interruptor(lv_event_t *e) {
    lv_obj_t *sw = lv_event_get_target(e);
    if (lv_obj_has_state(sw, LV_STATE_CHECKED)) lv_led_on(led);
    else lv_led_off(led);
}

static void pestana_controles(lv_obj_t *p) {
    columna(p);

    lv_obj_t *c = tarjeta(p, "Botones", LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_add_event_cb(boton(c, "Normal"), al_pulsar, LV_EVENT_CLICKED, NULL);
    lv_obj_t *alt = boton(c, "Alternar");
    lv_obj_set_checkable(alt, true);
    lv_obj_t *ina = boton(c, "Inactivo");
    lv_obj_add_state(ina, LV_STATE_DISABLED);
    etq_pulsado = etiqueta(c, "Aún sin pulsar");

    c = tarjeta(p, "Casillas", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *cb = lv_checkbox_create(c);
    lv_checkbox_set_text(cb, "Recordar la página");
    lv_obj_add_state(cb, LV_STATE_CHECKED);
    cb = lv_checkbox_create(c);
    lv_checkbox_set_text(cb, "Mostrar notas al margen");
    cb = lv_checkbox_create(c);
    lv_checkbox_set_text(cb, "Opción inactiva");
    lv_obj_add_state(cb, LV_STATE_DISABLED);

    c = tarjeta(p, "Opción única", LV_FLEX_FLOW_COLUMN);
    static const char *TAM[] = {"Letra pequeña", "Letra mediana", "Letra grande"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *r = lv_checkbox_create(c);
        lv_checkbox_set_text(r, TAM[i]);
        lv_obj_set_radio_button(r, true);  /* LVGL marca solo uno del grupo */
        lv_obj_set_style_radius(r, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        if (i == 1) lv_obj_add_state(r, LV_STATE_CHECKED);
    }

    c = tarjeta(p, "Interruptores", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *f = fila(c);
    lv_obj_t *sw = lv_switch_create(f);
    lv_obj_set_size(sw, lv_dpx(70), lv_dpx(38));
    lv_obj_add_event_cb(sw, al_interruptor, LV_EVENT_VALUE_CHANGED, NULL);
    etiqueta(f, "Enciende el LED");
    led = lv_led_create(f);
    lv_obj_set_size(led, lv_dpx(28), lv_dpx(28));
    lv_led_set_color(led, lv_color_hex(0xB0B0B0));  /* encendido: claro con halo; apagado: oscuro */
    lv_led_off(led);
    f = fila(c);
    sw = lv_switch_create(f);
    lv_obj_set_size(sw, lv_dpx(70), lv_dpx(38));
    lv_obj_add_state(sw, LV_STATE_CHECKED);
    etiqueta(f, "Encendido de inicio");

    c = tarjeta(p, "Deslizador", LV_FLEX_FLOW_COLUMN);
    f = fila(c);
    lv_obj_t *s = lv_slider_create(f);
    lv_obj_set_flex_grow(s, 1);
    lv_obj_set_height(s, lv_dpx(14));
    lv_obj_set_style_margin_hor(s, lv_dpx(14), 0);
    lv_slider_set_value(s, 40, LV_ANIM_OFF);
    lv_obj_add_event_cb(s, al_deslizar, LV_EVENT_VALUE_CHANGED, NULL);
    etq_desliz = etiqueta(f, "40 %");
    lv_obj_set_width(etq_desliz, lv_dpx(70));
}

/* ------------------------------------------------------------------ */
/* Pestaña 2: Medidores                                                */
/* ------------------------------------------------------------------ */

static lv_obj_t *arco, *etq_arco, *barra, *escala, *aguja, *etq_aguja;
static int valor_aguja = 60;

static void al_arco(lv_event_t *e) {
    (void)e;
    int v = (int)lv_arc_get_value(arco);
    lv_label_set_text_fmt(etq_arco, "%d %%", v);
    lv_bar_set_value(barra, v, LV_ANIM_ON);
}

static void poner_aguja(void) {
    lv_scale_set_line_needle_value(escala, aguja, lv_dpx(120), valor_aguja);
    lv_label_set_text_fmt(etq_aguja, "%d km/h", valor_aguja);
}

static void al_aguja(lv_event_t *e) {
    int paso = (int)(intptr_t)lv_event_get_user_data(e);
    valor_aguja += paso;
    if (valor_aguja < 0) valor_aguja = 0;
    if (valor_aguja > 120) valor_aguja = 120;
    poner_aguja();
}

static void pestana_medidores(lv_obj_t *p) {
    columna(p);

    /* Arco que se arrastra con el dedo y mueve la barra */
    lv_obj_t *c = tarjeta(p, "Arco y barra de progreso", LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    arco = lv_arc_create(c);
    lv_obj_set_size(arco, lv_dpx(220), lv_dpx(220));
    lv_arc_set_value(arco, 65);
    lv_obj_set_style_arc_width(arco, lv_dpx(16), LV_PART_MAIN);
    lv_obj_set_style_arc_width(arco, lv_dpx(16), LV_PART_INDICATOR);
    lv_obj_add_event_cb(arco, al_arco, LV_EVENT_VALUE_CHANGED, NULL);
    etq_arco = lv_label_create(arco);
    lv_obj_set_style_text_font(etq_arco, f_titulo, 0);
    lv_obj_center(etq_arco);
    barra = lv_bar_create(c);
    lv_obj_set_size(barra, LV_PCT(100), lv_dpx(22));
    lv_bar_set_value(barra, 65, LV_ANIM_OFF);
    lv_label_set_text(etq_arco, "65 %");

    /* Indicador redondo con aguja */
    c = tarjeta(p, "Indicador", LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    escala = lv_scale_create(c);
    lv_obj_set_size(escala, lv_dpx(300), lv_dpx(300));
    lv_scale_set_mode(escala, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(escala, 0, 120);
    lv_scale_set_total_tick_count(escala, 25);
    lv_scale_set_major_tick_every(escala, 4);
    lv_scale_set_label_show(escala, true);
    lv_scale_set_angle_range(escala, 270);
    lv_scale_set_rotation(escala, 135);
    lv_obj_set_style_length(escala, lv_dpx(8), LV_PART_ITEMS);
    lv_obj_set_style_length(escala, lv_dpx(16), LV_PART_INDICATOR);
    lv_obj_set_style_line_width(escala, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_width(escala, 4, LV_PART_INDICATOR);
    aguja = lv_line_create(escala);
    lv_obj_set_style_line_width(aguja, lv_dpx(5), 0);
    lv_obj_set_style_line_rounded(aguja, true, 0);
    lv_obj_t *f = fila(c);
    lv_obj_set_flex_align(f, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(boton(f, LV_SYMBOL_MINUS), al_aguja, LV_EVENT_CLICKED, (void *)(intptr_t)-10);
    etq_aguja = etiqueta(f, "");
    lv_obj_add_event_cb(boton(f, LV_SYMBOL_PLUS), al_aguja, LV_EVENT_CLICKED, (void *)(intptr_t)10);
    poner_aguja();

    /* Gráficas */
    c = tarjeta(p, "Gráfica de líneas", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *g = lv_chart_create(c);
    lv_obj_set_size(g, LV_PCT(100), lv_dpx(200));
    lv_chart_set_type(g, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(g, 12);
    lv_chart_set_div_line_count(g, 5, 6);
    lv_chart_series_t *s1 = lv_chart_add_series(g, lv_color_black(), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_series_t *s2 = lv_chart_add_series(g, lv_color_hex(0x909090), LV_CHART_AXIS_PRIMARY_Y);
    static const int32_t V1[] = {20, 35, 30, 50, 45, 60, 58, 70, 66, 80, 75, 90};
    static const int32_t V2[] = {10, 15, 25, 20, 35, 30, 40, 38, 50, 45, 55, 60};
    for (int i = 0; i < 12; i++) {
        lv_chart_set_next_value(g, s1, V1[i]);
        lv_chart_set_next_value(g, s2, V2[i]);
    }

    c = tarjeta(p, "Gráfica de barras", LV_FLEX_FLOW_COLUMN);
    g = lv_chart_create(c);
    lv_obj_set_size(g, LV_PCT(100), lv_dpx(200));
    lv_chart_set_type(g, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(g, 7);
    lv_chart_set_div_line_count(g, 5, 0);
    s1 = lv_chart_add_series(g, lv_color_hex(0x404040), LV_CHART_AXIS_PRIMARY_Y);
    static const int32_t V3[] = {40, 65, 30, 80, 55, 90, 70};
    for (int i = 0; i < 7; i++) lv_chart_set_next_value(g, s1, V3[i]);
    etiqueta(c, "Lun   Mar   Mié   Jue   Vie   Sáb   Dom");
}

/* ------------------------------------------------------------------ */
/* Pestaña 3: Entrada                                                  */
/* ------------------------------------------------------------------ */

static lv_obj_t *giro;

/* El teclado aparece al tocar un campo y se va con ↵ (campo de una línea) o al
   tocar fuera. Va en la maquetación, debajo de las pestañas: al aparecer las
   encoge y el campo queda siempre a la vista. */
static void al_campo(lv_event_t *e) {
    lv_event_code_t cod = lv_event_get_code(e);
    lv_obj_t *ta = lv_event_get_target(e);
    if (cod == LV_EVENT_FOCUSED || cod == LV_EVENT_CLICKED) {
        if (lv_obj_is_hidden(teclado) || kt_get_campo(teclado) != ta) {
            kt_set_campo(teclado, ta);
            lv_obj_set_hidden(teclado, false);
            lv_obj_update_layout(lv_screen_active());
        }
        lv_obj_scroll_to_view_recursive(ta, LV_ANIM_OFF);  /* sin animación: un refresco */
    } else if (cod == LV_EVENT_DEFOCUSED) {
        ocultar_teclado();
    }
}

static void al_teclado(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_READY) {
        lv_obj_t *ta = kt_get_campo(teclado);
        if (ta) lv_obj_remove_state(ta, LV_STATE_FOCUSED);
        ocultar_teclado();
    }
}

static void al_giro(lv_event_t *e) {
    int paso = (int)(intptr_t)lv_event_get_user_data(e);
    if (paso > 0) lv_spinbox_increment(giro);
    else lv_spinbox_decrement(giro);
}

static void pestana_entrada(lv_obj_t *p) {
    columna(p);

    lv_obj_t *c = tarjeta(p, "Campos de texto", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *ta = lv_textarea_create(c);
    lv_obj_set_width(ta, LV_PCT(100));
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, "Tu nombre");
    lv_obj_add_event_cb(ta, al_campo, LV_EVENT_ALL, NULL);
    ta = lv_textarea_create(c);
    lv_obj_set_size(ta, LV_PCT(100), lv_dpx(130));
    lv_textarea_set_placeholder_text(ta, "Una nota de varias líneas…");
    lv_obj_add_event_cb(ta, al_campo, LV_EVENT_ALL, NULL);

    c = tarjeta(p, "Lista desplegable", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *dd = lv_dropdown_create(c);
    lv_obj_set_width(dd, LV_PCT(100));
    lv_dropdown_set_options(dd, "Génesis\nÉxodo\nLevítico\nNúmeros\nDeuteronomio\nJosué\nJueces\nRut");
    lv_obj_add_event_cb(dd, al_quitar_capa, LV_EVENT_CANCEL, NULL);  /* se cerró la lista */

    c = tarjeta(p, "Rodillo y selector numérico", LV_FLEX_FLOW_ROW);
    lv_obj_t *r = lv_roller_create(c);
    lv_roller_set_options(r, "Enero\nFebrero\nMarzo\nAbril\nMayo\nJunio\nJulio\nAgosto\n"
                             "Septiembre\nOctubre\nNoviembre\nDiciembre", LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(r, 3);
    lv_roller_set_selected(r, 11, LV_ANIM_OFF);
    lv_obj_t *col = lv_obj_create(c);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(col, lv_dpx(8), 0);
    lv_obj_add_event_cb(boton(col, LV_SYMBOL_MINUS), al_giro, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    giro = lv_spinbox_create(col);
    lv_spinbox_set_range(giro, 0, 999);
    lv_spinbox_set_digit_format(giro, 3, 0);
    lv_spinbox_set_value(giro, 150);
    lv_spinbox_set_step(giro, 1);
    lv_obj_set_width(giro, lv_dpx(90));
    lv_obj_add_event_cb(boton(col, LV_SYMBOL_PLUS), al_giro, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    c = tarjeta(p, "Calendario", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *cal = lv_calendar_create(c);
    lv_obj_set_size(cal, LV_PCT(100), lv_dpx(400));
    time_t ahora = time(NULL);
    struct tm *h = localtime(&ahora);
    lv_calendar_set_today_date(cal, h->tm_year + 1900, h->tm_mon + 1, h->tm_mday);
    lv_calendar_set_month_shown(cal, h->tm_year + 1900, h->tm_mon + 1);
    static const char *DIAS[] = {"Do", "Lu", "Ma", "Mi", "Ju", "Vi", "Sá"};
    lv_calendar_set_day_names(cal, DIAS);
    lv_calendar_add_header_arrow(cal);
}

/* ------------------------------------------------------------------ */
/* Pestaña 4: Listas                                                   */
/* ------------------------------------------------------------------ */

static void al_cerrar_dialogo(lv_event_t *e) {
    lv_msgbox_close_async(lv_event_get_user_data(e));
}

/* Al quitar una capa (diálogo con su fondo gris, lista desplegable, teclado)
   el refresco parcial deja tramas y velos en la tinta: refresco completo. */
static void al_quitar_capa(lv_event_t *e) {
    (void)e;
    kp_limpiar();
}

/* Cuadro de diálogo a la medida de la pantalla. El tema da a la cabecera y al
   pie una altura fija de LV_DPI_DEF/3 (~43 px), pensada para ~130 ppp: en
   300 ppp el botón del pie queda aplastado. Aquí se agrandan con lv_dpx(). */
static void dialogo(const char *titulo, const char *texto) {
    lv_obj_t *m = lv_msgbox_create(NULL);
    lv_obj_set_width(m, LV_PCT(85));
    /* se cierre con la X o con «Cerrar», el diálogo se borra: limpiar entonces */
    lv_obj_add_event_cb(m, al_quitar_capa, LV_EVENT_DELETE, NULL);

    lv_obj_t *t = lv_msgbox_add_title(m, titulo);
    lv_obj_set_style_text_font(t, f_titulo, 0);
    lv_obj_t *x = lv_msgbox_add_close_button(m);
    lv_obj_set_width(x, lv_dpx(60));
    lv_obj_t *cab = lv_msgbox_get_header(m);
    lv_obj_set_height(cab, lv_dpx(70));
    lv_obj_set_style_pad_hor(cab, lv_dpx(16), 0);
    lv_obj_set_style_pad_ver(cab, lv_dpx(8), 0);

    lv_msgbox_add_text(m, texto);
    lv_obj_set_style_pad_all(lv_msgbox_get_content(m), lv_dpx(20), 0);

    lv_obj_t *b = lv_msgbox_add_footer_button(m, "Cerrar");
    lv_obj_set_style_pad_hor(b, lv_dpx(30), 0);
    lv_obj_add_event_cb(b, al_cerrar_dialogo, LV_EVENT_CLICKED, m);
    lv_obj_t *pie = lv_msgbox_get_footer(m);
    lv_obj_set_height(pie, lv_dpx(80));
    lv_obj_set_style_pad_all(pie, lv_dpx(10), 0);
    lv_obj_set_flex_align(pie, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
}

static void al_elegir(lv_event_t *e) {
    dialogo("Elegiste", lv_event_get_user_data(e));
}

/* Lista hecha con una columna flex (lv_list está obsoleto en LVGL 9.6) */
static void lista_titulo(lv_obj_t *lista, const char *texto) {
    lv_obj_t *l = lv_label_create(lista);
    lv_label_set_text(l, texto);
    lv_obj_set_style_text_opa(l, LV_OPA_60, 0);
    lv_obj_set_style_pad_top(l, lv_dpx(8), 0);
}

static void lista_entrada(lv_obj_t *lista, const char *icono, const char *texto) {
    lv_obj_t *b = lv_button_create(lista);
    lv_obj_set_width(b, LV_PCT(100));
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(b, lv_dpx(16), 0);
    lv_obj_set_style_pad_ver(b, lv_dpx(12), 0);
    /* aspecto de fila de lista, no de botón: fondo claro y raya abajo */
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_text_color(b, lv_color_black(), 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_radius(b, 0, 0);
    lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0xD0D0D0), LV_STATE_PRESSED);
    lv_label_set_text(lv_label_create(b), icono);
    lv_label_set_text(lv_label_create(b), texto);
    lv_obj_add_event_cb(b, al_elegir, LV_EVENT_CLICKED, (void *)texto);
}

static void al_mensaje(lv_event_t *e) {
    (void)e;
    dialogo("Mensaje", "Así se ve un cuadro de diálogo de LVGL en la pantalla del Kindle. "
                       "Se cierra con «Cerrar» o con la X de la esquina.");
}

static void pestana_listas(lv_obj_t *p) {
    columna(p);

    lv_obj_t *c = tarjeta(p, "Lista con iconos", LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 0, 0);
    lista_titulo(c, "Archivos");
    lista_entrada(c, LV_SYMBOL_FILE, "Notas del sermón");
    lista_entrada(c, LV_SYMBOL_DIRECTORY, "Estudios");
    lista_entrada(c, LV_SYMBOL_IMAGE, "Mapas bíblicos");
    lista_entrada(c, LV_SYMBOL_AUDIO, "Himnos");
    lista_titulo(c, "Ajustes");
    lista_entrada(c, LV_SYMBOL_WIFI, "Red");
    lista_entrada(c, LV_SYMBOL_BATTERY_3, "Batería");
    lista_entrada(c, LV_SYMBOL_SETTINGS, "Preferencias");

    c = tarjeta(p, "Tabla", LV_FLEX_FLOW_COLUMN);
    lv_obj_t *t = lv_table_create(c);
    lv_obj_set_width(t, LV_PCT(100));
    lv_table_set_column_count(t, 2);
    static const char *TABLA[][2] = {
        {"Libro", "Capítulos"}, {"Génesis", "50"}, {"Salmos", "150"},
        {"Isaías", "66"}, {"Juan", "21"}, {"Apocalipsis", "22"},
    };
    for (unsigned i = 0; i < sizeof TABLA / sizeof TABLA[0]; i++) {
        lv_table_set_cell_value(t, i, 0, TABLA[i][0]);
        lv_table_set_cell_value(t, i, 1, TABLA[i][1]);
    }
    lv_obj_set_scrollable(t, false);  /* la tabla cabe entera: que no se mueva de lado */
    int32_t ancho = lv_display_get_horizontal_resolution(lv_display_get_default()) - lv_dpx(110);
    lv_table_set_column_width(t, 0, ancho * 6 / 10);
    lv_table_set_column_width(t, 1, ancho * 4 / 10);

    c = tarjeta(p, "Cuadro de diálogo", LV_FLEX_FLOW_ROW);
    lv_obj_add_event_cb(boton(c, "Mostrar mensaje"), al_mensaje, LV_EVENT_CLICKED, NULL);
}

/* ------------------------------------------------------------------ */

/* El contenedor de las pestañas siempre en la activa, sin animación. Sustituye
   al manejador propio del tabview, que al acabar cualquier desplazamiento del
   contenedor (también los de «desplazar al enfocar») recalculaba la pestaña por
   la posición y la cambiaba con animación: saltos de pestaña al deslizar en vertical. */
static void al_mover_contenido(lv_event_t *e) {
    lv_obj_t *tv = lv_event_get_user_data(e);
    lv_tabview_set_active(tv, lv_tabview_get_tab_active(tv), LV_ANIM_OFF);
}

/* Al tocar otra pestaña en la barra, el teclado se esconde */
static void al_cambiar_pestana(lv_event_t *e) {
    /* el calendario reenvía hacia arriba su «valor cambiado»: solo el del tabview */
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) return;
    ocultar_teclado();
}

/* Deslizar a izquierda o derecha cambia de pestaña sin animación. Se ignoran
   los gestos que nacen en controles que ya se arrastran de lado. */
static void al_gesto(lv_event_t *e) {
    /* tras LV_EVENT_GESTURE llega también LV_EVENT_GESTURE_LEFT/RIGHT/…: solo uno */
    if (lv_event_get_code(e) != LV_EVENT_GESTURE) return;
    lv_obj_t *origen = lv_indev_get_active_obj();  /* el control que se tocó */
    if (lv_obj_check_type(origen, &lv_slider_class) || lv_obj_check_type(origen, &lv_arc_class) ||
        lv_obj_check_type(origen, &lv_switch_class) || lv_obj_check_type(origen, &lv_buttonmatrix_class) ||
        lv_obj_check_type(origen, &lv_roller_class))
        return;
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
    lv_obj_t *tv = lv_event_get_current_target(e);
    int32_t n = (int32_t)lv_tabview_get_tab_count(tv);
    int32_t i = (int32_t)lv_tabview_get_tab_active(tv);
    if (dir == LV_DIR_LEFT && i + 1 < n) i++;
    else if (dir == LV_DIR_RIGHT && i > 0) i--;
    else return;
    lv_tabview_set_active(tv, (uint32_t)i, LV_ANIM_OFF);
    lv_indev_wait_release(lv_indev_active());  /* que el deslizamiento no acabe en clic */
    ocultar_teclado();                         /* el teclado no sigue a la otra pestaña */
}

void vitrina_crear(const lv_font_t *normal, const lv_font_t *titulo, const lv_font_t *letra_tecla,
                   const lv_font_t *letra_especial, lv_event_cb_t al_salir) {
    f_normal = normal;
    f_titulo = titulo;
    lv_display_t *disp = lv_display_get_default();
    /* Tema claro en grises: en tinta electrónica los colores salen como gris */
    lv_display_set_theme(disp, lv_theme_default_init(disp, lv_color_hex(0x303030),
                                                     lv_color_hex(0x808080), false, normal));

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_text_font(scr, normal, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_row(scr, 0, 0);

    /* Cabecera */
    lv_obj_t *cab = lv_obj_create(scr);
    lv_obj_set_size(cab, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(cab, 0, 0);
    lv_obj_set_style_border_side(cab, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_pad_hor(cab, lv_dpx(16), 0);
    lv_obj_set_style_pad_ver(cab, lv_dpx(8), 0);
    lv_obj_set_flex_flow(cab, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cab, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(cab, false);
    lv_obj_t *tit = lv_label_create(cab);
    lv_label_set_text_fmt(tit, "Vitrina LVGL %d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR);
    lv_obj_set_style_text_font(tit, titulo, 0);
    lv_obj_add_event_cb(boton(cab, LV_SYMBOL_CLOSE " Salir"), al_salir, LV_EVENT_CLICKED, NULL);

    /* Pestañas abajo */
    lv_obj_t *tv = lv_tabview_create(scr);
    lv_obj_set_width(tv, LV_PCT(100));
    lv_obj_set_flex_grow(tv, 1);
    lv_tabview_set_tab_bar_position(tv, LV_DIR_BOTTOM);
    lv_tabview_set_tab_bar_size(tv, lv_dpx(60));
    pestana_controles(lv_tabview_add_tab(tv, "Controles"));
    pestana_medidores(lv_tabview_add_tab(tv, "Medidores"));
    pestana_entrada(lv_tabview_add_tab(tv, "Entrada"));
    pestana_listas(lv_tabview_add_tab(tv, "Listas"));

    /* En tinta, arrastrar las pestañas de lado y que se animen hasta encajar
       obliga a refrescar sin parar. El contenido deja de moverse de lado y un
       deslizamiento horizontal cambia de pestaña de golpe, en un solo refresco
       (igual que tocar la barra de pestañas). */
    lv_obj_t *cont = lv_tabview_get_content(tv);
    lv_obj_set_scrollable(cont, false);
    /* El tabview registra en el contenedor un mismo manejador para LAYOUT_CHANGED
       y SCROLL_END (el primero de la lista); se quita y se pone el nuestro */
    if (lv_obj_get_event_count(cont) > 0)
        lv_obj_remove_event_cb(cont, lv_event_dsc_get_cb(lv_obj_get_event_dsc(cont, 0)));
    lv_obj_add_event_cb(cont, al_mover_contenido, LV_EVENT_LAYOUT_CHANGED, tv);
    lv_obj_add_event_cb(cont, al_mover_contenido, LV_EVENT_SCROLL_END, tv);
    /* LVGL entrega el gesto al primer antecesor que no lo burbujea; por defecto
       todos lo burbujean y se perdería: el tabview se queda con él */
    lv_obj_set_gesture_bubble(tv, false);
    lv_obj_add_event_cb(tv, al_gesto, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(tv, al_cambiar_pestana, LV_EVENT_VALUE_CHANGED, NULL);

    /* El diálogo y la lista desplegable abierta van en la capa superior, que no
       hereda la letra de la pantalla: sin esto salen en Montserrat 14 sin tildes */
    lv_obj_set_style_text_font(lv_layer_top(), normal, 0);

    /* Teclado en pantalla, escondido hasta tocar un campo */
    teclado = kt_crear(scr, letra_tecla, letra_especial);
    lv_obj_add_event_cb(teclado, al_teclado, LV_EVENT_READY, NULL);
    lv_obj_set_hidden(teclado, true);
}
