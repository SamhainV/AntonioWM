# AntonioWM 0.4.17-dev — Registro de desarrollo

## 30 de diciembre de 2026 · Recuperación

Worktree `/tmp/AntonioWM-floating-launcher`, rama `feature/floating-launcher`, base `cb1c047` (v0.4.16). Al reanudar, main estaba limpio y la rama no tenía commits propios. Se recuperaron los 13 archivos modificados y los 27 archivos nuevos, incluidos prototipos, fuentes, pruebas y capturas. No había procesos de prueba pendientes.

- Terminados antes de la interrupción: catálogo con descripciones, lector de configuración, tres diseños, seis paletas, panel, menú común y clásico, favoritos, atajos, recarga y capturas con y sin compositor.
- Verificados antes de la interrupción: compilaciones estrictas GCC y Clang, 108 y 54 ciclos respectivamente, 36 con ASan/UBSan, 24 con Valgrind, pruebas de acciones simuladas, iconos, catálogo y panel clásico. Los tres muestreos GCC coinciden en RSS, PSS, descriptores y recursos X11.
- A medias: el observador xwininfo perdió una ventana al terminar la animación con Picom. Se recuperó el reintento acotado en el script. Falta validar esa prueba.
- Pendientes de cierre: commits locales por fase, documentación de pruebas y revisión final. La instalación, integración y publicación siguen fuera del alcance autorizado.
- Observación: la retirada abrupta de dos clientes durante una reconfiguración RandR produjo avisos BadWindow. La prueba aislada también los reprodujo en v0.4.16. Se conserva el caso opcional AWM_ABRUPT=1.
