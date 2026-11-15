# Auditoría GTK CSD y movimiento EWMH

Fecha: 15 de noviembre de 2026. Base: `f51ab7a` (AntonioWM 0.4.15).
Rama de trabajo: `fix/gtk-csd-moveresize`.

## Seguimiento de BadWindow

Los cuatro GetProperty registrados aquí corresponden a la validación original.
Se han reproducido de nuevo junto con los ocho del cierre simultáneo de 30
ventanas. La investigación y corrección de ciclo de vida se documentan en
[BADWINDOW-AUDIT.md](BADWINDOW-AUDIT.md), en una rama independiente y sin
instalarla sobre el gestor habitual. La prueba CSD de esa rama ya no admite
exenciones de errores X11 de cierre.

## Diagnóstico

La cabecera integrada de Gedit y la ausencia de la barra de AntonioWM son
correctas. Gedit solicita explícitamente no recibir decoraciones del gestor.
El fallo al arrastrar esa cabecera sí pertenece a AntonioWM.

El gestor ya anunciaba `_NET_WM_MOVERESIZE` y recibía sus ClientMessage, pero
interpretaba `data.l[3]` como `Time`. Según EWMH ese campo contiene el **botón**.
GTK envía habitualmente `1`; pasarlo como tiempo a `XGrabPointer` puede producir
`GrabInvalidTime`, al ser anterior al último grab del servidor. Además, el código
activaba el estado de arrastre incluso si no había obtenido el grab. La ventana
quedaba sin el flujo de movimiento/liberación que necesita el gestor.

Referencia normativa y formato del mensaje:
<https://specifications.freedesktop.org/wm/latest-single/>
(apartado `_NET_WM_MOVERESIZE`).

Prueba real sobre el código original compilado en un árbol privado:

```text
Gedit, cabecera: (24,24) -> (24,24); esperado: (84,69); assertion falla.
Gedit, Alt+Button1: (24,24) -> (64,54); correcto.
Minimizar, restaurar y foco: correctos en la prueba independiente de Alt.
```

Con la corrección:

```text
Gedit, cabecera: (24,24) -> (84,69).
Gedit, Alt+Button1: (84,69) -> (124,99).
```

La causa no depende de LunaExplorer, del documento abierto ni de una excepción
para Gedit. El emisor de pruebas anterior también confundía botón y tiempo:
usaba `CurrentTime` (0), por lo que no detectaba el fallo de GTK con botón 1.

## Auditoría del código

| Área | Estado y conclusión |
| --- | --- |
| Gestión X11 | `client.c` gestiona MapRequest, ConfigureRequest, retirada y destrucción. Excluye override-redirect e InputOnly. |
| Reparenting | `decor.c` crea un frame y usa XAddToSaveSet/XReparentWindow incluso sin decoración. Un frame sin controles ni extents adicionales no duplica la cabecera GTK. |
| Decoración CSD | `hints.c` respeta `_MOTIF_WM_HINTS`, en particular flags=2 y decorations=0. Conservado. También decide decoración según tipo de ventana. |
| Eventos de ratón | `mouse.c` implementa ButtonPress, MotionNotify y ButtonRelease, Alt+Button1, Alt+Button3 y controles tradicionales. La compresión de movimientos ahora conserva el orden respecto de liberaciones y cancelaciones. |
| Grabs | Hay grabs pasivos para Alt y click-to-focus, con ReplayPointer para entregar el clic al cliente. Ahora un grab explícito fallido no deja un arrastre activo. |
| Movimiento y tamaño | Se reutiliza la geometría existente, límites de posición y WM_NORMAL_HINTS. Las ocho direcciones EWMH tienen ejes y anclajes explícitos. |
| ClientMessage/EWMH | El átomo ya se internaba, publicaba en `_NET_SUPPORTED` y despachaba. Se corrige su contenido; no se añade una ruta exclusiva de GTK. `_NET_MOVERESIZE_WINDOW` sigue siendo una solicitud de geometría distinta. |
| Teclado EWMH | Las direcciones 9/10 antes se trataban como arrastre con ratón. Ahora usan flechas en pasos de 10 píxeles; Enter/Escape terminan. Los otros campos no determinan el desplazamiento por teclado. |
| Cancelación | Dirección 11 cancela sólo la operación del cliente solicitado. Escape permite salir si se pierde la liberación inicial. Se liberan puntero y teclado al terminar, ocultar, retirar o limpiar clientes. Cancelar termina en la geometría actual; no restaura la anterior. |
| Botones | Se conserva el botón iniciador. Una liberación de otro botón no termina el gesto. Con botón 0 se acepta la primera liberación. |
| Foco/ICCCM | Se mantienen InputHint, WM_TAKE_FOCUS, WM_DELETE_WINDOW, WM_STATE, transients y foco publicado. Al iniciar una operación válida se enfoca/eleva el cliente por la ruta existente. |
| Diálogos | Se detectó además que cerrar un transient podía enfocar otra aplicación por orden de lista. Ahora se prefiere su padre si puede recibir foco; se conserva la selección anterior como fallback. |
| Barra/selector | Continúan usando los mismos clientes y propiedades. No dependen de que exista una barra de título del gestor. |
| `_GTK_FRAME_EXTENTS` | No se lee ni se publica soporte específico. Es información de márgenes/sombras del cliente, no la orden de arrastrar. No es necesaria para resolver este defecto. El ajuste visual de sombras bajo otros compositores queda fuera de esta corrección. |

Propiedades reales de Gedit en el servidor aislado:

```text
_MOTIF_WM_HINTS(_MOTIF_WM_HINTS) = 0x2, 0x0, 0x0, 0x0, 0x0
_NET_FRAME_EXTENTS(CARDINAL) = 0, 0, 0, 0
WM_CLASS(STRING) = "gedit", "Gedit"
WM_STATE(WM_STATE): window state: Normal
_GTK_FRAME_EXTENTS: no such atom on any window.
```

El servidor de pruebas no ejecuta un compositor. La falta de sombras o de
`_GTK_FRAME_EXTENTS` en esta ejecución no demuestra un fallo de GTK. Los avisos
de módulos GTK opcionales (`colorreload-gtk-module`,
`window-decorations-gtk-module`) observados en una ejecución no explican el
error EWMH y no se intentó corregirlos modificando la configuración del usuario.

## Cambios

- `src/ewmh.c`, `include/wm.h`: el argumento de movimiento es un botón.
- `src/mouse.c`: CurrentTime para grabs EWMH, validación de solicitudes y de grab,
  seguimiento del botón, teclado y Escape, cancelación y orden de eventos.
- `src/events.c`: entrega de teclas al gesto e independencia de movimientos de
  ratón cuando la operación es por teclado.
- `src/client.c`: liberar gestos al ocultar/limpiar y retornar foco al padre de
  un diálogo retirado.
- `tests/csd_moveresize_test.c`, fixtures GTK3/Qt6 y su lanzador: regresión del
  protocolo en ventanas tradicionales/CSD y pruebas reales.
- Emisor EWMH de pruebas: botón explícito opcional, Button1 por defecto. FASE 4
  presiona realmente el botón antes del gesto y lo libera después.
- `make csd-smoke`: ejecuta la nueva regresión.

No se fuerzan marcos, no se cambia LunaExplorer y no se modifica la política
habitual de decoración ni el formato de configuración.

## Método y reproducción

Se compilaron copias independientes en `/tmp/awm-csd-before`,
`/tmp/awm-csd-after` y `/tmp/awm-csd-san`. El ejecutable de trabajo y el instalado
se conservaron. Los servidores Xephyr usan displays distintos, configuración
temporal y las aplicaciones reales se ejecutan con directorios XDG temporales.
Gedit usa `--standalone`, un documento generado para la prueba y D-Bus privado.
No se utilizó ningún documento personal.

```sh
# Compilar la rama en un árbol privado; no requiere instalar.
RUN_DIR=$(mktemp -d /tmp/awm-csd-build.XXXXXX)
cp -R Makefile config.h include src tests "$RUN_DIR/"
make -C "$RUN_DIR" -j4
WM_BINARY="$RUN_DIR/antoniowm" ./tests/run_csd_moveresize.sh

# O bien, tras compilar el ejecutable de desarrollo:
make csd-smoke
```

Requisitos: Xephyr, Gedit, Xlib/XTest de desarrollo, xprop, xwininfo, xdpyinfo,
compilador C y D-Bus. Los fixtures adicionales usan GTK3 y Qt6Widgets de
desarrollo; el lanzador anuncia SKIP si faltan. Las pruebas anteriores necesitan
además xdotool y libXRes. Como no estaban instalados, se descargaron paquetes
Debian y se extrajeron exclusivamente en `/tmp/awm-csd-deps/root`; se usaron
PATH, LD_LIBRARY_PATH y AWM_XRES_LIBRARY por proceso. No se instalaron paquetes.

El lanzador rechaza un display ocupado y conserva evidencias bajo
`/tmp/awm-csd-test.*`: logs de servidor/gestor/aplicaciones, propiedades,
árbol de ventanas y resultados. Los modos CSD_REAL_ONLY, CSD_GEDIT_ONLY y
CSD_BASELINE_ALT_ONLY permiten aislar la comparación contra la versión original.

## Resultados y límites

- Compilación C11 con advertencias estrictas del proyecto y `-Werror`.
- Compilación y ejecución con ASan/UBSan (`detect_leaks=0`; no se certifican
  fugas de memoria de proceso mediante LeakSanitizer).
- Regresión EWMH: ocho direcciones de resize, movimiento, botón correcto y
  liberación ajena, teclado, cancelación, Escape, dirección inválida y grab
  ocupado. Ventanas tradicionales y sin decoración, minimizar/restaurar y
  retorno al padre con una aplicación ajena presente.
- Gedit real: cabecera, Alt+arrastre, borde CSD, minimizar/restaurar, foco y Alt+Tab.
- Fixture GtkHeaderBar real: las mismas operaciones, apertura/cierre de menú,
  diálogo modal transient y retorno del foco.
- Fixture Qt6 Widgets real con decoración tradicional: barra del gestor,
  Alt+arrastre, Alt+Button3, minimizar/restaurar, Alt+Tab, menú y diálogo.
- Batería aislada existente: parser .desktop, FASES 1–4, barra, multimonitor y
  resize, capturas, panel/menú, systray, autostart, miniaturas y estrés con
  24 clientes, cierre durante movimiento/resize y salida limpia.
- Integración X11, incluida renderización de iconos ARGB/WM_HINTS/fallback,
  miniaturas visibles/minimizadas, escritorios 1/4/6/16, cambios/reinicios y
  fullscreen. XRes: 120 recursos antes y después de 40 ciclos; 0 bytes de
  pixmaps adicionales.
- Selector visual Alt+Tab: MRU, reversa, cancelación, varios monitores, ventanas
  minimizadas, cierre concurrente, más de 12 ventanas y limpieza. XRes:
  193 recursos antes y después de 15 gestos; 0 bytes de pixmaps adicionales.

Incidencias observadas, sin ocultarlas:

1. Los primeros intentos de batería se detuvieron por xdotool/libXRes ausentes;
   se resolvió con las copias temporales citadas.
2. Una repetición de FASE 4 agotó la espera al retirar un strut. La ejecución
   completa previa y la repetición aislada con diagnóstico pasaron. Se ajustó
   además el gesto del emisor de prueba para presionar/liberar un botón real.
   La batería completa final con ese emisor corregido terminó con código 0.
   Un pase posterior no constituye una demostración de ausencia de carreras
   intermitentes fuera del defecto reproducido de CSD.
3. Al cerrar Gedit aparecen cuatro `BadWindow`, petición 20 (GetProperty), sobre
   su XID ya destruido. Se reprodujeron también con el código original en la
   prueba independiente de Alt. El manejador existente los considera
   recuperables: no hubo cierre del WM ni diagnóstico ASan/UBSan asociado.
   En aquella validación la prueba registraba esos mensajes y aceptaba ese
   código/petición para XIDs cuyo cierre había solicitado. Esa exención se
   elimina en la rama de auditoría BadWindow: cualquier diagnóstico X11 hace
   fallar la prueba. Véase el seguimiento al principio de este documento.

No se probó en el escritorio activo ni se certifica toda combinación de GTK4,
Qt, tema y compositor. Sí se reprodujo y corrigió el defecto con Gedit real y se
verificaron los caminos comunes de GTK3 y Qt6 en X11 aislado.

La rama es una candidata para instalación autorizada posterior. No se instaló,
activó ni publicó; tampoco se reinició el AntonioWM real, Xorg o la sesión.

### Evidencias finales de esta ejecución

Resultados completos conservados localmente (ignorados por Git) en
`tests/evidence/gtk-csd/`:

| Archivo | Resultado |
| --- | --- |
| `baseline-header.log` | Fallo esperado de arrastre de cabecera sobre la base original. |
| `baseline-alt.log` | Alt correcto y los cuatro diagnósticos recuperables ya presentes en la base. |
| `csd-sanitized.log` | Regresión completa CSD/tradicional, GTK/Qt, Alt+Tab y sanitizadores: código 0. |
| `regressions.log` | Batería general final completa: código 0. |
| `integration-sanitized.log` | Integración y 40 ciclos XRes con WM sanitizado: código 0. |
| `switcher.log` | Selector visual y 15 ciclos XRes: código 0. |

Los directorios temporales conservan las propiedades y logs originales; el
lanzador imprime la ruta exacta al terminar. El informe no depende de que esos
directorios temporales sobrevivan a una limpieza del sistema.
