#ifndef KINDLE_PANTALLA_H
#define KINDLE_PANTALLA_H

#include "lvgl.h"

/* Abre /dev/fb0 y crea la pantalla de LVGL (L8, refresco parcial de tinta). */
lv_display_t *kp_crear(void);
/* Devuelve la pantalla que había al abrir y cierra el framebuffer. */
void kp_cerrar(void);
/* Cierra el framebuffer sin devolver la copia guardada (para reiniciar la app). */
void kp_cerrar_sin_restaurar(void);
int kp_ancho(void);
int kp_alto(void);
/* Estructura del EPDC que respondió: PW2, Zelda, Rex o einkfb. */
const char *kp_variante(void);
/* Pide un refresco completo GC16 (con parpadeo) de toda la pantalla en el
   próximo cuadro, para limpiar restos tras cerrar diálogos o menús. */
void kp_limpiar(void);
/* Espera a que termine el último refresco de tinta enviado. */
void kp_esperar(void);
/* 1 si el framebuffer ya no es lo que pintó la app (otro, p. ej. cvm, repintó) */
int kp_fb_ajeno(void);
/* vuelve a copiar al framebuffer lo último que pintó LVGL y refresca la pantalla */
void kp_fb_restaurar(void);

#endif
