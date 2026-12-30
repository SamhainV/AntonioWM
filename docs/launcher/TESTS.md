# Validación de AntonioWM 0.4.17

Spotlight y el menú del sistema se validaron en hardware real, incluidas las capturas regionales, el portapapeles y la recuperación de las preferencias habituales. Launchpad e Hybrid Glass superaron las pruebas automatizadas y quedan pendientes de validación física adicional.

Base `v0.4.16` en `cb1c047`. La interfaz está en el commit `3f07364`. Se usaron servidores privados Xvfb de 1600 × 960 y Xephyr para el menú clásico. Se guardaron [ocho capturas](README.md) con el catálogo del equipo, cuatro con Picom y cuatro sin compositor.

## Pruebas y alcance

| Ejecución | Recargas de diseño y tema | Resultado |
|---|---:|---|
| GCC 14.2, compilación estricta | 108 | Superada |
| Clang 19.1.7, compilación estricta | 54 | Superada |
| GCC con ASan, LSan y UBSan | 36 | Sin diagnósticos al terminar |
| Valgrind 3.24, Memcheck | 24 | 0 errores y 0 bytes perdidos |
| Picom con animaciones | 21 | Superada sin avisos X11 del gestor |

El ensayo sin compositor comprueba la geometría y lee un píxel del fondo en las 18 combinaciones de diseño y paleta. Comprueba el mismo PID durante todos los cambios. El programa de pruebas también verifica la recarga desde el menú y mediante SIGHUP, el atajo alternativo, la apertura desde el panel, navegación con ratón y teclado, el cierre exterior, el modo clásico, favoritos, valores extremos, búsqueda con acentos y ejecución de una entrada local de prueba. El catálogo de medición contiene 60 entradas de prueba y una entrada para Unicode.

Las ejecuciones normales y con sanitizadores incluyen dos monitores lógicos RandR, foco después de Esc, pantalla completa, salida al usar Alt+Tab, cambio de escritorio y redimensionamiento. Las pruebas no sustituyen una comprobación con pantallas físicas de distinta densidad. El script de Xephyr para el menú anterior usa explícitamente el modo clásico y oculta la lupa para comparar la geometría anterior.

Las pruebas de configuración, iconos y Desktop Entry pasaron. El binario `popup-actions` sustituye la función que ejecuta comandos por un registro en memoria. Comprueba bloqueo, suspensión, hibernación, cierre de sesión, reinicio, apagado y confirmaciones. No se ejecutó ninguna acción de energía real.

## Recursos medidos

Resultados del proceso GCC normal después de cerrar la ventana en cada punto de control, con el lanzador ya usado. Los valores incluyen al gestor completo. PSS suma la memoria proporcional del gestor y sus hijos. El tiempo de CPU corresponde al proceso principal.

| Ciclo | RSS KiB | PSS KiB | Descriptores | Ventanas X11 | GC | Pictures | Bytes de pixmaps | CPU acumulada |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 18 | 30 256 | 22 039 | 7 | 5 | 3 | 3 | 0 | 1,07 s |
| 63 | 30 256 | 22 039 | 7 | 5 | 3 | 3 | 0 | 1,88 s |
| 108 | 30 256 | 22 039 | 7 | 5 | 3 | 3 | 0 | 2,91 s |

Con Picom y animaciones, los muestreos de los ciclos 18, 19 y 21 dieron 30 792 KiB de RSS, 22 424 KiB de PSS, 7 descriptores, 5 ventanas, 3 GC, 3 Pictures y 59 733 bytes de pixmaps en cada lectura.

XRes mostró también 68 capturas pasivas de atajos, un juego de glifos y siete cursores en los tres puntos. El script compara todos los tipos de recursos obtenidos y el número de descriptores. Las capturas activas se comprueban funcionalmente al volver a usar el teclado y el ratón.

| Diseño | Mediana de apertura | Muestras |
|---|---:|---:|
| Spotlight | 17,37 ms | 30 |
| Launchpad | 14,01 ms | 30 |
| Hybrid Glass | 19,24 ms | 30 |

El intervalo abarca el envío de teclas con xdotool y la detección de la ventana en el árbol X11, incluyendo el coste del observador. No mide la terminación de la decodificación asíncrona de todos los iconos. Tampoco es una medida de una sesión NVIDIA física.

En Memcheck se registraron 0 bytes definitivamente, indirectamente o posiblemente perdidos y 86 945 bytes todavía alcanzables al salir. El resultado corresponde al proceso principal, con diagnósticos de hijos tras fork silenciados. Las mediciones no prueban ausencia de fugas en todos los entornos. Una pérdida inicial de 400 bytes en la ruta Cairo/Xlib dejó de aparecer al cambiar a un búfer local de imagen.

## Incidencias y límites

- Al terminar abruptamente dos clientes durante una reconfiguración RandR aparecieron avisos BadWindow. La prueba comparativa aislada de 12 iteraciones produjo 22 avisos de lectura de propiedades en v0.4.16 y 10 en la rama de desarrollo. Los recuentos dependen del orden de los eventos. No se modificó el tratamiento histórico de esas ventanas. Con la geometría estabilizada y el cierre normal por Alt+F4, el recorrido final no produjo avisos X11. El caso abrupto queda accesible con `AWM_ABRUPT=1`.
- El mapeo de teclado de prueba conserva la tecla acentuada hasta que la procesa el gestor. El observador xwininfo puede perder una ventana al terminar un fundido. El script reintenta como máximo tres lecturas de ese observador si desaparece la ventana y mantiene la comprobación de diagnósticos del gestor.
- Los efectos de transparencia dependen del compositor. No se verificó la autorización real de las acciones de energía ni se instaló el binario. No se repitieron la auditoría R5 ni la prueba de 24 horas.

## Reproducción en un entorno de desarrollo

Además de las dependencias de compilación, el ensayo necesita Python 3, Xvfb, xauth, xdotool, xmodmap, xwininfo, xprop, xrandr y libXRes. Picom es opcional. Para capturas se necesitan ImageMagick y, si se elige un fondo, feh. El script crea un directorio de usuario temporal y su propio servidor. Desde la raíz del worktree se puede ejecutar

```sh
make check
make test-client popup-actions-test config-icons-test desktop-entries-smoke
AWM_CYCLES=90 tests/popup_x11.sh
AWM_PICOM=1 AWM_CYCLES=3 tests/popup_x11.sh
AWM_CYCLES=6 tests/popup_x11.sh valgrind --child-silent-after-fork=yes --leak-check=full --errors-for-leak-kinds=definite,indirect --error-exitcode=82 ./antoniowm
```

El contador AWM_CYCLES se añade a las 18 combinaciones iniciales. Para la variante Clang se utilizó `make CC=clang-19 check`. El binario de sanitizadores se compiló con `-O1 -g -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer` y se enlazó con `-fsanitize=address,undefined`.

## Integración final de 0.4.17

El 31 de diciembre de 2026 se ejecutaron `make check`, las pruebas de acciones simuladas, configuración, iconos y catálogo, y 21 recargas en Xvfb por variante (sin compositor y con Picom). Las dos ejecuciones de `tests/screenshot_reload.py` en Xephyr superaron las comprobaciones de captura regional y recuperación de dispositivos en los tres diseños y ambos menús.

SHA-256 del binario local de esta compilación con GCC, dependiente del entorno de construcción, `d8710e702e68e2df5a8241909bd8d7f96f23333634cec297934dd9e7f6741fc3`.
