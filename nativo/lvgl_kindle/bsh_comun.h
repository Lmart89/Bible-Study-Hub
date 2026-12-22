/* Lo que comparten las pantallas del boceto de BSH con LVGL (bsh_boceto.c: el lector, el
   panel, el selector y la ficha de ajustes; bsh_modulos.c: comentario y diccionario).
   Medidas en píxeles de la pantalla de 1072 de ancho (PW3, PW4), escaladas con U(). */
#pragma once
#include "lvgl.h"
#include "bsh_texto.h"
#include "sqlite3.h"

extern int ancho, alto;
#define U(v) ((int32_t)((v) * ancho / 1072))
#define NEGRO lv_color_black()
#define BLANCO lv_color_white()
#define ALTO_BARRA U(110)
/* versión de BSH-LVGL: la muestra «Acerca de» y la compara con GitHub; armar.py la copia a
   salida/lvglprueba/VERSION para bsh-actualizar.sh */
#define BSH_VERSION "1.0"

extern const char *LIBROS[66];
extern const lv_font_t *f_ui, *f_ui_b, *f_ref, *f_peq, *f_tit;
/* tamaños de las filas de opciones (como BSH Touch): sección, texto normal, negrita y título sans */
extern const lv_font_t *f_sec, *f_gr, *f_gr_b, *f_tit_s;
/* la letra de iconos (nerdfonts) de las filas */
extern const lv_font_t *f_ico, *f_est;

/* piezas de interfaz (bsh_boceto.c) */
lv_obj_t *caja(lv_obj_t *padre);
lv_obj_t *texto(lv_obj_t *padre, const lv_font_t *f, const char *t);
lv_obj_t *imagen(lv_obj_t *padre, const lv_image_dsc_t *d, lv_color_t color);
lv_obj_t *boton(lv_obj_t *padre, int w, int h, const char *t, const lv_font_t *f, int lleno,
                lv_event_cb_t cb, void *dato);
lv_obj_t *boton_icono(lv_obj_t *padre, const lv_image_dsc_t *ic, lv_event_cb_t cb, void *dato);
/* Lista con desplazamiento por paginas (como KOReader: deslizar pasa de pagina, sin arrastre
   continuo). «vista» recorta el contenido; el contenido se arma en «contenido»; la barra de
   scroll es hija de «vista» y no se mueve. */
typedef struct ListaPag {
    lv_obj_t *vista;
    lv_obj_t *contenido;
    lv_obj_t *pista, *pulgar;
    int pag, paginas, paso;
    struct ListaPag *sig;
} ListaPag;

/* Crea la vista (en padre, x, y, w, h) y su contenido. La barra va a «barra_der» px del borde
   derecho de la vista, con «barra_ancho» de ancho (0 = sin barra). Devuelve el contenido. */
lv_obj_t *lista_pag_crear(ListaPag *l, lv_obj_t *padre, int x, int y, int w, int h,
                          int barra_der, int barra_ancho);
void lista_pag_actualizar(ListaPag *l);   /* tras llenar el contenido: mide, cuenta paginas y barra */
void lista_pag_ir(ListaPag *l, int pag);  /* cambia de pagina sin animacion */

void avisar(const char *txt);
void pintar_estado(lv_timer_t *t);
void crear_estado(lv_obj_t *barra);
void restaurar_estado_lector(void);

/* el texto de los módulos con las letras y ajustes del lector, y dónde va en la pantalla */
void estilo_texto(BtEstilo *e);
void estilo_texto_mod(BtEstilo *e);
void colocar_vista(lv_obj_t *o, int alto_pie);
/* una letra Noto Sans nueva (negrita o normal), en px de la pantalla de 1072; NULL si falla */
const lv_font_t *fuente_sans(int px_1072, int negrita);
/* letras de la interfaz: Noto Serif (titulares) e Inter (peso 0 normal, 1 seminegrita, 2 negrita) */
const lv_font_t *fuente_serif(int px_1072, int negrita);
const lv_font_t *fuente_inter(int px_1072, int peso);
/* ficha de Ajustes de lectura en una sección: 0 = Biblia, 1 = Otros módulos (bsh_boceto.c) */
void abrir_ajustes_lectura(int seccion);

/* el pasaje del lector: verso 0 = ninguno elegido (todo el capítulo) */
void pasaje_actual(int *libro, int *cap, int *verso);
/* texto sin marcas del versículo elegido o, si no hay, del capítulo (malloc: liberar) */
char *texto_pasaje(void);
/* versículos desde..hasta (desde 0 = el capítulo entero) para la vista previa; liberar *v y *buf */
int versos_pasaje(int libro, int cap, int desde, int hasta, BtVerso **v, char **buf);
void ir_a_verso(int libro, int cap, int verso);
/* página actual (1..N) y total de páginas del capítulo abierto en el lector */
void lector_pagina_info(int *pagina, int *paginas);

/* Búsqueda en la Biblia (FTS5), en bsh_boceto.c. «q» es la consulta FTS5 (palabras entre
   comillas). Llena hasta «max» filas de la página (desde 0) y devuelve el total; -1 si falla
   (el motivo queda en err). El extracto lleva \x01 y \x02 alrededor de lo encontrado. */
typedef struct {
    int libro, cap, verso;
    char extracto[600];
} BusFila;
int biblia_buscar(const char *q, int libro_desde, int libro_hasta, int pagina, int max, BusFila *filas,
                  int *n_filas, char *err, size_t nerr);

/* bsh_modulos.c */
void abrir_comentario(void);
void abrir_diccionario(void);
void abrir_busqueda(void);
void abrir_favoritos(void);
void abrir_favoritos_estrella(void);   /* guardar/quitar el versículo resaltado en las listas */
void abrir_notas(void);
void abrir_devocional(void);
void abrir_ajustes_avanzados(void);
void prueba_modulos(void);
void salir_app(void);
void bsh_reiniciar(void);   /* main.c: guarda y vuelve a lanzar la app */
