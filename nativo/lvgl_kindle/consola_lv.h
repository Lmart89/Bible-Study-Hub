#ifndef CONSOLA_LV_H
#define CONSOLA_LV_H

#include "lvgl.h"

/* Crea la Consola con LVGL en la pantalla activa.
   normal/titulo/grande: letras ya escaladas a los ppp; al_salir: lo llama «Salir». */
void consola_crear(const lv_font_t *normal, const lv_font_t *titulo, const lv_font_t *grande,
                   lv_event_cb_t al_salir);

/* Al cerrar la app: reanuda lo que se pausó desde la consola */
void consola_salir(void);

#endif
