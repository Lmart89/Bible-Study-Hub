/*
 * pulsar: simula la pulsación de un botón del Kindle, para probar apps por SSH.
 * Hermana de nativo/consola/pruebas/tocar.c: escribe en /dev/input/eventN y el
 * kernel entrega los eventos a quien tenga el dispositivo acaparado (EVIOCGRAB).
 *
 * Uso: pulsar CÓDIGO [dispositivo]
 *   sin dispositivo, usa el primero que declare ese código de tecla.
 * Códigos del K4: 103 arriba, 108 abajo, 105 izquierda, 106 derecha,
 *   194 centro, 158 atrás, 102 inicio, 191/193 pasar página.
 */
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int fd;

static void ev(int tipo, int codigo, int valor) {
    struct input_event e;
    memset(&e, 0, sizeof e); /* hora en cero: la pone el kernel */
    e.type = tipo;
    e.code = codigo;
    e.value = valor;
    if (write(fd, &e, sizeof e) != sizeof e) perror("write");
}

#define BIT(arr, n) ((arr[(n) / (8 * sizeof(long))] >> ((n) % (8 * sizeof(long)))) & 1)

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "uso: pulsar CÓDIGO [dispositivo]\n");
        return 2;
    }
    int codigo = atoi(argv[1]);
    char ruta[32];
    if (argc > 2) {
        snprintf(ruta, sizeof ruta, "%s", argv[2]);
        fd = open(ruta, O_WRONLY);
    } else {
        fd = -1;
        for (int i = 0; i < 16 && fd < 0; i++) {
            snprintf(ruta, sizeof ruta, "/dev/input/event%d", i);
            int f = open(ruta, O_RDWR);
            if (f < 0) continue;
            unsigned long bits[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
            memset(bits, 0, sizeof bits);
            ioctl(f, EVIOCGBIT(EV_KEY, sizeof bits), bits);
            if (BIT(bits, codigo)) fd = f;
            else close(f);
        }
    }
    if (fd < 0) {
        fprintf(stderr, "ningún dispositivo tiene la tecla %d\n", codigo);
        return 1;
    }
    ev(EV_KEY, codigo, 1);
    ev(EV_SYN, SYN_REPORT, 0);
    usleep(80000);
    ev(EV_KEY, codigo, 0);
    ev(EV_SYN, SYN_REPORT, 0);
    printf("tecla %d en %s\n", codigo, ruta);
    return 0;
}
