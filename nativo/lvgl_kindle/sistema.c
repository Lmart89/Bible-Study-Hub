/*
 * Lectura del sistema para la Consola con LVGL. Las funciones vienen de la
 * Consola original (nativo/consola/consola.c) y el diccionario de procesos es
 * el mismo (nativo/consola/procesos.h).
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <linux/input.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "procesos.h"
#include "sistema.h"

/* ================================================================== */
/* Utilidades de lectura                                                */
/* ================================================================== */

static int leer(const char *ruta, char *buf, size_t tam) {
    FILE *f = fopen(ruta, "r");
    if (!f) { buf[0] = 0; return -1; }
    size_t n = fread(buf, 1, tam - 1, f);
    fclose(f);
    buf[n] = 0;
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == ' ')) buf[--n] = 0;
    return 0;
}

static long leer_num(const char *ruta, long def) {
    char b[64];
    if (leer(ruta, b, sizeof b) < 0 || !b[0]) return def;
    return strtol(b, NULL, 10);
}

/* Busca «clave» en un archivo tipo /proc/meminfo o cpuinfo y copia lo que sigue a ':' */
static int campo(const char *ruta, const char *clave, char *out, size_t tam) {
    FILE *f = fopen(ruta, "r");
    char l[256];
    out[0] = 0;
    if (!f) return -1;
    while (fgets(l, sizeof l, f)) {
        if (strncmp(l, clave, strlen(clave)) == 0) {
            char *p = strchr(l, ':');
            if (!p) continue;
            p++;
            while (*p == ' ' || *p == '\t') p++;
            p[strcspn(p, "\n")] = 0;
            snprintf(out, tam, "%s", p);
            fclose(f);
            return 0;
        }
    }
    fclose(f);
    return -1;
}

static long meminfo_kb(const char *clave) {
    char b[64];
    if (campo("/proc/meminfo", clave, b, sizeof b) < 0) return -1;
    return strtol(b, NULL, 10);
}

/* Memoria en uso (kB) y total; sin MemAvailable (kernel < 3.14) usa Free+Buffers+Cached */
void sis_memoria(long *usada, long *total) {
    long mt = meminfo_kb("MemTotal"), ma = meminfo_kb("MemAvailable");
    if (ma < 0) {
        long fr = meminfo_kb("MemFree"), bu = meminfo_kb("Buffers"), ca = meminfo_kb("Cached");
        ma = (fr > 0 ? fr : 0) + (bu > 0 ? bu : 0) + (ca > 0 ? ca : 0);
    }
    *total = mt > 0 ? mt : 1;
    *usada = mt - ma;
}

static void tam_legible(double bytes, char *out, size_t tam) {
    if (bytes >= 1e9) snprintf(out, tam, "%.1f GB", bytes / 1e9);
    else snprintf(out, tam, "%.0f MB", bytes / 1e6);
}

void sis_duracion(long s, char *out, size_t tam) {
    long d = s / 86400, h = (s / 3600) % 24, m = (s / 60) % 60;
    if (d > 0) snprintf(out, tam, "%ld d %ld h %ld min", d, h, m);
    else if (h > 0) snprintf(out, tam, "%ld h %ld min", h, m);
    else if (m > 0) snprintf(out, tam, "%ld min %ld s", m, s % 60);
    else snprintf(out, tam, "%ld s", s);
}

double sis_encendido(void) {
    char b[64];
    if (leer("/proc/uptime", b, sizeof b) < 0) return 0;
    return atof(b);
}

void sis_carga(char *out, size_t tam) {
    char b[64];
    double a = 0, c = 0, d = 0;
    if (leer("/proc/loadavg", b, sizeof b) == 0) sscanf(b, "%lf %lf %lf", &a, &c, &d);
    snprintf(out, tam, "%.2f  %.2f  %.2f", a, c, d);
}

static const char *modelo(const char *cod) {
    static const struct { const char *c, *n; } t[] = {
        {"G000T6", "Paperwhite 4"}, {"G000T1", "Paperwhite 4"}, {"G000T2", "Paperwhite 4"},
        {"G000T3", "Paperwhite 4"}, {"G000T7", "Paperwhite 4"}, {"G000PP", "Paperwhite 4"},
        {"G090G1", "Paperwhite 3"}, {"G090G2", "Paperwhite 3"}, {"G090G4", "Paperwhite 3"},
        {"G0B0GA", "Paperwhite 3"}, {"90G1", "Paperwhite 3"},
        {"B00E", "Kindle 4"}, {"B023", "Kindle 4"}, {"9023", "Kindle 4"},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (strncmp(cod, t[i].c, strlen(t[i].c)) == 0) return t[i].n;
    return "Kindle";
}

void sis_ip_wifi(char *out, size_t tam) {
    struct ifaddrs *lista, *a;
    snprintf(out, tam, "sin conexión");
    if (getifaddrs(&lista) < 0) return;
    for (a = lista; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
        if (strcmp(a->ifa_name, "wlan0") != 0) continue;
        inet_ntop(AF_INET, &((struct sockaddr_in *)a->ifa_addr)->sin_addr, out, tam);
        break;
    }
    freeifaddrs(lista);
}

static int nucleos(void) {
    FILE *f = fopen("/proc/cpuinfo", "r");
    char l[256];
    int n = 0;
    if (!f) return 1;
    while (fgets(l, sizeof l, f)) if (strncmp(l, "processor", 9) == 0) n++;
    fclose(f);
    return n ? n : 1;
}

/* Nombre del táctil: el dispositivo de entrada con ABS_MT_POSITION_X */
static void nombre_tactil(char *out, size_t tam) {
    snprintf(out, tam, "sin táctil");
    for (int i = 0; i < 16; i++) {
        char ruta[32], nombre[64] = "";
        snprintf(ruta, sizeof ruta, "/dev/input/event%d", i);
        int fd = open(ruta, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        unsigned long bits[(ABS_MAX + 1 + 8 * sizeof(long) - 1) / (8 * sizeof(long))];
        memset(bits, 0, sizeof bits);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof bits), bits);
        int t = (bits[ABS_MT_POSITION_X / (8 * sizeof(long))] >> (ABS_MT_POSITION_X % (8 * sizeof(long)))) & 1;
        if (t) ioctl(fd, EVIOCGNAME(sizeof nombre), nombre);
        close(fd);
        if (t) { snprintf(out, tam, "%s", nombre[0] ? nombre : "sí"); return; }
    }
}

/* Carpeta de la batería en /sys/class/power_supply (la primera con capacity) */
static char dir_bat[160] = "";

static void buscar_bateria(void) {
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    if (!d) return;
    while ((e = readdir(d))) {
        char ruta[256];
        if (e->d_name[0] == '.') continue;
        snprintf(ruta, sizeof ruta, "/sys/class/power_supply/%s/capacity", e->d_name);
        if (leer_num(ruta, -1) < 0) continue;
        snprintf(dir_bat, sizeof dir_bat, "/sys/class/power_supply/%s/", e->d_name);
        break;
    }
    closedir(d);
}

static long bat_num(const char *archivo, long def) {
    char ruta[256];
    if (!dir_bat[0]) return def;
    snprintf(ruta, sizeof ruta, "%s%s", dir_bat, archivo);
    return leer_num(ruta, def);
}

/* Capacidad, estado y temperatura (°C) */
int sis_bateria(char *estado, size_t tam, int *temp) {
    int cap = -1;
    estado[0] = 0;
    *temp = -999;
    if (dir_bat[0]) {
        char ruta[256];
        cap = (int)bat_num("capacity", -1);
        snprintf(ruta, sizeof ruta, "%sstatus", dir_bat);
        leer(ruta, estado, tam);
        long t = bat_num("temp", -999);
        if (strstr(dir_bat, "max77696") && t > 0 && t < 200)
            *temp = (int)((t - 32) * 5 / 9); /* PW3: el max77696 da °F */
        else if (t > -40 && t < 90) *temp = (int)t;
        else if (t >= 100 && t < 900) *temp = (int)(t / 10);
    } else {
        /* K4/KT: /sys/devices/system/yoshi_battery («83%», temperatura en °F) */
        const char *yb = "/sys/devices/system/yoshi_battery/yoshi_battery0/";
        char ruta[160];
        snprintf(ruta, sizeof ruta, "%sbattery_capacity", yb);
        cap = (int)leer_num(ruta, -1);
        snprintf(ruta, sizeof ruta, "%sbattery_temperature", yb);
        long t = leer_num(ruta, -999);
        if (t > 0 && t < 200) *temp = (int)((t - 32) * 5 / 9);
        long carga = leer_num("/sys/devices/platform/fsl-usb2-udc/charging", -1);
        if (carga == 1) snprintf(estado, tam, "cargando");
        else if (carga == 0) snprintf(estado, tam, "descargando");
    }
    if (strcmp(estado, "Discharging") == 0) snprintf(estado, tam, "descargando");
    else if (strcmp(estado, "Charging") == 0) snprintf(estado, tam, "cargando");
    else if (strcmp(estado, "Full") == 0) snprintf(estado, tam, "llena");
    else if (strcmp(estado, "Not charging") == 0) snprintf(estado, tam, "sin cargar");
    return cap;
}

/* Consumo actual y tiempo estimado. PW4 da µA/µAh (estándar); PW3, mA/mAh.
   Se distingue por la magnitud de la carga. */
void sis_consumo(char *out, size_t tam) {
    long cur = bat_num("current_avg", 0);
    if (cur == 0) cur = bat_num("current_now", 0);
    long carga = bat_num("charge_now", -1), llena = bat_num("charge_full", -1);
    if (!dir_bat[0] || carga <= 0 || cur == 0) { snprintf(out, tam, "consumo: sin dato"); return; }
    if (carga > 20000) { cur /= 1000; carga /= 1000; llena /= 1000; } /* µ → m */
    char t[48];
    if (cur < 0) {
        long ma = -cur;
        if (ma == 0) ma = 1;
        sis_duracion(carga * 3600 / ma, t, sizeof t);
        snprintf(out, tam, "consumo %ld mA · quedan ~%s", ma, t);
    } else {
        long falta = llena > carga ? llena - carga : 0;
        sis_duracion(cur > 0 ? falta * 3600 / cur : 0, t, sizeof t);
        snprintf(out, tam, "cargando a %ld mA · llena en ~%s", cur, t);
    }
}

/* Desfase horario en segundos. La musl estática no entiende el TZif del Kindle,
   así que se lo preguntamos a «date» del sistema (p. ej. «-0500»). */
static long desfase = 0;

static long desfase_local(void) {
    char b[16] = "";
    FILE *p = popen("date +%z 2>/dev/null", "r");
    if (!p) return 0;
    if (!fgets(b, sizeof b, p)) b[0] = 0;
    pclose(p);
    if ((b[0] != '+' && b[0] != '-') || strlen(b) < 5) return 0;
    long h = (b[1] - '0') * 10 + (b[2] - '0'), m = (b[3] - '0') * 10 + (b[4] - '0');
    long s = h * 3600 + m * 60;
    return b[0] == '-' ? -s : s;
}

long sis_desfase(void) { return desfase; }

/* ================================================================== */
/* Datos fijos                                                          */
/* ================================================================== */

static SisFijos fijos;

const SisFijos *sis_fijos(void) { return &fijos; }

static void datos_fijos(int an, int al) {
    char usid[32], prettyver[128], hw[96], tmp[96];
    struct utsname un;
    uname(&un);
    leer("/proc/usid", usid, sizeof usid);
    usid[6] = 0;
    leer("/etc/prettyversion.txt", prettyver, sizeof prettyver);
    snprintf(fijos.so, sizeof fijos.so, "%s", prettyver[0] ? prettyver : "Kindle");
    fijos.so[strcspn(fijos.so, "(")] = 0;
    while (strlen(fijos.so) && fijos.so[strlen(fijos.so) - 1] == ' ') fijos.so[strlen(fijos.so) - 1] = 0;
    campo("/proc/cpuinfo", "Hardware", hw, sizeof hw);
    char *p = strstr(hw, "i.MX");
    char *q = strstr(hw, "MX5"); /* K4: «Amazon.com MX50 YOSHI Board» */
    if (p) snprintf(tmp, sizeof tmp, "%s", p);
    else if (q) snprintf(tmp, sizeof tmp, "i.%s", q);
    else snprintf(tmp, sizeof tmp, "%s", hw[0] ? hw : un.machine);
    tmp[strcspn(tmp, "(")] = 0;
    char *corte = strstr(tmp, " based"); /* PW3: «i.MX 6SoloLite based Wario Board» */
    if (corte) *corte = 0;
    corte = strstr(tmp, " Board");
    if (corte) *corte = 0;
    while (strlen(tmp) && tmp[strlen(tmp) - 1] == ' ') tmp[strlen(tmp) - 1] = 0;
    int n = nucleos();
    snprintf(fijos.cpu, sizeof fijos.cpu, "%s · %d núcleo%s", tmp, n, n == 1 ? "" : "s");
    snprintf(fijos.kernel, sizeof fijos.kernel, "%s %s", un.release, un.machine);
    snprintf(fijos.modelo, sizeof fijos.modelo, "%s (%s)", modelo(usid), usid[0] ? usid : "?");
    snprintf(fijos.pantalla, sizeof fijos.pantalla, "%dx%d · 8 bpp", an, al);
    nombre_tactil(fijos.tactil, sizeof fijos.tactil);
    struct statvfs sv;
    char t1[32], t2[32];
    snprintf(fijos.disco, sizeof fijos.disco, "?");
    if (statvfs("/mnt/us", &sv) == 0) {
        double tot = (double)sv.f_blocks * sv.f_frsize, lib = (double)sv.f_bavail * sv.f_frsize;
        tam_legible(tot - lib, t1, sizeof t1);
        tam_legible(tot, t2, sizeof t2);
        snprintf(fijos.disco, sizeof fijos.disco, "%s / %s", t1, t2);
        fijos.disco_pct = tot > 0 ? (int)((tot - lib) * 100 / tot) : 0;
    }
}

/* ================================================================== */
/* Procesos                                                             */
/* ================================================================== */

#define MAX_PROC 700

static Proc procs[MAX_PROC], previos[MAX_PROC];
static int n_procs = 0, n_previos = 0;
static unsigned long long total_prev = 0, ocioso_prev = 0;
static double cpu_total = 0;   /* % de CPU del sistema en el último intervalo */
static long HZ = 100;
static int hay_awesome = 0;

int sis_n_procs(void) { return n_procs; }
Proc *sis_proc(int i) { return &procs[i]; }
double sis_cpu_total(void) { return cpu_total; }
long sis_hz(void) { return HZ; }
const char *sis_cat_nombre(int cat) { return cat >= 0 && cat < N_CAT ? CAT_NOMBRE[cat] : "?"; }
const char *sis_cat_corto(int cat) { return cat >= 0 && cat < N_CAT ? CAT_CORTO[cat] : "?"; }
int sis_n_cat(void) { return N_CAT; }
int sis_cat_nucleo(void) { return CAT_NUCLEO; }

static const char *base(const char *ruta) {
    const char *b = strrchr(ruta, '/');
    return b ? b + 1 : ruta;
}

static const Conocido *buscar_conocido(const char *nombre) {
    for (size_t i = 0; i < sizeof CONOCIDOS / sizeof CONOCIDOS[0]; i++) {
        if (strcmp(CONOCIDOS[i].nombre, nombre) == 0) return &CONOCIDOS[i];
        /* comm se corta a 15 caracteres: «JunoStatusBarDr» */
        if (strlen(nombre) == 15 && strncmp(CONOCIDOS[i].nombre, nombre, 15) == 0) return &CONOCIDOS[i];
    }
    return NULL;
}

/* Pone nombre, categoría y descripción */
static void clasificar(Proc *p) {
    char arg0[128] = "";
    sscanf(p->cmd, "%127s", arg0);
    const char *b0 = base(arg0);

    if (!p->cmd[0] && p->pid != 1) {
        p->nucleo = 1;
        p->cat = CAT_NUCLEO;
        snprintf(p->nombre, sizeof p->nombre, "[%s]", p->comm);
        p->desc = "Hilo del núcleo (kernel): trabajo interno de Linux, sin programa propio.";
        return;
    }
    snprintf(p->nombre, sizeof p->nombre, "%s", b0[0] ? b0 : p->comm);

    /* Intérpretes: mostrar el script que corren */
    if (strcmp(b0, "sh") == 0 || strcmp(b0, "ash") == 0 || strcmp(b0, "bash") == 0 ||
        strcmp(p->comm, "sh") == 0) {
        const char *s = strstr(p->cmd, " /");
        if (strstr(p->cmd, "/proc/self/fd/")) {
            snprintf(p->nombre, sizeof p->nombre, "sh (upstart)");
            p->cat = CAT_SISTEMA;
            p->desc = "Intérprete de un servicio de upstart: el guion que arranca y vigila un servicio.";
            return;
        }
        if (s) {
            char script[128] = "";
            sscanf(s + 1, "%127s", script);
            snprintf(p->nombre, sizeof p->nombre, "sh: %s", base(script));
            p->cat = strncmp(script, "/mnt/us", 7) == 0 ? CAT_APPS : CAT_SISTEMA;
            p->desc = p->cat == CAT_APPS ? "Script lanzador de una app de /mnt/us."
                                         : "Script del sistema.";
            return;
        }
        p->cat = CAT_SISTEMA;
        p->desc = "Intérprete de órdenes (shell).";
        return;
    }
    /* KOReader y las apps que corren sobre él */
    if (strcmp(b0, "luajit") == 0 || strcmp(p->comm, "luajit") == 0 || strcmp(p->comm, "reader.lua") == 0) {
        p->cat = CAT_APPS;
        if (strstr(p->cmd, "bsh") || strstr(p->cmd, "BSH")) {
            snprintf(p->nombre, sizeof p->nombre, "Bible Study Hub");
            p->desc = "Bible Study Hub, sobre el LuaJIT de KOReader.";
        } else if (strstr(p->cmd, "kap")) {
            snprintf(p->nombre, sizeof p->nombre, "KAP");
            p->desc = "KAP (Kindle Audio Player), sobre el LuaJIT de KOReader.";
        } else if (strstr(p->cmd, "folio")) {
            snprintf(p->nombre, sizeof p->nombre, "Folio Text Editor");
            p->desc = "Folio Text Editor, sobre el LuaJIT de KOReader.";
        } else {
            snprintf(p->nombre, sizeof p->nombre, "KOReader");
            p->desc = "KOReader (LuaJIT).";
        }
        return;
    }
    /* Las apps de LVGL */
    if (strncmp(p->comm, "lvgl", 4) == 0) {
        p->cat = CAT_APPS;
        p->desc = "App nativa hecha con LVGL (nativo/lvgl_kindle).";
        return;
    }
    /* SSH: decir de quién es */
    if (strncmp(p->comm, "dropbear", 8) == 0) {
        p->cat = CAT_REMOTO;
        if (strstr(p->cmd, "jobman")) snprintf(p->nombre, sizeof p->nombre, "dropbear (jobman)");
        else if (strstr(p->cmd, "koreader")) snprintf(p->nombre, sizeof p->nombre, "dropbear (KOReader)");
        p->desc = strstr(p->cmd, " -2")
                      ? "Servidor SSH: atiende una sesión abierta."
                      : "Servidor SSH: espera conexiones.";
        return;
    }
    const Conocido *c = buscar_conocido(b0);
    if (!c) c = buscar_conocido(p->comm);
    if (c) {
        p->cat = c->cat;
        p->desc = c->desc;
        /* cvm sin awesome: firmware 4.x, donde cvm es toda la interfaz */
        if (strcmp(c->nombre, "cvm") == 0 && !hay_awesome) p->cat = CAT_INTERFAZ;
        return;
    }
    p->cat = CAT_DESCONOCIDO;
    p->desc = "Todavía no sabemos qué hace. Anótalo en HALLAZGOS cuando lo descubras.";
}

static int leer_proc(int pid, Proc *p) {
    char ruta[64], b[1024];
    memset(p, 0, sizeof *p);
    p->pid = pid;
    snprintf(ruta, sizeof ruta, "/proc/%d/stat", pid);
    if (leer(ruta, b, sizeof b) < 0) return -1;
    char *a = strchr(b, '('), *z = strrchr(b, ')');
    if (!a || !z || z < a) return -1;
    int n = (int)(z - a - 1);
    if (n > (int)sizeof p->comm - 1) n = sizeof p->comm - 1;
    memcpy(p->comm, a + 1, n);
    p->comm[n] = 0;
    unsigned long long ut = 0, st = 0;
    long rss = 0;
    if (sscanf(z + 2, "%c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %d %*d %llu %lu %ld",
               &p->estado, &p->ppid, &ut, &st, &p->hilos, &p->inicio, &p->vsz, &rss) < 8)
        return -1;
    p->tcpu = ut + st;
    p->rss_kb = rss * (sysconf(_SC_PAGESIZE) / 1024);
    /* orden completa: los argumentos van separados por \0 */
    snprintf(ruta, sizeof ruta, "/proc/%d/cmdline", pid);
    FILE *f = fopen(ruta, "r");
    if (f) {
        size_t m = fread(p->cmd, 1, sizeof p->cmd - 1, f);
        fclose(f);
        for (size_t i = 0; i < m; i++) if (p->cmd[i] == 0) p->cmd[i] = ' ';
        p->cmd[m] = 0;
        while (m > 0 && p->cmd[m - 1] == ' ') p->cmd[--m] = 0;
    }
    clasificar(p);
    return 0;
}

/* Lee /proc/stat: total de ticks y ticks ociosos */
static void ticks_cpu(unsigned long long *total, unsigned long long *ocioso) {
    char b[256];
    unsigned long long v[10] = {0};
    *total = *ocioso = 0;
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return;
    if (fgets(b, sizeof b, f))
        sscanf(b, "cpu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu",
               &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]);
    fclose(f);
    for (int i = 0; i < 8; i++) *total += v[i];
    *ocioso = v[3] + v[4];
}

void sis_muestrear(void) {
    memcpy(previos, procs, sizeof(Proc) * n_procs);
    n_previos = n_procs;
    n_procs = 0;
    unsigned long long total, ocioso;
    ticks_cpu(&total, &ocioso);
    unsigned long long dt = total - total_prev;
    if (total_prev && dt > 0)
        cpu_total = 100.0 * (double)(dt - (ocioso - ocioso_prev)) / (double)dt;
    DIR *d = opendir("/proc");
    struct dirent *e;
    hay_awesome = 0;
    if (d) {
        while ((e = readdir(d)) && n_procs < MAX_PROC) {
            if (!isdigit((unsigned char)e->d_name[0])) continue;
            Proc *p = &procs[n_procs];
            if (leer_proc(atoi(e->d_name), p) < 0) continue;
            if (strcmp(p->comm, "awesome") == 0) hay_awesome = 1;
            p->cpu = 0;
            for (int i = 0; i < n_previos; i++) {
                if (previos[i].pid == p->pid && previos[i].inicio == p->inicio) {
                    if (total_prev && dt > 0 && p->tcpu >= previos[i].tcpu)
                        p->cpu = 100.0 * (double)(p->tcpu - previos[i].tcpu) / (double)dt;
                    break;
                }
            }
            n_procs++;
        }
        closedir(d);
    }
    total_prev = total;
    ocioso_prev = ocioso;
}

Proc *sis_proc_por_pid(int pid) {
    for (int i = 0; i < n_procs; i++) if (procs[i].pid == pid) return &procs[i];
    return NULL;
}

void sis_mem_txt(long kb, char *out, size_t tam) {
    if (kb <= 0) snprintf(out, tam, "-");
    else if (kb >= 1024) snprintf(out, tam, "%.1f MB", kb / 1024.0);
    else snprintf(out, tam, "%ld kB", kb);
}

const char *sis_estado_corto(char e) {
    switch (e) {
    case 'R': return "R";
    case 'T': case 't': return "P"; /* pausado */
    case 'Z': return "Z";
    case 'D': return "D";
    default: return "";
    }
}

const char *sis_estado_largo(char e) {
    switch (e) {
    case 'R': return "corriendo";
    case 'S': return "durmiendo (espera algo)";
    case 'D': return "esperando al disco";
    case 'T': return "pausado (SIGSTOP)";
    case 't': return "detenido por un depurador";
    case 'Z': return "zombi (terminó, falta que el padre lo recoja)";
    case 'I': return "inactivo";
    default: return "?";
    }
}

void sis_usuario(int pid, char *out, size_t tam) {
    char ruta[64], uid_s[32] = "";
    snprintf(ruta, sizeof ruta, "/proc/%d/status", pid);
    campo(ruta, "Uid", uid_s, sizeof uid_s);
    int uid = atoi(uid_s);
    snprintf(out, tam, "%d", uid);
    FILE *f = fopen("/etc/passwd", "r");
    char l[256];
    if (!f) return;
    while (fgets(l, sizeof l, f)) {
        char nom[64];
        int u;
        if (sscanf(l, "%63[^:]:%*[^:]:%d", nom, &u) == 2 && u == uid) {
            snprintf(out, tam, "%s (%d)", nom, uid);
            break;
        }
    }
    fclose(f);
}

/* Puertos en los que escucha el proceso: inodos de sus sockets contra /proc/net */
void sis_puertos(int pid, char *out, size_t tam, int *n_fd) {
    static const struct { const char *ruta, *nombre; const char *estado; } tablas[] = {
        {"/proc/net/tcp", "tcp", "0A"}, {"/proc/net/tcp6", "tcp6", "0A"},
        {"/proc/net/udp", "udp", "07"}, {"/proc/net/udp6", "udp6", "07"},
    };
    unsigned long inodos[64];
    int n_ino = 0;
    char ruta[64];
    *n_fd = 0;
    out[0] = 0;
    snprintf(ruta, sizeof ruta, "/proc/%d/fd", pid);
    DIR *d = opendir(ruta);
    struct dirent *e;
    if (!d) { snprintf(out, tam, "sin permiso"); *n_fd = -1; return; }
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        (*n_fd)++;
        char enlace[300], destino[64];
        snprintf(enlace, sizeof enlace, "%s/%s", ruta, e->d_name);
        ssize_t m = readlink(enlace, destino, sizeof destino - 1);
        if (m <= 0) continue;
        destino[m] = 0;
        unsigned long ino;
        if (sscanf(destino, "socket:[%lu]", &ino) == 1 && n_ino < 64) inodos[n_ino++] = ino;
    }
    closedir(d);
    if (!n_ino) { snprintf(out, tam, "ninguno"); return; }
    size_t usado = 0;
    for (size_t t = 0; t < sizeof tablas / sizeof tablas[0]; t++) {
        FILE *f = fopen(tablas[t].ruta, "r");
        char l[512];
        if (!f) continue;
        if (!fgets(l, sizeof l, f)) { fclose(f); continue; }
        while (fgets(l, sizeof l, f)) {
            char local[64], st[8];
            unsigned long ino;
            if (sscanf(l, "%*s %63s %*s %7s %*s %*s %*s %*s %*s %lu", local, st, &ino) != 3) continue;
            if (strcmp(st, tablas[t].estado) != 0) continue;
            for (int i = 0; i < n_ino; i++) {
                if (inodos[i] != ino) continue;
                char *dp = strrchr(local, ':');
                unsigned port = dp ? (unsigned)strtoul(dp + 1, NULL, 16) : 0;
                usado += snprintf(out + usado, usado < tam ? tam - usado : 0, "%s%s %u",
                                  usado ? ", " : "", tablas[t].nombre, port);
            }
        }
        fclose(f);
    }
    if (!out[0]) snprintf(out, tam, "ninguno (%d sockets sin escuchar)", n_ino);
}

/* ================================================================== */
/* Acciones                                                             */
/* ================================================================== */

/* Procesos que nunca se tocan desde la consola, y por qué */
static const struct { const char *nombre, *motivo; } PROTEGIDOS[] = {
    {"init", "Es el primer proceso: sin él el Kindle se reinicia."},
    {"init.exe", "Es el primer proceso: sin él el Kindle se reinicia."},
    {"Xorg", "Servidor gráfico: sin él se cae toda la interfaz de Amazon."},
    {"lipc-daemon", "Bus de mensajes lipc: casi todo el sistema de Amazon depende de él."},
    {"dbus-daemon", "Bus de mensajes D-Bus: varios servicios dependen de él."},
    {"udevd", "Detecta el hardware: sin él el sistema queda inestable."},
    {"fsp", "Sirve la memoria del usuario (/mnt/us): esta app y tus libros están ahí."},
    {"volumd", "Monta la memoria del usuario."},
    {"powerd", "Controla la batería y la suspensión."},
};

/* Los que ya estaban pausados al abrir: los pausó el lanzador (awesome, la
   barra de estado, cvm...) para poder dibujar, y él los reanuda al salir */
#define MAX_LANZADOR 16
static struct { int pid; unsigned long long inicio; } del_lanzador[MAX_LANZADOR];
static int n_lanzador = 0;

int sis_proteccion(const Proc *p, const char **motivo) {
    *motivo = "";
    if (p->pid == 1) { *motivo = PROTEGIDOS[0].motivo; return SIS_PROTEGIDO; }
    if (p->nucleo) { *motivo = "Es un hilo del núcleo: no responde a pausas ni cierres."; return SIS_PROTEGIDO; }
    if (p->pid == getpid()) { *motivo = "Es esta app. Para salir, toca «Salir»."; return SIS_PROTEGIDO; }
    /* quien abrió la consola: el lanzador y los de más arriba */
    for (int a = getppid(), n = 0; a > 1 && n < 16; n++) {
        if (p->pid == a) {
            *motivo = "Abrió esta app: al salir, deja el Kindle como estaba.";
            return SIS_PROTEGIDO;
        }
        Proc *q = sis_proc_por_pid(a);
        a = q ? q->ppid : 0;
    }
    for (int i = 0; i < n_lanzador; i++)
        if (del_lanzador[i].pid == p->pid && del_lanzador[i].inicio == p->inicio) {
            *motivo = "Lo pausó el lanzador para que esta app pueda dibujar. Se reanuda solo al salir.";
            return SIS_PROTEGIDO;
        }
    for (size_t i = 0; i < sizeof PROTEGIDOS / sizeof PROTEGIDOS[0]; i++) {
        const char *n = PROTEGIDOS[i].nombre;
        if (strcmp(p->comm, n) == 0 || (strlen(p->comm) == 15 && strncmp(n, p->comm, 15) == 0)) {
            *motivo = PROTEGIDOS[i].motivo;
            return SIS_PROTEGIDO;
        }
    }
    switch (p->cat) {
    case CAT_APPS: case CAT_AUDIO: return SIS_LIBRE;
    case CAT_INTERFAZ: *motivo = "Es parte de la interfaz de Amazon. Si se detiene, el firmware puede creerla colgada, volcar su memoria (unos 400 MB en /mnt/us) y reiniciarla."; break;
    case CAT_LECTURA: *motivo = "Es el lector de Amazon: se cerraría el libro abierto. Si se detiene, el firmware puede volcar su memoria a /mnt/us."; break;
    case CAT_AMAZON: *motivo = "Servicio de Amazon: el sistema podría volver a iniciarlo."; break;
    case CAT_RED: *motivo = "Se cortaría la Wi-Fi o el Bluetooth (y el acceso por SSH)."; break;
    case CAT_REMOTO: *motivo = "Se cerraría el acceso por SSH."; break;
    case CAT_DESCONOCIDO: *motivo = "No sabemos qué hace. Si algo deja de funcionar, reinicia el Kindle."; break;
    default: *motivo = "Servicio del sistema. Si algo deja de funcionar, reinicia el Kindle."; break;
    }
    return SIS_DELICADO;
}

/* Lo que se pausó desde aquí se reanuda al salir, para no dejar nada congelado */
#define MAX_PAUSADOS 32
static struct { int pid; unsigned long long inicio; } pausados[MAX_PAUSADOS];
static int n_pausados = 0;

static void anotar_pausado(const Proc *p) {
    for (int i = 0; i < n_pausados; i++) if (pausados[i].pid == p->pid) return;
    if (n_pausados < MAX_PAUSADOS) { pausados[n_pausados].pid = p->pid; pausados[n_pausados].inicio = p->inicio; n_pausados++; }
}

static void quitar_pausado(int pid) {
    for (int i = 0; i < n_pausados; i++)
        if (pausados[i].pid == pid) { pausados[i] = pausados[--n_pausados]; return; }
}

/* Se compara el inicio para no despertar a otro proceso que heredó el PID */
void sis_reanudar_pausados(void) {
    sis_muestrear();
    for (int i = 0; i < n_pausados; i++) {
        Proc *p = sis_proc_por_pid(pausados[i].pid);
        if (p && p->inicio == pausados[i].inicio) {
            kill(p->pid, SIGCONT);
            fprintf(stderr, "reanudado al salir: %d %s\n", p->pid, p->nombre);
        }
    }
    n_pausados = 0;
}

static const char *error_es(int e) {
    switch (e) {
    case ESRCH: return "ya había terminado";
    case EPERM: return "sin permiso";
    default: return strerror(e);
    }
}

int sis_accion(int accion, int pid, unsigned long long inicio, char *aviso, size_t tam) {
    Proc *p = sis_proc_por_pid(pid);
    if (!p || p->inicio != inicio) { snprintf(aviso, tam, "El proceso ya no existe."); return -1; }
    const char *motivo;
    if (sis_proteccion(p, &motivo) == SIS_PROTEGIDO) { snprintf(aviso, tam, "Está protegido."); return -1; }
    int r = 0;
    switch (accion) {
    case SIS_PAUSAR:
        r = kill(pid, SIGSTOP);
        if (r == 0) { p->estado = 'T'; anotar_pausado(p); snprintf(aviso, tam, "Pausado. Al salir se reanuda solo."); }
        break;
    case SIS_REANUDAR:
        r = kill(pid, SIGCONT);
        if (r == 0) { p->estado = 'S'; quitar_pausado(pid); snprintf(aviso, tam, "Reanudado."); }
        break;
    case SIS_TERMINAR:
        r = kill(pid, SIGTERM);
        /* un proceso pausado no atiende SIGTERM hasta que se reanuda */
        if (r == 0 && p->estado == 'T') { kill(pid, SIGCONT); quitar_pausado(pid); }
        if (r == 0) snprintf(aviso, tam, "Se le pidió que se cierre.");
        break;
    case SIS_FORZAR:
        r = kill(pid, SIGKILL);
        if (r == 0) { quitar_pausado(pid); snprintf(aviso, tam, "Cierre forzado."); }
        break;
    }
    int err = errno;
    if (r != 0) snprintf(aviso, tam, "No se pudo: %s.", error_es(err));
    fprintf(stderr, "acción %d sobre %d %s: %s\n", accion, pid, p->nombre, r == 0 ? "bien" : error_es(err));
    return r;
}

/* ================================================================== */
/* Inicio                                                               */
/* ================================================================== */

void sis_iniciar(int ancho, int alto) {
    HZ = sysconf(_SC_CLK_TCK);
    if (HZ <= 0) HZ = 100;
    buscar_bateria();
    desfase = desfase_local();
    datos_fijos(ancho, alto);
    sis_muestrear();
    for (int i = 0; i < n_procs && n_lanzador < MAX_LANZADOR; i++)
        if (procs[i].estado == 'T') {
            del_lanzador[n_lanzador].pid = procs[i].pid;
            del_lanzador[n_lanzador].inicio = procs[i].inicio;
            n_lanzador++;
        }
}
