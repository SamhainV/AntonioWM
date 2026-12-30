# Compatibilidad de 0.4.17-dev con v0.4.16

Revisión dirigida del 30 de diciembre de 2026. Se comparó v0.4.16 con c28ff01 y se verificó la corrección a928ebc. No se repitieron la auditoría general ni la prueba de 24 horas.

## Captura y atajos

El registro de la sesión muestra la carga inicial de prueba.conf. La copia previa omitía screenshot.command. Ambas versiones usan por defecto maim sin -s, por lo que Ctrl+Mayús+Impr Pant copia toda la pantalla. La edición posterior era correcta. En c28ff01 la nueva recarga parcial leía el archivo en un hijo pero omitía el comando al copiar los datos al gestor. Este límite de la recarga nueva no afecta a la lectura inicial ni al reinicio interno de 0.4.16.

En Xephyr el ejecutable original, idéntico al candidato por SHA-256, entregó 1280 × 800 tras añadir el comando y recargar por SIGHUP. Con la corrección, el menú y SIGHUP aplican también captura, terminal y cambio de usuario. La prueba leyó y decodificó un PNG de 201 × 121 desde CLIPBOARD con Bloq Mayús y Bloq Num activos. La advertencia de maim sobre OpenGL sin compositor fue inocua en este ensayo. No se puede reconstruir el portapapeles de la sesión anterior.

```ini
screenshot.command=maim -s | xclip -selection clipboard -t image/png -i
```

Además, los nuevos diálogos consumían las pulsaciones mientras tenían el teclado. En a928ebc cerraban la ventana para delegar la captura, Super+Intro, maximización, pantalla completa, reinicio interno y atajos de escritorio al manejador habitual. Antes Super+Intro podía activar el resultado seleccionado. Se probaron captura y terminal con el lanzador abierto. Alt+Tab conserva su tratamiento y Alt+F4 no se reenvía desde el diálogo a la ventana que queda detrás.

## Configuración y menús

La prueba provisional ocultaba Reiniciar y Apagar y vaciaba sus comandos. Eliminadas esas anulaciones se recuperan los valores compilados. El menú moderno exige además que logind responda yes o challenge. Ambas consultas devolvieron yes. Se verificó cada opción como única fila posible con comandos inocuos y se probaron las confirmaciones mediante dobles. No se suspendió, reinició ni apagó el equipo.

El menú moderno y la lupa separan administración y aplicaciones. Para usar las categorías y Cambiar usuario del menú histórico con la lupa y Spotlight activos, basta con system_menu.classic=true. La disponibilidad de Cambiar usuario depende del comando configurado o de gdmflexiserver. No se modificaron los diseños ni las paletas.

La prueba anterior anulaba el autoarranque y omitía los cinco accesos y desktop.count=1. Se aplicaban cuatro escritorios y los valores compilados de miniaturas, que ya coincidían con los personales. El nuevo archivo privado conserva íntegro el original y añade las opciones visuales y confirmaciones. Los PNG se copiaron junto al archivo porque icons/ se resuelve respecto a su directorio. Se compararon los cinco ficheros byte a byte. Los cambios estructurales del panel, miniaturas y escritorios requieren Super+Mayús+R. El autoarranque se ejecuta al iniciar una sesión nueva.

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
- Prueba privada adicional con una copia del perfil y el binario candidato. Se registraron las cinco órdenes correctas al pulsar los iconos y las dos del autoarranque mediante sustitutos. Se verificaron visibilidad de energía y captura regional. Los perfiles y binarios privados permanecen fuera del repositorio.
- Catálogo Desktop Entry superado con categorías, filtros, precedencia, Exec, iconos y Terminal=true.
- Integración X11 superada. El observador de píxeles ahora cuenta el ancho de la lupa y su separación. Se verificaron iconos ARGB y alternativas, miniaturas, minimizar y restaurar, foco, Alt+Tab, pantalla completa, escritorios 1/4/6/16, migración de 16 a 4 y reinicios con clientes abiertos. XRes se mantuvo en 124 recursos tras 40 ciclos.

Queda pendiente la validación física en LightDM con los dos monitores, los programas reales y el pegado en una aplicación. Estas pruebas dirigidas no certifican todas las combinaciones de hardware, teclados y aplicaciones.

La [tercera prueba de capturas](CAPTURAS.md) actualiza el tratamiento del atajo y el perfil privado.
