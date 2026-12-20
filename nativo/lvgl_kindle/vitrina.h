#ifndef VITRINA_H
#define VITRINA_H

#include "lvgl.h"

/* Crea la vitrina de widgets en la pantalla activa.
   normal/titulo: letras ya escaladas a los ppp; letra_tecla/letra_especial:
   las del teclado (letras y teclas como 123); al_salir: lo llama «Salir». */
void vitrina_crear(const lv_font_t *normal, const lv_font_t *titulo, const lv_font_t *letra_tecla,
                   const lv_font_t *letra_especial, lv_event_cb_t al_salir);

#endif
