# AntonioWM 0.4.17-dev — Registro de desarrollo

## 30 de diciembre de 2026 · Recuperación

Worktree `/tmp/AntonioWM-floating-launcher`, rama `feature/floating-launcher`, base `cb1c047` (v0.4.16). Al reanudar, main estaba limpio y la rama no tenía commits propios. Se recuperaron los 13 archivos modificados y los 27 archivos nuevos, incluidos prototipos, fuentes, pruebas y capturas. No había procesos de prueba pendientes.

- Terminados antes de la interrupción: catálogo con descripciones, lector de configuración, tres diseños, seis paletas, panel, menú común y clásico, favoritos, atajos, recarga y capturas con y sin compositor.
- Verificados antes de la interrupción: compilaciones estrictas GCC y Clang, 108 y 54 ciclos respectivamente, 36 con ASan/UBSan, 24 con Valgrind, pruebas de acciones simuladas, iconos, catálogo y panel clásico. Los tres muestreos GCC coinciden en RSS, PSS, descriptores y recursos X11.
- A medias: el observador xwininfo perdió una ventana al terminar la animación con Picom. Se recuperó el reintento acotado en el script. Falta validar esa prueba.
- Pendientes de cierre: commits locales por fase, documentación de pruebas y revisión final. La instalación, integración y publicación siguen fuera del alcance autorizado.
- Observación: la retirada abrupta de dos clientes durante una reconfiguración RandR produjo avisos BadWindow. La prueba aislada también los reprodujo en v0.4.16. Se conserva el caso opcional AWM_ABRUPT=1.

## 30 de diciembre · Puntos de recuperación

- `835eeb4` guarda prototipos y registro inicial.
- `50a58ac` guarda catálogo y configuración.
- `3f07364` integra la interfaz y los servicios comunes.
- `c63bd89` incorpora las seis paletas.

Se ha reanudado únicamente la validación con Picom sobre el ejecutable conservado, sin recompilar. SHA-256 del ejecutable GCC: `9dfec0616ba10fa8309ef6e2c9cd1e608067ba625ede14fb0275db52ae5bdf15`.

## 30 de diciembre · Validación final

El ensayo pendiente terminó con código 0. Se completaron 21 ciclos animados con Picom y se mantuvieron estables las tres mediciones de recursos X11, memoria y descriptores. Los procesos de pruebas finalizaron. La corrección del observador queda guardada en las pruebas de integración.

Se conservaron los resultados válidos de las compilaciones y los ensayos previos sin repetirlos. La guía y las ocho capturas están en [docs/launcher](docs/launcher/README.md). El [informe de pruebas](docs/launcher/TESTS.md) registra las mediciones, el alcance de Valgrind y la incidencia heredada durante la retirada abrupta de clientes.

## Tercera prueba independiente · captura regional

El commit 90b1c59 conserva la ventana durante la selección y recupera ambos dispositivos de forma asíncrona. El ejecutable anterior perdió la ventana de Spotlight en la prueba de control. La compilación limpia y la incremental coinciden en SHA-256 `3263c5ef68dad03a6b5d996e175aa20037397cbd1362b0e49a9eb0d64cabf4e1`.

En Xephyr sin compositor y con Picom XRender se verificaron en total 20 selecciones y 10 cancelaciones sobre tres diseños y dos menús, con 7 descriptores del gestor tras cada acción. Se compararon los píxeles y el contenido de CLIPBOARD. La tubería temporizada actualizó la imagen en ambas sesiones. El incidente físico del portapapeles sigue sin causa demostrada. Véase [diagnóstico y reproducción](docs/launcher/CAPTURAS.md).

## Cierre de 0.4.17

Spotlight y el menú del sistema se validaron en hardware real, incluidas las capturas regionales, el portapapeles y la recuperación de las preferencias habituales. Launchpad e Hybrid Glass superaron las pruebas automatizadas y quedan pendientes de validación física adicional.
