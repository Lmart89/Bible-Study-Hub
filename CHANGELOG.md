# Cambios

## 1.14 (Paperwhite 3) — 2026-11-17

El Kindle 3 sigue en la 1.8 en este repositorio.

- **Devocional de hoy** (1.10): nueva fila en el panel del lector. Descarga el devocional del día desde el feed de cada
  fuente («Leyendo la Biblia» de Coalición por el Evangelio de inicio) y lo muestra limpio, con estilo para tinta
  electrónica. Las citas abren una vista previa del versículo y las lecturas abren el capítulo en la Biblia. Los días
  se guardan para leerlos sin conexión; se puede elegir otro día, deslizar entre días y mostrar el texto de las lecturas.
- **Editar fuentes** (1.11): nombre, autor, dirección del feed (se comprueba al cambiarla), cuántos días se guardan,
  orden de la lista, comprobar el feed, borrar lo guardado y quitar la fuente.
- **Progreso de la actualización** (1.12): la pantalla para recibir actualizaciones muestra el logo, una tarjeta
  redondeada con la dirección y el código, el estado arriba y una barra de carga redondeada; botón Cancelar suavizado.
- **Feeds Atom** (1.13): se leen feeds Atom (por ejemplo adevotion.org), se siguen las redirecciones de http a https y
  se reconocen los nombres de los libros en inglés.
- **Nuestro Pan Diario** (1.14): texto completo desde la API pública de odb.org, con el pasaje, el versículo clave,
  «Reflexiona y ora» y «La Biblia en un año»; «Fuentes sugeridas…» para añadir las fuentes conocidas.
- **GitHub en «Acerca de»** (1.9): la dirección del repositorio bajo la descripción.

## 1.8 — 2026-11-16

Primera versión publicada. Las dos versiones (Paperwhite 3 y Kindle 3) comparten el mismo núcleo.

- Nombres de archivos unificados: núcleo `bsh_*`, capas `bsh_pw3_*` y `bsh_k3_*`; datos en `bsh_usuario.sqlite` y
  `bsh.conf`. `bsh_migracion` pasa automáticamente los datos y ajustes de versiones anteriores sin sobrescribir.
- Búsqueda con alcance (*Dónde*) y modo (*Cómo*), conteo por libro y vista previa del versículo con las palabras
  resaltadas.
- Ajustes avanzados por categorías: módulos (importar por Wi-Fi o desde el Kindle), red, pantalla (contraste, modo
  nocturno, luz, tiempo de reposo), actualizaciones y aplicación.
- Actualización por Wi-Fi con servidor propio, barra de avance, comprobación SHA-256 y vuelta a la versión anterior.
- Barra superior con reloj, Wi-Fi y batería; pantalla de reposo propia.
- PW3: panel lateral deslizable con búsqueda, favoritos, ajustes y Salir; deslizar a los lados cambia de capítulo.
- K3: control completo con teclado y D-Pad, editor de notas con botones de formato, importación de bosquejos de Word.
