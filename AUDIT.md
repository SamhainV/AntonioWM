# Auditoría y validación X11 de AntonioWM

Auditoría iniciada el 13 de noviembre de 2026 sobre `v0.4.14`;
última revisión: 15 de noviembre de 2026. Este informe
publicable resume los cambios y las pruebas realmente realizadas. Las capturas,
logs, hashes de configuración personal, rutas de usuario y copias de instalación
se conservan únicamente como evidencias locales excluidas de Git.

## Investigación específica de BadWindow (rama independiente)

Las referencias históricas a los ocho errores del cierre masivo y los cuatro
GetProperty de Gedit se reproducen y analizan en
[docs/BADWINDOW-AUDIT.md](docs/BADWINDOW-AUDIT.md). La corrección propuesta en
`fix/x11-destroyed-clients` retira los clientes muertos por lotes y protege las
operaciones dependientes; no cambia el manejador de errores ni sus registros.
La versión estable instalada permanece intacta. Los apartados posteriores
conservan el estado histórico de cada validación anterior.

## Rendimiento de la propuesta BadWindow

La rama experimental incorpora la auditoría de
[transacciones X11](docs/X11-TRANSACTION-PERFORMANCE.md), con p50/p95/p99,
comparación estable/inicial/optimizada y límites de bloqueo del servidor.
La optimización mantiene cero BadWindow en los casos ensayados; las cifras
históricas de round trip no se equiparan a la duración de un único grab.
No se ha integrado ni instalado esta propuesta.

## Hallazgos y correcciones

| Gravedad | Ubicación | Reproducción / evidencia | Corrección |
|---|---|---|---|
| Media, funcional | `src/taskbar.c`, `layout_clients` | Abrir una ventana: el botón mostraba solo el título | Icono a la izquierda y texto truncado dentro del mismo botón |
| Media, funcional | `src/desktop.c`, `desktop_initialize`; `src/runtime_config.c`, `apply_value` | `desktop.count=6` era desconocida y se mantenía el número compilado | Recuento configurable entre 1 y 16 |
| Media, recuperación | `src/ewmh.c`, `ewmh_initialize`, `ewmh_get_window_desktop` | Reducir escritorios y reiniciar con ventanas abiertas | Escritorio actual y clientes fuera de rango pasan al último válido |
| Media, XID obsoleto | `src/tray.c`, `tray_handle_event` | Matar applets deja PropertyNotify/UnmapNotify antes de DestroyNotify; se observaron BadWindow, petición 20 | Consumir destrucción pendiente antes de consultar `_XEMBED_INFO` |
| Baja, observabilidad | `src/main.c`, `runtime_xerror` | Se silenciaban errores tolerados por el manejador | `ANTONIOWM_LOG_XERRORS=1` permite registrarlos |
| Baja, memoria al salir | `src/main.c`, `main` | LSan detectó 8.839 bytes en 128 asignaciones de Fontconfig | `FcFini()` después del cierre de Xft y X11; repetición sin informe |
| Pruebas | `smoke_task_preview_xephyr.sh`, `hover_task` | `mousemove --sync` podía bloquear al repetir destino | Movimiento sin esa espera; se sigue comprobando el estado de preview |
| Pruebas | `smoke_systray_xephyr.sh`, `start_wm` y conflicto de selección | EWMH se publica antes de terminar panel/tray | Esperas acotadas para panel y diagnóstico |
| Pruebas | `smoke_autostart_xephyr.sh`, `wait_for_count` | Contador vacío cuando el archivo aún no existe | Interpretarlo como cero |

Se revisaron gestión y destrucción de clientes, reparenting, foco, stacking,
eventos, preview, escritorios, EWMH, monitor, configuración y rutas de limpieza.
La compilación inicial estricta y el parser `.desktop` pasaron antes de los
cambios. La revisión no demuestra ausencia de errores en todos los caminos.

## Política de iconos

1. Se prioriza `_NET_WM_ICON`, CARDINAL/32. La propiedad está limitada a
   1.048.576 unidades; cada dimensión debe estar entre 1 y 2048. Se comprueba
   el número de píxeles antes de multiplicar o leer. Xlib representa esos
   elementos mediante long nativo también en LP64.
2. Se elige una resolución suficiente, o una pequeña disponible si ninguna
   alcanza el tamaño solicitado. Se convierte ARGB a RGBA, conserva la
   proporción y mezcla alfa con el fondo del botón.
3. Fallback `WM_HINTS`: `IconPixmapHint` monocromo o TrueColor de profundidad
   predeterminada, y máscara monocroma opcional que cubra la imagen. Se limitan
   dimensiones y memoria. Un manejador temporal captura errores de pixmaps
   obsoletos durante la lectura síncrona, tras drenar los errores anteriores.
4. Se dibuja un símbolo genérico si no hay imagen válida o la visual no
   permite pintarla. No se deduce la aplicación a partir del título.

La copia RGBA pertenece al cliente. Se invalida al cambiar o borrar
`_NET_WM_ICON` y al cambiar `WM_HINTS`; se libera al retirar o destruir el
cliente, fallar la decoración y cerrar/reiniciar. Los slots de clic y la
preview conservan su identidad. No se retienen pixmaps prestados del cliente.

## Escritorios y configuración

```ini
desktop.count=6
desktop.1.name=Trabajo
desktop.2.name=Web
desktop.6.name=Correo
```

- Rango 1–16. El valor predeterminado sigue siendo **cuatro**, con etiquetas
  1, 2, 3 y 4. También se acepta `desktop.1=Trabajo`.
- Las etiquetas omitidas son numéricas; cada etiqueta admite hasta 63 bytes.
  Los valores inválidos de count conservan el valor previo de esa carga.
- La carga respeta `ANTONIOWM_CONFIG`, después
  `$XDG_CONFIG_HOME/antoniowm/config`, después `~/.config/antoniowm/config`.
- `Super+Shift+r` reinicia internamente y recarga. No hay recarga por SIGHUP.
  Al reducir el número se ajustan clientes y escritorio actual al último
  válido. Se conserva sticky y se redimensionan las propiedades EWMH.
- Los atajos numéricos cubren hasta 9; el panel permite los restantes sujeto
  al espacio disponible. Las etiquetas largas se truncan.
- El README incluye un ejemplo personal opcional con cinco launchers y
  `desktop.count=1`. No cambia los valores predeterminados ni instala el
  fichero personal. `examples/config` conserva cuatro escritorios.

## Entorno y aislamiento

La conexión al X11 anfitrión estaba restringida dentro del sandbox; la consulta
con el mismo DISPLAY y autorización funcionó fuera de él. No había Xvfb, pero
sí Xvnc/TightVNC y Xephyr. Se usó Xvnc como anfitrión de servidores Xephyr;
los WMs de regresión se ejecutaron exclusivamente en pantallas anidadas.

Xephyr sobre esa versión de TightVNC fallaba en AllocARGBCursor. Se resolvió
con `-sw-cursor -no-host-grab`. Los servidores de prueba ofrecían Composite,
Render, XTest, RandR y XRes. xdotool y libXRes se extrajeron en un directorio
temporal sin instalar paquetes. Las ejecuciones fallidas por cursor, locks o
interferencia de recompilación no se cuentan como superadas. El runner final
usa una copia privada para que un reinicio no pierda su ejecutable.

## Pruebas ejecutadas

| Prueba | Resultado |
|---|---|
| `make check` inicial y final | Pasa con advertencias estrictas y `-Werror` |
| `make config-icons-test` | Pasa: 1/4/6 escritorios, etiquetas, entradas inválidas, ARGB/alfa, tamaños y datos truncados; propiedad simulada |
| Fases 1–3 y fase 4 | Pasan: foco, Alt+Tab, ICCCM, transients/tipos, decoraciones, size hints, EWMH, terminal y reinicio |
| Taskbar | Pasa: PNG/fallback, launchers, clics, foco, minimizar/restaurar y desactivación |
| Panel y menú | Pasa: ratón/teclado, Escape, clic exterior, catálogo .desktop, acciones y reloj/layout |
| Tray | Pasa: XEmbed, clic/rueda, popup, SIGKILL, altas/bajas, reinicios y conflicto de selección |
| Autostart | Pasa: comandos independientes, fallos tolerados, reinicios sin duplicados ni zombies |
| RandR y dos monitores | Pasa con monitores lógicos: maximizado/fullscreen, restauración y resize de bordes/esquinas |
| Captura | Pasa: PNG, locks, configuración runtime y procesos hijos |
| Preview | Pasa: retardo, contenido visible/Iconic, foco, invalidación, cierre, multimonitor, reinicio, desactivación y sin Composite |
| Stress | Pasa: 24 clientes, cierres durante move/resize, estados, escritorios, reinicio y SIGTERM |
| Integración Xlib/XTest nueva | Pasa: píxeles ARGB/alfa, iconos 512×512, propiedades malformadas/de tipo incorrecto, cambios y borrado, WM_HINTS/máscara/pixmap obsoleto, fallback, clic/restauración, hover rápido y cierres pendiente/visible |
| Escritorios con WM real | Pasan 1/4/6/16, etiquetas EWMH, entradas inválidas, nueve reinicios y reducción 16→4 con ventanas abiertas |
| XRes | 118 recursos / 0 bytes de pixmaps atribuidos al WM antes y después de 40 ciclos tras cinco de calentamiento |
| Aplicaciones reales | Chrome con perfil temporal/página local, xterm y xcalc: minimizar/restaurar, Alt+Tab, maximizar y reiniciar |
| Profundidades | 16 bits TrueColor: dibujo y píxel comprobado; 8 bits PseudoColor: genérico; WM_HINTS monocromo en ambas |

En la integración se comprueba que no queda una preview visible huérfana.
Las capturas inspeccionadas muestran iconos antes del título, elipsis sin
invadir otros botones, contenido de previews, selectores para 6/16 escritorios,
aplicaciones reales y dos monitores lógicos. Los registros examinados de
integración, aplicaciones y profundidades no contienen errores X11 con el
diagnóstico habilitado; esto no descarta cualquier carrera futura.

Comandos reproducibles desde la raíz del repositorio:

```sh
make check
make config-icons-test
# Con DISPLAY anfitrión y dependencias de pruebas disponibles:
./tests/run_isolated_regressions.sh
./tests/run_x11_integration.sh
./tests/run_icon_depths.sh
./tests/run_real_apps.sh
```

La integración requiere libXtst y libXRes, además de las herramientas de los
scripts. Admite `WM_BINARY`, `EVIDENCE_DIR`, `TEST_SANITIZERS` y
`AWM_XRES_LIBRARY`. Las regresiones admiten `WM_BINARY` y `TEST_SCREEN_BASE`.
Las evidencias se generan en `tests/evidence/`, excluido de Git: no se publican
capturas del escritorio, logs de aplicaciones, cookies ni copias instaladas.

## ASan, UBSan y LeakSanitizer

El WM completo se compiló con `-fsanitize=address,undefined`,
`-fno-omit-frame-pointer`, depuración y advertencias estrictas con `-Werror`.

**Detección de fugas desactivada:** suite completa, stress, integración y
unitario a `-O0` pasan con `ASAN_OPTIONS=detect_leaks=0`. Estas ejecuciones no
son comprobaciones de fugas. La espera de autostart produjo avisos de contador
vacío antes de su corrección; la repetición corregida también pasa.

**LeakSanitizer activado:** la primera integración con WM real señaló
8.839 bytes / 128 asignaciones de Fontconfig al salir. Tras añadir `FcFini()`
al cierre normal, la misma integración, nueve reinicios y la repetición con
iconos grandes/malformados pasan sin informes ASan/UBSan/LSan ni supresiones.
No se desactivó detect_leaks en esas ejecuciones. La limitación de LSan bajo
ptrace observada dentro del sandbox no se extrapola a estas pruebas fuera de él.

LSan comprueba la terminación final, no la imagen descartada por exec. XRes
aporta una medición independiente de estabilidad de los recursos vivos.

## Instalación local y validación posterior

Después de aceptar las pruebas aisladas, el usuario canceló el plan de VT3 y
hotplug físico y autorizó actualizar su instalación. Se guardó el ejecutable
anterior, se reemplazó únicamente el binario instalado de forma atómica y se
reinició internamente sin cerrar Xorg ni el gestor de sesiones. El hash del
proceso activo coincidió con el nuevo binario y la lista de clientes se mantuvo.
La configuración personal no se modificó, comprobado mediante hash antes y
después; no se publican su contenido, su hash ni los datos del escritorio.

El cliente `tests/installed_smoke.c` comprobó una ventana propia: icono verde
renderizado, contenido real de previews normal y minimizada y restauración por
clic. Pasó; se retiró su ventana y se restauraron foco/puntero. Se inspeccionó
el icono de Chrome junto a su título y los cuatro escritorios predeterminados
vigentes durante esa comprobación. No fue necesario rollback. Las copias y
las instrucciones locales de restauración se mantienen fuera del commit.

`installed_smoke.c` opera sobre una sesión habitual y no pertenece al runner
aislado: solo debe ejecutarse con autorización explícita. Los scripts de
sesión física quedaron preparados, pero no se ejecutaron y el usuario canceló
ese plan. Su inclusión como herramientas manuales no significa validación física.

## Límites y publicación

- Dos monitores lógicos y presencia de salidas reales comprobados; hotplug
  físico no ejecutado. El usuario ha considerado suficiente Xephyr/Xvnc.
- PseudoColor y pixmaps de color cuya profundidad no corresponde a la visual
  predeterminada usan fallback. No se adivina un colormap desconocido.
- Cambiar píxeles de WM_HINTS sin PropertyNotify no invalida la caché.
- No hay paginación del panel: muchos escritorios/launchers en una pantalla
  estrecha pueden dejar slots fuera del espacio disponible.
- No se han recorrido todas las aplicaciones, fallos de asignación ni carreras
  con clientes hostiles. La suite completa ASan/UBSan se ejecutó con LSan
  desactivado; la comprobación de fugas fue la integración instrumentada.
- El commit reúne código, correcciones, fuentes de pruebas, README,
  `examples/config` y este informe. Se excluyen binarios, backups, temporales,
  configuración personal, secretos y logs/capturas locales. No se cambia el
  predeterminado de cuatro escritorios ni se modifica `v0.4.14` o crea otro tag.

## Trabajo local posterior: selector visual de Alt+Tab

Base publicada: `7278216`. El árbol estaba limpio al empezar. La mejora se
entregó inicialmente sin commit. El usuario autoriza ahora un commit local
limitado al selector, sus pruebas y documentación: sin instalación, push ni
cambios de tags.

### Política comprobada antes de modificar

`client_cycle_focus()` sincroniza el foco, recorre `next`/`previous` de la lista
de clientes (orden de gestión, con wrap) y enfoca inmediatamente el candidato.
`can_receive_focus()` exige mapped, visible, no minimizada, escritorio actual
(o sticky) y un tipo/foco ICCCM elegible. Tipos normal, diálogo, utilidad y
barra de herramientas participan; dock y clientes sin input/WM_TAKE_FOCUS no.
`skip_taskbar` por sí solo no excluye de Alt+Tab. Las minimizadas se omiten:
se conserva esa política, sin restaurarlas ni introducir orden MRU.

### Implementación localizada

- `src/switcher.c`: popup override_redirect creado de forma diferida, con
  InputHint=false y sin foco, marco ni registro como cliente. Muestra iconos
  de la caché existente, títulos elipsizados y fila seleccionada. Las listas
  largas desplazan sus filas para mantener la selección visible.
- La navegación sigue llamando al mismo `client_cycle_focus()`. Un wrapper
  público del predicado existente permite dibujar exactamente los candidatos
  que acepta ese recorrido, sin copiar las reglas de elegibilidad.
- Monitor fijado al comenzar: el de la ventana enfocada, o el del puntero si
  no hay foco. Geometría centrada y acotada a ese monitor. No salta de pantalla
  al avanzar hacia un cliente de otro monitor.
- Grab de teclado sobre root, independiente del foco: conserva KeyRelease
  después de soltar Tab. Se consulta el mapa físico de teclas del modificador
  configurado, incluyendo Alt izquierdo/derecho. Solo al soltar la última Alt
  se oculta y se libera el grab. Escape cancela el popup sin deshacer el foco
  cambiado por el ciclo existente. Si no se consigue el grab, el ciclo previo
  sigue funcionando sin popup.
- No guarda punteros a clientes ni listas de XID persistentes: reconstruye la
  vista con la lista actual. Cierre/unmap de clientes, cambio de escritorio,
  RandR, cambio de mapping del teclado y cleanup cancelan la operación. Un
  reinicio destruye el popup antes de liberar clientes y dibujo.
- Se inhibe el foco por Enter y la programación de previews por movimiento
  del puntero mientras el selector está activo. Al ocultarlo se ignora solo el
  Enter generado por su propio XUnmapWindow (identificado por serial), para
  que el foco por ratón no deshaga la selección final; otros cruces siguen
  el tratamiento habitual. La política de stacking lo
  eleva sobre las ventanas enfocadas, también después de enfocar otra tarea.
- Integraciones pequeñas en keyboard, events, desktop, stacking y cleanup;
  Makefile incorpora el módulo y el target `switcher-smoke`.

### Verificación de esta mejora

Ejecutado con el WM real en Xephyr :151, dentro de Xvnc :150. Dos monitores
lógicos de 640×800 sobre un framebuffer 1280×800. No se utiliza la sesión
habitual para estas pruebas. El runner usa una copia privada del ejecutable y
rechaza una pantalla ya ocupada.

- `make check`: pasa con advertencias estrictas y `-Werror`.
- `tests/run_switcher.sh`: pasa en compilación normal. Xlib/XTest mantiene Alt
  físicamente pulsado, libera Tab, comprueba que el popup permanezca, avanza,
  retrocede con Shift y verifica el foco real al soltar Alt. Ambas teclas Alt
  también se comprueban: soltar una no cierra si la otra continúa pulsada.
- Comprueba orden, minimizadas excluidas (sin restauración), dock, input=false,
  otro escritorio y skip_taskbar elegible. Cubre cero/una ventana, Escape,
  cierre del cliente seleccionado y cambio de escritorio durante el gesto.
- Comprueba override_redirect, InputHint=false, ausencia en `_NET_CLIENT_LIST`
  y WM_STATE, foco en el cliente y liberación del grab con un segundo cliente.
  Icono y resaltado se validan por píxeles. El puntero sobre la taskbar no
  abre una preview encima del selector. Se ejecuta con
  `focus_follows_mouse=true`, incluyendo soltar Alt con el puntero encima de
  otro cliente situado debajo del popup: el foco permanece en el seleccionado.
- Monitor derecho con puntero en el izquierdo, y después monitor izquierdo:
  geometrías dentro de límites; lista de 31 clientes con desplazamiento y
  25 ciclos adicionales. Reinicio con el popup abierto y contador de arranques
  en el log, sin popup ni grab huérfanos al volver.
- Suite completa anterior y stress: pasan (fases 1–4, foco/teclado, taskbar,
  panel/menú, tray, autostart, screenshot, multimonitor/resize y previews).
- Compilación completa con ASan/UBSan y `-Werror`: pasa. La prueba específica
  del selector también pasa con ASan/UBSan y LeakSanitizer activo, sin informes
  de acceso, UB o fugas al salir. Se mantiene separada de las regresiones con
  `ASAN_OPTIONS=detect_leaks=0`, que no sirven como comprobación de fugas.

Capturas locales inspeccionadas: `right-forward.png`, `right-reverse.png`,
`left-monitor.png` y `scrolling.png`. Muestran icono, títulos, fila resaltada y
lista larga acotada. Logs/capturas quedan bajo `tests/evidence/switcher*`,
excluido de Git. Los tests nuevos son `tests/switcher_test.c` y
`tests/run_switcher.sh`.

### Hallazgo previo fuera del alcance

El primer intento destruía simultáneamente 30 ventanas durante el teardown y
registró BadWindow al consultar/enfocar candidatos que ya habían desaparecido.
Se reprodujo ese caso sin selector en el binario publicado: ocho BadWindow.
No se presenta como una regresión causada por el popup ni se oculta el intento
fallido. La suite del selector cierra por separado la lista de carga para
mantener ese problema previo separado de la comprobación de cierre durante
selección (que sí se ejecuta y pasa). No se amplía este cambio a un refactor de
la recuperación de foco ante destrucciones masivas. **El BadWindow preexistente
sigue pendiente; este commit no lo corrige.**

Limitaciones: monitores lógicos, sin hotplug físico ni instalación de esta
mejora. En monitores inferiores a 96×72 no se muestra el popup y se conserva
el cambio de foco; no se crea una geometría inválida. El foco sigue cambiando
inmediatamente como antes: Escape no revierte al cliente de inicio.


Comprobaciones finales y evidencias de esta fase: compilación estricta en
`tests/evidence/switcher-build-final.log`; prueba normal en
`switcher-final-result.log` y `switcher-final/`; prueba ASan/UBSan/LSan en
`switcher-asan-final-result.log` y `switcher-asan-final/`. La suite completa
normal está en `switcher-regressions.log`; su repetición ASan/UBSan con
`detect_leaks=0`, en `switcher-regressions-asan-no-lsan.log`. Las interrupciones
del anfitrión Xvnc y un intento con una opción no admitida por TightVNC no se
cuentan como pruebas del WM: se repitieron con el anfitrión dentro de la misma
ejecución de pruebas y una conexión de mantenimiento. No se modificó la
instalación para resolver esos fallos del entorno.

Resultado final de la repetición instrumentada completa: terminó con estado 0,
incluyendo la regresión de previews y el stress de 24 clientes. Esa ejecución
usa `detect_leaks=0`; la prueba específica final del selector mantiene LSan
activo y termina también con estado 0. Todos los servidores aislados se cierran
al finalizar los runners. Al terminar esa validación, `git diff --check` pasaba
y HEAD seguía siendo `7278216`; los tags coincidían con la lista previa. El ejecutable instalado conserva su
hash anterior; no se instala ni reinicia esta mejora en la sesión habitual.


### Revisión previa al commit local del selector

Se revisaron el diff y los archivos nuevos: solo contienen el selector visual,
sus integraciones de teclado/foco/stacking/limpieza, las pruebas Xlib/XTest y
la documentación correspondiente. No se modifica la recuperación de foco ante
cierres masivos ni se incluye ninguna corrección del BadWindow previo. Las
evidencias locales y ejecutables permanecen excluidos. Se repiten
`git diff --check` y `make check` con `-Werror` antes de crear el commit local:
ambas comprobaciones pasan. No se autoriza push, instalación ni creación de
tags.


## Rediseño local: tarjetas con contenido real y selección MRU (15 de noviembre)

Base: `10cb8fb`, árbol inicialmente limpio. Esta fase sustituye el selector de
filas anterior y **cambia deliberadamente su política de navegación**, conforme
a la petición nueva: incluye minimizadas, usa MRU, difiere el foco hasta soltar
Alt y devuelve el foco original al cancelar. Las descripciones históricas del
selector inicial conservadas arriba no describen esta nueva política.

### Archivos y arquitectura

- `src/switcher.c`: lista congelada de XID ordenada por recencia de foco, con
  desempate por orden de gestión; selección independiente del foco. Tarjetas
  de hasta 304 píxeles de ancho, imagen de hasta 288×180, título e icono,
  borde seleccionado de tres píxeles. Varias columnas/filas y páginas acotadas
  al monitor inicial. Solo la página visible conserva snapshots.
- `src/task_preview.c`: se reutilizan `acquire_source()`, `name_client_pixmap()`,
  `scaled_dimensions()` y `render_image()`. Este último admite un Drawable de
  destino; `thumbnail_snapshot()` ofrece una captura de una sola vez al
  selector. No se implementa un segundo motor de captura ni escalado.
- La carga de Composite/Render es independiente de `taskbar.preview` y del
  panel. Las ventanas elegibles se redirigen automáticamente al gestionarse,
  para conservar su backing store aunque estén tapadas; las capturas/escalados
  no se ejecutan continuamente. El estado y el pixmap minimizado comparten
  las rutas de ciclo de vida existentes y se liberan al retirar clientes.
- Los snapshots son pixmaps RGB propios de tamaño de tarjeta: Expose no
  vuelve a capturar la aplicación. Al salir se liberan snapshots y grab; el
  popup y su GC se reutilizan y se destruyen en cleanup. Su GC desactiva
  GraphicsExpose para no generar un bucle NoExpose al copiar imágenes.
- La lectura de miniaturas usa una transacción corta protegida y un manejador
  de error local, después de drenar errores previos. Un XID desaparecido da
  placeholder. La confirmación valida destrucciones pendientes bajo grab
  del servidor sin consumirlas del ciclo de vida normal. Esto se limita al
  selector; no cambia la recuperación de foco ante destrucciones masivas.
- `src/client.c`, `include/wm.h`: contador de recencia de foco y conexión del
  motor compartido al alta de clientes. No cambia la selección de foco normal
  fuera de Alt+Tab ni introduce propiedades EWMH adicionales.
- `tests/switcher_test.c`, `tests/run_switcher.sh`: sustituyen las expectativas
  antiguas de foco inmediato/minimizadas excluidas por las nuevas, y verifican
  contenido capturado. `tests/run_switcher_apps.sh` añade evidencia con cinco
  programas reales. `tests/smoke_xephyr.sh` adapta únicamente sus dos aserciones
  de minimizadas al comportamiento solicitado, y vuelve a minimizar la ventana
  para conservar el caso ICCCM posterior. README documenta la nueva experiencia.

### Comportamiento y límites

Alt+Tab inicia en la siguiente ventana MRU; Tab/Shift+Tab recorren el snapshot
congelado sin activar ventanas. Soltar la última Alt confirma y restaura una
minimizada si es necesario. Escape cancela y mantiene/restaura el foco original
si todavía es elegible. Un cliente nuevo no se inserta a mitad del gesto;
uno cerrado se elimina, ajustando el índice sin dereferenciar memoria liberada.

El popup override_redirect tiene InputHint=false, no recibe foco y queda fuera
de `_NET_CLIENT_LIST`, taskbar y el recorrido. Cambio de escritorio/monitor,
remapeo de teclado y reinicio cancelan el gesto. No se instalan compositores ni
se reclama una selección de compositor; se usa redirección automática de
ventanas individuales. El backing store tiene un coste de memoria dependiente
de las ventanas; las imágenes adicionales del selector están limitadas a la
página visible y no crecen con el número de gestos.

Sin Composite se muestran placeholders con iconos y títulos. También se usan
si una ventana ya estaba minimizada al iniciar el WM y no hay imagen retenida.
La recencia se mantiene en memoria y se reconstruye tras reinicio. En pantallas
inferiores a 192×160 se conserva la confirmación por teclado sin crear una
geometría de popup inválida. No se ha validado hotplug físico.

### Evidencias y pruebas de esta fase

Servidor Xvnc :150 como anfitrión, Xephyr :151 con dos monitores de 640×800;
Xephyr :152 para aplicaciones reales. No se ejecutan pruebas en el DISPLAY
habitual. Todas las evidencias se guardan en `tests/evidence/cards/`, ignorado
por Git, con programas y contenido desechables.

- Compilación inicial y final `make check`: pasa con advertencias estrictas y
  `-Werror`. `make config-icons-test` también pasa.
- `make switcher-smoke`: pasa con **taskbar.preview=false**. Se verifican por
  píxeles cinco contenidos distintos, incluido el pixmap conservado de una
  minimizada. Se incluyen ventanas horizontales y verticales sin deformación.
  El color de las imágenes ocupa miles de píxeles, no únicamente los iconos.
- Navegación: dos ventanas alternan mediante pulsaciones rápidas; cinco
  ventanas permiten avance/retroceso sin cambio de foco; Escape mantiene el
  origen y no restaura minimizadas. Confirmar sí las restaura. Ambas teclas Alt
  se comprueban; liberar una sola no confirma si la otra sigue pulsada.
- Orden congelado: un cliente nuevo que obtiene foco externo no se inserta
  durante el gesto. La confirmación sigue seleccionando la ventana del orden
  inicial. El cliente seleccionado puede cerrarse mientras el panel está
  visible, y se comprueba también cierre coincidente con la liberación de Alt.
- Doce ventanas adicionales: varias filas/páginas, selección dentro de límites,
  Escape sin cambios de foco, limpieza posterior. Cero y una ventana, incluida
  una única minimizada, también pasan.
- Dos monitores: el monitor del foco de origen se mantiene aunque la tarjeta
  elegida esté en el otro. También pasan cambio de escritorio y reinicio con
  selector visible; no quedan grabs ni popups visibles huérfanos.
- `SWITCHER_SERVER_ARGS='-extension Composite' SWITCHER_EXPECT_FALLBACK=1`:
  pasa el mismo test; no aparecen colores de contenido, sí iconos/títulos y
  placeholders. El WM arranca y confirma/restaura sin depender de Composite.
- Aplicaciones reales: xterm, xcalc, xedit, xfontsel y xmessage, cinco tarjetas
  reconocibles; foco sin cambio mientras se mantiene Alt y confirmación al
  soltarlo. Captura inspeccionada: `apps/five-applications.png`.
- CPU en reposo: el test mide ticks del proceso del WM durante 700 ms con el
  panel abierto. El resultado normal observado es 0 ticks; se comprueba que
  no haya repintado/captura en bucle. En la repetición final, XRes mide 193
  recursos antes y después de 15 gestos, con 0 bytes de pixmaps retenidos tras
  cancelar. Sin Composite: 187→187, también 0 bytes. Una medición anterior
  sin calentamiento mostró solo los dos recursos iniciales del popup y su GC;
  no se retiene una miniatura por gesto.
- Regresiones completas normales: pasan fases 1–4, foco, taskbar, tray,
  panel/menú, autostart, captura, RandR/resize, previews de barra y stress.
- ASan/UBSan: compilación completa estricta y prueba específica de tarjetas con
  LeakSanitizer activo pasan sin informes. La repetición de las regresiones
  completas usa `ASAN_OPTIONS=detect_leaks=0`: se registra por separado y no se
  presenta como comprobación de fugas. Los errores X11 tolerados se registran
  mediante `ANTONIOWM_LOG_XERRORS=1` en los WMs aislados.

Capturas inspeccionadas: `normal/five-real-thumbnails.png` (cinco contenidos,
minimizada y relaciones de aspecto distintas), `normal/many-real-thumbnails.png`
(lista larga), `apps/five-applications.png` (programas reales),
`fallback/fallback-five.png` (ausencia de Composite). Logs: `normal/client.log`,
`normal/wm.log`, `fallback/`, `asan/`, `regressions.log`,
`regressions-asan-no-lsan.log`, `build-final.log` y `asan-build-final.log`.

Los primeros ensayos detectaron repintados innecesarios: XCopyArea con el GC
anterior generaba NoExpose, que volvía a disparar el dibujo. Se corrigió con
un GC específico y geometría/mapeo solo cuando cambian; no se contabilizan los
intentos fallidos como pruebas superadas. Las capturas también motivaron
conservar la redirección del contenido oculto en lugar de adquirir únicamente
una superficie al abrir el popup.

**El BadWindow preexistente de destrucción masiva sigue separado y pendiente.**
No se atribuye a las tarjetas ni se presenta como corregido. No se instala,
reinicia la sesión habitual, crea commit, hace push ni se cambia ningún tag en
esta fase. Las pruebas aisladas no sustituyen una validación de hardware real.

Cierre de la validación de tarjetas: la repetición final ASan/UBSan de la suite
completa terminó con estado 0, incluido el stress. Se corrigió una espera del
test `smoke_task_preview_xephyr.sh`: EWMH se publica antes de terminar la carga
del motor de captura y, bajo ASan, el grep inmediato del diagnóstico sin
Composite podía ejecutarse demasiado pronto. Ahora se espera de forma acotada
el mismo diagnóstico y se comprueba la vida del WM. El intento fallido queda
en `cards/regressions-asan-first-attempt.log`; no se cuenta como superado.
La prueba específica de tarjetas con LSan activo también termina con estado 0,
sin supresiones ni informes, y las pruebas de CPU/XRes finales muestran 0 ticks
en 700 ms y 193→193 recursos (187→187 sin Composite), 0 bytes de pixmaps de
snapshot retenidos al cancelar. Las capturas con programas reales se revisaron
visualmente. `tests/run_switcher_apps.sh` no se conecta a la sesión habitual.


### Preparación de instalación controlada en la sesión habitual — 2026-11-15

Autorización posterior del usuario: instalar las tarjetas de Alt+Tab de forma
reversible, sin cambiar configuración, cerrar aplicaciones ni crear commit,
push o tags. Esta fase sustituye únicamente la prohibición de instalación de
la fase aislada anterior; su validación personal sigue pendiente.

- `git status --short` y `git diff` revisados: cambios del selector, motor de
  miniaturas compartido, pruebas y documentación; el BadWindow preexistente
  sigue pendiente, sin corrección ajena al cambio.
- `git diff --check`, `make check` (compilación con `-Werror`) y
  `make config-icons-test`: pasan. Nueva repetición normal y sin Composite del
  selector: pasa. Compilación ASan/UBSan y selector con LSan activo: pasan;
  regresiones completas ASan/UBSan con `detect_leaks=0`: pasan, sin constituir
  prueba de fugas. Logs en `tests/evidence/cards/` y
  `tests/evidence/deployment-cards-20261115-012031/` (ignorados por Git).
- Binario nuevo SHA256:
  `439cced43fb481dd7a08bf0abf30d526dc563cb3f6889b3f55c73f41a79a9cf8`.
  Anterior instalado y ejecutándose SHA256:
  `b8debd0f31638e469c77748db36580444f83291cea125a3462bfbb7db739a5c8`.
- Copia local anterior verificada byte a byte; instalación preparada con copia
  protegida en `/usr/local/lib/antoniowm/backups/20261115-012031/`, comprobación
  de hashes y sustitución mediante rename en el directorio del ejecutable,
  conservando propietario y modo (root:root, 0755).
- Recuperación preparada: `sudo
  /usr/local/lib/antoniowm/backups/20261115-012031/restore.sh` desde una TTY
  libre; restaura atómicamente y envía Super+Mayús+R al WM existente. La
  conexión X11, identidad de AntonioWM y teclas XTest se han comprobado con
  `restart-wm --check`, sin enviar entrada. Sintaxis y hashes de scripts
  verificados y sustitución/restauración ensayada en un directorio privado.
  No se presenta ese ensayo como una restauración real del sistema.
- Configuración personal: checksum previo conservado y sin cambios.

**Pendiente:** autenticación sudo local del usuario para ejecutar el instalador;
comprobación del ejecutable instalado, reinicio interno, comprobación de
clientes/proceso y prueba manual del selector en el escritorio habitual.
No se ha sustituido aún el ejecutable ni enviado el reinicio en esta fase.


### Instalación y reinicio interno verificados — 2026-11-15

El usuario ejecutó el instalador mediante sudo y confirmó su finalización sin
errores. Se comprobó después que `/usr/local/bin/antoniowm` coincide con el
binario nuevo (SHA256 `439cced43fb481dd7a08bf0abf30d526dc563cb3f6889b3f55c73f41a79a9cf8`),
con propietario root:root y modo 0755. La copia protegida
`/usr/local/lib/antoniowm/backups/20261115-012031/antoniowm.previous` coincide
con el hash anterior registrado. La configuración personal conserva su checksum.

Se ejecutó el helper protegido `restart-wm --restart`, equivalente a
Super+Mayús+R, después de comprobar identidad y acceso con `--check`.
El proceso AntonioWM conserva PID 1622 y `/proc/1622/exe` tiene ahora el hash
nuevo: evidencia de exec interno efectivo, no solo de sustitución en disco.
Xorg conserva PID 1335; no se cerraron ni reiniciaron servicios o sesión.

La comparación de propiedades X11 antes/después confirma los mismos cuatro
XID en `_NET_CLIENT_LIST`, sus PID de aplicación vivos y estados `WM_STATE`,
`_NET_WM_STATE` y escritorio sin cambios. Cada ventana responde a la consulta
`xwininfo`. EWMH mantiene un escritorio, índice 0 y etiqueta "1", como indica
la configuración personal. La identidad del WM y la conexión X11 vuelven a
pasar `restart-wm --check`. No se encontraron nuevos BadWindow/BadMatch/
BadDrawable, X Error ni fallos de ejecución en el tramo del registro de sesión
posterior al reinicio; esto no demuestra resuelto el BadWindow preexistente.

Evidencia local ignorada por Git: `session-before.json`, `session-after.json`
y `session-restart.log` en `tests/evidence/deployment-cards-20261115-012031/`.
No se incorporan registros de sesión ni datos personales al repositorio.

Recuperación disponible desde una TTY libre (Ctrl+Alt+F3, iniciar sesión):
`sudo /usr/local/lib/antoniowm/backups/20261115-012031/restore.sh`.
Restaura el binario anterior atómicamente y solicita el reinicio interno;
volver con Ctrl+Alt+F7. No se ejecutó una restauración real porque la
instalación y el reinicio superaron estas comprobaciones.

**Pendiente de confirmación del usuario:** funcionamiento interactivo de las
aplicaciones y prueba personal de Alt+Tab: miniaturas, MRU, minimizadas y
Escape. Las comprobaciones de procesos/propiedades no sustituyen esa prueba.
No se ha creado commit, realizado push ni modificado tags.


## Publicación 0.4.15 — Selector Alt+Tab con miniaturas de ventanas

El 15 de noviembre de 2026 el usuario confirmó personalmente el funcionamiento
del nuevo Alt+Tab en su sesión habitual de Debian 13 y dio por validada la
funcionalidad. Queda cerrada la validación personal pendiente de la sección
anterior. Autorizó publicar el commit en origin/main y la etiqueta v0.4.15.

Se actualiza `AWM_VERSION` a `0.4.15`: `antoniowm --version` y `-v` imprimen
`AntonioWM 0.4.15`, también sin DISPLAY. README y examples/config identifican
la versión nueva. Se conserva el historial 0.4.14, incluidos sus resultados y
su etiqueta original. Cuatro escritorios siguen siendo el valor de fábrica.

La revisión del diff incluye el selector, el motor de miniaturas compartido,
seguimiento MRU, pruebas, documentación y versión. No incluye una corrección
del BadWindow preexistente de destrucción masiva: continúa pendiente.
Los binarios, capturas, backups, logs y configuración personal permanecen
excluidos del commit.

Comprobaciones de publicación:

- `git diff --check`, `make check` (incluye `-Werror`) y
  `make config-icons-test`: pasan.
- `make switcher-smoke`, normal y con
  `SWITCHER_SERVER_ARGS='-extension Composite' SWITCHER_EXPECT_FALLBACK=1`:
  pasan sobre el binario 0.4.15, en Xephyr con anfitrión Xvnc aislado.
- Compilación 0.4.15 con `-Werror -fsanitize=address,undefined` y prueba
  específica del selector con LeakSanitizer activo: pasan sin diagnósticos.
  Esta prueba es distinta de la regresión completa ASan/UBSan anterior con
  `detect_leaks=0`, que no se presenta como comprobación de fugas.
- El primer intento concurrente de las regresiones de publicación agotó el
  timeout de `xdotool windowactivate --sync` antes del maximizado; no se cuenta
  como superado. Se repite la suite completa de forma secuencial.

Evidencia local ignorada: `tests/evidence/release-0.4.15/`; compilación estricta
y configuración en `tests/evidence/cards/release-0.4.15-{build,config}.log`.
La compilación de publicación solo genera el binario del repositorio. No se
sustituye de nuevo `/usr/local/bin/antoniowm` ni se reinicia el WM o la sesión;
el ejecutable instalado conserva su hash verificado, y la configuración
personal conserva su checksum. La cadena de versión del ejecutable instalado
corresponde a la compilación anterior y solo cambiará con otra instalación
expresamente autorizada.


La repetición secuencial de `tests/run_isolated_regressions.sh` sobre 0.4.15
terminó con estado 0: fases 1–4, configuración/taskbar, RandR/resize, captura,
panel/menú, XEmbed, autostart, previews de tareas y estrés de 24 clientes.
El runner completo y el selector ASan/UBSan/LSan terminaron con estado 0;
logs `regressions-serial.log`, `serial-result.log` y `asan-result.log`.
Preparada publicación mediante commit descriptivo y etiqueta anotada v0.4.15
sobre el mismo commit, con push explícito de main y esa única etiqueta.
Las etiquetas anteriores se comprueban por sus objetos, sin recrearlas.
