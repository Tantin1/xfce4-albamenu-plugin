# Personalizar Alba Menu con GTK 3

Alba usa el tema GTK del escritorio. Podés ajustar el menú y el botón del panel desde `~/.config/gtk-3.0/gtk.css`. Si definiste `XDG_CONFIG_HOME`, usá `$XDG_CONFIG_HOME/gtk-3.0/gtk.css`. El complemento no modifica ese archivo.

## Redondear la ventana

Agregá esta regla al final del archivo, sin borrar tus otras reglas.

```css
#alba { border-radius: 30px; }
```

Guardá el archivo y reiniciá el panel con `xfce4-panel --restart` para que GTK vuelva a leerlo. Abrí el menú y revisá las esquinas. Para deshacer un cambio, quitá la regla correspondiente y reiniciá el panel.

Desde el parche 0002, la caja de contenido es hija directa de la ventana. Podés retirar la antigua regla `#alba > frame > border`. Aplicá el radio y cualquier borde de la ventana a `#alba`. Un fondo opaco en un contenedor que llegue hasta las esquinas puede tapar la curva, porque GTK 3 no recorta automáticamente a todos los descendientes.

Para ver el escritorio en las esquinas hace falta una superficie con canal alfa. En X11 también hace falta tener activa la composición. Si tu sesión carece de esa capacidad, conviene quitar la regla de redondeo. El menú funciona con el aspecto normal del tema.

Alba crea ese canal alfa solo cuando hace falta. Al construir la ventana dibuja sus cuatro esquinas con el tema y tu `gtk.css`. Si son rectas y el fondo es opaco, usa una ventana opaca, como Whisker, y el compositor la copia sin mezclarla con lo que hay debajo. Si alguna esquina es redonda, o el fondo o `opacity` son translúcidos, usa una ventana con canal alfa. Con un fondo opaco, además, le indica al compositor que todo es opaco salvo las esquinas. Un radio de hasta 63 px se detecta por esquina; uno mayor, o un borde translúcido, se trata como fondo translúcido. Si cambiás de tema con el menú construido, la ventana se rehace con la variante que corresponda en la siguiente apertura.

## Selectores

El botón del panel está fuera de la ventana. Usá `button.alba-button` para el botón real y `#alba` para el menú. Las reglas afectan a todas las instancias de Alba. Para evitar cambios en otras aplicaciones, mantené las clases genéricas como `.bar` y `.tile` dentro de `#alba`.

### Panel y cabecera

| Selector | Elemento |
| --- | --- |
| `button.alba-button` | Botón del panel. Conserva el nombre de XFCE `#xfce-panel-toggle-button`. |
| `button.alba-button:checked` | Botón mientras está abierto el menú. |
| `button.alba-button image`, `button.alba-button label` | Icono y texto visibles según las preferencias. |
| `#alba` | Ventana principal. |
| `#alba-header`, `#alba-footer` | Contenedores históricos del buscador y de la barra inferior. Siguen usando `.bar`. |
| `#alba-search` | Campo de búsqueda. Admite `:focus`. |
| `#alba-search-hint` | Texto de ayuda superpuesto al campo vacío. |
| `#alba-switch-page` | Botón que alterna entre Inicio y Todas cuando la barra lateral está oculta. Al pie de la lista tiene además la clase `switch-bottom`, con texto e icono. |
| `#alba-preferences` | Botón de preferencias, si el panel permite configurarlo. |

### Barras y grupos desde el parche 0004

En **Propiedades → Distribución de componentes** elegís qué aparece y en qué orden. El CSS cambia la apariencia de esos elementos. De arriba hacia abajo, el menú coloca la barra superior, el buscador si está arriba, el área de aplicaciones, el buscador si está abajo y la barra inferior. La columna derecha opcional queda a la derecha del área de aplicaciones, entre las barras. Hay un solo buscador. Las barras adicionales, sus grupos y sus separadores solo aparecen cuando tienen contenido.

| Selector | Elemento |
| --- | --- |
| `#alba .bar` | Todas las barras presentes. |
| `#alba-top-bar`, `#alba-top` | Contenedor exterior y fila interior de la barra superior opcional. |
| `#alba-top-left`, `#alba-top-center`, `#alba-top-right` | Grupos superior izquierdo, central y derecho. |
| `#alba-footer`, `#alba-bottom` | Contenedor exterior y fila interior de la barra inferior opcional. |
| `#alba-bottom-left`, `#alba-bottom-center`, `#alba-bottom-right` | Grupos inferior izquierdo, central y derecho. |
| `#alba-header`, `#alba-search-container` | Contenedor exterior y fila interior que acompañan al buscador arriba o abajo. |
| `#alba-search-left`, `#alba-search-right` | Grupos inmediatamente a los lados del área de búsqueda y navegación. |
| `#alba-search-field` | Superposición que contiene `#alba-search` y `#alba-search-hint`. |
| `#alba-column`, `#alba .column` | Columna derecha, con sus elementos de arriba hacia abajo. |
| `#alba .column-item` | Cada acceso de la columna: un botón con icono y nombre. |

Con las categorías ocultas, `#alba-switch-page` sigue al campo y precede al grupo derecho. Este control de navegación queda disponible aunque ocultes todos los componentes opcionales.

Los identificadores de los controles se conservan al moverlos. Usá `#alba-session` para el botón en cualquier lugar o `#alba-top-right #alba-session` solo cuando esté en ese grupo. Las reglas antiguas con una relación de hijo directo como `#alba-footer > button` deben actualizarse a `#alba-footer button` porque ahora hay cajas intermedias. Las reglas de un contenedor dejan de afectar a un elemento si lo movés fuera de él.

### Navegación y aplicaciones

| Selector | Elemento |
| --- | --- |
| `#alba-navigation` | Lista lateral. Conserva `#alba .nav` y `#alba .sidebar`. |
| `#alba-navigation row`, `#alba-navigation row:selected` | Todas las filas de navegación y la fila seleccionada. |
| `#alba-nav-home`, `#alba-nav-all`, `#alba-nav-recent` | Inicio, Todas y Recientes. |
| `#alba .alba-category` | Cada fila de categoría de Garcon. Admite `:hover` y `:selected`. |
| `#alba .section` | Rótulo de categorías cuando la barra muestra texto. |
| `#alba .heading` | Títulos de secciones de Inicio y de la lista de resultados. |
| `#alba-results`, `#alba-count` | Página de resultados y contador. |
| `#alba-applications` | Lista de resultados, recientes y aplicaciones en modo lista. |
| `#alba-grid` | Cuadrícula de Todas y de las categorías. En Ligero, el tema puede usar `#alba-grid:selected` para la selección. |
| `#alba-clear-history`, `#alba-empty` | Botón para vaciar el historial y vista sin resultados. |

Algunos temas, como Adwaita y Greybird, no resaltan las filas de una lista ni los mosaicos de una cuadrícula al pasar el puntero. Al abrirse, Alba dibuja con el tema activo una celda normal y otra bajo el puntero. Si se ven iguales, agrega un resaltado sutil sobre las celdas sin seleccionar: `alpha(currentColor, 0.08)`. Si el tema tiene su propio resaltado, Alba no agrega nada. La comprobación se repite solo cuando cambiás el tema o su variante oscura. Para usar otro color, o `transparent` para quitarlo, agregá esta regla a tu `gtk.css`:

```css
#alba iconview.cell:hover:not(:selected),
#alba treeview.cell:hover:not(:selected) {
    background-color: alpha(currentColor, 0.12);
}
```

En ambos perfiles, las listas de aplicaciones, las búsquedas y la página Recientes usan `GtkTreeView`. Podés cambiar la tipografía, la separación general y los estados que admite el tema. El icono, el texto y la estrella de una fila se dibujan con renderizadores y carecen de nodos CSS independientes.

### Inicio y favoritas

| Selector | Elemento |
| --- | --- |
| `#alba-home` | Contenido de Inicio. Sus listas van de borde a borde y toman el fondo de la ventana: Alba aplica `#alba-home .view:not(:selected) { background-color: transparent; }`. Los títulos (`.home-heading`) quedan alineados con los iconos de las filas. |
| `#alba-favorites` | Cuadrícula cuando hay favoritas y está desactivada la edición. |
| `#alba .tile`, `#alba .tile image`, `#alba .tile label` | Botón, icono y texto de cada favorita en Personalización avanzada. |
| `#alba-edit-favorites` | Botón **Hecho** del modo de ordenar favoritas. |
| `#alba-app-menu` | Menú contextual (un `popover`). Sus entradas son `modelbutton` con los nombres `#alba-add-favorite`, `#alba-remove-favorite`, `#alba-move-up`, `#alba-move-down`, `#alba-arrange-favorites`, `#alba-to-desktop`, `#alba-to-panel` y `#alba-edit-launcher`. |
| `#alba .alba-favorite-editor` | Fila de edición. Usá `#alba .alba-favorite-editor button` para seleccionar sus controles. |
| `#alba-quick`, `#alba-show-all` | Resumen de Recientes o Más aplicaciones y botón para abrir la lista completa. |
| `treeview#alba-quick` | Accesos de Inicio en Ligero. Admite `-AlbaQuickList-row-padding` para la altura de sus filas. Ver [Altura de los accesos de Inicio](#altura-de-los-accesos-de-inicio). |
| `#alba .quick` | Vista de accesos en Ligero o cada botón de acceso en Personalización avanzada. |

### Perfiles de rendimiento

Elegí **Propiedades → Apariencia → Perfil de rendimiento** y guardá. El cambio se aplica al volver a abrir el menú, sin reiniciar el panel. Si editás el archivo `gtk.css`, GTK puede necesitar el reinicio del panel para leer las reglas nuevas.

**Ligero** usa `#alba.alba-lightweight`. Tanto `#alba-grid` como `#alba-favorites` son vistas `GtkIconView` con celdas compartidas. Los accesos de Inicio usan un `GtkTreeView`. Podés dar un estilo distinto a cada vista, pero los mosaicos individuales no exponen botones, imágenes ni etiquetas para CSS. Elegí los tamaños de iconos desde Apariencia.

**Personalización avanzada** usa `#alba.alba-customizable`. Cada elemento es un botón dentro de un `flowboxchild` de `GtkFlowBox`. Los accesos de Inicio se disponen en una sola columna. Al crear un botón, una imagen y una etiqueta por elemento, los catálogos grandes pueden necesitar más memoria y tiempo de apertura.

| Sección | Botón | Icono | Texto |
| --- | --- | --- | --- |
| Todas y categorías en cuadrícula | `.alba-app-tile` | `.alba-app-icon` | `.alba-app-label` |
| Favoritas | `.alba-favorite-tile` y `.tile` | `.alba-favorite-icon` | `.alba-favorite-label` |
| Accesos de Inicio | `.alba-quick-tile` y `.quick` | `.alba-quick-icon` | `.alba-quick-label` |

```css
#alba.alba-lightweight #alba-favorites { font-weight: bold; }
#alba.alba-customizable .alba-app-tile {
    margin: 2px;
    border: 1px solid transparent;
    border-radius: 10px;
    transition: background-color 160ms ease, border-color 160ms ease;
}
#alba.alba-customizable .alba-app-tile:hover,
#alba.alba-customizable .alba-app-tile:focus {
    background-color: alpha(currentColor, 0.08);
    border-color: alpha(currentColor, 0.30);
    box-shadow: inset 0 0 0 1px alpha(currentColor, 0.12);
}
#alba.alba-customizable .alba-favorite-icon { margin-bottom: 3px; }
#alba.alba-customizable .alba-favorite-label { font-weight: bold; }
#alba.alba-customizable #alba-quick flowboxchild:first-child .alba-quick-label {
    font-style: italic;
}
```

En el perfil avanzado, usá `:hover`, `:active` y `:focus` sobre los botones. Las reglas con `flowboxchild:nth-child(2)` siguen la posición del elemento cuando cambia el orden. Entre la cuadrícula y el botón hay un `flowboxchild`, por eso conviene usar `#alba-favorites .tile`. El color de los iconos simbólicos depende del tema. Los márgenes, bordes y mínimos de tamaño pueden reducir la cantidad de columnas.

### Altura de los accesos de Inicio

En Ligero, los accesos que aparecen bajo Recientes, o bajo Más aplicaciones cuando el historial está vacío, son una lista `GtkTreeView` llamada `#alba-quick`. Sus filas carecen de nodos CSS, por eso `#alba-applications` y las reglas sobre `row` no las alcanzan. Tres valores suman su altura además del icono y del texto:

| Propiedad en `treeview#alba-quick` | Qué controla | Valor de Alba |
| --- | --- | --- |
| `padding-top`, `padding-bottom` | Relleno CSS. GTK lo aplica a cada fila de la lista. | 5 px, de la regla `#alba .quick` |
| `-AlbaQuickList-row-padding` | Relleno vertical de las celdas del icono y del texto. Acepta de 0 a 32. | -1: lo calcula Alba a partir de **Espaciado** |
| `-GtkTreeView-vertical-separator` | Separación entre filas. | La del tema |

Para la lista más compacta, agregá esta regla. El icono conserva el tamaño elegido en Apariencia, y la fila queda tan alta como el icono:

```css
treeview#alba-quick {
    padding-top: 0;
    padding-bottom: 0;
    -AlbaQuickList-row-padding: 0;
    -GtkTreeView-vertical-separator: 0;
}
```

Un punto intermedio deja aire alrededor del texto:

```css
treeview#alba-quick {
    padding-top: 1px;
    padding-bottom: 1px;
    -AlbaQuickList-row-padding: 2;
}
```

Con el tema Adwaita, iconos de 32 px y el espaciado predeterminado, cada fila mide 52 px. La regla intermedia la deja en 40 px y la compacta, en 32 px. Las categorías, Todas, la búsqueda, Recientes y las favoritas no cambian. Para volver al valor de Alba, quitá la regla o usá `-AlbaQuickList-row-padding: -1`. El prefijo `treeview` limita la regla a Ligero. En Personalización avanzada, `#alba-quick` es una cuadrícula de botones: para cambiar la altura, usá `#alba-quick .quick { padding: 1px 10px; }` y **Espaciado**. Mantené 10 px a los lados para que los iconos sigan alineados con los títulos.

Para que las listas de Inicio vuelvan a tener el fondo de lista del tema, agregá `#alba-home .view:not(:selected) { background-color: @theme_base_color; }` (o el color que use tu tema para las listas).

### Identidad, accesos y acciones de sesión

| Selector | Elemento |
| --- | --- |
| `#alba-avatar`, `#alba-user` | Imagen y nombre de usuario. |
| `#alba-footer button` | Conjunto de botones de la barra inferior. |
| `#alba-home-folder`, `#alba-settings` | Carpeta personal y configuración de XFCE. |
| `#alba-lock`, `#alba-session` | Bloqueo de pantalla y opciones de sesión. |
| `#alba-documents`, `#alba-pictures`, `#alba-music`, `#alba-videos`, `#alba-downloads` | Carpetas del usuario. |
| `#alba-computer`, `#alba-run` | Equipo y Ejecutar un programa. |
| `#alba-recent-apps`, `#alba-recent-files` | Botones de alternar de Aplicaciones y Archivos recientes. Con su página abierta están en estado `:checked`. |

Algunas acciones solo aparecen si el programa correspondiente está instalado, y las carpetas, si están definidas. Para resaltar el reciente abierto con otro estilo que el del tema: `#alba .column-item:checked { font-weight: bold; }`. Con las favoritas de Inicio en lista, `#alba-favorites` toma la forma de los accesos de Inicio: en Ligero es `treeview#alba-favorites` (admite `-AlbaQuickList-row-padding`) y en Personalización avanzada, botones `.quick`. En la columna, el avatar mide 48 px. Para juntar los accesos: `#alba .column-item { padding: 3px 8px; }`. Para dirigirte a un icono concreto podés usar, por ejemplo, `#alba-lock image`.

## Ejemplos combinables

Estas reglas son opcionales. `currentColor` toma el color de texto que el tema asigna al control en su estado actual.

### Botón del panel e indicador de apertura

```css
button.alba-button { border-radius: 12px; }
button.alba-button:checked { box-shadow: inset 0 -2px currentColor; }
```

### Buscador y categorías

```css
#alba-search { border-radius: 16px; min-height: 40px; }
#alba-search-hint { font-style: italic; }
#alba-navigation row { padding: 8px 10px; border-radius: 9px; }
#alba .alba-category label { font-weight: bold; }
```

### Una cabecera con nombre centrado y dos grupos junto al buscador

Ubicá el avatar arriba a la izquierda, el nombre arriba en el centro y las opciones de sesión arriba a la derecha. Colocá el buscador abajo con dos botones a cada lado. Este ejemplo toma el color de selección de los temas que definen `@theme_selected_bg_color`. Si tu tema carece de ese color, reemplazá `@theme_selected_bg_color` por `currentColor`.

```css
#alba-top {
    background-color: alpha(@theme_selected_bg_color, 0.18);
    border: 1px solid alpha(@theme_selected_bg_color, 0.60);
    border-radius: 18px;
    padding: 3px 8px;
}
#alba-top-center { padding: 0 16px; border-radius: 10px; background-color: alpha(currentColor, 0.09); }
#alba-top-center #alba-user { font-weight: bold; }
#alba-search-container { margin: 2px 4px; }
#alba-search-left, #alba-search-right {
    background-color: alpha(currentColor, 0.07);
    border-radius: 14px;
    box-shadow: inset 0 0 0 1px alpha(currentColor, 0.20);
}
#alba-search { border-radius: 14px; }
```

### Destacar solo el centro y la derecha de la barra inferior

```css
#alba-bottom { margin: 0 4px; }
#alba-bottom-center { padding: 0 10px; border-radius: 12px; }
#alba-bottom-right {
    background-color: alpha(currentColor, 0.08);
    border: 1px solid alpha(currentColor, 0.25);
    border-radius: 16px;
}
```

Cada caja admite fondo, margen, relleno, borde, sombra y radio propios. `alpha()` deja ver la superficie de abajo, que puede ser el fondo de la ventana. Una sombra exterior puede recortarse en el límite de la superficie. Para evitarlo, probá `inset` o dejá margen alrededor del grupo.

El centro usa la alineación de GTK y se desplaza si los extremos necesitan espacio. El nombre puede abreviarse con puntos suspensivos. Pasá el puntero para leerlo completo. En un menú angosto, los botones, las fuentes grandes y los mínimos impuestos por el tema pueden limitar el espacio del buscador o ensanchar la ventana. Repartí algunos elementos entre barras o reducí el relleno. Para retirar un grupo, mové u ocultá sus elementos desde las preferencias. La opacidad cero conserva el espacio y el área de clic.

### Favoritas, aplicaciones y sesión

```css
#alba-favorites .tile { padding: 9px 3px; border-radius: 10px; }
#alba .quick { border-radius: 8px; }
#alba-applications { -GtkTreeView-vertical-separator: 8; }
#alba-footer button { border-radius: 12px; }
#alba-session { border: 1px solid currentColor; }
```

Para ajustar el tamaño del icono o la distancia entre el icono y el texto del panel, usá **Propiedades → Botón del panel**. Los márgenes o tamaños mínimos grandes en CSS pueden aumentar el espacio que solicita GTK.
