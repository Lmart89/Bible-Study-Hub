/*
 * Lectura del sistema para la Consola con LVGL: datos del Kindle, procesos y
 * acciones sobre ellos (pausar, reanudar, terminar). Sacado de la Consola
 * original (nativo/consola/consola.c), sin nada de dibujo.
 */
#ifndef SISTEMA_H
#define SISTEMA_H

#include <stddef.h>

typedef struct {
    int pid, ppid, hilos, cat, nucleo;
    char estado;
    char comm[32];
    char nombre[64];    /* lo que se muestra */
    char cmd[256];      /* orden completa */
    const char *desc;
    unsigned long long tcpu;   /* utime + stime, en ticks */
    unsigned long long inicio; /* starttime, en ticks desde el arranque */
    unsigned long vsz;         /* bytes */
    long rss_kb;
    double cpu;                /* % en el último intervalo */
} Proc;

typedef struct {
    char so[96], cpu[96], kernel[96], modelo[64], disco[64], pantalla[48], tactil[64];
    int disco_pct;
} SisFijos;

/* Al abrir: datos fijos, batería, zona horaria y primera muestra */
void sis_iniciar(int ancho, int alto);
const SisFijos *sis_fijos(void);

/* Toma una muestra de los procesos (el % de CPU es desde la anterior) */
void sis_muestrear(void);
int sis_n_procs(void);
Proc *sis_proc(int i);
Proc *sis_proc_por_pid(int pid);
double sis_cpu_total(void);
long sis_hz(void);

void sis_memoria(long *usada_kb, long *total_kb);
int sis_bateria(char *estado, size_t tam, int *temp); /* capacidad en %, o -1 */
void sis_consumo(char *out, size_t tam);
void sis_ip_wifi(char *out, size_t tam);
double sis_encendido(void);   /* segundos */
long sis_desfase(void);       /* segundos respecto a UTC */
void sis_carga(char *out, size_t tam);

void sis_duracion(long s, char *out, size_t tam);
void sis_mem_txt(long kb, char *out, size_t tam);
const char *sis_cat_nombre(int cat);
const char *sis_cat_corto(int cat);
int sis_n_cat(void);
int sis_cat_nucleo(void);     /* la categoría de los hilos del núcleo */
const char *sis_estado_largo(char e);
const char *sis_estado_corto(char e);
void sis_usuario(int pid, char *out, size_t tam);
void sis_puertos(int pid, char *out, size_t tam, int *n_fd);

/* Acciones */
enum { SIS_LIBRE, SIS_DELICADO, SIS_PROTEGIDO };
enum { SIS_PAUSAR, SIS_REANUDAR, SIS_TERMINAR, SIS_FORZAR };
int sis_proteccion(const Proc *p, const char **motivo);
/* Hace la acción y deja en «aviso» lo que pasó. Devuelve 0 si salió bien. */
int sis_accion(int accion, int pid, unsigned long long inicio, char *aviso, size_t tam);
/* Al salir: reanuda lo que se pausó desde aquí */
void sis_reanudar_pausados(void);

#endif
