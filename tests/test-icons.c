/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"
#include <glib/gstdio.h>

static gchar *directory;
static GtkWidget *window;

static GIcon *
file_icon(const gchar *name)
{
    g_autofree gchar *path = g_build_filename(directory, name, NULL);
    g_autoptr(GFile) file = g_file_new_for_path(path);
    return g_file_icon_new(file);
}

static void
save_png(const gchar *name)
{
    g_autofree gchar *path = g_build_filename(directory, name, NULL);
    g_autoptr(GdkPixbuf) image = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 48, 30);
    gdk_pixbuf_fill(image, 0x2080e0ff);
    g_assert_true(gdk_pixbuf_save(image, path, "png", NULL, NULL));
}

static void
save_svg(const gchar *name, const gchar *style, const gchar *fill)
{
    g_autofree gchar *path = g_build_filename(directory, name, NULL);
    /* GTK symbolic SVGs use #bebebe for the foreground mask. Palette
     * classes such as "error" are recolored separately by GTK. */
    g_autofree gchar *svg = g_strdup_printf(
        "<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>"
        "<circle class='%s' cx='16' cy='16' r='14' fill='%s'/></svg>", style, fill);
    g_assert_true(g_file_set_contents(path, svg, -1, NULL));
}

static void
save_theme_index(void)
{
    g_autofree gchar *path = g_build_filename(directory, "AlbaTest", "index.theme", NULL);
    const gchar *index =
        "[Icon Theme]\n"
        "Name=AlbaTest\n"
        "Comment=Temporary icon theme for Alba tests\n"
        "Directories=48x48/apps,scalable/actions\n"
        "Inherits=\n\n"
        "[48x48/apps]\n"
        "Size=48\n"
        "Type=Fixed\n"
        "Context=Applications\n\n"
        "[scalable/actions]\n"
        "Size=32\n"
        "Type=Scalable\n"
        "MinSize=16\n"
        "MaxSize=64\n"
        "Context=Actions\n";
    g_assert_true(g_file_set_contents(path, index, -1, NULL));
}

static void
save_theme_svg(const gchar *name, const gchar *style, const gchar *fill)
{
    g_autofree gchar *path = g_build_filename(directory, "AlbaTest", "scalable", "actions", name, NULL);
    g_autofree gchar *svg = g_strdup_printf(
        "<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>"
        "<circle class='%s' cx='16' cy='16' r='14' fill='%s'/></svg>", style, fill);
    g_assert_true(g_file_set_contents(path, svg, -1, NULL));
}

static cairo_surface_t *
draw(GtkCellRenderer *cell, GIcon *icon, gboolean clipped)
{
    gint scale = gtk_widget_get_scale_factor(window);
    const GdkRectangle area = { 0, 0, 64, 56 };
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64 * scale, 56 * scale);
    cairo_surface_set_device_scale(surface, scale, scale);
    cairo_t *cr = cairo_create(surface);
    if (clipped) {
        cairo_rectangle(cr, 0, 80, 8, 8);
        cairo_clip(cr);
    }
    g_object_set(cell, "gicon", icon, NULL);
    gtk_cell_renderer_render(cell, cr, window, &area, &area, 0);
    g_object_set(cell, "gicon", NULL, NULL);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    return surface;
}

static void
same_as_gtk(gconstpointer data)
{
    g_autoptr(GtkCellRenderer) cell = g_object_ref_sink(alba_icon_cell(GTK_ICON_SIZE_DND, 6, 3));
    g_autoptr(GtkCellRenderer) stock = g_object_ref_sink(gtk_cell_renderer_pixbuf_new());
    g_object_set(stock, "stock-size", GTK_ICON_SIZE_DND, "xpad", 6u, "ypad", 3u, NULL);
    g_autoptr(GtkCssProvider) effects = gtk_css_provider_new();
    GtkStyleContext *style = gtk_widget_get_style_context(window);
    if (data) {
        g_assert_true(gtk_css_provider_load_from_data(effects, "* { -gtk-icon-effect: dim; }", -1, NULL));
        gtk_style_context_add_provider(style, GTK_STYLE_PROVIDER(effects), GTK_STYLE_PROVIDER_PRIORITY_USER);
    }
    const gchar *files[] = {"wide.png", "circle.svg", "mono-symbolic.svg"};
    for (guint i = 0; i < G_N_ELEMENTS(files); i++) {
        g_autoptr(GIcon) icon = file_icon(files[i]);
        g_object_set(stock, "gicon", icon, NULL);
        GtkRequisition expected, actual;
        gtk_cell_renderer_get_preferred_size(stock, window, &expected, NULL);
        gtk_cell_renderer_get_preferred_size(cell, window, &actual, NULL);
        g_assert_cmpint(actual.width, ==, expected.width);
        g_assert_cmpint(actual.height, ==, expected.height);
        cairo_surface_t *a = draw(stock, icon, FALSE);
        cairo_surface_t *b = draw(cell, icon, FALSE);
        gint bytes = cairo_image_surface_get_stride(a) * cairo_image_surface_get_height(a);
        g_test_message("compare %s", files[i]);
        g_assert_cmpmem(cairo_image_surface_get_data(a), bytes, cairo_image_surface_get_data(b), bytes);
        cairo_surface_destroy(a);
        cairo_surface_destroy(b);
    }
    /* Themed icons keep GTK's own painting path. */
    g_autoptr(GIcon) themed = g_themed_icon_new("alba-available-icon");
    for (guint pass = 0; pass < 2; pass++) {
        cairo_surface_t *a = draw(stock, themed, FALSE);
        cairo_surface_t *b = draw(cell, themed, FALSE);
        gint bytes = cairo_image_surface_get_stride(a) * cairo_image_surface_get_height(a);
        g_assert_cmpmem(cairo_image_surface_get_data(a), bytes, cairo_image_surface_get_data(b), bytes);
        cairo_surface_destroy(a);
        cairo_surface_destroy(b);
    }
    if (data)
        gtk_style_context_remove_provider(style, GTK_STYLE_PROVIDER(effects));
    alba_clear_file_icons(window);
}

enum { MANY = 40 };

static GtkIconInfo *
lookup(const gchar *name)
{
    GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(window));
    g_autoptr(GIcon) icon = g_themed_icon_new(name);
    return gtk_icon_theme_lookup_by_gicon_for_scale(theme, icon, 32, gtk_widget_get_scale_factor(window),
        GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE | GTK_ICON_LOOKUP_DIR_LTR);
}

/* GtkIconTheme keeps only 32 unused lookups. Push other icons through it. */
static void
churn(void)
{
    for (guint i = 0; i < MANY; i++) {
        g_autofree gchar *name = g_strdup_printf("alba-other-%u", i);
        g_autoptr(GtkIconInfo) info = lookup(name);
        g_assert_nonnull(info);
    }
}

static void
themed_lifetime(void)
{
    g_autoptr(GtkCellRenderer) cell = g_object_ref_sink(alba_icon_cell(GTK_ICON_SIZE_DND, 6, 3));
    for (guint i = 0; i < MANY; i++) {
        g_autofree gchar *name = g_strdup_printf("alba-many-%u", i);
        g_autoptr(GIcon) icon = g_themed_icon_new(name);
        cairo_surface_destroy(draw(cell, icon, FALSE));
    }
    /* Painting more than 32 icons keeps each GtkIconInfo, with its pixbuf,
     * answering GTK's next lookup of the first one from its cache. */
    GtkIconInfo *first = lookup("alba-many-0");
    g_assert_nonnull(first);
    g_object_add_weak_pointer(G_OBJECT(first), (gpointer *)&first);
    g_object_unref(first);
    churn();
    g_assert_nonnull(first);
    /* Nothing is kept after a theme or scale change clears the cache. */
    alba_clear_file_icons(window);
    churn();
    g_assert_null(first);
}

static void
file_lifetime(void)
{
    g_autoptr(GtkCellRenderer) cell = g_object_ref_sink(alba_icon_cell(GTK_ICON_SIZE_DIALOG, 0, 0));
    GIcon *first = file_icon("wide.png");
    g_object_add_weak_pointer(G_OBJECT(first), (gpointer *)&first);
    cairo_surface_destroy(draw(cell, first, TRUE));
    g_object_unref(first);
    g_assert_null(first);

    GIcon *refs[100] = {0};
    for (guint i = 0; i < G_N_ELEMENTS(refs); i++) {
        g_autofree gchar *name = g_strdup_printf("test-%u.png", i);
        save_png(name);
        refs[i] = file_icon(name);
        g_object_add_weak_pointer(G_OBJECT(refs[i]), (gpointer *)&refs[i]);
        cairo_surface_destroy(draw(cell, refs[i], FALSE));
        g_object_unref(refs[i]);
    }
    guint live = 0;
    for (guint i = 0; i < G_N_ELEMENTS(refs); i++)
        live += refs[i] != NULL;
    g_assert_cmpuint(live, <=, 96);
    gint scale = gtk_widget_get_scale_factor(window);
    g_assert_cmpuint(live * 48 * 30 * 4 * scale * scale, <=, 1024 * 1024);
    g_assert_null(refs[0]);
    g_assert_nonnull(refs[99]);
    GIcon *same = file_icon("test-99.png");
    g_object_add_weak_pointer(G_OBJECT(same), (gpointer *)&same);
    cairo_surface_destroy(draw(cell, same, FALSE));
    g_object_unref(same);
    g_assert_null(same);
    g_assert_nonnull(refs[99]);
    alba_clear_file_icons(window);
    for (guint i = 0; i < G_N_ELEMENTS(refs); i++)
        g_assert_null(refs[i]);
}

static void
resolution(void)
{
    Alba a = {.window = window, .fallback = g_themed_icon_new("application-x-executable")};
    AlbaApp one = {.icon = g_themed_icon_new("alba-missing-12345")};
    AlbaApp two = {.icon = g_themed_icon_new("alba-available-icon")};
    g_assert_true(alba_display_icon(&a, &one) == a.fallback);
    g_assert_true(alba_display_icon(&a, &two) == two.icon);
    for (guint i = 0; i < 100; i++)
        g_assert_true(alba_display_icon(&a, &one) == a.fallback);
    g_autoptr(GIcon) file = file_icon("absent.png");
    AlbaApp absent = {.icon = file};
    g_assert_true(alba_display_icon(&a, &absent) == a.fallback);
    g_assert_cmpuint(g_hash_table_size(a.resolved_icons), ==, 3);
    for (guint i = 0; i < 1050; i++) {
        g_autofree gchar *name = g_strdup_printf("alba-missing-icon-%u", i);
        g_autoptr(GIcon) missing = g_themed_icon_new(name);
        AlbaApp app = {.icon = missing};
        g_assert_true(alba_display_icon(&a, &app) == a.fallback);
    }
    g_assert_cmpuint(g_hash_table_size(a.resolved_icons), ==, 1024);
    save_png("absent.png");
    alba_clear_models(&a);
    g_assert_true(alba_display_icon(&a, &absent) == file);
    alba_clear_models(&a);
    g_assert_null(a.resolved_icons);
    g_object_unref(a.fallback);
    g_object_unref(one.icon);
    g_object_unref(two.icon);
}

static void
navigation(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(window), box);
    GtkWidget *mono = alba_nav_icon("mono-symbolic", 24);
    GtkWidget *palette = alba_nav_icon("palette-symbolic", 24);
    gtk_container_add(GTK_CONTAINER(box), mono);
    gtk_container_add(GTK_CONTAINER(box), palette);
    gtk_widget_show_all(window);
    g_assert_cmpint(gtk_image_get_storage_type(GTK_IMAGE(mono)), ==, GTK_IMAGE_SURFACE);
    g_assert_cmpint(gtk_image_get_storage_type(GTK_IMAGE(palette)), ==, GTK_IMAGE_ICON_NAME);
    g_autoptr(GtkCssProvider) provider = gtk_css_provider_new();
    GtkStyleContext *context = gtk_widget_get_style_context(mono);
    gtk_style_context_add_provider(context, GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_USER);
    const gchar *styles[] = {"image { color: red; transition: none; }", "image { color: blue; transition: none; }"};
    guint32 colors[] = {0xffff0000, 0xff0000ff};
    for (guint i = 0; i < G_N_ELEMENTS(styles); i++) {
        g_assert_true(gtk_css_provider_load_from_data(provider, styles[i], -1, NULL));
        while (g_main_context_iteration(NULL, FALSE)) {}
        cairo_surface_t *canvas = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64, 64);
        cairo_t *cr = cairo_create(canvas);
        gtk_widget_draw(mono, cr);
        cairo_destroy(cr);
        cairo_surface_destroy(canvas);
        cairo_surface_t *surface = NULL;
        g_object_get(mono, "surface", &surface, NULL);
        gint width = 24 * gtk_widget_get_scale_factor(window);
        g_assert_cmpint(cairo_image_surface_get_width(surface), ==, width);
        cairo_surface_flush(surface);
        guint32 *pixels = (guint32 *)cairo_image_surface_get_data(surface);
        g_assert_cmphex(pixels[(width + 1) * (width / 2)], ==, colors[i]);
        cairo_surface_destroy(surface);
    }
    gtk_widget_destroy(box);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    directory = g_dir_make_tmp("alba-icons-XXXXXX", NULL);
    g_assert_nonnull(directory);
    g_setenv("XDG_CONFIG_HOME", directory, TRUE);
    if (!gtk_init_check(&argc, &argv)) {
        g_rmdir(directory);
        g_free(directory);
        return 77;
    }
    save_png("wide.png");
    save_svg("circle.svg", "", "#ff5500");
    save_svg("mono-symbolic.svg", "", "#bebebe");
    save_svg("palette-symbolic.svg", "error", "#bebebe");
    g_autofree gchar *theme_dir = g_build_filename(directory, "AlbaTest", "48x48", "apps", NULL);
    g_autofree gchar *actions_dir = g_build_filename(directory, "AlbaTest", "scalable", "actions", NULL);
    g_assert_cmpint(g_mkdir_with_parents(theme_dir, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(actions_dir, 0700), ==, 0);
    save_png("AlbaTest/48x48/apps/alba-available-icon.png");
    for (guint i = 0; i < MANY; i++) {
        g_autofree gchar *many = g_strdup_printf("AlbaTest/48x48/apps/alba-many-%u.png", i);
        g_autofree gchar *other = g_strdup_printf("AlbaTest/48x48/apps/alba-other-%u.png", i);
        save_png(many);
        save_png(other);
    }
    /* Register a real temporary icon theme. Without index.theme GTK may
     * silently fall back to the host theme, making these assertions test
     * whichever icons happen to be installed on the developer's machine. */
    save_theme_index();
    save_theme_svg("mono-symbolic.svg", "", "#bebebe");
    save_theme_svg("palette-symbolic.svg", "error", "#bebebe");
    GtkIconTheme *icon_theme = gtk_icon_theme_get_default();
    gtk_icon_theme_prepend_search_path(icon_theme, directory);

    /* The default/screen GtkIconTheme is a singleton. GTK forbids calling
     * gtk_icon_theme_set_custom_theme() on it; select the test theme through
     * GtkSettings instead, which is the supported desktop integration path. */
    GtkSettings *settings = gtk_settings_get_default();
    g_assert_nonnull(settings);
    g_object_set(settings, "gtk-icon-theme-name", "AlbaTest", NULL);
    gtk_icon_theme_rescan_if_needed(icon_theme);
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_realize(window);

    /* Prove the screen's icon theme resolves our fixtures, not a similarly
     * named icon inherited from the host desktop. */
    g_autofree gchar *mono_theme_path = g_build_filename(actions_dir, "mono-symbolic.svg", NULL);
    g_autofree gchar *palette_theme_path = g_build_filename(actions_dir, "palette-symbolic.svg", NULL);
    GtkIconTheme *screen_theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(window));
    g_autoptr(GIcon) mono_gicon = g_themed_icon_new("mono-symbolic");
    g_autoptr(GIcon) palette_gicon = g_themed_icon_new("palette-symbolic");
    gint scale = gtk_widget_get_scale_factor(window);
    g_autoptr(GtkIconInfo) mono_info = gtk_icon_theme_lookup_by_gicon_for_scale(
        screen_theme, mono_gicon, 24, scale, GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE);
    g_autoptr(GtkIconInfo) palette_info = gtk_icon_theme_lookup_by_gicon_for_scale(
        screen_theme, palette_gicon, 24, scale, GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE);
    g_assert_nonnull(mono_info);
    g_assert_nonnull(palette_info);
    g_assert_cmpstr(gtk_icon_info_get_filename(mono_info), ==, mono_theme_path);
    g_assert_cmpstr(gtk_icon_info_get_filename(palette_info), ==, palette_theme_path);
    g_test_add_data_func("/icons/gtk", NULL, same_as_gtk);
    g_test_add_data_func("/icons/css", "dim", same_as_gtk);
    g_test_add_func("/icons/files", file_lifetime);
    g_test_add_func("/icons/themed", themed_lifetime);
    g_test_add_func("/icons/resolution", resolution);
    g_test_add_func("/icons/navigation", navigation);
    gint status = g_test_run();
    gtk_widget_destroy(window);
    g_autofree gchar *path = g_build_filename(theme_dir, "alba-available-icon.png", NULL);
    g_autofree gchar *mono_path = g_build_filename(actions_dir, "mono-symbolic.svg", NULL);
    g_autofree gchar *palette_path = g_build_filename(actions_dir, "palette-symbolic.svg", NULL);
    g_autofree gchar *index_path = g_build_filename(directory, "AlbaTest", "index.theme", NULL);
    g_remove(path);
    for (guint i = 0; i < MANY; i++) {
        g_autofree gchar *many = g_strdup_printf("%s/alba-many-%u.png", theme_dir, i);
        g_autofree gchar *other = g_strdup_printf("%s/alba-other-%u.png", theme_dir, i);
        g_remove(many);
        g_remove(other);
    }
    g_remove(mono_path);
    g_remove(palette_path);
    g_remove(index_path);
    g_rmdir(theme_dir);
    g_rmdir(actions_dir);
    g_autofree gchar *scalable_dir = g_path_get_dirname(actions_dir);
    g_autofree gchar *size_dir = g_path_get_dirname(theme_dir);
    g_autofree gchar *test_theme = g_path_get_dirname(size_dir);
    g_rmdir(scalable_dir);
    g_rmdir(size_dir);
    g_rmdir(test_theme);
    g_autoptr(GDir) dir = g_dir_open(directory, 0, NULL);
    const gchar *name;
    while ((name = g_dir_read_name(dir))) {
        g_autofree gchar *path = g_build_filename(directory, name, NULL);
        g_remove(path);
    }
    g_rmdir(directory);
    g_free(directory);
    return status;
}
