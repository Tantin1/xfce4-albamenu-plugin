/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"
#include <libintl.h>
#include <string.h>

static void construct(XfcePanelPlugin *plugin);
XFCE_PANEL_PLUGIN_REGISTER(construct)

/* The box takes its natural size, centered as a unit even when the panel
 * gives this item the width of a wider neighbour in another row. */
GtkWidget *
alba_button_new(AlbaButton *view, gboolean preview)
{
    GtkWidget *button = preview ? xfce_panel_create_button() : xfce_panel_create_toggle_button();
    view->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(view->box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(view->box, GTK_ALIGN_CENTER);
    view->image = gtk_image_new();
    view->label = gtk_label_new(NULL);
    gtk_box_pack_start(GTK_BOX(view->box), view->image, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(view->box), view->label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(button), view->box);
    gtk_widget_show(view->box);
    gtk_widget_set_no_show_all(view->image, TRUE);
    gtk_widget_set_no_show_all(view->label, TRUE);
    return button;
}

static void
set_icon(GtkWidget *image, const gchar *name, gint pixels)
{
    g_autoptr(GIcon) icon = NULL;
    if (g_path_is_absolute(name)) {
        g_autoptr(GFile) file = g_file_new_for_path(name);
        icon = g_file_icon_new(file);
    } else {
        icon = g_themed_icon_new(name);
        g_themed_icon_append_name(G_THEMED_ICON(icon), ALBA_PANEL_ICON);
        g_themed_icon_append_name(G_THEMED_ICON(icon), "start-here");
    }
    /* GtkImage loads GIcons at the widget's scale and recolours symbolic
     * icons with the current theme. Avoid reloading files while typing. */
    GIcon *current = NULL;
    if (gtk_image_get_storage_type(GTK_IMAGE(image)) == GTK_IMAGE_GICON)
        gtk_image_get_gicon(GTK_IMAGE(image), &current, NULL);
    if (!current || !g_icon_equal(current, icon))
        gtk_image_set_from_gicon(GTK_IMAGE(image), icon, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(image), pixels);
}

/* A symbolic grid can occupy as little as 10 of the 16 units in its SVG.
 * Measure the theme's padding on a small sample, leaving the asset intact. */
static gdouble
grid_coverage(GtkIconTheme *theme)
{
    g_autoptr(GdkPixbuf) sample = gtk_icon_theme_load_icon(theme, ALBA_PANEL_ICON, 32,
                                                           GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
    if (!sample || !gdk_pixbuf_get_has_alpha(sample))
        return 1.0;
    gint w = gdk_pixbuf_get_width(sample), h = gdk_pixbuf_get_height(sample);
    gint x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (gint y = 0; y < h; y++) {
        const guchar *row = gdk_pixbuf_read_pixels(sample) + y * gdk_pixbuf_get_rowstride(sample);
        for (gint x = 0; x < w; x++) {
            if (row[4 * x + 3] < 64)
                continue;
            x0 = MIN(x0, x);
            y0 = MIN(y0, y);
            x1 = MAX(x1, x);
            y1 = MAX(y1, y);
        }
    }
    gint span = MAX(x1 - x0, y1 - y0) + 1;
    return span > 0 ? (gdouble)span / MAX(w, h) : 1.0;
}

gint
alba_button_render(Alba *a, const ButtonPrefs *p, AlbaButton *preview)
{
    XfcePanelPluginMode mode = xfce_panel_plugin_get_mode(a->plugin);
    gboolean vertical = mode != XFCE_PANEL_PLUGIN_MODE_HORIZONTAL;
    gboolean image = p->mode != ALBA_TEXT;
    gboolean text = p->mode != ALBA_ICON;
    gint edge = xfce_panel_plugin_get_size(a->plugin) / (gint)MAX(1u, xfce_panel_plugin_get_nrows(a->plugin));
    GtkStyleContext *ctx = gtk_widget_get_style_context(a->button);
    GtkStateFlags state = gtk_style_context_get_state(ctx);
    GtkBorder border, pad;
    gtk_style_context_get_padding(ctx, state, &pad);
    gtk_style_context_get_border(ctx, state, &border);
    gint across = vertical ? pad.left + pad.right + border.left + border.right
                           : pad.top + pad.bottom + border.top + border.bottom;
    gint room = MAX(1, edge - MAX(2, across));
    const gchar *name = p->icon;
    if (!*name || (g_path_is_absolute(name) && !g_file_test(name, G_FILE_TEST_IS_REGULAR)))
        name = ALBA_PANEL_ICON;
    gint pixels = p->size;
    if (p->automatic && image) {
        gdouble fill = 1.0;
        if (g_str_equal(name, ALBA_PANEL_ICON)) {
            if (!a->grid_fill)
                a->grid_fill = grid_coverage(gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->button)));
            fill = a->grid_fill;
        }
        pixels = (gint)(0.65 * edge / fill + 0.5);
    }
    pixels = CLAMP(pixels, 1, room);

    AlbaButton *faces[] = { &a->face, preview };
    for (guint i = 0; i < G_N_ELEMENTS(faces) && faces[i]; i++) {
        AlbaButton *v = faces[i];
        GtkWidget *button = gtk_widget_get_parent(v->box);
        /* Show a horizontal sample in Preferences even on a tall deskbar. */
        gboolean upright = vertical && i == 0;
        gboolean deskbar = upright && mode == XFCE_PANEL_PLUGIN_MODE_DESKBAR;
        gtk_orientable_set_orientation(GTK_ORIENTABLE(v->box),
                                       upright ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
        gtk_box_set_spacing(GTK_BOX(v->box), p->gap);
        gtk_label_set_angle(GTK_LABEL(v->label), upright && !deskbar ? 270 : 0);
        gtk_label_set_text(GTK_LABEL(v->label), *p->label ? p->label : "Alba");
        gtk_label_set_ellipsize(GTK_LABEL(v->label), deskbar ? PANGO_ELLIPSIZE_END : PANGO_ELLIPSIZE_NONE);
        gtk_label_set_max_width_chars(GTK_LABEL(v->label), deskbar ? 1 : -1);
        gtk_widget_set_size_request(v->label, deskbar ? room : -1, -1);
        if (image)
            set_icon(v->image, name, pixels);
        gtk_widget_set_visible(v->image, image);
        gtk_widget_set_visible(v->label, text);
        gint margin = p->padding + (text ? 4 : 0);
        gtk_widget_set_margin_start(v->box, upright ? 0 : margin);
        gtk_widget_set_margin_end(v->box, upright ? 0 : margin);
        gtk_widget_set_margin_top(v->box, upright ? margin : 0);
        gtk_widget_set_margin_bottom(v->box, upright ? margin : 0);
        gint length = text ? -1 : edge + 2 * p->padding;
        gtk_widget_set_size_request(button, upright ? edge : length, upright ? length : edge);
    }
    return pixels;
}

static void
theme_changed(GtkIconTheme *theme, Alba *a)
{
    a->grid_fill = 0;
    alba_update_button(a);
    alba_icons_changed(a);
}

static gboolean
size_changed(XfcePanelPlugin *plugin, gint size, Alba *a)
{
    alba_update_button(a);
    return TRUE;
}

static void
mode_changed(XfcePanelPlugin *plugin, XfcePanelPluginMode mode, Alba *a)
{
    alba_close(a);
    alba_update_button(a);
}

/* Options that never require building the menu again. The size and the
 * compact sidebar are applied by layout() on every opening, the first page
 * when opening, and the others belong to the panel button. */
static gboolean
keeps_menu(OptionId id)
{
    switch (id) {
    case WIDTH: case HEIGHT: case COMPACT: case START:
    case MODE: case AUTOMATIC: case SIZE: case PADDING: case GAP:
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean
apply_settings(gpointer data)
{
    Alba *a = data;
    a->settings_id = 0;
    gboolean open = a->window && gtk_widget_get_visible(a->window);
    gint before[N_OPTIONS];
    for (guint i = 0; i < N_OPTIONS; i++)
        before[i] = *alba_value(&a->prefs, i);
    Placement placement = a->prefs.placement;
    gboolean rebuild = FALSE, resize = FALSE;
    /* Models, favorites and history are compared and refreshed by the load.
     * Any option that changes them also rebuilds the menu below. */
    alba_settings_load(a);
    for (guint i = 0; i < N_OPTIONS; i++) {
        if (*alba_value(&a->prefs, i) == before[i])
            continue;
        if (!keeps_menu(i))
            rebuild = TRUE;
        else if (i == WIDTH || i == HEIGHT || i == COMPACT)
            resize = TRUE;
    }
    if (memcmp(&placement, &a->prefs.placement, sizeof placement))
        rebuild = TRUE;
    alba_update_button(a);
    if (rebuild) {
        alba_destroy_menu(a);
        if (open)
            alba_open(a);
    } else if (resize) {
        alba_resize(a);
    }
    return G_SOURCE_REMOVE;
}

static gboolean
sync_lists(gpointer data)
{
    Alba *a = data;
    a->lists_id = 0;
    if (!a->settings_id)
        alba_sync_lists(a);
    return G_SOURCE_REMOVE;
}

static void
setting_changed(XfconfChannel *channel, const gchar *key, const GValue *value, Alba *a)
{
    /* Storing the initial profile with the first ID list is not a switch. */
    if (g_str_has_suffix(key, alba_options[RENDER_PROFILE].key) && value &&
        G_VALUE_HOLDS_INT(value) && g_value_get_int(value) == a->prefs.render_profile)
        return;
    /* Defer external updates until this signal batch or the next opening. */
    if (g_str_has_suffix(key, "/favorites") || g_str_has_suffix(key, "/recent")) {
        a->lists_dirty = TRUE;
        if (!a->lists_id && a->window && gtk_widget_get_visible(a->window))
            a->lists_id = g_idle_add(sync_lists, a);
        return;
    }
    if (!a->settings_id)
        a->settings_id = g_idle_add(apply_settings, a);
}

static void
toggled(GtkToggleButton *button, Alba *a)
{
    if (a->syncing)
        return;
    if (gtk_toggle_button_get_active(button))
        alba_open(a);
    else
        alba_close(a);
}

static gboolean
remote(XfcePanelPlugin *plugin, const gchar *name, const GValue *value, Alba *a)
{
    if (!g_str_equal(name, "popup"))
        return FALSE;
    GtkToggleButton *button = GTK_TOGGLE_BUTTON(a->button);
    gtk_toggle_button_set_active(button, !gtk_toggle_button_get_active(button));
    return TRUE;
}

static void
configure(XfcePanelPlugin *plugin, Alba *a)
{
    alba_settings_show(a);
}

static void
about(XfcePanelPlugin *plugin, Alba *a)
{
    GtkWidget *dialog = gtk_about_dialog_new();
    gtk_about_dialog_set_program_name(GTK_ABOUT_DIALOG(dialog), _("Alba Menu"));
    gtk_about_dialog_set_version(GTK_ABOUT_DIALOG(dialog), VERSION);
    gtk_about_dialog_set_website(GTK_ABOUT_DIALOG(dialog), PACKAGE_URL);
    gtk_about_dialog_set_logo_icon_name(GTK_ABOUT_DIALOG(dialog), ALBA_PANEL_ICON);
    gtk_about_dialog_set_license_type(GTK_ABOUT_DIALOG(dialog), GTK_LICENSE_GPL_2_0);
    gtk_about_dialog_set_comments(GTK_ABOUT_DIALOG(dialog), _("An application launcher for the Xfce panel."));
    xfce_panel_plugin_take_window(plugin, GTK_WINDOW(dialog));
    g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
    gtk_widget_show(dialog);
}

static void
release(XfcePanelPlugin *plugin, Alba *a)
{
    g_signal_handlers_disconnect_by_data(gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->button)), a);
    if (a->settings_id)
        g_source_remove(a->settings_id);
    if (a->lists_id)
        g_source_remove(a->lists_id);
    if (a->reload_id)
        g_source_remove(a->reload_id);
    if (a->dialog)
        gtk_widget_destroy(a->dialog);
    alba_destroy_menu(a);
    alba_clear_models(a);
    alba_catalog_free(a->catalog);
    alba_settings_clear(&a->prefs);
    g_clear_object(&a->fallback);
    if (a->style) {
        gtk_style_context_remove_provider_for_screen(gtk_widget_get_screen(GTK_WIDGET(plugin)),
                                                     GTK_STYLE_PROVIDER(a->style));
        g_object_unref(a->style);
    }
    if (a->hover) {
        gtk_style_context_remove_provider_for_screen(gtk_widget_get_screen(GTK_WIDGET(plugin)),
                                                     GTK_STYLE_PROVIDER(a->hover));
        g_object_unref(a->hover);
    }
    g_free(a->hover_theme);
    g_free(a->row_font);
    if (a->channel) {
        g_signal_handlers_disconnect_by_data(a->channel, a);
        g_object_unref(a->channel);
        xfconf_shutdown();
    }
    g_free(a);
}

static void
construct(XfcePanelPlugin *plugin)
{
    bindtextdomain(GETTEXT_PACKAGE, LOCALEDIR);
    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
    garcon_set_environment_xdg(GARCON_ENVIRONMENT_XFCE);
    Alba *a = g_new0(Alba, 1);
    a->plugin = plugin;
    a->fallback = g_themed_icon_new("application-x-executable");
    a->dirty = TRUE;
    g_autoptr(GError) error = NULL;
    if (xfconf_init(&error)) {
        a->channel = xfconf_channel_new_with_property_base(xfce_panel_get_channel_name(),
                                                           xfce_panel_plugin_get_property_base(plugin));
        g_signal_connect(a->channel, "property-changed", G_CALLBACK(setting_changed), a);
        xfce_panel_plugin_menu_show_configure(plugin);
    } else {
        g_warning("Alba: %s", error->message);
    }
    alba_settings_load(a);
    xfce_panel_plugin_set_small(plugin, TRUE);
    xfce_panel_plugin_menu_show_about(plugin);
    a->button = alba_button_new(&a->face, FALSE);
    /* Keep the native #xfce-panel-toggle-button name for panel themes. */
    gtk_style_context_add_class(gtk_widget_get_style_context(a->button), "alba-button");
    gtk_widget_set_tooltip_text(a->button, _("Alba Menu"));
    atk_object_set_name(gtk_widget_get_accessible(a->button), _("Alba Menu"));
    gtk_container_add(GTK_CONTAINER(plugin), a->button);
    xfce_panel_plugin_add_action_widget(plugin, a->button);
    gtk_widget_show_all(a->button);
    alba_update_button(a);
    g_signal_connect_swapped(a->button, "notify::scale-factor", G_CALLBACK(alba_update_button), a);
    g_signal_connect(gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->button)),
                     "changed", G_CALLBACK(theme_changed), a);
    g_signal_connect(a->button, "toggled", G_CALLBACK(toggled), a);
    g_signal_connect(plugin, "size-changed", G_CALLBACK(size_changed), a);
    g_signal_connect(plugin, "mode-changed", G_CALLBACK(mode_changed), a);
    g_signal_connect(plugin, "remote-event", G_CALLBACK(remote), a);
    g_signal_connect(plugin, "configure-plugin", G_CALLBACK(configure), a);
    g_signal_connect(plugin, "about", G_CALLBACK(about), a);
    g_signal_connect(plugin, "free-data", G_CALLBACK(release), a);
    alba_schedule_reload(a);
}
