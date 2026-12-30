# Capturas con el lanzador abierto · tercera prueba

En a928ebc, Ctrl+Mayús+Impr Pant pasaba por la misma rama que Super+Intro. La llamada a popup_close destruía la ventana antes de ejecutar el comando. El menú moderno compartía la rama y el clásico consumía el atajo. Eliminar solo el cierre habría dejado el teclado y el puntero en poder del gestor.

En 90b1c59 se mantienen la ventana, la consulta y el búfer. El gestor libera ambos dispositivos y sincroniza X11 antes de ejecutar el comando. Un proceso auxiliar espera al intérprete porque el gestor ignora SIGCHLD. El bucle atiende X11 y observa el cierre de una tubería privada. Ni el intérprete ni el propietario persistente de CLIPBOARD conservan su extremo de escritura. Al terminar el comando se vuelven a tomar ambos dispositivos si el diálogo continúa abierto. Si otro cliente impide recuperarlos, se cierra el diálogo y se libera cualquier captura parcial. No se fuerza el foco sobre clientes antiguos.

El comando debe terminar al concluir la selección. Evita lanzar el selector en segundo plano o mantener xclip en primer plano indefinidamente. Una recarga o una ventana nueva pueden cerrar el diálogo como de costumbre. Fuera de estos diálogos se conserva la ejecución habitual y el valor predeterminado de pantalla completa de 0.4.16.

## Perfil de prueba

El perfil privado contiene esta línea. El archivo temporal es privado y se elimina al salir del intérprete. Solo se publica una selección si maim termina correctamente. Con una tubería simple, xclip puede recibir la entrada vacía al cancelar y el estado de la tubería normalmente corresponde a xclip.

```ini
screenshot.command=f=$(mktemp) || exit 1; trap 'rm -f "$f"' EXIT; maim -s > "$f" && xclip -selection clipboard -t image/png -i < "$f"
```

El comando temporizado ejecutado desde la terminal no recorre el manejador de atajos. El archivo de 3840 × 1080 demuestra que la captura directa funcionó. No registra quién poseía CLIPBOARD ni qué bytes recibió la aplicación. En Xephyr, durante sleep todavía se lee la selección anterior. Tras terminar la tubería cambia su propietario y se lee un PNG nuevo de 1280 × 800. No se ha reproducido la persistencia de la imagen anterior tras finalizar. No se puede determinar la causa histórica a partir de ese archivo y del registro de sesión.

Para distinguir la captura, la transferencia y el pegado en una sesión real, ejecuta esto en una terminal y abre Spotlight durante la espera. Se sustituirá el portapapeles al completar la captura.

```sh
(
  set -e
  d=$(mktemp -d)
  echo "$d"
  sleep 5
  maim "$d/origen.png"
  xclip -selection clipboard -t image/png -i < "$d/origen.png"
  xclip -selection clipboard -t image/png -o > "$d/leido.png"
  sha256sum "$d"/*.png
  cmp "$d/origen.png" "$d/leido.png" && echo 'Contenido idéntico'
)
```

Las imágenes quedan en el directorio indicado y pueden contener información privada. Si coinciden pero la aplicación pega otra imagen, comprueba el destino y vuelve a leer CLIPBOARD después de pegar.

## Prueba automatizada

Desde una copia de compilación con los auxiliares de prueba, un DISPLAY anfitrión y :197 y :198 libres, ejecuta

```sh
make all test-client
AWM_EVIDENCE=/tmp/awm-sin-compositor python3 tests/screenshot_reload.py
AWM_PICOM=1 AWM_EVIDENCE=/tmp/awm-con-compositor python3 tests/screenshot_reload.py
```

Cada ejecución usa Xephyr y XTest. Se comprueba el ancho de cada diseño y el mismo identificador X11 visible antes y durante el arrastre. Se comparan 100 × 60 píxeles interiores con la referencia tomada antes del atajo. Se comprueban dos tamaños consecutivos, propietario y bytes completos de CLIPBOARD frente al archivo de maim, Escape sin sustitución, foco del cliente, ambas capturas de entrada, descriptores y cierre por clic exterior. Escape se mantiene 150 ms para que el selector detecte la pulsación. También se ensayan los menús moderno y clásico y la tubería temporizada original. La prueba requiere Linux con /proc. La sesión física con dos monitores queda pendiente.
