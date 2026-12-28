> La candidata R5 y sus límites se describen en las [notas de 0.4.16](0.4.16.md). Las mediciones de noviembre siguientes son históricas.

# Auditoría de rendimiento de las transacciones X11

Fecha: 15 de noviembre de 2026. Rama: `fix/x11-destroyed-clients`.
Comparaciones: estable `8b58078` (0.4.15), corrección BadWindow inicial `0aff971`,
y optimización posterior de esta rama. Ningún binario se instaló ni activó.

## Qué significaban los 272 ms

El dato histórico **272 233 µs** era el máximo de una llamada XSync del cliente
de estrés, no un cronómetro de XGrabServer. Aquella muestra no tenía etiqueta
de operación ni traza: **no es posible atribuir su instancia exacta a una
función retrospectivamente**, ni afirmar que X11 estuvo bloqueado 272 ms
seguidos en una única sección crítica.

Se repitió la misma familia de cargas con etiquetas y sin instrumentar el WM:
la mayor espera fue **175 769 µs**, en el XSync de una solicitud de activación
tras crear una ráfaga de 30 ventanas. La traza separada identifica MapRequest,
client_manage y los repintados de barra como rutas costosas. Las aperturas
realizaban tres o cuatro repintados completos dentro de una transacción.

La espera del cliente incluye cola de peticiones, varias transacciones,
planificación y trabajo del servidor. Su valor no equivale a la duración de
un grab. La evidencia apunta al trabajo repetido y al encadenamiento de grabs;
no demuestra que aquella muestra histórica fuese una única operación de 272 ms.
En la repetición final de diez ciclos, el máximo del mismo tipo de XSync fue
**9 647 µs** (normal) y **8 687 µs** (sanitizado), sin errores X11.

## Método de medición

Todos los ensayos usaron Xephyr dentro de Xvnc, sin entrada ni documentos del
escritorio real. Cada versión tuvo configuración temporal, sin autostart ni
launchers. Los binarios comparados se compilaron con -O2 y **sin instrumentación**.
Se hicieron tres repeticiones por versión y carga, en ejecución secuencial:

- Normal: seis ventanas, sin productor de estrés.
- Estrés: 30 ventanas y un proceso independiente que cambia un título cada
  10 ms (100 notificaciones por segundo).
- Ventanas grandes: seis ventanas de 1000×700; se miden teclado, selector y
  barra. No se mezclan esas muestras con movimiento/redimensionamiento.

La sonda independiente realiza XNoOp + XSync aproximadamente cada milisegundo.
Sus resultados aquí se limitan al intervalo de interacción, excluyendo la
preparación y el cierre masivo. Incluyen también planificación del proceso:
son una medida de respuesta del servidor, **no sólo tiempo de grab**.

Las métricas de entrada son:

- Teclado: desde inyectar F6 hasta recibir KeyPress en la aplicación de prueba.
- Mover/redimensionar: hasta confirmar la geometría exacta solicitada, con
  saltos de cuatro píxeles. Cada muestra requiere una actualización nueva.
- Alt+Tab: hasta confirmar píxeles reales de miniatura, no únicamente IsViewable.
  Se descarta un gesto inicial de calentamiento por repetición.
- Barra: hasta confirmar minimización/restauración y foco por WM_STATE/EWMH.
  No se presenta esa métrica como una medición de cada píxel del repintado.

Se conservan todas las muestras CSV. Los percentiles son rangos más próximos
(ceil(n·p)), agregando las tres repeticiones. No son una garantía probabilística
para otros equipos. Los modos de latencia desactivan previews de hover para
no mezclar el retardo configurado de hover con respuesta de clic; la corrección
y el contenido de las miniaturas se comprueban en las regresiones separadas.

Los ensayos piloto detectaron carreras del propio verificador al soltar Alt
antes de confirmar Escape y al buscar un icono que la barra no dibuja cuando
los botones son estrechos. Se corrigió el verificador y esos pilotos no forman
parte de las tablas. También se observó una espera de entrada encolada en Xlib,
corregida en el WM y descrita abajo; los diagnósticos piloto se conservan.
Las 27 ejecuciones de las tablas terminaron correctamente.

## Percentiles de respuesta

Todas las cifras son **milisegundos**. E = estable; B = BadWindow inicial;
O = optimizada. La tabla conserva tamaños de muestra y máximos para que un
p99 favorable no oculte una cola poco frecuente.

### Normal

| Métrica | Versión | n | p50 | p95 | p99 | Máximo |
|---|---|---:|---:|---:|---:|---:|
| Sonda X11 | E | 3376 | 0.554 | 8.765 | 9.614 | 179.115 |
| Sonda X11 | B | 2282 | 2.738 | 15.981 | 19.973 | 108.234 |
| Sonda X11 | O | 2528 | 0.316 | 6.354 | 7.170 | 23.783 |
| Teclado | E | 600 | 0.220 | 0.262 | 0.402 | 1.994 |
| Teclado | B | 600 | 0.225 | 0.275 | 0.312 | 3.548 |
| Teclado | O | 600 | 0.225 | 0.272 | 0.397 | 3.164 |
| Mover | E | 360 | 0.720 | 2.006 | 3.613 | 11.450 |
| Mover | B | 360 | 0.880 | 2.726 | 4.149 | 5.682 |
| Mover | O | 360 | 0.656 | 1.966 | 5.215 | 5.744 |
| Resize | E | 360 | 1.387 | 2.003 | 2.266 | 2.481 |
| Resize | B | 360 | 3.540 | 4.078 | 4.242 | 4.456 |
| Resize | O | 360 | 2.454 | 3.445 | 4.039 | 5.063 |
| Alt+Tab visible | E | 300 | 1.886 | 2.315 | 2.700 | 3.480 |
| Alt+Tab visible | B | 300 | 16.039 | 20.807 | 47.216 | 108.446 |
| Alt+Tab visible | O | 300 | 2.255 | 3.024 | 3.918 | 5.397 |
| Minimizar desde barra | E | 300 | 4.309 | 5.529 | 5.787 | 6.396 |
| Minimizar desde barra | B | 300 | 5.836 | 7.515 | 8.239 | 10.951 |
| Minimizar desde barra | O | 300 | 2.761 | 3.783 | 4.145 | 4.353 |
| Restaurar desde barra | E | 300 | 7.428 | 9.303 | 10.086 | 10.945 |
| Restaurar desde barra | B | 300 | 8.036 | 9.509 | 10.683 | 12.344 |
| Restaurar desde barra | O | 300 | 2.471 | 3.435 | 3.898 | 5.162 |

### Estrés

| Métrica | Versión | n | p50 | p95 | p99 | Máximo |
|---|---|---:|---:|---:|---:|---:|
| Sonda X11 | E | 6311 | 1.858 | 9.234 | 17.947 | 162.027 |
| Sonda X11 | B | 3228 | 9.037 | 33.043 | 43.203 | 71.557 |
| Sonda X11 | O | 3944 | 0.202 | 11.018 | 13.444 | 71.068 |
| Teclado | E | 600 | 0.203 | 0.573 | 1.087 | 16.538 |
| Teclado | B | 600 | 0.165 | 0.271 | 15.483 | 28.900 |
| Teclado | O | 600 | 0.255 | 0.439 | 2.688 | 4.044 |
| Mover | E | 360 | 0.490 | 2.926 | 5.518 | 13.215 |
| Mover | B | 360 | 0.856 | 3.507 | 4.479 | 4.879 |
| Mover | O | 360 | 0.681 | 4.857 | 7.551 | 9.404 |
| Resize | E | 360 | 1.345 | 1.963 | 4.772 | 24.144 |
| Resize | B | 360 | 5.493 | 7.107 | 8.946 | 12.876 |
| Resize | O | 360 | 2.491 | 3.663 | 4.051 | 4.439 |
| Alt+Tab visible | E | 300 | 11.852 | 18.557 | 23.132 | 25.079 |
| Alt+Tab visible | B | 300 | 48.327 | 68.864 | 87.244 | 107.967 |
| Alt+Tab visible | O | 300 | 7.829 | 20.927 | 23.044 | 23.919 |
| Minimizar desde barra | E | 300 | 14.689 | 20.933 | 23.769 | 30.995 |
| Minimizar desde barra | B | 300 | 16.211 | 22.207 | 23.813 | 29.186 |
| Minimizar desde barra | O | 300 | 3.425 | 4.226 | 5.429 | 5.694 |
| Restaurar desde barra | E | 300 | 22.570 | 29.579 | 32.200 | 37.107 |
| Restaurar desde barra | B | 300 | 24.347 | 33.292 | 39.000 | 44.143 |
| Restaurar desde barra | O | 300 | 3.767 | 4.537 | 5.687 | 6.434 |

### Ventanas grandes

| Métrica | Versión | n | p50 | p95 | p99 | Máximo |
|---|---|---:|---:|---:|---:|---:|
| Sonda X11 | E | 3992 | 0.577 | 7.812 | 13.958 | 62.554 |
| Sonda X11 | B | 1677 | 6.792 | 18.896 | 26.313 | 129.467 |
| Sonda X11 | O | 2090 | 0.344 | 10.378 | 12.366 | 40.960 |
| Teclado | E | 600 | 0.228 | 0.275 | 0.429 | 2.136 |
| Teclado | B | 600 | 0.224 | 0.275 | 0.355 | 3.794 |
| Teclado | O | 600 | 0.228 | 0.272 | 0.350 | 3.072 |
| Alt+Tab visible | E | 300 | 3.084 | 4.424 | 12.239 | 16.038 |
| Alt+Tab visible | B | 300 | 18.167 | 25.910 | 32.506 | 64.638 |
| Alt+Tab visible | O | 300 | 3.566 | 5.352 | 6.381 | 19.570 |
| Minimizar desde barra | E | 300 | 4.890 | 6.428 | 7.794 | 8.436 |
| Minimizar desde barra | B | 300 | 8.300 | 9.973 | 10.627 | 11.061 |
| Minimizar desde barra | O | 300 | 3.175 | 4.841 | 5.895 | 6.411 |
| Restaurar desde barra | E | 300 | 7.923 | 10.499 | 12.277 | 16.131 |
| Restaurar desde barra | B | 300 | 8.367 | 9.705 | 10.674 | 11.679 |
| Restaurar desde barra | O | 300 | 3.343 | 5.515 | 6.677 | 7.779 |

## Cuánto bloquea realmente XGrabServer

`tests/x11_transaction_trace.c` observa las llamadas originales, sin añadir
peticiones X11. Guarda en memoria y escribe el CSV al salir, nunca dentro del
grab. Los ámbitos privados atribuyen trabajo a barra, selector, snapshots,
creación/retirada de clientes y texto. No están compilados en el producto.

Se registran t0 antes de XGrabServer, t1 al recibir la barrera nativa de entrada,
t2 antes de XUngrabServer y t3 al recibir una barrera posterior. Por orden de
peticiones de la conexión, el tiempo de bloqueo real pertenece al intervalo:

```text
t2 - t1 <= duración real del grab <= t3 - t0
```

En la versión antigua, t3 puede ser la barrera de la siguiente transacción.
Si entre ambas hay una espera del cliente, su cota superior es amplia: **no se
interpreta ese hueco como servidor bloqueado**. En la optimizada existe una
confirmación inmediatamente después de liberar el servidor; las cotas son
mucho más estrechas para todas las transacciones.

| Carga optimizada | n | p50 inferior–superior | p95 inferior–superior | p99 inferior–superior | Máximo inferior–superior |
|---|---:|---:|---:|---:|---:|
| Ráfagas/cierres de 30 | 45 233 | 0.012–0.046 | 0.045–0.334 | 2.021–2.429 | 22.263–23.663 |
| Seis ventanas grandes | 9 721 | 0.006–0.042 | 0.185–0.857 | 1.537–1.752 | 9.558–9.736 |

En el perfil antiguo, el mayor intervalo estrechamente acotado de MapRequest
estuvo entre **32.391 y 32.764 ms**, con cuatro repintados de barra. En el nuevo,
los MapRequest tienen una mediana de cota inferior de **3.013 ms** frente a
**6.849 ms**, y p99 **9.799 ms** frente a **28.977 ms**. El máximo nuevo global
corresponde al primer pintado/captura del selector con 30 ventanas, no al cierre
masivo ni a una espera de poll con el servidor retenido.

Las trazas identifican llamadas y cotas, pero su instrumentación puede alterar
la planificación aunque no añada peticiones. Una primera técnica que añadía
XSync al medir cada liberación modificó especialmente la cesión entre clientes;
se descartó para la comparación final. Por ello las tablas de respuesta usan
binarios sin perfilador y los tiempos internos se presentan por separado.

## Optimizaciones aplicadas y protección conservada

1. **Un repintado por evento.** Las solicitudes de barra y selector se marcan
   pendientes y se ejecutan una vez al finalizar la transacción exterior.
   El perfil pasó de tres/cuatro repintados por apertura a uno. El render sigue
   protegido; no se usan punteros Client o XIDs vivos después de soltar el grab.
2. **Colores de paleta reutilizados.** La paleta del WM tiene píxeles asignados
   de sólo lectura. Se evita XQueryColor por cada texto con una caché pequeña,
   invalidada en draw_cleanup. En el perfil de ráfagas, las consultas de color
   dentro de grabs pasaron de **51 813 a 2**. Se verifican también 16 y 8 bits.
3. **Confirmar la liberación.** XSync después de XUngrabServer confirma que el
   servidor se ha liberado antes de encolar otro grab. La espera está fuera de
   la sección crítica y permite atender a las otras conexiones. No se promete
   una política de planificación concreta del servidor.
4. **Barrera posterior sólo si hace falta.** La segunda conciliación dentro del
   evento se conserva para XKillClient emitido por el propio WM. No se repite
   sin necesidad en eventos ordinarios: otras conexiones siguen bloqueadas y
   la conciliación inicial ya cubre sus destrucciones anteriores.
5. **No dormir con entrada pendiente.** Renderizado/XSync puede leer eventos
   en la cola interna de Xlib y vaciar el socket. Se vuelve a comprobar XPending
   antes de poll para no esperar actividad nueva cuando ya hay trabajo en memoria.
   Un ensayo de movimiento exacto de un píxel que antes se detenía vuelve a pasar.

Siguen vigentes la retirada por lotes, el rechazo de DestroyNotify sintéticos,
las generaciones de XID y los grabs anidables. El manejador runtime_xerror y
sus registros permanecen idénticos. Los renders/snapshots necesarios siguen
dentro de la protección: soltarlos arbitrariamente reabriría la carrera.

## Valoración para integración

**No recomendaría integrar 0aff971 sin estas optimizaciones.** La variante
optimizada sí me parece adecuada para una integración controlada: la matriz
final de regresión y sanitizadores ha terminado íntegramente con código 0.

En carga normal, teclado y selector responden en pocos milisegundos; la barra
mejora respecto de la estable. Bajo estrés, Alt+Tab queda cerca de la estable y
la barra mejora ampliamente. No todas las cifras son iguales o mejores: el
p99 de teclado estresado aumenta unos 1.6 ms respecto de la estable y mover
unos 2 ms. Se documentan esos costes, no se ocultan con una afirmación general
de que ninguna métrica empeora.

Un grab excepcional de unos 24 ms bajo estrés puede superar un intervalo de
16.7 ms a 60 Hz. Por tanto **no se garantiza ausencia absoluta de saltos de
frame**, ni latencia máxima en cualquier hardware o aplicación. No se han
observado en la optimización las esperas de 175–272 ms del ensayo anterior.
Las mediciones son de X11 aislado, no una validación del escritorio habitual
con todas sus aplicaciones y cargas. No se instala ni activa nada para resolver
esa limitación sin autorización independiente.

## Reproducción y evidencias

- `tests/run_x11_latency.sh`: runner aislado con WM_BINARY, LATENCY_MODE
  (normal/stress/large), LATENCY_REPETITIONS, EVIDENCE_DIR y display libre.
- `tests/x11_latency_bench.c`: cliente de interacción y sonda independiente;
  LATENCY_POINTER_STEP=1 permite repetir el ensayo de entrada rápida exacta.
- `tests/summarize_x11_latency.py`: JSON con p50/p95/p99, máximos y muestras.
- `tests/profile_x11_transactions.py`: construye una copia instrumentada privada
  a partir de un ref o del árbol de trabajo, sin ejecutar ni instalar el gestor.
  Su LD_PRELOAD y AWM_GRAB_TRACE se usan sólo en un runner aislado.

Evidencias locales (ignoradas por Git):
`tests/evidence/x11-performance-20261115/`. Se conservan los CSV sin filtrar,
logs de las 27 ejecuciones, pilotos separados, perfiles pasivos, código de
instrumentación, resumen JSON y logs completos de regresión/sanitizadores.


## Regresiones finales después de las modificaciones

Fuentes y cabeceras de la copia probada se compararon con el árbol de trabajo.
Se completaron sin errores:

- Compilación estricta -Werror y unitarias de configuración/iconos/.desktop.
- 1 500 cierres masivos y 900 destrucciones tempranas/concurrentes, retirada,
  XID reutilizado y XKillClient de una conexión con varias ventanas.
- Regresiones completas, incluidos foco, barra, escritorios, tray y miniaturas.
- Gedit real y fixtures GTK3/Qt6, sin exenciones de errores X11.
- Selector visual Alt+Tab y pruebas XRes.
- Integración X11 y renderizado de iconos a 16 y 8 bits.
- Estrés, Gedit/GTK/Qt, selector e integración bajo ASan/UBSan/LSan con
  `detect_leaks=1:halt_on_error=1`, sin supresiones.
- Observador independiente de todos los errores de protocolo, incluidos los
  manejadores temporales: registro vacío en el optimizado.
- Runner público y ensayo exacto de un píxel: sin espera de entrada encolada.

XRes permanece en **88 → 88 recursos / 0 bytes de pixmaps** tras el estrés,
**120 → 120** en 40 ciclos de integración y **193 → 193** en 15 gestos del
selector. No hay crecimiento de recursos ni errores de sanitizador observados.

Los logs están en `tests/evidence/x11-performance-20261115/regression/`,
`final-check.log`, `protocol-errors.log` y `fast-input-regression/`.
Se conserva también la auditoría de BadWindow original; no se borran sus
reproducciones ni los pilotos de esta investigación.

No se ha cambiado la versión 0.4.15 ni main. El ejecutable instalado, el proceso
habitual y su configuración permanecen intactos. No hay instalación, activación,
reinicio de la sesión, merge ni push en esta auditoría.
