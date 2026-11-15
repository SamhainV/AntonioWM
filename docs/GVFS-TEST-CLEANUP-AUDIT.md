# Auditoría comparativa de limpieza GVFS — 15 de noviembre de 2026

## Conclusión

La investigación separa tres causas: los montajes huérfanos procedían de
activación D-Bus sin supervisión completa; los fallos CSD/BadWindow observados
inicialmente usaban un ejecutable local desactualizado; y la batería general
tenía requisitos de entorno y de salida de evidencias que no estaban cubiertos
en una copia limpia del repositorio.

No se han modificado los fuentes del WM, sus cabeceras, su configuración
personal ni el binario instalado. No se han cambiado las aserciones de
`csd_moveresize_test.c` ni de `destroyed_clients_test.c`. No se han modificado
manejadores de errores, añadido supresiones ni aceptado diagnósticos X11.

La corrección está autorizada para integrarse en `main`. Conserva la versión
0.4.15 y la etiqueta existente; no instala ni reinicia el gestor habitual.

## Causa de GVFS

Creadores exactos:

- `tests/run_csd_moveresize.sh`: `/tmp/awm-csd-test.XXXXXX`.
- `tests/evidence/deployment-csd-20261115-cc1361c/real-apps-isolated.sh`:
  `/tmp/awm-deploy-apps.XXXXXX`.
- Otra copia del segundo script está bajo
  `tests/evidence/badwindow-20261115/after/tests/evidence/deployment-csd-20261115-cc1361c/`.

Los scripts de despliegue son evidencias locales ignoradas por Git, no un
instalador versionado. No existe un objetivo `make install` en este árbol.

`dbus-run-session` creaba un bus distinto del habitual, pero cargaba los
servicios estándar de activación. Los registros históricos de Gedit muestran activación de portales y de
monitores GVFS. Las variables GIO/GTK del cliente no bloqueaban esa cadena.
Los traps originales solo señalaban PID de wrapper/aplicación, WM y Xephyr;
no supervisaban descendientes, no comprobaban montajes y no forzaban salida
tras INT/TERM. Matar el wrapper no garantiza terminar sus servicios.

Los ocho montajes originales ya habían sido desmontados: no se puede
reconstruir el PID creador de cada uno. Sí se han identificado los creadores
de ambos patrones, la cadena de activación y el defecto de limpieza.

## Comparación CSD y BadWindow

La base inicial de la auditoría es `125468e908fcfd2d6863c06211771530b85e8f86`.
El ejecutable local `./antoniowm`, que usaban los runners por defecto, era
anterior a los fuentes de esa revisión. Su SHA-256 inicial era
`1ac3ccda74814835f29186ec63cc5a3cdabdea09c2df3de53108847293eff92d`.
No contenía los símbolos `events_reap_destroyed` ni `x11_transaction_*`.

Se extrajo `git archive 125468e` en directorios privados y se compilaron la
base y la candidata con los mismos flags estrictos y `-Werror`. Sus fuentes
del WM y las secciones `.text` de sus binarios son idénticos. Los ELF completos se compilaron con depuración en rutas distintas; se ha
verificado directamente la igualdad de sus secciones de código ejecutable.
El manifiesto conserva hashes e identificadores de compilación.

| Reproducción | Binario local antiguo | `125468e` recién compilado |
| --- | --- | --- |
| Protocolo CSD con el shell anterior, detenido antes de lanzar aplicaciones/D-Bus | Falla 134, aserción de tamaño | Pasa 0 |
| Protocolo CSD con supervisor | Falla 134, misma aserción | Pasa, también dentro de CSD completo |
| Arrastre de cabecera de Gedit con bus sin activación | Falla 134, no se mueve | Pasa, delta exacta 60/45 |
| Alt-arrastre de Gedit | El runner se detiene en la cabecera | Pasa, delta exacta 40/30 |
| Destrucción de clientes | BadWindow en WM y cliente de prueba | Pasa diez ciclos completos |
| Observador independiente de errores, dos ciclos solicitados | Se detiene antes de completarlos: 914 errores registrados | Cero errores; completa los dos ciclos |

La comparación del protocolo anterior usa el shell original y las mismas
aserciones, terminando antes de la parte que podía activar GVFS. No se ha
reintroducido deliberadamente el bus original con activación de escritorio.
La reproducción de Gedit utiliza siempre un bus seguro sin activación.

El error inicialmente señalado es **BadWindow, código 3, petición 20
GetProperty, minor 0**, dirigido a XID ya destruido. En el control positivo,
el observador registra 714 errores de ese tipo y 200 errores adicionales
repartidos entre otras peticiones. Se conserva la lista completa, no solo
los diagnósticos visibles del WM. El cliente antiguo también acaba leyendo
WM_STATE de un XID inválido en el control de notificación sintética.

El observador de `tests/x11_error_observer.c` se precarga únicamente en los
WM privados y reenvía cada error al manejador seleccionado; no lo silencia.
Con la base recién compilada y con la candidata registra cero errores.
La protección optimizada sigue pasando notificaciones DestroyNotify
sintéticas, generaciones sucesivas con reutilización de XID, muerte anterior
a MapRequest, mutaciones concurrentes, retirada/remapeo y XKillClient de una
conexión completa. No se necesitó cambiar el código de producción.

Hubo un segundo fallo de infraestructura: faltaba `libXRes.so.1` en la ruta
normal. Con los binarios actuales, el primer intento se detenía en la aserción
que comprueba dlopen, sin diagnósticos BadWindow. Las repeticiones completas
usan `AWM_XRES_LIBRARY` para indicar una copia temporal de esa biblioteca,
sin instalarla en el sistema.
El runner ahora comprueba esa dependencia antes de iniciar X11; mantiene la
aserción original del cliente.

## Cambios y garantías de propiedad

- `tests/isolated_session.py`: asigna siempre un directorio nuevo mediante
  mkdtemp y HOME/XDG privados, con runtime 0700. El socket D-Bus está dentro
  de ese runtime. No incluye directorios de servicios ni activación systemd;
  elimina direcciones heredadas de bus de sesión, starter y accesibilidad.
- Arranca una sesión/grupo de procesos nuevo. Un marcador de sesión evita
  reutilizar accidentalmente un AWM_TEST_ROOT heredado de otra ejecución.
  El líder no se recoge hasta señalar el grupo, evitando reutilización del
  PGID durante ese intervalo. Se restablece SIGCHLD a su disposición normal
  para que un SIG_IGN heredado no provoque recolección automática del líder.
- El supervisor actúa como subreaper. Termina el grupo propio con TERM y KILL;
  adopta descendientes que se separaron mediante setsid, comprueba su PPid
  contra el suyo y los señala por pidfd. Recoge los hijos terminados.
- La orden interna de terminación del WM comprueba pertenencia a la sesión
  supervisada y usa pidfd. Los runners CSD/despliegue ya no hacen limpieza
  mediante listas de PID individuales potencialmente caducados.
- El único desmontaje permitido es el punto exacto `runtime/gvfs` del
  directorio recién asignado y con tipo exacto `fuse.gvfsd-fuse`. Intenta
  desmontaje normal y, si persiste, lazy, con timeout. Otros tipos, incluidos
  `fuse.onedriver` y `fuse.portal`, se conservan y se informa del residual.
  No utiliza búsqueda global por nombre de proceso ni desmontajes recursivos.
- Conserva evidencias y no borra directorios temporales de otras ejecuciones.
  La limpieza no contiene rutas a `/run/user/1000/gvfs` ni OneDrive.
- `tests/test_wm_build.sh`: compila fuentes actuales en una copia privada
  cuando no se indica `WM_BINARY`; un binario explícito se conserva para
  comparaciones/sanitizadores. Guarda su SHA-256. No recompila ni reemplaza
  `./antoniowm` ni ningún ejecutable instalado.
- Se actualizaron `run_csd_moveresize.sh`, `run_destroyed_clients.sh` y
  `run_x11_integration.sh` para usar esos mecanismos.
- `tests/run_deploy_apps.sh` es la entrada mantenida para el escenario de
  despliegue. Requiere `LUNA_BINARY` y `DEPLOY_TEST_BASE`; permite configurar `XDO_TOOL`.
  Las dos entradas históricas locales ahora redirigen a este runner; están
  ignoradas por Git y no forman parte de un diff versionado normal.
- `tests/x11_integration.c` y su runner respetan el directorio de evidencias.
  Las capturas usan nombres concretos en un directorio propio por defecto;
  se elimina el barrido que convertía y borraba todos los PPM de
  `tests/evidence`, incluidos posibles archivos ajenos. Las aserciones
  funcionales se conservan y se añaden comprobaciones de ruta.
- `tests/test_isolated_session.py` cubre procesos, señales, aislamiento del
  bus, selección de montajes, fallback lazy y errores de desmontaje mediante
  mocks. `tests/test_isolated_session_fuse.py` añade pruebas reales opt-in.

Estas comprobaciones impiden que la limpieza seleccione procesos GVFS de la
sesión habitual: no pertenecen a la sesión/grupo nuevo ni son descendientes
adoptados de este supervisor. Tampoco seleccionan el montaje de OneDrive o
GVFS habitual: las rutas no coinciden y el tipo onedriver se rechaza incluso
en un punto simulado con el nombre esperado.

## FUSE real y límites de la primera comprobación

El informe inicial confundió la ausencia de `/dev/fuse` en el sandbox con su
indisponibilidad en el entorno de ejecución. Fuera del sandbox sí existe el
dispositivo. Se han hecho pruebas reales allí, además de conservar los mocks.

Las pruebas reales inician explícitamente `gvfsd --no-fuse` y
`gvfsd-fuse -f` bajo el HOME/runtime/bus privado del supervisor. No usan
`--replace`, servicios del bus habitual ni un montaje preexistente.

Seis escenarios reales: salida normal, salida 7, SIGINT, SIGTERM, SIGHUP y
muerte SIGKILL del daemon FUSE. En este último se comprueba realmente
`ENOTCONN` al consultar el montaje privado antes de salir y se verifica después
su desaparición de mountinfo. En cada caso todos los montajes anteriores
siguen presentes. Son pruebas FUSE reales; los mocks, por separado, verifican
la selección y el fallback sin equivaler a una validación de kernel.

## Batería y evidencias

Las pruebas gráficas finales se ejecutan sobre un **Xvnc privado :194** con
Xephyr anidados, nunca sobre el WM de :0. Los primeros intentos de batería
normal e instrumentada encontraron un crash de Xephyr en AllocARGBCursor.
Se reprodujo también con el script original de `125468e`. Para este anfitrión
se usa un wrapper temporal `Xephyr -sw-cursor -no-host-grab`; no se cambian
las aserciones ni se acepta el crash como pase.

Otro primer intento de integración falló al abrir una captura: EVIDENCE_DIR
se aplicaba a logs, pero el cliente seguía escribiendo en una ruta fija que
no existía en git archive. Se corrigió el arnés y se repite la prueba.

Los sanitizadores se aplican al WM completo con
`-fsanitize=address,undefined -fno-omit-frame-pointer` y
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`,
`LSAN_OPTIONS=exitcode=23`, sin supresiones. Los clientes GTK/Qt del toolkit
no se presentan como compilaciones instrumentadas de esas bibliotecas. LSan
comprueba salidas normales; no analiza las asignaciones anteriores a un exec.

Las evidencias detalladas se conservan solo localmente, fuera de Git. Incluyen
matrices de resultados, hashes de compilación, observación independiente de
errores de protocolo y comparaciones de montajes/procesos anteriores y
posteriores. Los runners imprimen su directorio propio al terminar. No se
publican logs, capturas, tablas de procesos ni datos de la sesión personal.

Resultados finales (código 0 en todos los casos de validación):

| Validación | Normal | ASan/UBSan/LSan |
| --- | --- | --- |
| CSD completo: protocolo, Gedit, GTK3, Qt6, transients, foco y Alt+Tab | Pasa | Pasa |
| Destrucción: cinco ciclos con los runners finales | Pasa | Pasa |
| Regresiones generales: parser, fases 1–4, taskbar, monitores/resize, capturas, panel/menú, systray, autostart, miniaturas y estrés | Pasa | Pasa |
| Selector Alt+Tab específico, recursos, cierre concurrente y reinicio | Pasa | Pasa |
| Integración X11, iconos, 1/4/6/16 escritorios y reinicios | Pasa | Pasa |
| Limpieza: señales, fallo, SIGKILL del cliente, setsid, TERM ignorado, SIGCHLD heredado, bus y mocks | 15 pruebas pasan | No aplica |
| GVFS/FUSE real, incluido endpoint desconectado confirmado | 6 pruebas pasan | No aplica |

Además, `125468e` y la candidata completan diez ciclos de destrucción cada
uno en la comparación específica y dos ciclos con el observador independiente.
El selector conserva 193 → 193 recursos tras quince gestos y la integración
120 → 120 tras cuarenta ciclos, sin incremento de bytes de pixmaps.
Los logs finales no contienen informes ASan, UBSan, LSan ni diagnósticos X11.
La sintaxis shell de los runners modificados y `git diff --check` pasan.

Las capturas de host anteriores y posteriores conservan **todas las líneas
de montajes preexistentes**, incluidas las de `/run/user/1000/gvfs` y
el punto de montaje habitual de OneDrive, con sus mismos ID de montaje. Conservan también los PID
y tiempos de inicio de todos los procesos habituales cuyo nombre comienza
por gvfs/onedriver. No queda ningún montaje `runtime/gvfs` bajo los prefijos
de pruebas. `df -h` termina con código 0 en la comprobación final fuera del sandbox.

Las dos reproducciones de control que fallan son deliberadas:
`stable-original-smoke-unadapted` reproduce el crash ambiental del cursor y
`old-csd-real-reproduced` reproduce el defecto del binario antiguo. No se
cuentan como validaciones superadas ni se mezclan con los pases finales.


## Límites que permanecen

- SIGKILL dirigido al propio supervisor, SIGSTOP indefinido, un fallo del
  kernel o apagado abrupto no ejecutan handlers de Python. No se promete
  limpieza automática en esos casos. Sí se prueban la muerte abrupta del
  cliente/daemon y señales capturables al supervisor. La ausencia de
  activación D-Bus sigue bloqueando la cadena GVFS original aunque no llegue
  a ejecutarse la limpieza; no es un contenedor para comandos arbitrarios
  que creen otros montajes explícitamente.
- No se ha certificado integración de portales/accesibilidad/volúmenes
  remotos mediante el bus de escritorio: se deshabilita deliberadamente en
  estas pruebas aisladas. La instancia FUSE real es vacía, sin OneDrive ni
  volúmenes remotos asociados.
- El escenario histórico específico de LunaExplorer no se ejecuta: requiere
  un binario externo y fixtures de despliegue. Su entrada usa el mismo
  supervisor verificado; GTK3, Qt6 y Gedit se validan con fixtures actuales.
- Los directorios en /tmp son evidencias conservadas y pueden desaparecer
  con una limpieza posterior del sistema. No deben ejecutarse snapshots
  históricos como sustituto de los runners mantenidos.

## Recuperación segura después de SIGKILL al supervisor

SIGKILL al supervisor impide ejecutar su limpieza. Es distinto de SIGKILL al
cliente o daemon FUSE: esos dos casos sí se supervisan y se han probado. No
hay un barrido automático de ejecuciones antiguas, porque podría seleccionar
recursos que ya no pertenecen a la prueba.

Antes de cualquier recuperación manual deben cumplirse estas condiciones:

1. Identificar **una sola ejecución** mediante su mensaje `Evidence:` y la
   procedencia de su directorio. Debe ser un directorio propio bajo `/tmp`,
   con uno de los prefijos admitidos, sin componentes simbólicos y perteneciente
   al usuario que ejecutó la prueba. Un nombre que coincida con el patrón no
   demuestra por sí solo la propiedad. Si falta esa evidencia, no actuar.
2. Si el supervisor sigue vivo, comprobar su identidad y solicitar primero
   SIGTERM para que ejecute su limpieza normal. Si ya murió, no señalar un
   PID o PGID leído de un archivo antiguo: puede haberse reutilizado.
   `session.pid` identifica la sesión durante la ejecución, pero no constituye
   una autorización permanente para terminar ese número de proceso.
3. Para procesos supervivientes, verificar de nuevo su identidad actual,
   tiempo de inicio, sesión y entorno `AWM_TEST_ROOT` frente a esa ejecución.
   Mantener una referencia pidfd mientras se comprueba y señala el proceso.
   No usar `pkill`, `killall` ni señales a grupos deducidos de PID caducados.
   Si no se puede demostrar la pertenencia, detener la recuperación.
4. Solo considerar el punto exacto `<directorio-propio>/runtime/gvfs`, y
   únicamente cuando `/proc/self/mountinfo` confirme allí el tipo
   `fuse.gvfsd-fuse`. Comprobar que la ruta no se ha sustituido ni redirigido.
   Intentar desmontaje normal; utilizar lazy solo si persiste ese mismo punto
   y se mantiene la prueba de propiedad. No desmontar rutas de la sesión
   habitual, OneDrive ni otros tipos de filesystem, aunque estén desconectados.
5. Volver a comprobar procesos y mountinfo antes de eliminar cualquier dato.
   La opción predeterminada es conservar las evidencias. No utilizar globs,
   desmontajes globales ni borrados recursivos como método de recuperación.

Estas condiciones describen una recuperación verificada; no añaden un modo
que permita tomar posesión de temporales o procesos ajenos. Las pruebas FUSE
reales requieren Linux, las operaciones pidfd/subreaper, `fusermount3`, los
binarios GVFS usados por el fixture y acceso a `/dev/fuse`. Se solicitan con
`AWM_REAL_FUSE_TESTS=1 python3 tests/test_isolated_session_fuse.py -v`.
Si no hay acceso al dispositivo, los mocks se mantienen como comprobación
de selección y errores, sin presentarlos como una prueba FUSE real.
