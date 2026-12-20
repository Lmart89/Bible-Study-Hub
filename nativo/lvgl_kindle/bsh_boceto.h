/* Boceto de Bible Study Hub nativo con LVGL (BSH-LVGL): el lector de la Biblia. */
#pragma once
#include "lvgl.h"

void bshb_crear(void (*al_salir)(lv_event_t *));
void bshb_salir(void);   /* guarda la posición (main.c, al cerrar) */
/* La pantalla se apaga (botón de encendido, tapa o reposo): si=1 pinta la pantalla de
   suspensión de BSH sobre todo; si=0 la quita y repinta todo con un refresco completo. */
void bshb_dormir(int si);
int bshb_prueba(void);   /* BSH_PRUEBA=1: pinta y pasa páginas sin pantalla, con tiempos */
