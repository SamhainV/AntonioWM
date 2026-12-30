# Lanzador de AntonioWM 0.4.17

Spotlight y el menú del sistema se validaron en hardware real, incluidas las capturas regionales, el portapapeles y la recuperación de las preferencias habituales. Launchpad e Hybrid Glass superaron las pruebas automatizadas y quedan pendientes de validación física adicional.

La lupa o **Super+Espacio** abre Spotlight con Glass Dark. El botón AntonioWM abre el menú de administración. Una sola ventana recibe la entrada mientras está abierta.

| Diseño | Con Picom | Sin compositor | Distribución inicial |
|---|---|---|---|
| `spotlight` | [Captura](glass/spotlight.png) | [Captura](spotlight.png) | Lista de 644 × 526 |
| `launchpad` | [Captura](glass/launchpad.png) | [Captura](launchpad.png) | Cuadrícula de 920 × 684 |
| `hybrid` | [Captura](glass/hybrid.png) | [Captura](hybrid.png) | Favoritos en cuadrícula y resultados en lista, 766 × 606 |
| Menú común | [Captura](glass/system.png) | [Captura](system.png) | 296 píxeles de ancho y altura según las acciones disponibles |

Las capturas proceden de servidores Xvfb privados de 1600 × 960 con el catálogo del equipo. Las descripciones se leen del campo `Comment` de cada aplicación y pueden aparecer en otro idioma.

## Cambiar el diseño sin reiniciar

Edita `~/.config/antoniowm/config`. Si están definidos, se respetan `XDG_CONFIG_HOME` y la ruta explícita `ANTONIOWM_CONFIG`. Un ejemplo mínimo para Launchpad con Nord es

```ini
popup.layout=launchpad
popup.theme=nord
popup.view=auto
```

Guarda el archivo y elige **AntonioWM → Recargar configuración**. También se admite enviar `SIGHUP` al PID del gestor. El selector abierto se cierra, se actualizan los atajos y el panel, y la próxima apertura usa la nueva distribución. La propiedad de la raíz `_ANTONIOWM_POPUP_GENERATION` cambia tras una lectura correcta.

La recarga en caliente afecta a `popup.*`, `search_button.*`, `system_menu.*` y los comandos `screenshot.command`, `terminal`, `system.switch_user.command`, `system.logout.command`, `system.reboot.command` y `system.poweroff.command`. Mantiene el catálogo, los clientes, los escritorios, el resto del panel y el autostart. Si falla la lectura se conserva la configuración en uso. El resto de las opciones históricas conserva su mecanismo de inicio.

Para recuperar el comportamiento anterior completo usa

```ini
system_menu.classic=true
popup.enabled=false
```

Si solo activas `system_menu.classic`, la lupa y el atajo siguen disponibles. El tema `classic` cambia los colores de la interfaz moderna de forma independiente.

## Uso

- Escribe para filtrar por nombre y, por defecto, descripción. Retroceso borra un carácter UTF-8. La búsqueda ignora diferencias de mayúsculas y distingue acentos. Se conservan hasta 191 bytes de consulta.
- Las flechas, Tab y Mayús+Tab cambian la selección. Intro ejecuta la entrada seleccionada a través del procesador de archivos Desktop Entry de AntonioWM. El texto escrito nunca se interpreta como una orden.
- F2 o clic derecho añade o quita un favorito. F3 y los botones superiores cambian de vista durante esa apertura. Para recuperar la vista mixta vuelve a abrir Hybrid Glass con `view=auto`.
- La rueda desplaza el contenido. La etiqueta de categoría inferior recorre las categorías del catálogo y vuelve a Todas.
- Esc, el mismo atajo o clic exterior cierran la interfaz. Alt+Tab cierra el lanzador y entrega la navegación al selector de ventanas.
- El menú ofrece información del proyecto, apertura de la configuración mediante `xdg-open`, recarga y acceso al lanzador. Acerca de muestra la versión compilada y un enlace pulsable al proyecto. Conviene crear el archivo de configuración antes de usar la opción de apertura.

## Opciones

Se aceptan pares `clave=valor`. Los booleanos de estas secciones usan `true` o `false`. Los valores numéricos fuera de rango y los colores mal formados recuperan el valor predeterminado. El lector conserva hasta 96 pares de las tres secciones, con claves de hasta 47 bytes y valores de hasta 511. Si se repite una clave prevalece la última entrada aceptada.

### Lanzador

Usa el prefijo `popup.` con cada clave de la tabla.

| Clave | Valor inicial y alternativas |
|---|---|
| enabled | true |
| layout | spotlight, launchpad, hybrid |
| view | auto, grid o list |
| theme | glass-dark, glass-light, midnight-blue, nord, minimal, classic |
| shortcut | Super+space, Super+F1 a Super+F12, Super+letra minúscula libre o none. Se reservan f y m |
| width, height | Geometría propia del diseño, 360–1600 y 240–1200 |
| position, monitor | center o top. Monitor -1 bajo el puntero o índice 0–63 con retorno al activo si falta |
| scale | Automática según DPI global de X11. Valor explícito de 75 a 200 por ciento. Se reduce para caber en el monitor |
| columns, gap | 6 columnas como máximo inicial, ajustables de 1 a 12 según espacio. Separación 6, de 2 a 20 |
| icon_size | 40, 72 o 56 según diseño. De 12 a 96, limitado a 48 en lista |
| show_favorites, favorites | true. Hasta 32 identificadores .desktop separados por comas |
| recents, recent_limit | false y 6. Límite 1–24, solo en memoria y solo para aperturas desde el lanzador |
| search_comments, categories | true, true |
| animate, duration | false y 130 ms. Intervalo de 40–400 ms. Apertura y cierre por Esc, atajo o clic exterior con compositor |
| blur | true. Solicitud de desenfoque para compositores compatibles |
| radius, margin | 24 y 24. Rangos 0–48 y 4–40 |
| font, font_size | Noto Sans, 16. Tamaño 11–24 |
| border, shadow, opacity | true, sombra según tema, 94 o 100. Opacidad 60–100 por ciento |

Los favoritos iniciales son Firefox ESR, Thunderbird, Spotify, GIMP, Writer y VLC cuando están disponibles. Ejemplo de sustitución

```ini
popup.favorites=firefox-esr.desktop,org.gnome.Calculator.desktop,vlc.desktop
```

La selección interactiva se guarda junto al archivo de configuración, con sufijo `.favorites`, mediante sustitución atómica. La primera línea identifica la lista configurada y la segunda contiene los identificadores fijados. Si cambia la lista configurada se prioriza la nueva. Al desactivar recientes se borra su lista de memoria.

### Paletas y menú

Los [seis ejemplos](../../examples/themes) se pueden copiar al archivo de configuración. Sustituye el bloque visual anterior para evitar que una personalización previa siga prevaleciendo. Los ejemplos no fijan la distribución. Para usar los valores incorporados basta con `popup.theme`.

Los colores admiten `#RRGGBB` y se llaman `background`, `text`, `muted`, `accent`, `selection`, `hover`, `line` y `field`. Se pueden personalizar por separado con los prefijos `popup.` y `system_menu.`. Los colores del menú heredan los del lanzador si se omiten.

El prefijo `system_menu.` admite también `width` (230–1600), `position` (left, center, right), `margin` (10), `radius` (17), `font`, `font_size` (15), `icon_size` (20, limitado visualmente a 32), `opacity`, `border`, `shadow`, `separators`, `classic`, `label` e `icon`. El icono del botón es un glifo o la palabra `search`.

Las claves `show_about`, `show_settings`, `show_reload`, `show_open`, `show_lock`, `show_suspend`, `show_hibernate`, `show_logout`, `show_reboot` y `show_poweroff` controlan las opciones visibles. Las confirmaciones `confirm_logout`, `confirm_reboot` y `confirm_poweroff` están activadas inicialmente. Cancelar es la selección predeterminada.

La detección consulta logind en segundo plano y reconoce XScreenSaver en ejecución. Se omiten las acciones sin respuesta afirmativa o que no permiten solicitar autenticación. La autorización final depende de la sesión. No se modifican las políticas del sistema. Los comandos personalizados `system.logout.command`, `system.reboot.command` y `system.poweroff.command` mantienen el significado histórico.

### Botón de búsqueda

```ini
search_button.visible=true
search_button.position=after
search_button.icon=search
search_button.label=
search_button.width=34
search_button.gap=4
search_button.background=#30363c
search_button.text=#8edaff
search_button.tooltip=Aplicaciones
```

La posición admite before o after respecto al botón AntonioWM. La anchura admite 22–180 píxeles y la separación 0–32. El icono admite una lupa dibujada con `search`, un glifo de texto o un valor vacío.

## Arquitectura y límites

- Los tres diseños comparten el catálogo ordenado, la búsqueda, los favoritos, las acciones, la ventana y el manejo de eventos. Las celdas se calculan para la vista activa. Se crea un único búfer de imagen durante la apertura y se libera al cerrar. La aplicación enfocada conserva el foco durante las capturas temporales de teclado y ratón.
- Cairo dibuja los contornos y el texto en memoria. XShape de Xext recorta la ventana y permite un cierre animado transparente a la entrada. GLib aporta tratamiento de UTF-8 y escritura consistente. Xlib entrega el búfer a la ventana. Este enfoque evita añadir un toolkit de ventanas y evita conservar superficies Cairo asociadas al servidor.
- La caché del lanzador se llena a demanda, hasta 168 imágenes ARGB de 80 × 80, unos 4,1 MiB. Un hijo creado al primer uso hereda el catálogo por copia en escritura y decodifica iconos fuera del bucle X11. El lector PNG existente conserva sus límites. GdkPixbuf es opcional para SVG del directorio hicolor del sistema, con entrada máxima de 512 KiB. Si falta un icono se utiliza una inicial.
- La consulta del catálogo y la búsqueda no recorren directorios al teclear. El índice usa hasta 255 bytes de nombre y 500 de descripción por entrada. Se mantienen los límites de 4096 entradas, 16 MiB de lectura de catálogo y lotes de 256 eventos.
- El compositor decide si aplica sombras, transparencia y desenfoque. Sin compositor se dibuja un fondo opaco. La escala automática utiliza los DPI globales que comunica X11, con ajuste geométrico por monitor. Los idiomas con composición compleja dependen de XIM y de la cobertura de la fuente.

[Resultados y reproducción de las pruebas](TESTS.md)

## Compatibilidad con 0.4.16

Consulta el [informe de compatibilidad](COMPATIBILIDAD.md) para distinguir la recarga de comandos del reinicio interno y comprobar la captura regional.

Consulta las [pruebas de captura con el lanzador visible](CAPTURAS.md) y el diagnóstico del portapapeles.
