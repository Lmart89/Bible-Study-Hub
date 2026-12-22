/* Interfaz de inicio de BSH-LVGL («BSH Inicio»): portada tipo tableta con
   Continuar leyendo, accesos rápidos, biblioteca de estudio y navegación inferior.
   Se monta sobre el lector en lv_layer_top(); ocultarla deja ver el lector. */
#pragma once
#include "lvgl.h"

void inicio_crear(int abrir);     /* crea la capa; abrir=1 la muestra en la página Inicio */
void inicio_mostrar(void);        /* la muestra y vuelve a la página Inicio */
void inicio_ocultar(void);        /* la oculta: queda el lector de abajo */
void inicio_pagina(int pagina);   /* 0 = Inicio, 1 = Estudiar */
int inicio_es_visible(void);
