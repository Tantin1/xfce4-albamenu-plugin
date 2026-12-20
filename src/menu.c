/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The menu window: build, place, open and close, shape, hover, Wayland layer, reload. */
#include "menu-private.h"
#include <string.h>
#if HAVE_LAYER_SHELL
#include <gtk-layer-shell.h>
#endif

/* Spacing and typography only. Colors, corners, focus and selection come
 * from the active GTK theme. No provider is attached to other applications. */
static const gchar style[] =
    "#alba .heading { font-size: 120%; font-weight: bold; }"
    "#alba .section { font-size: 92%; font-weight: bold; }"
    "#alba .tile { padding: 7px 3px; }"
    "#alba .tile label { font-size: 95%; }"
    "#alba .nav row { padding: 9px 10px; }"
    "#alba .nav { padding: 8px; }"
    "#alba .bar button { padding: 5px; min-width: 24px; min-height: 24px; }"
    "#alba .quick { padding: 5px 9px; }"
    /* Home: rows from edge to edge, aligned with their titles, and lists that
     * take the window's background instead of drawing a box of their own. */
    "#alba treeview.quick { padding-left: 0; padding-right: 0; }"
    "#alba button.quick { padding-left: 10px; padding-right: 10px; }"
    "#alba .home-list > flowboxchild { padding-left: 0; padding-right: 0; }"
    "#alba-home .view:not(:selected) { background-color: transparent; }"
    "#alba .column-item { padding: 5px 8px; }"
    "#alba .switch-bottom { padding: 6px 10px; margin: 4px 6px 0; }"
    "#alba entry { min-height: 36px; }"
    "#alba treeview { -GtkTreeView-horizontal-separator: 10; }";

void
show_message(Alba *a, const gchar *title, const gchar *detail)
{
    alba_close(a);
    GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", title);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    xfce_panel_plugin_take_window(a->plugin, GTK_WINDOW(dialog));
    g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
    gtk_widget_show(dialog);
}

static void
show_error(Alba *a, const gchar *detail)
{
    show_message(a, _("Could not start the application"), detail);
}

void
launch(Alba *a, AlbaApp *app)
{
    if (!app)
        return;
    g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new_from_filename(app->path);
    if (!info || g_desktop_app_info_get_is_hidden(info) || !g_app_info_should_show(G_APP_INFO(info))) {
        show_error(a, _("This launcher is missing or is no longer available."));
        alba_schedule_reload(a);
        return;
    }
    GdkDisplay *display = gtk_widget_get_display(a->window);
    g_autoptr(GdkAppLaunchContext) context = gdk_display_get_app_launch_context(display);
    gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
    gdk_app_launch_context_set_icon(context, app->icon);
    g_autoptr(GError) error = NULL;
    alba_close(a);
    if (!g_app_info_launch(G_APP_INFO(info), NULL, G_APP_LAUNCH_CONTEXT(context), &error)) {
        show_error(a, error ? error->message : app->name);
        return;
    }
    if (a->prefs.remember) {
        alba_remember(a->prefs.recent, app->id, a->prefs.recent_limit);
        alba_save_ids(a, FALSE);
    }
}

/* Folders and files, with the default application for their type. */
void
open_uri(Alba *a, const gchar *uri)
{
    g_autoptr(GError) error = NULL;
    guint32 time = gtk_get_current_event_time();
    alba_close(a);
    if (!gtk_show_uri_on_window(NULL, uri, time, &error))
        show_error(a, error->message);
}

void
quick_action(GtkButton *button, Alba *a)
{
    const gchar *program = g_object_get_data(G_OBJECT(button), "program");
    const gchar *uri = g_object_get_data(G_OBJECT(button), "uri");
    gchar *argv[] = {(gchar *)program, g_object_get_data(G_OBJECT(button), "argument"), NULL};
    g_autoptr(GError) error = NULL;
    if (uri) {
        open_uri(a, uri);
    } else if (program) {
        alba_close(a);
        if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error))
            show_error(a, error->message);
    }
}

#if HAVE_LAYER_SHELL
/* Some layer-shell compositors immediately return ON_DEMAND focus to the
 * last regular window. A temporary modal layer keeps keyboard navigation
 * working. Its transparent sibling takes just the dismissing outside click.
 * Only the current output is covered. Destroy the buffer on every hide. */
static gboolean
clear_backdrop(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);
    return TRUE;
}

static gboolean
dismiss(GtkWidget *widget, GdkEvent *event, Alba *a)
{
    if (event->type == GDK_BUTTON_PRESS || event->type == GDK_TOUCH_BEGIN) {
        alba_close(a);
        return TRUE;
    }
    return FALSE;
}

static void
prepare_layer(Alba *a)
{
    if (!gtk_layer_is_supported() || a->backdrop)
        return;
    GdkScreen *screen = gtk_widget_get_screen(a->button);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    GdkMonitor *monitor = gdk_display_get_monitor_at_window(gtk_widget_get_display(a->button),
                                                             gtk_widget_get_window(a->button));
    if (!visual || !monitor)
        return;
    a->backdrop = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GtkWindow *layer = GTK_WINDOW(a->backdrop);
    gtk_window_set_screen(layer, screen);
    gtk_widget_set_visual(a->backdrop, visual);
    gtk_widget_set_app_paintable(a->backdrop, TRUE);
    gtk_window_set_decorated(layer, FALSE);
    gtk_layer_init_for_window(layer);
    gtk_layer_set_namespace(layer, "albamenu-dismiss");
    gtk_layer_set_monitor(layer, monitor);
    gtk_layer_set_layer(layer, GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_keyboard_mode(layer, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_exclusive_zone(layer, -1);
    for (int edge = 0; edge < GTK_LAYER_SHELL_EDGE_ENTRY_NUMBER; edge++)
        gtk_layer_set_anchor(layer, edge, TRUE);
    gtk_widget_add_events(a->backdrop, GDK_BUTTON_PRESS_MASK | GDK_TOUCH_MASK);
    g_signal_connect(a->backdrop, "draw", G_CALLBACK(clear_backdrop), NULL);
    g_signal_connect(a->backdrop, "event", G_CALLBACK(dismiss), a);
    gtk_widget_show(a->backdrop);
}

static void
layer_mapped(GtkWidget *window, Alba *a)
{
    if (a->backdrop && gtk_layer_is_layer_window(GTK_WINDOW(window)))
        gtk_layer_set_keyboard_mode(GTK_WINDOW(window), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
}
#endif

/* With layer-shell the panel hides the window when it loses toplevel focus,
 * which a drag may cause. Connected before the panel's handler: while a drag
 * is under way, stop the notification from reaching it. */
static void
focus_guard(GtkWidget *window, GParamSpec *pspec, Alba *a)
{
    ALBA_DEBUG("toplevel focus %d%s\n", gtk_window_has_toplevel_focus(GTK_WINDOW(window)),
               a->dragging ? " (dragging: kept open)" : "");
    if (a->dragging)
        g_signal_stop_emission_by_name(window, "notify::has-toplevel-focus");
}

/* During a drag the transparent surface that takes the dismissing click
 * would cover the desktop and the panel, and take the drop. */
void
drag_shield(Alba *a, gboolean dragging)
{
    a->dragging = dragging;
    if (!a->backdrop)
        return;
    gboolean show = !dragging && a->window && gtk_widget_get_visible(a->window);
    ALBA_DEBUG("dismiss surface %s\n", show ? "back" : "hidden");
    gtk_widget_set_visible(a->backdrop, show);
}

static void
hidden(GtkWidget *window, Alba *a)
{
    close_app_menu(a);
    g_clear_pointer(&a->backdrop, gtk_widget_destroy);
    /* Remapping thousands of hidden buttons would penalize every opening
     * of Home. Only keep them across closes if reopening this very page. */
    if (a->flow_apps && (a->prefs.start != ALL || a->flow_apps != a->catalog->apps)) {
        a->flow_apps = NULL;
        destroy_children(a->grid);
    }
    a->syncing = TRUE;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->button), FALSE);
    gtk_entry_set_text(GTK_ENTRY(a->search), "");
    a->syncing = FALSE;
}

/* The window's shape as the theme and gtk.css paint it: how far each
 * corner is transparent along its edges, and whether any part of the
 * background is translucent. Only four corner tiles are painted. */
enum { CORNER_PROBE = 64 };
typedef struct {
    gint corner[4]; /* top-left, top-right, bottom-left, bottom-right */
    gboolean translucent;
} WindowShape;

static guint8
alpha_at(cairo_surface_t *tile, gint x, gint y)
{
    const guint8 *row = cairo_image_surface_get_data(tile) + y * cairo_image_surface_get_stride(tile);
    return ((const guint32 *)row)[x] >> 24;
}

static void
window_shape(GtkWidget *window, gint width, gint height, WindowShape *shape)
{
    GtkStyleContext *style = gtk_widget_get_style_context(window);
    gdouble opacity = 1;
    gtk_style_context_get(style, gtk_style_context_get_state(style), "opacity", &opacity, NULL);
    *shape = (WindowShape){ .translucent = opacity < 1 };
    if (shape->translucent || width < 2 * CORNER_PROBE || height < 2 * CORNER_PROBE) {
        shape->translucent = TRUE;
        return;
    }
    cairo_surface_t *tile = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, CORNER_PROBE, CORNER_PROBE);
    for (gint c = 0; c < 4 && !shape->translucent; c++) {
        gboolean right = c & 1, bottom = c & 2;
        cairo_t *cr = cairo_create(tile);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_translate(cr, right ? CORNER_PROBE - width : 0, bottom ? CORNER_PROBE - height : 0);
        gtk_render_background(style, cr, 0, 0, width, height);
        gtk_render_frame(style, cr, 0, 0, width, height);
        cairo_destroy(cr);
        cairo_surface_flush(tile);
        /* Walk both edges from the corner to the first opaque pixel. The
         * tile's inner pixel must be opaque, or the background is not. */
        gint edge = right ? CORNER_PROBE - 1 : 0, rim = bottom ? CORNER_PROBE - 1 : 0;
        gint inner = CORNER_PROBE - 1 - edge, step = right ? -1 : 1, vstep = bottom ? -1 : 1;
        gint along = 0, down = 0;
        while (along < CORNER_PROBE && alpha_at(tile, edge + step * along, rim) < 255)
            along++;
        while (down < CORNER_PROBE && alpha_at(tile, edge, rim + vstep * down) < 255)
            down++;
        shape->corner[c] = MAX(along, down);
        if (shape->corner[c] >= CORNER_PROBE || alpha_at(tile, inner, CORNER_PROBE - 1 - rim) < 255)
            shape->translucent = TRUE;
    }
    cairo_surface_destroy(tile);
}

static gboolean
needs_alpha(const WindowShape *shape)
{
    return shape->translucent || shape->corner[0] || shape->corner[1] || shape->corner[2] || shape->corner[3];
}

/* An ARGB window is composited as translucent unless it says which part is
 * opaque. GTK 3 claims the whole rectangle even with rounded corners, so
 * declare it without the corner squares, or nothing if the background is
 * translucent. The compositor then skips everything under the rest. */
static void
apply_shape(Alba *a)
{
    GtkWidget *widget = a->window;
    GdkWindow *window = gtk_widget_get_window(widget);
    gint width = gtk_widget_get_allocated_width(widget), height = gtk_widget_get_allocated_height(widget);
    WindowShape shape;
    window_shape(widget, width > 1 ? width : a->prefs.width, height > 1 ? height : a->prefs.height, &shape);
    gboolean argb = gdk_screen_get_rgba_visual(gtk_widget_get_screen(widget)) && needs_alpha(&shape);
    if (argb != a->translucent)
        a->reshape = TRUE; /* Rebuilt with the other visual on the next opening. */
    if (!a->translucent || !window || width <= 1)
        return;
    if (shape.translucent) {
        gdk_window_set_opaque_region(window, NULL);
        return;
    }
    cairo_rectangle_int_t whole = { 0, 0, width, height };
    cairo_region_t *opaque = cairo_region_create_rectangle(&whole);
    for (gint c = 0; c < 4; c++) {
        gint r = shape.corner[c];
        cairo_rectangle_int_t corner = { c & 1 ? width - r : 0, c & 2 ? height - r : 0, r, r };
        cairo_region_subtract_rectangle(opaque, &corner);
    }
    gdk_window_set_opaque_region(window, opaque);
    cairo_region_destroy(opaque);
}

/* Adwaita and Greybird, among others, give no hover to the rows of a list
 * or the items of an icon view, while flat buttons do have one. Draw a plain
 * and a hovered cell with the current theme, and only where both look the
 * same, add a subtle hover. A theme or a gtk.css rule that has one wins. */
static gboolean
cell_has_hover(GtkWidget *view)
{
    enum { SIZE = 8 };
    g_object_ref_sink(view);
    GtkStyleContext *style = gtk_widget_get_style_context(view);
    cairo_surface_t *cells[2];
    for (gint i = 0; i < 2; i++) {
        cells[i] = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, SIZE, SIZE);
        cairo_t *cr = cairo_create(cells[i]);
        gtk_style_context_save(style);
        gtk_style_context_add_class(style, GTK_STYLE_CLASS_CELL);
        gtk_style_context_set_state(style, i ? GTK_STATE_FLAG_PRELIGHT : GTK_STATE_FLAG_NORMAL);
        gtk_render_background(style, cr, 0, 0, SIZE, SIZE);
        gtk_render_frame(style, cr, 0, 0, SIZE, SIZE);
        gtk_style_context_restore(style);
        cairo_destroy(cr);
        cairo_surface_flush(cells[i]);
    }
    gboolean differs = memcmp(cairo_image_surface_get_data(cells[0]), cairo_image_surface_get_data(cells[1]),
                              (gsize)cairo_image_surface_get_stride(cells[0]) * SIZE) != 0;
    cairo_surface_destroy(cells[0]);
    cairo_surface_destroy(cells[1]);
    gtk_widget_destroy(view);
    g_object_unref(view);
    return differs;
}

/* Checked when opening, only after the theme or its dark variant changes. */
static void
update_hover(Alba *a, GdkScreen *screen)
{
    g_autofree gchar *theme = NULL;
    gboolean dark = FALSE;
    g_object_get(gtk_settings_get_for_screen(screen), "gtk-theme-name", &theme,
                 "gtk-application-prefer-dark-theme", &dark, NULL);
    g_autofree gchar *key = g_strconcat(theme ? theme : "", dark ? ":dark" : "", NULL);
    if (g_strcmp0(key, a->hover_theme) == 0)
        return;
    g_free(a->hover_theme);
    a->hover_theme = g_steal_pointer(&key);
    g_autoptr(GString) rules = g_string_new(NULL);
    if (!cell_has_hover(gtk_icon_view_new()))
        g_string_append(rules, "#alba iconview.cell:hover:not(:selected)");
    if (!cell_has_hover(gtk_tree_view_new()))
        g_string_append_printf(rules, "%s#alba treeview.cell:hover:not(:selected)", rules->len ? ", " : "");
    if (rules->len)
        g_string_append(rules, " { background-color: alpha(currentColor, 0.08); }");
    if (!a->hover && !rules->len)
        return;
    if (!a->hover) {
        a->hover = gtk_css_provider_new();
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(a->hover),
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_data(a->hover, rules->str, -1, NULL);
}

static void
build_menu(Alba *a)
{
    GdkScreen *screen = gtk_widget_get_screen(a->button);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (!a->style) {
        a->style = gtk_css_provider_new();
        gtk_css_provider_load_from_data(a->style, style, -1, NULL);
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(a->style),
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }

    a->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_screen(GTK_WINDOW(a->window), screen);
    g_signal_connect_swapped(a->window, "notify::scale-factor", G_CALLBACK(alba_clear_file_icons), a->window);
    g_signal_connect_object(gtk_widget_get_settings(a->window), "notify::gtk-theme-name",
                            G_CALLBACK(alba_clear_file_icons), a->window, G_CONNECT_SWAPPED);
    gtk_widget_set_name(a->window, "alba");
    add_class(a->window, a->prefs.render_profile == ALBA_LIGHTWEIGHT
                         ? "alba-lightweight" : "alba-customizable");
    /* Like Whisker, use an opaque window unless the theme or gtk.css round
     * or tint it: the compositor then copies it instead of blending it over
     * everything below on every frame. */
    WindowShape shape;
    window_shape(a->window, a->prefs.width, a->prefs.height, &shape);
    a->translucent = visual && needs_alpha(&shape);
    a->reshape = FALSE;
    if (a->translucent)
        gtk_widget_set_visual(a->window, visual);
    g_signal_connect_swapped(a->window, "realize", G_CALLBACK(apply_shape), a);
    g_signal_connect_swapped(a->window, "size-allocate", G_CALLBACK(apply_shape), a);
    g_signal_connect_swapped(a->window, "style-updated", G_CALLBACK(apply_shape), a);
    gtk_window_set_title(GTK_WINDOW(a->window), _("Alba Menu"));
    gtk_window_set_decorated(GTK_WINDOW(a->window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(a->window), FALSE);

    GtkWidget *root = box(GTK_ORIENTATION_VERTICAL, 0, 0);
    gtk_container_add(GTK_CONTAINER(a->window), root);
    GtkWidget *body = box(GTK_ORIENTATION_HORIZONTAL, 0, 0);
    GtkWidget *column = arrange(a, &a->prefs, root, body);
    a->nav = gtk_list_box_new();
    gtk_widget_set_name(a->nav, "alba-navigation");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(a->nav), GTK_SELECTION_SINGLE);
    gtk_list_box_set_header_func(GTK_LIST_BOX(a->nav), nav_header, a, NULL);
    add_class(a->nav, "nav");
    add_class(a->nav, "sidebar");
    a->sidebar = pack(body, scroll(a->nav), FALSE);
    GtkWidget *divider = pack(body, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
    /* The pages, and below them the Home/All button if it goes there. */
    GtkWidget *left = pack(body, box(GTK_ORIENTATION_VERTICAL, 0, 0), TRUE);
    a->pages = pack(left, gtk_stack_new(), TRUE);
    if (a->prefs.side == SIDE_HIDDEN && a->prefs.switch_bottom)
        a->switch_page = pack(left, switch_button(a, TRUE), FALSE);
    if (a->prefs.side == SIDE_RIGHT) {
        gtk_box_reorder_child(GTK_BOX(body), left, 0);
        gtk_box_reorder_child(GTK_BOX(body), a->sidebar, 2);
    } else if (a->prefs.side == SIDE_HIDDEN) {
        gtk_widget_set_no_show_all(a->sidebar, TRUE);
        gtk_widget_set_no_show_all(divider, TRUE);
    }
    if (column) {
        pack(body, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
        a->column = pack(body, column, FALSE);
    }
    /* Never measure an inactive catalog when opening Home. */
    gtk_stack_set_homogeneous(GTK_STACK(a->pages), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(a->pages), GTK_STACK_TRANSITION_TYPE_NONE);
    a->home = box(GTK_ORIENTATION_VERTICAL, a->prefs.spacing, 0);
    gtk_widget_set_name(a->home, "alba-home");
    gtk_widget_set_margin_top(a->home, 12);
    gtk_widget_set_margin_bottom(a->home, 12);
    a->home_scroll = scroll(a->home);
    gtk_stack_add_named(GTK_STACK(a->pages), a->home_scroll, "home");
    build_list(a);
    g_signal_connect(a->nav, "row-activated", G_CALLBACK(nav_activated), a);
    g_signal_connect(a->search, "changed", G_CALLBACK(search_changed), a);
    g_signal_connect(a->window, "key-press-event", G_CALLBACK(key_pressed), a);
    g_signal_connect(a->window, "hide", G_CALLBACK(hidden), a);
#if HAVE_LAYER_SHELL
    g_signal_connect(a->window, "map", G_CALLBACK(layer_mapped), a);
#endif
    g_signal_connect(a->window, "notify::has-toplevel-focus", G_CALLBACK(focus_guard), a);
    gtk_widget_show_all(root);
}

static void
layout(Alba *a)
{
    GdkDisplay *display = gtk_widget_get_display(a->button);
    GdkMonitor *monitor = gdk_display_get_monitor_at_window(display, gtk_widget_get_window(a->button));
    GdkRectangle area = {0, 0, 1024, 768};
    if (monitor)
        gdk_monitor_get_geometry(monitor, &area);
    gint edge = xfce_panel_plugin_get_size(a->plugin) + 8;
    gboolean horizontal = xfce_panel_plugin_get_orientation(a->plugin) == GTK_ORIENTATION_HORIZONTAL;
    gint w = MIN(a->prefs.width, area.width - (horizontal ? 8 : edge));
    gint h = MIN(a->prefs.height, area.height - (horizontal ? edge : 8));
    gboolean compact = a->prefs.category_icons && (a->prefs.compact || w < 545);
    gint side = compact ? MAX(56, a->prefs.category_size + 36) : CLAMP(w / 4 + 6, 154, 196);
    if (a->prefs.side == SIDE_HIDDEN)
        side = 0;
    gtk_widget_set_size_request(a->sidebar, side, -1);
    gtk_widget_set_size_request(a->window, MAX(300, w), MAX(260, h));
    build_nav(a, compact);
}

/* For a new width, height or compact sidebar. Widgets, models and pages stay. */
void
alba_resize(Alba *a)
{
    if (!a->window)
        return;
    /* A name in the column has its own width limit. */
    if (a->user && !(a->column && gtk_widget_is_ancestor(a->user, a->column))) {
        GtkWidget *root = gtk_bin_get_child(GTK_BIN(a->window));
        GtkWidget *bar = a->user;
        while (gtk_widget_get_parent(bar) != root)
            bar = gtk_widget_get_parent(bar);
        fit_user(a->user, bar, a->prefs.width);
    }
    if (gtk_widget_get_visible(a->window)) {
        /* Reopen to place it again next to the panel at the new size. */
        alba_close(a);
        alba_open(a);
    }
}

/* All source arrays, row pointers and button data belong to this catalog.
 * Detach the views before dropping those pointers, even while hidden. */
static void
discard_content(Alba *a)
{
    a->home_valid = FALSE;
    a->row_height = 0;
    a->first = NULL;
    a->flow_apps = NULL;
    g_clear_object(&a->files);
    while (!g_queue_is_empty(&a->icon_views))
        gtk_widget_destroy(g_queue_pop_head(&a->icon_views));
    if (a->window) {
        alba_clear_file_icons(a->window);
        gtk_tree_view_set_model(GTK_TREE_VIEW(a->list), NULL);
        if (GTK_IS_ICON_VIEW(a->grid))
            gtk_icon_view_set_model(GTK_ICON_VIEW(a->grid), NULL);
        else if (a->grid)
            destroy_children(a->grid);
        destroy_children(a->home);
    }
    alba_clear_models(a);
}

void
alba_icons_changed(Alba *a)
{
    /* A previously missing themed icon may now be available and vice versa. */
    a->nav_valid = FALSE;
    discard_content(a);
    if (a->window && gtk_widget_get_visible(a->window)) {
        build_nav(a, a->compact);
        gtk_list_box_select_row(GTK_LIST_BOX(a->nav),
                                gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), a->page));
        alba_refresh(a);
    }
}

static gboolean
reload(gpointer data)
{
    Alba *a = data;
    a->reload_id = 0;
    g_autoptr(GError) error = NULL;
    AlbaCatalog *fresh = alba_catalog_load(NULL, alba_schedule_reload, a, &error);
    if (!fresh) {
        g_warning("Alba: %s", error ? error->message : "Garcon");
        return G_SOURCE_REMOVE;
    }
    a->dirty = FALSE;
    a->nav_valid = FALSE;
    gboolean open = a->window && gtk_widget_get_visible(a->window);
    discard_content(a);
    alba_catalog_free(a->catalog);
    a->catalog = fresh;
    if (open) {
        layout(a);
        if (a->page >= CATEGORY && (guint)(a->page - CATEGORY) >= fresh->categories->len)
            a->page = ALL;
        GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), a->page);
        gtk_list_box_select_row(GTK_LIST_BOX(a->nav), row);
        alba_refresh(a);
    }
    return G_SOURCE_REMOVE;
}

void
alba_schedule_reload(gpointer data)
{
    Alba *a = data;
    a->dirty = TRUE;
    if (a->reload_id)
        g_source_remove(a->reload_id);
    a->reload_id = g_timeout_add(220, reload, a);
}

void
alba_open(Alba *a)
{
    if (a->window && gtk_widget_get_visible(a->window))
        return;
    if (a->dirty) {
        if (a->reload_id)
            g_source_remove(a->reload_id);
        reload(a);
    }
    if (a->channel && a->lists_dirty)
        alba_sync_lists(a);
    update_hover(a, gtk_widget_get_screen(a->button));
    gboolean can_configure = a->channel && !xfce_panel_plugin_get_locked(a->plugin);
    if (a->window && (a->can_configure != can_configure || a->reshape))
        alba_destroy_menu(a);
    a->can_configure = can_configure;
    if (!a->window)
        build_menu(a);
    layout(a);
    ALBA_DEBUG("open\n");
    select_page(a, a->prefs.start);
    reset_scroll(a->sidebar);
    reset_scroll(a->home_scroll);
    gtk_widget_grab_focus(a->search);
    a->syncing = TRUE;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->button), TRUE);
    a->syncing = FALSE;
#if HAVE_LAYER_SHELL
    prepare_layer(a);
#endif
    xfce_panel_plugin_popup_window(a->plugin, GTK_WINDOW(a->window), a->button);
    gtk_widget_grab_focus(a->search);
}

void
alba_close(Alba *a)
{
    if (a->window)
        gtk_widget_hide(a->window);
}

void
alba_destroy_menu(Alba *a)
{
    if (a->drop_id) {
        g_source_remove(a->drop_id);
        a->drop_id = 0;
    }
    if (a->window) {
        alba_close(a);
        close_app_menu(a);
        gtk_widget_destroy(a->window);
        a->window = NULL;
        a->nav_valid = a->home_valid = FALSE;
        a->row_height = 0;
        g_clear_pointer(&a->row_font, g_free);
        a->first = NULL;
        a->grid = a->grid_scroll = a->switch_page = a->user = a->column = NULL;
        a->views[0] = a->views[1] = NULL;
        g_clear_object(&a->files);
        a->flow_apps = NULL;
        g_queue_clear(&a->icon_views);
        alba_forget_model(a, &a->matches);
        alba_forget_model(a, &a->recent_apps);
    }
}
