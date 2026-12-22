# Menú Alba 0.2.0

[![Paquetes](https://github.com/Tantin1/xfce4-albamenu-plugin/actions/workflows/paquetes.yml/badge.svg)](https://github.com/Tantin1/xfce4-albamenu-plugin/actions/workflows/paquetes.yml)

Lanzador de aplicaciones para el panel de Xfce 4.20. Está escrito en C11 con GTK 3, Garcon, Xfconf, GIO y libxfce4panel. Incluye traducción al español e interfaz de reserva en inglés. Licencia GPL-2.0-or-later.

Código, versiones y avisos de errores: <https://github.com/Tantin1/xfce4-albamenu-plugin>

[Pruebas, límites y galería de 16 capturas de la versión 0.1.0](docs/PRUEBAS.md) · [Registro de ejecución](docs/evidencia.txt)

![Inicio con el tema GTK claro](docs/capturas/01-inicio-x11.png)

## Paquetes

Cada versión publicada en [Releases](https://github.com/Tantin1/xfce4-albamenu-plugin/releases) trae paquetes listos. Descargá el de tu distribución y, desde la carpeta de descarga, instalalo con:

| Distribución | Comando |
| --- | --- |
| Debian 13 | `sudo apt install ./xfce4-albamenu-plugin_0.2.0-1~debian13_amd64.deb` |
| Ubuntu 26.04 | `sudo apt install ./xfce4-albamenu-plugin_0.2.0-1~ubuntu26.04_amd64.deb` |
| Fedora (la versión estable más reciente) | `sudo dnf install ./xfce4-albamenu-plugin-0.2.0-1.fc*.x86_64.rpm` |
| Arch Linux, CachyOS y derivadas | `sudo pacman -U ./xfce4-albamenu-plugin-0.2.0-1-x86_64.pkg.tar.zst` |

Después ejecutá `xfce4-panel -r` y agregá Alba al panel. Debian 12 y Ubuntu 24.04 no tienen paquete: traen Xfce 4.18 y Alba necesita la biblioteca del panel 4.20.

Los paquetes los arma el flujo «Paquetes» de GitHub Actions (`.github/workflows/paquetes.yml`), que compila y corre las pruebas en contenedores de cada distribución. Lo hace en cada cambio de `master`, con una versión de desarrollo como `0.2.0+git12.g0e978e8`, y deja los paquetes en la ejecución, en **Actions → Paquetes → la ejecución → Artifacts** (hace falta iniciar sesión en GitHub, y se conservan 90 días). Al publicar una versión con la etiqueta `v` más el número de `meson.build` (por ejemplo `v0.2.0`), arma los paquetes con el número limpio y los adjunta a esa versión. Las recetas están en `packaging/`: `debian/`, `xfce4-albamenu-plugin.spec` (Fedora) y `PKGBUILD` (Arch).

No mezcles un paquete con una instalación hecha con `meson install`: ocupan los mismos archivos. Antes de pasar de una a otra, desinstalá la anterior.

## Compilar en CachyOS o Arch Linux

Descargá el código con git o el archivo de la versión desde la página **Releases** del repositorio. Estos comandos son compatibles con Fish y Bash. Con git:

```sh
git clone https://github.com/Tantin1/xfce4-albamenu-plugin.git
cd xfce4-albamenu-plugin
```

O, desde la carpeta donde descargaste el archivo de la versión:

```sh
tar -xzf xfce4-albamenu-plugin-0.2.0.tar.gz
cd xfce4-albamenu-plugin-0.2.0
```

Después, en cualquiera de los dos casos:

```sh
sudo pacman -S --needed base-devel meson ninja pkgconf gettext gtk3 glib2 garcon xfconf xfce4-panel exo gtk-layer-shell
meson setup build --prefix=/usr --libdir=lib --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

Para revisar los archivos o probar el módulo sin instalarlo en el sistema, generá una instalación temporal.

```sh
meson install -C build --destdir "$PWD/stage"
```

### Instalación opcional con pacman

Desde la raíz del proyecto y como usuario normal, compilá el paquete local. El PKGBUILD toma el código de la carpeta superior y necesita que mantengas la estructura del archivo descargado.

```sh
cd packaging
makepkg -s
```

Si querés instalarlo, ejecutá lo siguiente en esa misma carpeta.

```sh
sudo pacman -U ./xfce4-albamenu-plugin-0.2.0-1-x86_64.pkg.tar.zst
```

El nombre anterior corresponde al formato habitual de makepkg. Si usás otro formato de compresión, usá el nombre que produjo el comando. Para desinstalar, quitá primero Alba del panel y ejecutá `sudo pacman -R xfce4-albamenu-plugin`.

## Compilar en Debian 13

Una vez extraído el archivo, ejecutá estos comandos desde la raíz del proyecto.

```sh
sudo apt install build-essential pkg-config meson ninja-build gettext libgtk-3-dev libglib2.0-dev libgarcon-1-dev libxfconf-0-dev libxfce4panel-2.0-dev libxfce4ui-2-dev libexo-2-dev libgtk-layer-shell-dev xfce4-panel
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

En Debian, Meson detecta el directorio multiarch. Si compilás en x86-64 y necesitás indicarlo, agregá `--libdir=lib/x86_64-linux-gnu` al comando de configuración.

## Instalación manual opcional

Elegí una sola modalidad de instalación. Si preferís instalar con Meson, después de compilar y probar ejecutá lo siguiente desde la raíz del proyecto.

```sh
sudo meson install -C build --no-rebuild
```

Conservá la carpeta de compilación para desinstalar con `sudo ninja -C build uninstall`. Si instalaste con pacman, desinstalá con pacman.

## Agregarlo al panel

1. Abrí el menú contextual del panel y elegí **Panel → Añadir nuevos elementos**.
2. Buscá **Menú Alba** y agregalo junto a tu menú actual. Podés conservar los dos durante las pruebas.
3. Si el panel sigue usando la lista anterior, volvé a abrir el selector. También podés cerrar sesión y volver a entrar cuando te convenga.
4. En **Configuración → Teclado → Atajos de aplicación**, podés asignar el comando siguiente a la combinación que prefieras. Evitá usar el mismo atajo en dos menús.

```sh
xfce4-panel --plugin-event=albamenu:popup
```

Las pruebas incluidas usan un panel aislado. El proyecto no ejecuta ningún comando para reiniciar tu panel. Para actualizar un módulo que ya está cargado, quitá ese elemento y volvé a añadirlo cuando quieras cargar la versión nueva. Si querés conservar tus preferencias, cerrá sesión y volvé a entrar en lugar de quitar la instancia.

## Uso

| Acción | Control |
| --- | --- |
| Buscar por nombre, ejecutable, palabras clave o descripción | Escribí al abrir el menú |
| Seleccionar un resultado desde el buscador | ↑ o ↓ |
| Pasar a la columna derecha o a las categorías | → o ← (desde el buscador, solo con el cursor al final del texto; en una cuadrícula, desde el primer o el último mosaico de la fila) |
| Recorrer la columna derecha | ↑ o ↓ (no sale de la columna) |
| Recorrer las zonas: buscador, categorías, aplicaciones, columna, botón Inicio/Todas y botones de las barras | Tab y Mayús+Tab |
| Abrir la selección | Intro o un clic en la fila |
| Menú contextual de una aplicación | Clic derecho, tecla Menú o Mayús+F10 sobre la selección (también desde el buscador) |
| Agregar o quitar una favorita | Menú contextual, estrella de la lista o Ctrl+D sobre la selección |
| Ordenar favoritas | Arrastrarlas en Inicio, o menú contextual → Subir, Bajar u Ordenar favoritas… |
| Llevar una aplicación al escritorio, al panel o a una carpeta | Arrastrarla fuera del menú |
| Salir del modo de ordenar | Hecho o Esc |
| Volver al buscador | Ctrl+F o Ctrl+L |
| Ir a Inicio, Todas o Recientes | Ctrl+1, Ctrl+2 o Ctrl+3 |
| Cerrar el menú contextual, salir del modo de ordenar, limpiar la búsqueda y después cerrar | Esc |
| Personalizar el lanzador | Preferencias de Alba o Propiedades del complemento en el panel |

Alba toma los programas que Garcon considera visibles en Xfce. Reúne los submenús dentro de la categoría superior y elimina duplicados en la vista general. La búsqueda admite varias palabras en cualquier orden e ignora mayúsculas y tildes. El texto escrito se usa para buscar. Para iniciar aplicaciones se usa la entrada de escritorio mediante GIO.

La primera vez se muestran las favoritas predeterminadas disponibles en el sistema. El nombre corto de algunas aplicaciones se usa en la cuadrícula. El texto completo aparece al pasar el puntero. Los accesos rápidos abren la carpeta personal, el gestor de configuración, el bloqueo de pantalla y el diálogo de sesión, según los comandos disponibles. La identificación del usuario proviene de la cuenta local.

### Configuración y privacidad

**Apariencia** permite partir de una distribución. Cada una ajusta valores normales que podés modificar después. Una combinación distinta aparece como **Personalizada**.

| Distribución | Sección inicial | Categorías | Vista de Todas y categorías |
| --- | --- | --- | --- |
| Híbrida, predeterminada | Inicio | Izquierda | Lista |
| Clásica | Todas | Izquierda | Lista |
| Moderna | Todas | Izquierda | Cuadrícula |
| Minimalista | Todas | Ocultas | Lista |
| Dos columnas | Inicio | Ocultas | Sin cambios |

**Dos columnas** arma un esquema de menú clásico de dos columnas. A la izquierda, Inicio con las favoritas en lista y, al pie, el botón «Todas las aplicaciones ›», que pasa a «‹ Volver». Inicio no muestra las aplicaciones recientes, porque ya están en la columna. A la derecha, la columna reúne el avatar, el nombre, las carpetas del usuario, Archivos recientes y Aplicaciones recientes. El buscador va abajo, con la configuración, las preferencias de Alba, el bloqueo y la sesión a su derecha. El menú pasa a 550 píxeles de ancho, más proporcionado para una lista que para una cuadrícula. Además de la tabla, cambia la **Distribución de componentes** y la forma de Inicio, y oculta los componentes que no usa (Ejecutar, Vídeos y Equipo). Después podés ajustarlo: reordenar dentro de la columna lo mantiene como Dos columnas, y mover u ocultar un componente lo convierte en Personalizada. El ancho se puede ajustar sin dejar de ser Dos columnas. Al elegir otra distribución desde Dos columnas, los componentes vuelven a su lugar tradicional, las favoritas de Inicio a la cuadrícula, las recientes a Inicio y el ancho a 680 píxeles.

- **Apariencia → Perfil de rendimiento** afecta a todas las cuadrículas y a los accesos de Inicio de esta instancia. **Ligero** reutiliza celdas y es el valor inicial al crear una instancia o restablecer las preferencias. **Personalización avanzada** ofrece botones, iconos y textos con selectores CSS propios. Guardá y volvé a abrir el menú para cambiar de perfil. Consultá [THEMING.md](THEMING.md) para ver ejemplos.
- Inicio combina favoritas en cuadrícula, o en lista si así lo elegís en **Comportamiento**, y un resumen de hasta tres recientes, que también se puede ocultar. Si no hay recientes, ofrece otras aplicaciones. **Ver todas** abre la lista completa correspondiente. Las búsquedas y Recientes siempre usan la lista. Las descripciones se aplican a las listas de resultados y el contador a su cabecera, también en la cuadrícula.
- El buscador admite posición superior o inferior. Al abrir, escribí directamente. En la cuadrícula, ↓ selecciona el primer elemento y ↑ el último. Después usá las flechas e Intro. Escribir vuelve al buscador.
- Las categorías pueden quedar a la izquierda, a la derecha u ocultas. En este último caso, un botón alterna entre Inicio y Todas. Va junto al buscador o, si lo elegís en **Distribución de componentes**, al pie de la lista, como en los menús clásicos: muestra «Todas las aplicaciones ›» en Inicio y «‹ Volver» en cualquier otra página. Los atajos de sección siguen disponibles.
- El tamaño inicial es 680 × 570 píxeles lógicos, limitado por el monitor. Por debajo de 545 px de ancho, la barra lateral se compacta si los iconos están activados. Si desactivás los iconos, queda el texto. La separación regula la distancia de las cuadrículas, los accesos de Inicio y el relleno vertical de las filas. En las listas, todas las filas miden lo mismo: con las descripciones activas, una aplicación sin descripción ocupa el mismo alto que las demás.
- **Comportamiento** permite abrir Inicio, Todas o Recientes, mostrar las favoritas de Inicio en cuadrícula o en lista, ocultar las recientes de Inicio y elegir orden manual o alfabético para las favoritas. Se ordena por el nombre completo traducido, aunque el título del mosaico sea más corto. El orden manual queda guardado. Para mover las favoritas volvé al modo manual y usá el menú contextual. **Mostrar títulos de sección en Inicio** se puede desactivar: Inicio queda con las favoritas, una línea y las recientes, sin títulos ni «Ver todo».
- **Distribución de componentes** reúne el buscador, la identificación del usuario y las acciones de sesión. El esquema refleja los cambios al editar. Las distribuciones de Apariencia no tocan las posiciones ni el orden, salvo **Dos columnas**.
- **Avanzado** exporta el formulario actual a un INI local, importa un perfil completo de Alba o restablece los valores iniciales. El archivo incluye el texto y el nombre o ruta del icono, además de las preferencias del historial. Excluye las imágenes, la lista de favoritas y los lanzamientos. Las rutas locales deben existir en el otro equipo. Revisá el límite y la activación del historial antes de guardar.
- **Guardar** aplica los ajustes a la instancia sin reiniciar el panel. **Cancelar** descarta también una importación o un restablecimiento. El botón tiene vista previa en vivo. El borrado inmediato del historial es irreversible.

### Teclado entre zonas

La ventana se recorre por zonas: el buscador, las categorías, la página de aplicaciones o archivos, la columna derecha, el botón Inicio/Todas y los botones de las barras. **Tab** y **Mayús+Tab** pasan de una zona a la siguiente en ese orden; en las barras, cada botón es una parada. **←** y **→** van a la zona que está al lado en la pantalla, así que respetan las categorías a la izquierda o a la derecha. La columna recuerda el último acceso usado, y al volver de ella con la flecha se regresa a la fila o al mosaico de donde se salió. Escribir en cualquier zona sigue llevando al buscador.

### Menú contextual

El clic derecho sobre cualquier aplicación (en listas, cuadrículas, favoritas y recientes de Inicio, en los dos perfiles) abre un menú dentro de la ventana de Alba. Con el teclado, la tecla Menú o Mayús+F10 lo abren para la aplicación seleccionada, incluso con el foco en el buscador.

- **Agregar a favoritas** o **Quitar de favoritas**.
- Para una favorita en orden manual: **Subir**, **Bajar** y **Ordenar favoritas…**, que abre la lista de Inicio con botones para mover y quitar. **Hecho** o Esc la cierran.
- **Agregar al escritorio** copia el lanzador a la carpeta del escritorio (XDG), lo marca como ejecutable y, si el sistema de archivos guarda metadatos (GVfs), como confiable, para que xfdesktop no pregunte antes de abrirlo. Si ya existe uno con ese nombre, avisa y no lo reemplaza.
- **Agregar al panel** ejecuta `xfce4-panel --add=launcher` con el lanzador. Si hay varios paneles, Xfce pregunta en cuál.
- **Editar lanzador…** abre `exo-desktop-item-edit`. Los lanzadores del sistema no se pueden modificar: Alba crea una copia en `~/.local/share/applications` con el mismo nombre, que reemplaza al original en el menú, y abre la copia. Para volver al original, borrá esa copia.

Antes de esta versión, el clic derecho en la cuadrícula agregaba o quitaba la favorita directamente. Ese atajo sigue en Ctrl+D.

### Arrastrar

- **En Inicio**, con orden manual, las favoritas se reordenan arrastrándolas sobre otra: en lista, la línea indica si queda antes o después; en cuadrícula, el lado del mosaico; en Personalización avanzada, el botón de destino se resalta y la favorita toma su lugar. Soltar en el espacio libre la deja última. Con orden alfabético no se reordena.
- **Cualquier aplicación** (de Todas, las categorías, la búsqueda, Recientes o Inicio) se puede arrastrar fuera del menú: al panel para crear un lanzador, al escritorio o a una carpeta del gestor de archivos. Alba ofrece siempre **copiar** el archivo `.desktop`, nunca moverlo, así que el lanzador original no se toca. Al soltar fuera, el menú se cierra.
- Un arrastre que vuelve al menú sin soltarse en otro programa lo deja abierto. En X11, Alba vuelve a tomar el control del ratón y el teclado que el panel le había dado, para que un clic fuera lo siga cerrando.
- En Wayland, mientras dura el arrastre, Alba oculta la superficie transparente con la que detecta el clic fuera (si no, la suelta caería sobre ella y no en el escritorio o el panel) y no deja que la pérdida de foco que provoca el arrastre cierre el menú.
- Mientras se arrastra se ve solo el icono de la aplicación.

### Diagnóstico

Con la variable `ALBA_DEBUG=1` en el entorno del panel, Alba anota en la salida de error, con los segundos transcurridos, los arrastres (qué se arrastra, qué pidió el destino y cómo terminó), los cambios de foco de la ventana y cada apertura. Para verlos en una terminal:

```sh
xfce4-panel -q; ALBA_DEBUG=1 xfce4-panel &
```

Las líneas empiezan con `alba`. Para guardarlas en un archivo mientras usás el equipo, `xfce4-panel -q; env ALBA_DEBUG=1 xfce4-panel > ~/alba-debug.log 2>&1 & disown`. Para volver a la normalidad, `xfce4-panel -r`.

### Distribución de componentes

1. En **Propiedades → Distribución de componentes**, elegí **Arriba** o **Abajo** para el buscador. Siempre está disponible para escribir al abrir el menú.
2. Para cada elemento, elegí una posición superior o inferior (izquierda, centro o derecha), un lado del buscador, la **Columna derecha** u **Oculto**. Lo que colocás junto al buscador se mueve con él.
3. Usá las flechas para intercambiar un elemento con el vecino del mismo grupo. La tabla mantiene sus filas en orden fijo. El esquema muestra el orden visual y reserva el centro para las aplicaciones. Representa los componentes elegidos. El menú omite acciones que faltan en el sistema y respeta el bloqueo del panel.
4. Pulsá **Guardar**. Si ocultaste el botón de preferencias, podés volver por el menú contextual del complemento en el panel. **Restablecer distribución de componentes** recupera solo estas posiciones, orden y visibilidad, incluido el buscador superior.

La **Columna derecha** aparece a la derecha del área de aplicaciones cuando tiene algún elemento visible. Lista sus elementos de arriba hacia abajo, con icono y nombre, y los separa en grupos: identidad, lugares, herramientas, sesión y preferencias. El avatar se agranda y el nombre se centra. Para los elementos de la columna, las flechas de la tabla apuntan hacia arriba y hacia abajo, y mueven el elemento en ese sentido.

**Aplicaciones recientes** y **Archivos recientes** no abren nada: muestran su lista en el área de aplicaciones y quedan marcados mientras está abierta. Otro clic o el botón Inicio/Todas regresan a Inicio, y al volver a abrir el menú se muestra la página inicial. Aplicaciones recientes requiere el historial activado. Archivos recientes muestra la lista compartida de GTK (la misma que usan Thunar y las aplicaciones GTK), con los archivos más nuevos primero y la carpeta de cada uno; omite los marcados como privados y los locales que ya no existen, y no aparece si los recientes están desactivados en la configuración del escritorio. Intro o un clic abren el archivo con su aplicación predeterminada.

Los accesos **Documentos**, **Imágenes**, **Música**, **Videos** y **Descargas** abren las carpetas del usuario (XDG) con el gestor de archivos predeterminado. Se omiten si la carpeta no está definida, no existe o es la carpeta personal. **Equipo** abre `computer:///` y necesita GVfs. **Ejecutar un programa** abre `xfce4-appfinder --collapsed`. Estos accesos empiezan ocultos y en la columna; también pueden ir en las barras.

Por ejemplo, para dejar el nombre arriba y los accesos junto a un buscador inferior, elegí **Superior central** para el nombre, **Superior izquierda** para el avatar y distribuí los botones entre **Izquierda del buscador** y **Derecha del buscador**. La barra inferior desaparece al quedar vacía.

Los perfiles INI nuevos usan `version=5` e incluyen las posiciones y el orden. La versión 3 agrega los accesos de la columna; la 4, los recientes, la posición del botón Inicio/Todas y las opciones de Inicio; la 5, los títulos de Inicio. Un perfil anterior se importa con esas opciones en su valor inicial. Alba lee los perfiles de la versión 1 del parche 0003 con la disposición tradicional, conserva su posición del buscador y sus opciones de visibilidad. Un perfil incompatible o con una distribución inválida se rechaza sin modificar el formulario. Los componentes que no figuran en la distribución guardada o importada, como los que se agreguen en versiones posteriores, toman su lugar tradicional junto a sus vecinos; lo mismo vale para sus opciones al importar perfiles de una versión anterior a la que los introdujo. Antes de volver al parche 0003 conviene conservar una copia del perfil antiguo, ya que esa versión solo reconoce el formato 1.

Los archivos INI incluyen la opción `render-profile` desde la versión 2. Al importar un INI v1 o v2 sin esa clave, o al detectar una instancia anterior con preferencias o listas guardadas, Alba elige **Personalización avanzada** para conservar los estilos de favoritas con `.tile`. Una instancia antigua sin datos guardados recibe el mismo valor que una nueva.

### Botón del panel

En **Propiedades → Botón del panel** elegí solo icono, solo texto o ambos. Un texto vacío se muestra como «Alba» cuando el modo requiere una etiqueta. Las etiquetas guardadas con la versión original se conservan. La vista previa horizontal y el botón del panel se actualizan al editar. **Guardar** conserva los cambios y **Cancelar** recupera el estado anterior. **Restablecer botón del panel** solo afecta esta pestaña.

- **Automático** apunta al 65 % de una fila y respeta el espacio que dejan el borde y el relleno de GTK. La cuadrícula predeterminada compensa el margen transparente de su diseño. El tamaño mostrado en la vista previa incluye ese margen.
- **Manual** permite pedir entre 8 y 128 píxeles lógicos. El valor efectivo se limita a lo que cabe en la fila. GTK aplica la escala de la pantalla.
- **Elegir icono** abre el selector de XFCE (Exo). Podés buscar en el tema o elegir un archivo de imagen, incluido SVG o PNG. Alba guarda la ruta local. Si el archivo falta al actualizar el botón, se usa la cuadrícula predeterminada.
- **Margen lateral** agrega espacio a los dos lados del botón. **Separación entre icono y texto** regula la distancia entre ambos. En los paneles verticales se aplican sobre el eje vertical. En modo escritorio (deskbar) el texto se mantiene horizontal.

Cada instancia guarda sus ajustes en el canal del panel, normalmente `xfce4-panel`, bajo `/plugins/plugin-N`. El número lo asigna Xfce. Se puede localizar con `xfconf-query -c xfce4-panel -lv | grep albamenu`.

| Propiedades | Tipo y valores |
| --- | --- |
| width, height | Enteros de 460 a 1100 y de 360 a 900 |
| tile-size | Entero de 24 a 64 |
| render-profile | 0 para Ligero y 1 para Personalización avanzada |
| start | 0 para Inicio, 1 para Todas y 2 para Recientes con el historial activo |
| side | 0 para izquierda, 1 para derecha y 2 para ocultar las categorías |
| grid, search-bottom | Booleanos para la cuadrícula de aplicaciones y el buscador inferior |
| app-size | 0 a 3, tamaños de icono de GTK desde menú hasta diálogo |
| category-size, spacing | Enteros de 12 a 32 y de 0 a 12 píxeles |
| category-icons, show-count | Booleanos para iconos de categorías y contador |
| alphabetical, recent-limit | Booleano para favoritas por nombre y entero de 1 a 50 para el historial |
| show-avatar, show-name | Booleanos para la identificación del usuario |
| show-folder, show-settings, show-lock, show-session | Booleanos para los cuatro accesos rápidos y de sesión |
| show-preferences | Booleano para el botón de preferencias de Alba |
| show-documents, show-pictures, show-music, show-videos, show-downloads, show-computer, show-run, show-recent-apps, show-recent-files | Booleanos para los accesos agregados con la columna; falsos al principio |
| favorites-list, home-recent, home-titles | Booleanos para las favoritas de Inicio en lista (falso), la sección de recientes de Inicio (verdadero) y sus títulos (verdadero) |
| switch-bottom | Booleano para el botón Inicio/Todas al pie de la lista (falso: junto al buscador) |
| components | Cadena de pares `componente=posición` separados por comas. El orden de los pares define el orden dentro de cada grupo. |
| compact, descriptions, remember | Booleanos |
| icon, label | Nombre del icono del tema o ruta absoluta, y texto personalizado |
| button-mode | 0 para solo icono, 1 para solo texto y 2 para ambos |
| button-auto, button-size | Booleano para el modo automático y entero de 8 a 128 para el manual |
| button-padding, button-gap | Enteros de 0 a 48 y de 0 a 32 píxeles respectivamente |
| favorites, recent | Listas de identificadores de escritorio |

Alba escribe cada componente una vez en `components`, incluso si está oculto. Al leerla, los que faltan toman su lugar tradicional. Los nombres corresponden a los identificadores de [THEMING.md](THEMING.md) sin el prefijo `alba-`, y la columna se llama `column`. Si falta la propiedad o está dañada, se usa esta distribución sin cambiar las opciones `show-*` ni `search-bottom`.

```text
avatar=bottom-left,user=bottom-left,home-folder=bottom-right,settings=bottom-right,lock=bottom-right,session=bottom-right,preferences=search-right,documents=column,pictures=column,music=column,videos=column,downloads=column,computer=column,run=column,recent-apps=column,recent-files=column
```

**Recientes** está activado de forma predeterminada. Por defecto guarda hasta 12 identificadores locales de aplicaciones cuyo lanzamiento aceptó GIO. El límite se puede ajustar entre 1 y 50. Reducirlo descarta los registros más antiguos al guardar. No guarda búsquedas, documentos ni horas de uso. Desactivar la función en **Comportamiento** y guardar borra la lista y oculta Recientes. Si era la sección inicial, se abre Inicio. El botón de borrado inmediato funciona incluso si después cancelás el diálogo. El historial solo incluye las aperturas desde Alba. El programa iniciado podría fallar después de que GIO aceptó la solicitud.

## Personalización con GTK 3

El menú y el botón del panel respetan el tema GTK. Consultá [THEMING.md](THEMING.md) para personalizarlos desde `~/.config/gtk-3.0/gtk.css`, redondear las esquinas o cambiar el espaciado de un control.

## X11 y Wayland

El complemento usa la función de posicionamiento de ventanas de libxfce4panel 4.20. En X11 el panel gestiona el cierre al perder el foco. En Wayland conviene compilar con **gtk-layer-shell** 0.6 o posterior. Meson lo detecta automáticamente y el PKGBUILD lo incluye. Probé la versión 0.9.0 con Sway y XWayland desactivado.

Con un compositor compatible con layer-shell, Alba pide el foco de teclado exclusivo mientras el menú está abierto y usa una superficie transparente en ese monitor para recibir el clic exterior. Ese clic se consume al cerrar el menú. La superficie se destruye al ocultarlo. En un entorno sin esa extensión se conserva el comportamiento que ofrece el panel, con posibles diferencias en el foco y el cierre. En la prueba de Sway, el foco podía volver a la aplicación anterior sin este ajuste.

## Verificación después de aplicar un parche

Después de aplicar un parche, compilar, instalar y reiniciar el panel, `bash tests/check.sh` revisa en un minuto que todo esté en orden:

- una compilación limpia en una carpeta temporal, con los avisos como errores, y sus pruebas unitarias;
- que el módulo exporte solo el punto de entrada del panel;
- el catálogo en español;
- que `build/` esté al día y sea lo instalado, y que no haya un paquete instalado encima;
- que el panel en ejecución use el módulo instalado y no una copia anterior;
- restos `.orig` o `.rej` de un parche que no entró completo.

No modifica `build/`. Con `bash tests/check.sh --x11` corre además la prueba gráfica de la sección siguiente. Termina con código distinto de cero si algo falló.

## Prueba gráfica reproducible en X11

La prueba usa Xvfb, Xfwm4, un bus D-Bus privado y una carpeta personal temporal. Crea una entrada de escritorio que ejecuta touch y comprueba la escritura inmediata con el buscador arriba y abajo entre botones, las favoritas, el lanzamiento desde búsqueda y cuadrícula, el historial y los efectos de renombrar y retirar esa entrada tras volver a la cuadrícula. También abre Descargas desde la columna derecha y un archivo desde Archivos recientes, con el botón Inicio/Todas al pie de la lista, mediante una aplicación de prueba que solo anota lo que recibe. Usa un perfil independiente y lo elimina al salir. En Debian podés instalar las herramientas con `sudo apt install xvfb xauth xdotool xfwm4 dbus-daemon`.

En CachyOS o Arch, las utilidades adicionales se instalan con `sudo pacman -S --needed xorg-server-xvfb xorg-xauth xdotool xfwm4 dbus`.

Si instalaste el módulo, ejecutá `bash tests/x11.sh`. Para probar directamente desde el árbol temporal con un panel que descubra prefijos XDG, ejecutá lo siguiente desde la raíz del proyecto.

```sh
meson install -C build --destdir "$PWD/stage"
env XDG_DATA_DIRS="$PWD/stage/usr/share:/usr/local/share:/usr/share" bash tests/x11.sh
```

En equipos lentos o bajo emulación, ampliá las esperas con `env ALBA_BOOT=32 ALBA_WAIT=4 bash tests/x11.sh`. La prueba usa su propio archivo de menú XDG y limita el catálogo a la entrada de prueba. En una instalación temporal, algunas cadenas pueden aparecer en inglés porque gettext busca su traducción en el prefijo configurado al compilar.

## Desarrollo

- `src/plugin.c` registra el módulo externo y conecta el botón y los eventos de Xfce.
- La ventana del menú está repartida en varios archivos que comparten `src/menu-private.h`. `src/menu.c` construye, ubica, abre y cierra la ventana. `src/views.c` crea las listas, cuadrículas y botones de aplicaciones; `src/home.c`, Inicio y sus favoritas; `src/pages.c`, la navegación lateral, las páginas de resultados y la búsqueda; `src/keys.c`, el teclado; `src/components.c`, las barras y la distribución de componentes; `src/widgets.c`, las piezas básicas. El módulo solo exporta el punto de entrada del panel. Usa GTK para la selección, los colores, los estados de los botones y el tema de iconos. La ventana es opaca, como la de Whisker, salvo que el tema o `gtk.css` redondeen sus esquinas o vuelvan translúcido su fondo. Así el compositor la copia en lugar de mezclarla con lo que hay debajo en cada cuadro.
- Las listas usan el modo de altura fija de GTK. La fila más alta del catálogo se mide una vez por catálogo y fuente, y las demás toman su altura. Así GTK no mide cada fila al cambiar de página ni con cada tecla de la búsqueda.
- Las etiquetas fijas de la interfaz y las cuadrículas de Ligero no se vuelven a medir cuando solo cambia `:backdrop`, que GTK alterna dos veces en cada apertura. Repintan con los colores nuevos.
- `src/models.c` crea los modelos de Todas y de cada categoría en la primera visita. Al cambiar una favorita se actualiza su fila en los modelos que la incluyen. La búsqueda y los recientes conservan como máximo una fuente temporal cada uno. Una recarga del catálogo libera los modelos antes de retirar las aplicaciones.
- La resolución de iconos se comparte entre páginas. Se guardan hasta 1024 respuestas por catálogo y tema de iconos, incluidas las que requieren el icono alternativo. Los modelos contienen referencias a GIcon, sin decodificar cada imagen al crear la tabla.
- `src/icons.c` usa las dimensiones lógicas de GTK en las celdas. Conserva los píxeles de archivos locales normales solo después de dibujarlos y, para los iconos de tema, una referencia a la búsqueda de GTK con la imagen ya cargada, con un límite compartido de 96 entradas y 1 MiB por ventana. GTK guarda por su cuenta solo 32 búsquedas, menos de las que muestra una cuadrícula grande. El dibujo final, los efectos CSS y los archivos simbólicos quedan a cargo de GTK. Los botones individuales del perfil avanzado conservan sus GtkImage.
- La barra de categorías reutiliza la máscara de los símbolos monocromos. Cada GtkImage sigue el color del tema y sus transiciones sin acumular una rasterización por color intermedio. Los símbolos con colores de estado conservan la paleta nativa.
- Ligero conserva hasta seis vistas de iconos de aplicaciones por ventana, incluida la activa. Al superar el límite reutiliza la vista que lleva más tiempo sin usarse. Personalización avanzada comparte una sola cuadrícula de resultados y actualiza sus botones al cambiar de categoría. Los botones que sobran se ocultan para reutilizarlos al volver a una página más grande, sin superar la cantidad de Todas. Se conservan al cerrar el menú, con la cuadrícula oculta para que GTK no les vuelva a aplicar el estilo al abrir en Inicio, y se rehacen si cambian el catálogo, el tema de iconos o las preferencias que reconstruyen el menú.
- `src/catalog.c` procesa los menús, conserva las categorías y escucha los cambios de Garcon.
- `src/ranking.c` normaliza el índice, puntúa resultados y limita la lista de aperturas.
- `src/settings.c` gestiona Xfconf y el diálogo de propiedades. `src/options.c` centraliza los valores iniciales, los límites y la lectura y escritura de perfiles.
- `po/` contiene los catálogos de gettext. Para regenerar la plantilla usá `meson compile -C build xfce4-albamenu-plugin-pot`.
- `tests/` reúne pruebas de GLib, una configuración de panel aislada y la prueba gráfica. La suite `icons` compara el dibujo con GTK y verifica las cachés. Se omite si no hay una pantalla GTK disponible.
- `docs/` contiene capturas reales y el detalle de las pruebas.

El plugin requiere GTK 3.24, GIO Unix 2.64, Garcon y Xfconf 4.18, y libxfce4panel 4.20 o posteriores dentro de las API compatibles de GTK 3. Se distribuye el código fuente para que el módulo se enlace con las bibliotecas de tu distribución.

La disposición de instalación para Arch se puede consultar en el [listado oficial del paquete xfce4-panel](https://archlinux.org/packages/extra/x86_64/xfce4-panel/files/).
