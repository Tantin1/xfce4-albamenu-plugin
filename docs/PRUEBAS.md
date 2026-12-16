# Menú Alba 0.1.0 · Informe de pruebas

El módulo se compiló, se cargó en dos paneles de Xfce y se usó para abrir aplicaciones. Las capturas son imágenes completas del escritorio virtual a 1280 × 800. La cuenta de prueba se llama Alba. En la galería se incluyen distintas iteraciones del desarrollo. Las capturas del foco y del clic exterior corresponden a la corrección de Wayland.

- [Guía de compilación y uso](../README.md)
- [Extractos de las ejecuciones](evidencia.txt)

## Entorno

| Componente | Configuración de prueba |
| --- | --- |
| Compilación | Debian 13 x86-64, GCC 14.2.0, Meson 1.7.0, Ninja, C11 |
| Ejecución | Máquina virtual QEMU con TCG, 3 CPU virtuales, 2 GiB de RAM y sin tarjeta de red |
| Bibliotecas | GTK 3.24.49, GLib y GIO 2.84.4, Garcon y Xfconf 4.20.0, libxfce4panel 4.20.4, gtk-layer-shell 0.9.0 |
| X11 | Xvfb, Xfwm4, xfce4-panel 4.20.4, Adwaita claro y Papirus |
| Wayland | Sway 1.10.1 con salida virtual, Pixman, XWayland desactivado, xfce4-panel 4.20.4, Adwaita oscuro y Papirus-Dark |
| Aislamiento | Cuenta sin privilegios, perfiles de usuario y sesiones D-Bus independientes. El panel carga Alba en un proceso wrapper-2.0 externo |

## Verificaciones

| Prueba | Resultado observado |
| --- | --- |
| Compilación | Meson en modos debugoptimized y release con avisos tratados como errores. Se instalaron en directorios temporales el módulo, el descriptor del panel y la traducción. |
| Dependencia opcional | También compiló en release ocultando gtk-layer-shell a Meson. Pasaron las pruebas del núcleo. La prueba gráfica de Wayland usó la dependencia. |
| Pruebas del núcleo | Los cuatro casos de GLib pasaron. Incluyen texto Unicode, coincidencias de varias palabras, orden de resultados, historial con límite y duplicados, y un menú Garcon temporal con submenús y filtros XDG. |
| Diagnóstico | GCC con -fanalyzer terminó sin diagnósticos. Los cuatro casos del núcleo pasaron con AddressSanitizer, UndefinedBehaviorSanitizer y detección de fugas dentro de la máquina virtual. La interfaz se ejecutó aparte con los errores críticos de GLib configurados como fatales. |
| X11 | Se abrió Mousepad desde el buscador y se verificaron su ventana, proceso e identificador en Recientes. El panel inferior de 40 px y el superior de 48 px anclaron el menú al borde correspondiente. |
| Personalización | En Wayland se pasó Terminal al primer puesto y se quitó Mousepad de favoritas. Al reabrir se conservaron ambos cambios. En X11 se abrió el diálogo de propiedades. Se guardaron la barra compacta y la ocultación de descripciones. Se comprobó en Xfconf el clic sobre la estrella de Accesibilidad. |
| Apertura repetida | En la serie con el panel arriba, xwininfo registró 12 pares consecutivos de ventana visible y oculta sobre la misma ventana. El sexto cierre fue un clic exterior y los demás usaron Escape. |
| Automatización X11 | Con una entrada temporal se buscó sin tilde, se marcó con Ctrl+D y se abrió con Intro. Se comprobó la creación de un archivo testigo, la lista de recientes, su borrado al desactivarla y que no se volviera a crear el archivo tras retirar la entrada. La prueba pasó tanto con el módulo del sistema de prueba como con la compilación release en una carpeta temporal. Se comprobó la ruta del módulo cargado en el mapa de memoria del proceso. |
| Wayland | Se abrió el menú con el botón y con el evento remoto. Al buscar galculator y presionar Intro, la ventana apareció en el árbol de Sway. Con la calculadora activa se buscó terminal y se cerró Alba haciendo clic fuera. También se verificó el cierre sobre el escritorio vacío. |
| Idioma | msgfmt validó los 50 mensajes en español. Se inspeccionó la interfaz en español. El inglés es el idioma de origen. |

## Ajustes realizados durante las pruebas

- El campo de búsqueda empieza con el foco. Para que GTK mantenga visible la pista al estar vacío, se añadió una etiqueta que deja pasar los clics.
- Se ajustó cómo se buscan los iconos de las aplicaciones para que un icono genérico no tape el del programa. Se acortaron los nombres largos de algunos mosaicos y se conservó su texto completo al pasar el puntero.
- En Sway, una aplicación activa podía recuperar el foco inmediatamente. Se corrigió en la ruta de gtk-layer-shell con foco exclusivo temporal y una superficie transparente que consume el clic de cierre en el monitor del menú. Esa superficie ocupa memoria mientras está visible. Se destruye al cerrar.
- En emulación, una prueba anterior falló al buscar el cambio de favoritas. El script actual espera la ventana y la confirmación de Xfconf, vuelve a enfocar el buscador y usa su propio catálogo de prueba.

## Recursos

Lecturas del proceso externo de Alba en una sesión ya utilizada, con el catálogo de 30 aplicaciones. Los datos provienen de `/proc/PID/smaps_rollup` y `/proc/PID/stat`. Ambas sesiones estaban activas. En X11 se dejó configurado el menú compacto y en Wayland el tamaño inicial. La memoria PSS reparte las páginas compartidas entre los procesos que las usan. RSS cuenta todas las páginas residentes del proceso.

| Estado de la ventana | PSS | RSS | Memoria privada modificada |
| --- | ---: | ---: | ---: |
| X11 oculta, panel de 48 px | 12 198 KiB | 38 760 KiB | 7 080 KiB |
| Wayland oculta, panel de 40 px | 13 679 KiB | 39 568 KiB | 8 820 KiB |
| Wayland abierta sobre Galculator | 17 125 KiB | 45 084 KiB | 10 192 KiB |
| Wayland tras cerrar con Escape | 13 681 KiB | 39 568 KiB | 8 820 KiB |

En una ventana de reposo de 15 segundos la suma de los contadores de CPU de usuario y sistema aumentó una unidad en X11 y quedó igual en Wayland. Son muestras puntuales en emulación. No permiten deducir el coste exacto en otra PC, medir la latencia real de los fotogramas ni afirmar una ventaja frente a Whisker. El catálogo se carga en el hilo de la interfaz y la consulta recorre sus entradas. Un catálogo mucho más grande podría hacer más visible ese coste. Se reutilizan el índice, la ventana y la página de inicio cuando son válidos. Los cambios de Garcon se agrupan en un intervalo de 220 ms.

## Cómo repetir las pruebas

La guía de compilación explica cómo ejecutar `meson test -C build --print-errorlogs` y `bash tests/x11.sh`. Para ver cada caso por separado se puede ejecutar `./build/test-alba`. Para revisar el núcleo con sanitizadores, desde la raíz del proyecto y con GCC o Clang compatible, se pueden usar estos comandos.

```sh
meson setup build-san -Db_sanitize=address,undefined -Dbuildtype=debug
meson compile -C build-san
env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./build-san/test-alba
```

Para repetir la comprobación manual de Wayland, usá una sesión de pruebas que ejecute xfce4-panel con el módulo y un compositor compatible con layer-shell. La máquina virtual y su sistema de archivos no forman parte del paquete.

1. Abrí Alba desde el panel y escribí el nombre de una aplicación instalada. Verificá que el primer resultado queda seleccionado.
2. Presioná Intro. Comprobá que aparece la ventana de la aplicación y que figura en Recientes al volver al menú.
3. Con esa ventana activa, ejecutá el atajo asignado a `xfce4-panel --plugin-event=albamenu:popup`. El menú debe conservar el foco y recibir texto.
4. Hacé clic fuera del menú. Repetí el cierre sobre el escritorio vacío. Comprobá que se puede volver a interactuar con el escritorio.
5. Para comprobar la privacidad, desactivá Recientes en Propiedades, guardá y volvé a abrir Alba. La lista local debe quedar vacía.

## Límites de esta versión

- La versión 0.1.0 requiere la API de xfce4-panel 4.20. Solo se verificó gráficamente el panel 4.20.4. El módulo no apunta a Xfce 4.18 ni a GTK 4.
- Se ejercitaron las funciones del PKGBUILD en un entorno Debian con prefijo de instalación temporal. Quedan pendientes makepkg, pacman y la instalación en una sesión real de CachyOS.
- La sesión de Sway verifica el backend nativo Wayland de GTK y el panel. Quedan por probar otros compositores, varios monitores, escalas HiDPI o fraccionarias, paneles verticales, panel autoocultable y temas como Lavanda Sea. La superficie de cierre se limita al monitor del menú.
- Las sesiones gráficas mínimas carecían de gestor completo de sesión y de logind. El registro incluye advertencias por esos servicios y por un protocolo de espacios de trabajo ausente en Sway. No se ejercitaron el bloqueo y la salida de sesión ni se validaron todos los accesos del pie.
- La detección de fugas cubre las funciones del núcleo que ejecuta el test. Los ciclos de apertura de la interfaz no constituyen una prueba exhaustiva de fugas. No se ensayaron sesiones de varios días ni catálogos de miles de aplicaciones.
- Las categorías se muestran en un nivel. La búsqueda se limita a las aplicaciones del menú. Esta versión no importa preferencias de Whisker, no busca documentos y no ejecuta como comandos las consultas escritas.
- Las favoritas e historial se guardan por instancia en Xfconf. Los lanzamientos aceptados por GIO se anotan aunque el programa falle más tarde. Recientes viene activado, conserva hasta 12 identificadores y se puede desactivar.

## Capturas completas

- [01-inicio-x11.png](capturas/01-inicio-x11.png) — Inicio en X11 con tema claro y panel inferior de 40 px.
- [02-inicio-wayland.png](capturas/02-inicio-wayland.png) — Inicio en Wayland con tema oscuro e historial activo.
- [03-busqueda-x11.png](capturas/03-busqueda-x11.png) — La búsqueda de «configuracion» encuentra nombres con tilde.
- [04-editar-favoritas.png](capturas/04-editar-favoritas.png) — Controles para ordenar y quitar favoritas.
- [05-preferencias.png](capturas/05-preferencias.png) — Preferencias de menú, botón y privacidad.
- [06-compacto.png](capturas/06-compacto.png) — Menú de 680 × 570 px con barra lateral compacta y sin descripciones.
- [07-panel-superior.png](capturas/07-panel-superior.png) — Panel superior de 48 px, etiqueta Alba y menú de 495 × 451 px.
- [08-estrella.png](capturas/08-estrella.png) — La estrella de Accesibilidad queda marcada y Xfconf recibe su identificador.
- [09-mousepad.png](capturas/09-mousepad.png) — Ventana real de Mousepad abierta desde el menú.
- [10-todas-wayland.png](capturas/10-todas-wayland.png) — Catálogo de 30 aplicaciones en la sesión Wayland.
- [11-buscar-galculator.png](capturas/11-buscar-galculator.png) — Galculator seleccionado tras escribir su nombre.
- [12-galculator.png](capturas/12-galculator.png) — Galculator se abre con Intro en Sway.
- [13-foco-wayland.png](capturas/13-foco-wayland.png) — Búsqueda de terminal sobre otra ventana en Wayland.
- [14-clic-exterior.png](capturas/14-clic-exterior.png) — El clic exterior cierra el menú y deja visible la calculadora.
- [15-cierre-escritorio.png](capturas/15-cierre-escritorio.png) — Menú cerrado tras hacer clic en el fondo del escritorio.
- [16-favoritas-wayland.png](capturas/16-favoritas-wayland.png) — Terminal en primer lugar y Mousepad quitado de favoritas después de reabrir el menú en Wayland.
