/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"

/* GtkIconInfo keeps a separate symbolic pixbuf for each palette, including
 * intermediate foreground colors during a row transition. For single-color
 * symbols only, let GtkImage draw a reusable, tinted surface instead. */
typedef struct {
    gchar *name;
    cairo_surface_t *mask, *image;
    GdkRGBA color;
} NavIcon;

static void
nav_icon_free(gpointer data)
{
    NavIcon *icon = data;
    g_clear_pointer(&icon->mask, cairo_surface_destroy);
    g_clear_pointer(&icon->image, cairo_surface_destroy);
    g_free(icon->name);
    g_free(icon);
}

static gboolean
tint_icon(GtkWidget *widget, cairo_t *cr, NavIcon *icon)
{
    if (!icon->mask)
        return FALSE;
    GtkStyleContext *style = gtk_widget_get_style_context(widget);
    GdkRGBA color;
    gtk_style_context_get_color(style, gtk_style_context_get_state(style), &color);
    if (!gdk_rgba_equal(&icon->color, &color)) {
        icon->color = color;
        cairo_t *paint = cairo_create(icon->image);
        cairo_set_operator(paint, CAIRO_OPERATOR_CLEAR);
        cairo_paint(paint);
        cairo_set_operator(paint, CAIRO_OPERATOR_OVER);
        gdk_cairo_set_source_rgba(paint, &color);
        cairo_mask_surface(paint, icon->mask, 0, 0);
        cairo_destroy(paint);
    }
    return FALSE; /* GtkImage applies CSS, alignment and the current clip. */
}

static gboolean
foreground_only(GdkPixbuf *pixbuf)
{
    /* The probe maps success, warning and error to black. Any visible
     * non-white pixel requires GTK's full palette, including custom colors. */
    const guchar *pixels = gdk_pixbuf_read_pixels(pixbuf);
    if (!gdk_pixbuf_get_has_alpha(pixbuf))
        return FALSE;
    for (gint y = 0; y < gdk_pixbuf_get_height(pixbuf); y++) {
        const guchar *p = pixels + y * gdk_pixbuf_get_rowstride(pixbuf);
        for (gint x = 0; x < gdk_pixbuf_get_width(pixbuf); x++, p += 4)
            if (p[3] && (p[0] != 255 || p[1] != 255 || p[2] != 255))
                return FALSE;
    }
    return TRUE;
}

static void
load_nav_icon(GtkWidget *widget, NavIcon *icon)
{
    g_clear_pointer(&icon->image, cairo_surface_destroy);
    g_clear_pointer(&icon->mask, cairo_surface_destroy);
    GtkImage *image = GTK_IMAGE(widget);
    GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(widget));
    gint scale = gtk_widget_get_scale_factor(widget);
    GtkIconLookupFlags dir = gtk_widget_get_direction(widget) == GTK_TEXT_DIR_RTL
        ? GTK_ICON_LOOKUP_DIR_RTL : GTK_ICON_LOOKUP_DIR_LTR;
    g_autoptr(GIcon) source = g_themed_icon_new(icon->name);
    g_autoptr(GtkIconInfo) info = gtk_icon_theme_lookup_by_gicon_for_scale(theme, source,
        gtk_image_get_pixel_size(image), scale, GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE | dir);
    const GdkRGBA white = {1, 1, 1, 1}, black = {0, 0, 0, 1};
    g_autoptr(GdkPixbuf) pixbuf = NULL;
    if (info && gtk_icon_info_is_symbolic(info))
        pixbuf = gtk_icon_info_load_symbolic(info, &white, &black, &black, &black, NULL, NULL);
    if (!pixbuf || !foreground_only(pixbuf)) {
        gtk_image_set_from_icon_name(image, icon->name, GTK_ICON_SIZE_BUTTON);
        return;
    }
    icon->mask = gdk_cairo_surface_create_from_pixbuf(pixbuf, scale, NULL);
    icon->image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
        gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf));
    cairo_surface_set_device_scale(icon->image, scale, scale);
    icon->color.alpha = -1;
    gtk_image_set_from_surface(image, icon->image);
}

static void
nav_scale_changed(GtkWidget *widget, GParamSpec *pspec, NavIcon *icon)
{
    if (gtk_widget_get_realized(widget))
        load_nav_icon(widget, icon);
}

static void
nav_direction_changed(GtkWidget *widget, GtkTextDirection previous, NavIcon *icon)
{
    if (gtk_widget_get_realized(widget))
        load_nav_icon(widget, icon);
}

GtkWidget *
alba_nav_icon(const gchar *name, gint pixels)
{
    GtkWidget *image = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(image), pixels);
    if (g_str_has_suffix(name, "-symbolic")) {
        NavIcon *icon = g_new0(NavIcon, 1);
        icon->name = g_strdup(name);
        g_object_set_data_full(G_OBJECT(image), "alba-nav-icon", icon, nav_icon_free);
        g_signal_connect(image, "draw", G_CALLBACK(tint_icon), icon);
        g_signal_connect(image, "realize", G_CALLBACK(load_nav_icon), icon);
        g_signal_connect(image, "notify::scale-factor", G_CALLBACK(nav_scale_changed), icon);
        g_signal_connect(image, "direction-changed", G_CALLBACK(nav_direction_changed), icon);
        g_signal_connect_swapped(image, "style-updated", G_CALLBACK(gtk_widget_queue_draw), image);
    }
    return image;
}

/* Absolute paths take a different path from themed names: a GFileIcon can
 * be decoded again on every paint. GtkIconTheme keeps only its 32 most
 * recently used themed lookups alive, and a grid can show more than that, so
 * every repaint would load and rasterize each icon again. Keep a per-window
 * LRU of recently painted icons, shared by lists, favorites and category
 * views: decoded files, and a reference to each themed GtkIconInfo so GTK's
 * own lookup is answered from its cache with the pixbuf already loaded.
 * Themed icons are still painted by GtkCellRendererPixbuf with its own
 * lookup, so CSS icon styles, palettes and effects are unchanged. */
enum { MAX_FILES = 96, MAX_BYTES = 1024 * 1024 };
typedef struct {
    GIcon *file;
    gint size, scale, flags;
    GdkPixbuf *pixels; /* GFileIcon */
    GtkIconInfo *info; /* GThemedIcon */
    gsize bytes;
} FileIcon;

typedef struct {
    GQueue recent;
    GtkCellRenderer *painter;
    gsize bytes;
} FileCache;

static void
file_free(gpointer data)
{
    FileIcon *item = data;
    g_object_unref(item->file);
    g_clear_object(&item->pixels);
    g_clear_object(&item->info);
    g_free(item);
}

static void
cache_free(gpointer data)
{
    FileCache *cache = data;
    g_queue_clear_full(&cache->recent, file_free);
    g_clear_object(&cache->painter);
    g_free(cache);
}

void
alba_clear_file_icons(GtkWidget *window)
{
    g_object_set_data(G_OBJECT(window), "alba-file-cache", NULL);
}

static FileIcon *
cached(FileCache *cache, GIcon *icon, gint size, gint scale, gint flags)
{
    for (GList *l = cache->recent.head; l; l = l->next) {
        FileIcon *item = l->data;
        if (item->size == size && item->scale == scale && item->flags == flags &&
            g_icon_equal(item->file, icon)) {
            if (l != cache->recent.head) {
                g_queue_unlink(&cache->recent, l);
                g_queue_push_head_link(&cache->recent, l);
            }
            return item;
        }
    }
    return NULL;
}

static void
remember(FileCache *cache, FileIcon *item)
{
    while (cache->recent.length && (cache->recent.length >= MAX_FILES ||
                                    cache->bytes + item->bytes > MAX_BYTES)) {
        FileIcon *last = g_queue_pop_tail(&cache->recent);
        cache->bytes -= last->bytes;
        file_free(last);
    }
    g_queue_push_head(&cache->recent, item);
    cache->bytes += item->bytes;
}

static GdkPixbuf *
file_pixels(FileCache *cache, GtkWidget *widget, GIcon *file, gint size)
{
    gint scale = gtk_widget_get_scale_factor(widget);
    FileIcon *hit = cached(cache, file, size, scale, 0);
    if (hit)
        return hit->pixels;

    GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(widget));
    g_autoptr(GtkIconInfo) info = gtk_icon_theme_lookup_by_gicon_for_scale(theme, file, size, scale,
        GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE);
    if (!info || gtk_icon_info_is_symbolic(info))
        return NULL;
    g_autoptr(GdkPixbuf) pixels = gtk_icon_info_load_icon(info, NULL);
    if (!pixels)
        return NULL;
    gsize bytes = (gsize)gdk_pixbuf_get_rowstride(pixels) * gdk_pixbuf_get_height(pixels);
    if (bytes > MAX_BYTES)
        return NULL;
    FileIcon *item = g_new0(FileIcon, 1);
    *item = (FileIcon){ .file = g_object_ref(file), .size = size, .scale = scale,
                        .pixels = g_steal_pointer(&pixels), .bytes = bytes };
    remember(cache, item);
    return item->pixels;
}

/* Use exactly the lookup GtkCellRendererPixbuf makes for an unstyled view:
 * forced stock size, builtin icons and the widget direction. If a theme
 * requests another icon style, GTK's key differs and it loads as before. */
static void
keep_themed(FileCache *cache, GtkWidget *widget, GIcon *icon, gint size)
{
    gint scale = gtk_widget_get_scale_factor(widget);
    gint flags = GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE |
        (gtk_widget_get_direction(widget) == GTK_TEXT_DIR_RTL ? GTK_ICON_LOOKUP_DIR_RTL
                                                              : GTK_ICON_LOOKUP_DIR_LTR);
    if (cached(cache, icon, size, scale, flags))
        return;
    GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(widget));
    GtkIconInfo *info = gtk_icon_theme_lookup_by_gicon_for_scale(theme, icon, size, scale, flags);
    if (!info)
        return;
    /* Symbolic variants are recolored per palette by GTK and loaded on
     * demand. Count one image of that size against the memory limit. */
    gsize bytes = (gsize)size * size * scale * scale * 4;
    if (!gtk_icon_info_is_symbolic(info)) {
        g_autoptr(GdkPixbuf) pixels = gtk_icon_info_load_icon(info, NULL);
        if (pixels)
            bytes = (gsize)gdk_pixbuf_get_rowstride(pixels) * gdk_pixbuf_get_height(pixels);
    }
    if (bytes > MAX_BYTES) {
        g_object_unref(info);
        return;
    }
    FileIcon *item = g_new0(FileIcon, 1);
    *item = (FileIcon){ .file = g_object_ref(icon), .size = size, .scale = scale, .flags = flags,
                        .info = info, .bytes = bytes };
    remember(cache, item);
}

typedef struct {
    GtkCellRendererPixbuf parent;
    GtkIconSize size;
    gint pixels;
} AlbaIconCell;
typedef GtkCellRendererPixbufClass AlbaIconCellClass;
G_DEFINE_TYPE(AlbaIconCell, alba_icon_cell, GTK_TYPE_CELL_RENDERER_PIXBUF)

static void
draw_cell(GtkCellRenderer *cell, cairo_t *cr, GtkWidget *widget, const GdkRectangle *background,
          const GdkRectangle *area, GtkCellRendererState flags)
{
    GdkRectangle clip;
    if (!gdk_cairo_get_clip_rectangle(cr, &clip) || !gdk_rectangle_intersect(area, &clip, NULL))
        return;

    g_autoptr(GIcon) icon = NULL;
    g_object_get(cell, "gicon", &icon, NULL);
    AlbaIconCell *self = (AlbaIconCell *)cell;
    GtkCellRendererClass *parent = GTK_CELL_RENDERER_CLASS(alba_icon_cell_parent_class);
    FileCache *cache = NULL;
    if (self->pixels && (G_IS_FILE_ICON(icon) || G_IS_THEMED_ICON(icon))) {
        GObject *window = G_OBJECT(gtk_widget_get_toplevel(widget));
        cache = g_object_get_data(window, "alba-file-cache");
        if (!cache) {
            cache = g_new0(FileCache, 1);
            g_object_set_data_full(window, "alba-file-cache", cache, cache_free);
        }
    }
    if (cache && G_IS_THEMED_ICON(icon))
        keep_themed(cache, widget, icon, self->pixels);
    if (cache && G_IS_FILE_ICON(icon)) {
        GdkPixbuf *pixels = file_pixels(cache, widget, icon, self->pixels);
        if (pixels) {
            /* Passing the physical pixbuf as GIcon preserves HiDPI and GTK's
             * CSS icon effects. Do not mutate the model-bound cell on draw. */
            if (!cache->painter)
                cache->painter = g_object_ref_sink(gtk_cell_renderer_pixbuf_new());
            gint xpad, ypad;
            gtk_cell_renderer_get_padding(cell, &xpad, &ypad);
            gtk_cell_renderer_set_padding(cache->painter, xpad, ypad);
            g_object_set(cache->painter, "stock-size", self->size, "gicon", pixels, NULL);
            parent->render(cache->painter, cr, widget, background, area, flags);
            g_object_set(cache->painter, "gicon", NULL, NULL);
            return;
        }
    }
    parent->render(cell, cr, widget, background, area, flags);
}

static void
alba_icon_cell_class_init(AlbaIconCellClass *klass)
{
    GTK_CELL_RENDERER_CLASS(klass)->render = draw_cell;
}

static void
alba_icon_cell_init(AlbaIconCell *cell)
{
}

GtkCellRenderer *
alba_icon_cell(GtkIconSize size, gint xpad, gint ypad)
{
    GtkCellRenderer *cell = g_object_new(alba_icon_cell_get_type(), "stock-size", size, NULL);
    gtk_cell_renderer_set_padding(cell, xpad, ypad);
    /* GTK3 uses the nominal size for GIcon. Include padding exactly once
     * and skip constructing an icon helper at every layout query. */
    gint width, height;
    if (gtk_icon_size_lookup(size, &width, &height)) {
        gtk_cell_renderer_set_fixed_size(cell, width + 2 * xpad, height + 2 * ypad);
        ((AlbaIconCell *)cell)->size = size;
        ((AlbaIconCell *)cell)->pixels = MIN(width, height);
    }
    return cell;
}
