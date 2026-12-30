# Compatibilidad de 0.4.17 con v0.4.16

Spotlight y el menú del sistema se validaron en hardware real, incluidas las capturas regionales, el portapapeles y la recuperación de las preferencias habituales. Launchpad e Hybrid Glass superaron las pruebas automatizadas y quedan pendientes de validación física adicional.

Revisión dirigida del 30 de diciembre de 2026. Se comparó v0.4.16 con c28ff01 y se verificó la corrección a928ebc. No se repitieron la auditoría general ni la prueba de 24 horas.

## Captura y atajos

La lectura inicial de screenshot.command funcionaba en 0.4.16. En c28ff01 la recarga parcial omitía el comando al copiar los datos al gestor. Sin esta clave se mantiene la captura de pantalla completa.

En Xephyr el ejecutable original, idéntico al candidato por SHA-256, entregó 1280 × 800 tras añadir el comando y recargar por SIGHUP. Con la corrección, el menú y SIGHUP aplican también captura, terminal y cambio de usuario. La prueba leyó y decodificó un PNG de 201 × 121 desde CLIPBOARD con Bloq Mayús y Bloq Num activos. La advertencia de maim sobre OpenGL sin compositor fue inocua en este ensayo. No se puede reconstruir el portapapeles de la sesión anterior.

```ini
screenshot.command=f=$(mktemp) || exit 1; trap 'rm -f "$f"' EXIT; maim -s > "$f" && xclip -selection clipboard -t image/png -i < "$f"
```

Además, los nuevos diálogos consumían las pulsaciones mientras tenían el teclado. En a928ebc cerraban la ventana para delegar la captura, Super+Intro, maximización, pantalla completa, reinicio interno y atajos de escritorio al manejador habitual. Antes Super+Intro podía activar el resultado seleccionado. Se probaron captura y terminal con el lanzador abierto. Alt+Tab conserva su tratamiento y Alt+F4 no se reenvía desde el diálogo a la ventana que queda detrás.

## Configuración y menús

La prueba provisional ocultaba Reiniciar y Apagar y vaciaba sus comandos. Eliminadas esas anulaciones se recuperan los valores compilados. El menú moderno exige además que logind responda yes o challenge. Ambas consultas devolvieron yes. Se verificó cada opción como única fila posible con comandos inocuos y se probaron las confirmaciones mediante dobles. No se suspendió, reinició ni apagó el equipo.

El menú moderno y la lupa separan administración y aplicaciones. Para usar las categorías y Cambiar usuario del menú histórico con la lupa y Spotlight activos, basta con system_menu.classic=true. La disponibilidad de Cambiar usuario depende del comando configurado o de gdmflexiserver. No se modificaron los diseños ni las paletas.

Los iconos relativos se resuelven desde el directorio de configuración. Para aplicar cambios estructurales del panel, miniaturas o escritorios usa Super+Mayús+R. El autoarranque se ejecuta al iniciar una sesión nueva.

## Evidencia y reproducción

Desde el árbol de desarrollo, con un servidor X anfitrión y :197 libre, se puede ejecutar la prueba específica con Xephyr, XTest, xauth, xprop, xwininfo, xdpyinfo, maim, xclip e ImageMagick.

```sh
make all test-client
make popup-actions-test
sh tests/test_desktop_entries.sh
python3 tests/screenshot_reload.py
WM_BINARY="$PWD/antoniowm" sh tests/run_x11_integration.sh
```

- Prueba específica superada con los tres lanzadores, menú, recarga, terminal, acceso del panel, bandeja XEmbed y una sola ejecución del autoarranque.

- Catálogo Desktop Entry superado con categorías, filtros, precedencia, Exec, iconos y Terminal=true.
- Integración X11 superada. El observador de píxeles ahora cuenta el ancho de la lupa y su separación. Se verificaron iconos ARGB y alternativas, miniaturas, minimizar y restaurar, foco, Alt+Tab, pantalla completa, escritorios 1/4/6/16, migración de 16 a 4 y reinicios con clientes abiertos. XRes se mantuvo en 124 recursos tras 40 ciclos.
