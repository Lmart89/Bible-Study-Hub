/* Motor de texto del boceto de BSH con LVGL: maqueta bloques de texto (los versículos de un
   capítulo, o los párrafos de un comentario o un artículo de diccionario) en páginas,
   justificado o a la izquierda, y los pinta en un objeto de LVGL. Sustituye al
   ScrollHtmlWidget (MuPDF) de la app de KOReader. Cada vista es independiente: el lector, el
   comentario y el diccionario tienen la suya.

   El texto de cada bloque llega con marcas de un byte: \x01 cursiva, \x02 fin de cursiva,
   \x03 negrita, \x04 fin de negrita, \x05 salto de línea, y los enlaces (subrayados) como
   \x06 href \x07 texto \x08. Los punteros deben seguir vivos
   mientras se muestre (no se copian). */
#pragma once
#include "lvgl.h"

typedef struct {
    int num;          /* número del versículo (en negrita delante); 0 = sin número */
    int fin_parrafo;  /* 1: un renglón entero después (si no, medio) */
    const char *txt;  /* con marcas, terminado en \0 */
} BtVerso;

typedef struct {
    const lv_font_t *f[4];      /* 0 normal, 1 negrita, 2 cursiva, 3 negrita cursiva */
    const lv_font_t *titulo;    /* el título de la primera página («Juan 1») */
    int letra_px;               /* tamaño de la letra (para los espacios entre párrafos) */
    int interlineado;           /* en centésimas: 145 = 1.45 */
    int justificar;             /* 0: a la izquierda */
} BtEstilo;

typedef struct BtVista BtVista;

BtVista *bt_crear(lv_obj_t *padre);   /* se libera sola al borrar su objeto */
lv_obj_t *bt_obj(BtVista *v);
/* Maqueta (el objeto ya debe tener su tamaño). Devuelve los ms que tardó. */
int bt_cargar(BtVista *v, const char *titulo, const BtVerso *b, int n, const BtEstilo *e);
int bt_paginas(BtVista *v);
int bt_pagina(BtVista *v);                 /* desde 0 */
void bt_ir_pagina(BtVista *v, int p);      /* repinta solo el texto */
int bt_pagina_de_verso(BtVista *v, int num);
int bt_verso_en(BtVista *v, int32_t x, int32_t y);   /* coordenadas de pantalla; 0 si ninguno */
/* el enlace tocado (con margen para el dedo): puntero al href, que termina en \x07; detrás va el
   texto visible del enlace hasta \x08. NULL si no hay ninguno cerca. */
const char *bt_enlace_en(BtVista *v, int32_t x, int32_t y);
void bt_seleccionar(BtVista *v, int num);  /* 0 = ninguno; repinta */
int bt_seleccionado(BtVista *v);

/* HTML de un módulo (comentario, diccionario) → bloques con marcas. Devuelve cuántos bloques
   dejó en *bloques (en un búfer nuevo que hay que liberar con free(*buf) y free(*bloques)). */
int bt_html_a_bloques(const char *html, BtVerso **bloques, char **buf);
