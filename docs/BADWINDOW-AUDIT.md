# Ciclo de vida X11: auditoría BadWindow

Fecha: 15 de noviembre de 2026. Base estable: `8b58078` (0.4.15).
Rama de investigación: `fix/x11-destroyed-clients`.

## Seguimiento de rendimiento

La medición inicial de 272 ms era un round trip del cliente, no una duración
medida de XGrabServer. La auditoría posterior, percentiles, intervalos reales de
bloqueo y optimizaciones están en
[X11-TRANSACTION-PERFORMANCE.md](X11-TRANSACTION-PERFORMANCE.md).
Los tiempos del apartado original de validación se conservan como históricos.

## Reproducción antes de modificar el gestor

Se compiló la base estable en una copia privada y se ejecutó bajo Xephyr,
alojado en Xvnc con cursor software y sin entrada del escritorio habitual.
Se mantuvo `ANTONIOWM_LOG_XERRORS=1` durante las pruebas.

1. Crear 30 ventanas y destruirlas en orden de creación reproduce exactamente
   **ocho BadWindow, petición 20 (GetProperty)**. Los XIDs corresponden a las
   últimas cuatro ventanas, dos consultas por ventana.
2. Gedit real, documento temporal y D-Bus privado: su cierre reproduce los
   **cuatro BadWindow/GetProperty** documentados anteriormente.
3. Variantes de destrucción inversa, foco, selector y transients producen además
   peticiones 28/29/42 sobre un candidato ya muerto: GrabButton, UngrabButton y
   SetInputFocus. La reproducción inicial de las cuatro variantes registró
   90 diagnósticos, no atribuidos únicamente al GetProperty histórico.

Evidencias locales ignoradas por Git:
`tests/evidence/badwindow-20261115/baseline-30/`, `baseline-destroy/`,
`baseline-gedit.log` y el directorio de Gedit que ese log identifica.

## Causas

Un `DestroyNotify` es información del servidor sobre un XID que ya no existe,
no una orden que vaya a destruirlo al atenderla el gestor. Por tanto, tratar
los eventos exclusivamente en orden de llegada deja objetos Client obsoletos
mientras otros eventos anteriores aún se están procesando.

En el cierre masivo, `handle_unmap_notify` sincronizaba y buscaba la destrucción
**sólo de esa ventana**. `client_unmanage` actualizaba inmediatamente la barra,
workarea y foco. Al desaparecer botones de la barra se hacían visibles otras
entradas cuyos iconos todavía no se habían cargado; consultar sus propiedades
causaba los ocho GetProperty sobre ventanas también destruidas. Si el cliente
retirado tenía foco, el candidato elegido de la lista podía estar igualmente
muerto, causando operaciones de grab y foco inválidas.

En Gedit quedaban PropertyNotify delante de DestroyNotify. Las rutas de hints,
protocolos y decoración intentaban leer propiedades del cliente desaparecido.
Comprobar únicamente UnmapNotify no protegía esos caminos.

Además, hacer una consulta de existencia y luego otra petición no elimina una
carrera X11: otra conexión puede destruir la ventana entre ambas. Un `XSync`
sólo, o silenciar BadWindow en el manejador, no establece una vida útil estable.

## Corrección

### Retirada por lotes antes de cualquier consulta dependiente

`events_reap_destroyed` recoge las destrucciones reales ya notificadas para los
clientes gestionados. Marca el conjunto completo y `client_reap_destroyed`
separa la liberación de recursos de la publicación/recuperación de foco:

- Se olvidan drag, botones, preview, asociaciones de escritorio, frames e iconos.
- Se retira todo el conjunto muerto antes de repintar, recalcular workarea o
  elegir foco. El padre transient vivo conserva preferencia; un padre muerto
  queda excluido igual que los otros candidatos.
- Barra, EWMH y foco se actualizan después de retirar el lote.
- El selector conserva XIDs, no punteros Client; su refresco poda las entradas
  retiradas y libera sus snapshots antes de volver a dibujar.

La retirada normal por UnmapNotify sigue siendo distinta: una ventana viva
puede retirarse y mapearse después. Se mantiene la limpieza/reparenting ICCCM.

### Eventos obsoletos y generaciones del XID

Se eliminan únicamente los eventos dirigidos a la ventana y anteriores a su
DestroyNotify. No se borra toda la cola que comparta ese número: otro cliente
puede reutilizar inmediatamente el XID para una ventana nueva, cuyo MapRequest
posterior debe conservarse. La prueba usa XCB para forzar esa reutilización.

Las notificaciones DestroyNotify sintéticas no se aceptan como prueba de
muerte del objeto del servidor. Para ventanas que mueren antes de gestionarse,
se omiten MapRequest y solicitudes de extents obsoletas y se conserva la
notificación real para el subsistema propietario (por ejemplo la bandeja).

### Cerrar la carrera entre notificación y petición

`src/x11.c` implementa secciones críticas X11 anidables:

1. Grab del servidor y barrera XSync al entrar en una transacción exterior.
2. Recogida de destrucciones pendientes y procesamiento de un evento.
3. Nueva conciliación antes del refresco final: XKillClient emitido por el
   propio gestor puede destruir varias ventanas dentro del mismo evento.
4. Ungrab y flush al salir; **no se conserva el grab durante poll()**.

El escaneo inicial y su publicación, los ticks de miniaturas y la limpieza también concilian antes de inspeccionar
clientes. Los grabs que ya utilizaban captura de miniaturas, confirmación del
selector y escaneo inicial pasan por el mismo contador: un ungrab interior no
puede liberar accidentalmente la protección exterior.

La protección evita que otra conexión destruya un XID vivo entre la barrera y
las operaciones dependientes. No se ha añadido una comprobación GetAttributes
por cada consulta ni una captura general que oculte errores.

**El manejador runtime_xerror y sus registros no se modifican.** Se elimina la
exención de BadWindow/GetProperty del test GTK CSD: ahora cualquier diagnóstico
X11 de esas pruebas hace fallar la ejecución.

## Pruebas de regresión específicas

`make destroyed-clients-smoke` ejecuta `tests/run_destroyed_clients.sh` en un
servidor Xephyr nuevo; no se conecta al WM de la sesión habitual.

El cliente de prueba cubre:

- Lotes de 30 ventanas: orden de creación e inverso, candidato superviviente,
  selector activo y transients con PropertyNotify obsoletos.
- Destrucción antes de MapRequest y de `_NET_REQUEST_FRAME_EXTENTS`.
- Churn sin grab del servidor por el cliente: propiedades, unmap y destrucción
  concurrentes con los round trips del WM.
- Retirada viva, remapeo y foco, para no confundir retirada con muerte.
- DestroyNotify sintético y reutilización inmediata del mismo XID.
- XKillClient iniciado por el WM contra una conexión propietaria de varias ventanas.
- XRes tras calentamiento y ciclos, y latencia observada de round trips.

Requisitos adicionales de esta prueba: XTest, XCB de desarrollo y libXRes.
Se puede señalar una biblioteca temporal con AWM_XRES_LIBRARY. El runner
conserva logs; WM_BINARY permite elegir un binario privado y DESTROY_TEST_CYCLES
el número de repeticiones. El comportamiento por defecto es estricto: no hay
lista de errores aceptados ni supresiones.

## Alcance y limitaciones

Las secciones críticas están limitadas a la ejecución de un evento/tick o a la
limpieza. Ese límite es de trabajo, no una garantía temporal absoluta: captura,
repintado o una cola grande pueden aumentar la latencia. La prueba registra el
máximo observado y falla si un round trip supera dos segundos. Los resultados
medidos se documentan con la validación final; no se certifica latencia máxima
para cualquier hardware o carga.

Se corrigen las dos reproducciones y sus caminos compartidos de clientes
normales. Esto no convierte en válidos XIDs arbitrarios enviados por clientes
malformados, ni garantiza que recursos externos que ya eran inválidos antes de
la barrera (por ejemplo pixmaps ajenos referidos por hints incorrectos) existan.
Los mecanismos de validación/fallback de iconos y Composite se conservan. No se
presenta esta auditoría como una prueba de todos los mensajes X11 posibles.

Las pruebas están aisladas. La versión estable instalada y su configuración
no se modifican ni se reinician. No hay merge, push ni incremento de versión.


## Validación final de esta rama

La matriz final se ejecutó sobre una copia privada exacta del código terminado;
fuentes y cabeceras se compararon después con el árbol de trabajo. Todos los
pasos terminaron con código 0, sin listas de errores aceptados:

| Prueba | Resultado |
| --- | --- |
| Compilación C11 estricta con -Werror y unitarias | Pasa |
| Diez ciclos: 1 500 cierres en lotes de 30 y 900 destrucciones tempranas/concurrentes, más controles de retirada, generaciones y conexión | Pasa, cero diagnósticos X11 |
| Regresiones completas existentes, incluido estrés de 24 clientes | Pasa |
| Gedit real, GtkHeaderBar GTK3 y Qt6 | Pasa, cero diagnósticos X11 de cierre |
| Selector visual Alt+Tab, foco diferido, Escape, cierre concurrente y recursos | Pasa |
| Integración X11: iconos, miniaturas, foco, escritorios, fullscreen y reinicios aislados | Pasa |
| Cinco ciclos de estrés con ASan/UBSan/LSan | Pasa |
| Gedit/GTK/Qt, selector e integración con ASan/UBSan/LSan | Pasa |

LSan estuvo activo con `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`, sin
supresiones. Comprueba las salidas normales de los procesos instrumentados;
no se presenta como una comprobación de asignaciones anteriores a un exec.

XRes se mantuvo en **88 recursos / 0 bytes de pixmaps** después del calentamiento
y las repeticiones de destrucción, tanto normal como instrumentado. La
integración mantuvo **120 → 120** recursos tras 40 ciclos y el selector
**193 → 193** tras 15 gestos, sin incremento de bytes de pixmaps.

Los máximos observados de round trip fueron **272 233 µs** en estrés normal y
**221 616 µs** con sanitizadores. Son mediciones de esta carga y máquina, no
límites garantizados. Documentan el coste de las secciones críticas y motivan
mantenerlas fuera de cualquier espera de entrada.

### Observación independiente del protocolo

`tests/x11_error_observer.c` es un interpositor sólo de pruebas. Registra cada
error antes de reenviarlo, sin alterarlo, al manejador Xlib elegido por el WM.
También observa los errores que pudieran llegar durante una captura temporal
de iconos o miniaturas. Se compiló como biblioteca LD_PRELOAD y se aplicó sólo
al proceso WM de runners aislados mediante un wrapper temporal.

El control positivo del binario estable produjo **exactamente ocho** errores
de protocolo BadWindow/GetProperty. Con el binario corregido, dos ciclos de
estrés y Gedit real generaron **cero errores de protocolo**, incluidos los
manejadores temporales. Esto complementa los logs normales y evita interpretar
un posible trap preexistente como prueba de ausencia de errores.

Evidencias conservadas en `tests/evidence/badwindow-20261115/` (ignoradas por Git):

- `baseline-30/`, `baseline-destroy/` y `baseline-gedit-evidence/`.
- `final/results.log`, logs completos de regresión/estrés y evidencia GTK/Qt.
- `final/sanitized-*`: compilación, estrés, GTK/Qt, selector e integración.
- `protocol-errors-baseline.log`: ocho errores del control positivo.
- `protocol-errors.log`: vacío en el corregido, con control del mismo observador.
- `observer-stress.log`, `observer-gedit.log` y `verification.json`.

No quedan errores conocidos de las reproducciones solicitadas. Permanecen los
límites de alcance y latencia descritos arriba. No se ha instalado ni activado
esta rama sobre el gestor habitual.
