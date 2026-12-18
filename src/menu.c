/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"
#include <string.h>
#if HAVE_LAYER_SHELL
#include <gtk-layer-shell.h>
#endif

typedef enum { APPS_GRID, FAVORITES_GRID, HOME_SHORTCUTS } GridKind;

static void home_items(Alba *a, GPtrArray *apps, GridKind kind);
static void toggle_favorite(Alba *a, AlbaApp *app);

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
    "#alba entry { min-height: 36px; }"
    "#alba treeview { -GtkTreeView-horizontal-separator: 10; }";

static void
add_class(GtkWidget *w, const gchar *name)
{
    gtk_style_context_add_class(gtk_widget_get_style_context(w), name);
}

static GtkWidget *
pack(GtkWidget *box, GtkWidget *w, gboolean expand)
{
    gtk_box_pack_start(GTK_BOX(box), w, expand, TRUE, 0);
    return w;
}

static GtkWidget *
box(GtkOrientation orientation, gint spacing, gint border)
{
    GtkWidget *w = gtk_box_new(orientation, spacing);
    gtk_container_set_border_width(GTK_CONTAINER(w), border);
    return w;
}

/* GTK 3 measures any widget with text again when only its color changes,
 * and the menu toggles :backdrop twice on every opening, once when shown
 * and once when focused. Each label then resizes its whole branch of the
 * window, and GtkIconView measures and places every item again. When only
 * :backdrop changed and the font and opacity are the same, the layout
 * cannot change: these widgets repaint with the new colors instead. */
typedef struct {
    GtkStateFlags state;
    const gchar *font; /* interned */
    gdouble opacity;
} StyleMemo;

static gboolean
backdrop_only(GtkWidget *widget, StyleMemo *memo)
{
    GtkStyleContext *style = gtk_widget_get_style_context(widget);
    GtkStateFlags state = gtk_widget_get_state_flags(widget);
    PangoFontDescription *description = NULL;
    gdouble opacity = 1;
    gtk_style_context_get(style, gtk_style_context_get_state(style),
                          "font", &description, "opacity", &opacity, NULL);
    g_autofree gchar *name = description ? pango_font_description_to_string(description) : NULL;
    g_clear_pointer(&description, pango_font_description_free);
    const gchar *font = g_intern_string(name);
    gboolean same = memo->font && font == memo->font && opacity == memo->opacity &&
                    (state ^ memo->state) == GTK_STATE_FLAG_BACKDROP;
    *memo = (StyleMemo){ state, font, opacity };
    return same;
}

typedef struct {
    GtkLabel parent;
    StyleMemo memo;
} AlbaLabel;
typedef GtkLabelClass AlbaLabelClass;
G_DEFINE_TYPE(AlbaLabel, alba_label, GTK_TYPE_LABEL)

static void
alba_label_style_updated(GtkWidget *widget)
{
    if (backdrop_only(widget, &((AlbaLabel *)widget)->memo))
        gtk_widget_queue_draw(widget);
    else
        GTK_WIDGET_CLASS(alba_label_parent_class)->style_updated(widget);
}

static void
alba_label_class_init(AlbaLabelClass *klass)
{
    GTK_WIDGET_CLASS(klass)->style_updated = alba_label_style_updated;
}

static void
alba_label_init(AlbaLabel *label)
{
}

static GtkWidget *
label(const gchar *title, const gchar *css)
{
    GtkWidget *w = g_object_new(alba_label_get_type(), "label", title, NULL);
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    if (css)
        add_class(w, css);
    return w;
}

static void
truncate_label(GtkWidget *w)
{
    gtk_label_set_ellipsize(GTK_LABEL(w), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(w), 1);
    gtk_label_set_max_width_chars(GTK_LABEL(w), 1);
}

static GtkWidget *
symbol(const gchar *name, gint size)
{
    GtkWidget *image = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(image), size);
    return image;
}

static GtkWidget *
flat_button(const gchar *name, const gchar *tip, GCallback handler, Alba *a)
{
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_container_add(GTK_CONTAINER(b), symbol(name, 18));
    gtk_widget_set_tooltip_text(b, tip);
    atk_object_set_name(gtk_widget_get_accessible(b), tip);
    g_signal_connect(b, "clicked", handler, a);
    return b;
}

static GtkWidget *
scroll(GtkWidget *child)
{
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sw), child);
    return sw;
}

static void
reset_scroll(GtkWidget *sw)
{
    GtkAdjustment *v = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw));
    gtk_adjustment_set_value(v, gtk_adjustment_get_lower(v));
}

static void
destroy_children(GtkWidget *w)
{
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(w));
    for (GList *l = children; l; l = l->next)
        gtk_widget_destroy(l->data);
}

static void
show_error(Alba *a, const gchar *detail)
{
    alba_close(a);
    GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                                               "%s", _("Could not start the application"));
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    xfce_panel_plugin_take_window(a->plugin, GTK_WINDOW(dialog));
    g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
    gtk_widget_show(dialog);
}

static void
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

static void
quick_action(GtkButton *button, Alba *a)
{
    const gchar *program = g_object_get_data(G_OBJECT(button), "program");
    gchar *argv[] = {(gchar *)program, NULL};
    g_autoptr(GError) error = NULL;
    alba_close(a);
    if (program) {
        if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error))
            show_error(a, error->message);
    } else {
        g_autofree gchar *uri = g_filename_to_uri(g_get_home_dir(), NULL, &error);
        if (!uri || !gtk_show_uri_on_window(NULL, uri, gtk_get_current_event_time(), &error))
            show_error(a, error->message);
    }
}

static void
select_page(Alba *a, gint page)
{
    GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), page);
    if (!row)
        return;
    a->page = page;
    if (a->switch_page) {
        const gchar *tip = page == HOME ? _("All applications") : _("Home");
        GtkWidget *image = gtk_bin_get_child(GTK_BIN(a->switch_page));
        gtk_image_set_from_icon_name(GTK_IMAGE(image), page == HOME ? "view-app-grid-symbolic"
                                                                   : "go-home-symbolic", GTK_ICON_SIZE_BUTTON);
        gtk_widget_set_tooltip_text(a->switch_page, tip);
        atk_object_set_name(gtk_widget_get_accessible(a->switch_page), tip);
    }
    a->editing = FALSE;
    a->syncing = TRUE;
    gtk_list_box_select_row(GTK_LIST_BOX(a->nav), row);
    gtk_entry_set_text(GTK_ENTRY(a->search), "");
    a->syncing = FALSE;
    alba_refresh(a);
}

static void
switch_page(GtkButton *button, Alba *a)
{
    select_page(a, a->page == HOME ? ALL : HOME);
    gtk_widget_grab_focus(a->search);
}

static void
nav_activated(GtkListBox *list, GtkListBoxRow *row, Alba *a)
{
    if (a->syncing || !row)
        return;
    select_page(a, gtk_list_box_row_get_index(row));
    gtk_widget_grab_focus(a->search);
}

static void
nav_row(Alba *a, const gchar *id, const gchar *title, const gchar *icon, gboolean compact)
{
    GtkWidget *row = gtk_list_box_row_new();
    if (id)
        gtk_widget_set_name(row, id);
    else
        add_class(row, "alba-category");
    GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 10, 0);
    if (a->prefs.category_icons) {
        GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->nav));
        const gchar *name = (icon && *icon) ? icon : "applications-other";
        g_autofree gchar *symbolic = g_strconcat(name, "-symbolic", NULL);
        if (gtk_icon_theme_has_icon(theme, symbolic))
            name = symbolic;
        else if (!gtk_icon_theme_has_icon(theme, name))
            name = "folder-symbolic";
        pack(line, alba_nav_icon(name, a->prefs.category_size), FALSE);
    }
    if (!compact) {
        GtkWidget *title_label = pack(line, label(title, NULL), TRUE);
        truncate_label(title_label);
    }
    gtk_widget_set_tooltip_text(row, title);
    atk_object_set_name(gtk_widget_get_accessible(row), title);
    gtk_container_add(GTK_CONTAINER(row), line);
    gtk_container_add(GTK_CONTAINER(a->nav), row);
}

static void
nav_header(GtkListBoxRow *row, GtkListBoxRow *previous, gpointer data)
{
    Alba *a = data;
    if (gtk_list_box_row_get_index(row) != CATEGORY)
        return;
    GtkWidget *header = a->compact ? gtk_separator_new(GTK_ORIENTATION_HORIZONTAL)
                                   : label(_("Categories"), "section");
    add_class(header, "dim-label");
    gtk_widget_set_margin_start(header, 10);
    gtk_widget_set_margin_end(header, 8);
    gtk_widget_set_margin_top(header, 18);
    gtk_widget_set_margin_bottom(header, 6);
    gtk_list_box_row_set_header(row, header);
    gtk_widget_show(header);
}

static void
build_nav(Alba *a, gboolean compact)
{
    if (a->nav_valid && a->compact == compact)
        return;
    a->compact = compact;
    a->nav_valid = TRUE;
    destroy_children(a->nav);
    nav_row(a, "alba-nav-home", _("Home"), "go-home", compact);
    nav_row(a, "alba-nav-all", _("All apps"), "view-app-grid", compact);
    nav_row(a, "alba-nav-recent", _("Recent"), "document-open-recent", compact);
    if (a->catalog) {
        for (guint i = 0; i < a->catalog->categories->len; i++) {
            AlbaCategory *cat = g_ptr_array_index(a->catalog->categories, i);
            nav_row(a, NULL, cat->name, cat->icon, compact);
        }
    }
    gtk_widget_show_all(a->nav);
    gtk_widget_set_visible(GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), RECENT)),
                           a->prefs.remember);
}

static void
launch_button(GtkButton *button, Alba *a)
{
    launch(a, g_object_get_data(G_OBJECT(button), "app"));
}

/* Keep the cell renderers theme- and scale-aware. */
static GtkIconSize
app_icon_size(Alba *a)
{
    static const GtkIconSize sizes[] = { GTK_ICON_SIZE_MENU, GTK_ICON_SIZE_LARGE_TOOLBAR,
                                         GTK_ICON_SIZE_DND, GTK_ICON_SIZE_DIALOG };
    return sizes[a->prefs.app_size];
}

void
alba_favorite_changed(Alba *a, AlbaApp *app)
{
    if (!app)
        return;
    alba_update_models(a, app);
    guint index;
    if (a->flow_apps && g_ptr_array_find(a->flow_apps, app, &index)) {
        GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(a->grid), index);
        GtkWidget *button = gtk_bin_get_child(GTK_BIN(child));
        g_autofree gchar *caption = alba_grid_caption(a, app);
        gtk_label_set_text(g_object_get_data(G_OBJECT(button), "caption"), caption);
    }
}

static void
toggle_button_favorite(Alba *a, GtkWidget *b)
{
    toggle_favorite(a, g_object_get_data(G_OBJECT(b), "app"));
}

static gboolean
tile_click(GtkWidget *b, GdkEventButton *event, Alba *a)
{
    if (event->button != GDK_BUTTON_SECONDARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;
    gtk_widget_grab_focus(b);
    toggle_button_favorite(a, b);
    return TRUE;
}

static void
bind_button(Alba *a, GtkWidget *button, GtkWidget *icon, GtkWidget *name,
            AlbaApp *app, GridKind kind)
{
    g_autofree gchar *caption = kind == APPS_GRID ? alba_grid_caption(a, app) : NULL;
    const gchar *title = caption ? caption : (kind == FAVORITES_GRID ? alba_tile_caption(app) : app->name);
    const gchar *detail = kind == APPS_GRID ? _("Toggle favorite with right-click or Ctrl+D")
                                            : app->description;
    g_autofree gchar *tip = *detail ? g_strdup_printf("%s\n%s", app->name, detail) : g_strdup(app->name);
    g_object_set_data(G_OBJECT(button), "app", app);
    GIcon *next = alba_display_icon(a, app);
    GIcon *current = NULL;
    if (gtk_image_get_storage_type(GTK_IMAGE(icon)) == GTK_IMAGE_GICON)
        gtk_image_get_gicon(GTK_IMAGE(icon), &current, NULL);
    if (!current || !g_icon_equal(current, next))
        gtk_image_set_from_gicon(GTK_IMAGE(icon), next, app_icon_size(a));
    gtk_label_set_text(GTK_LABEL(name), title);
    gtk_widget_set_tooltip_text(button, tip);
    atk_object_set_name(gtk_widget_get_accessible(button), app->name);
}

static GtkWidget *
app_button(Alba *a, AlbaApp *app, GridKind kind)
{
    static const gchar *const buttons[] = { "alba-app-tile", "alba-favorite-tile", "alba-quick-tile" };
    static const gchar *const images[] = { "alba-app-icon", "alba-favorite-icon", "alba-quick-icon" };
    static const gchar *const labels[] = { "alba-app-label", "alba-favorite-label", "alba-quick-label" };
    gboolean tile = kind != HOME_SHORTCUTS;
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    add_class(b, buttons[kind]);
    if (kind != APPS_GRID)
        add_class(b, tile ? "tile" : "quick");
    GtkWidget *line = box(tile ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, tile ? 7 : 12, 0);
    GtkWidget *icon = gtk_image_new();
    add_class(icon, images[kind]);
    if (kind == FAVORITES_GRID)
        gtk_image_set_pixel_size(GTK_IMAGE(icon), a->prefs.tile_size);
    pack(line, icon, FALSE);
    /* A plain label: buttons are created and dropped by the hundred, where
     * AlbaLabel's style check costs more than the relayout it avoids. */
    GtkWidget *name = pack(line, gtk_label_new(NULL), TRUE);
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    add_class(name, labels[kind]);
    truncate_label(name);
    if (tile) {
        gtk_widget_set_size_request(b, 100, -1);
        gtk_label_set_xalign(GTK_LABEL(name), 0.5);
        gtk_label_set_yalign(GTK_LABEL(name), 0);
        gtk_label_set_justify(GTK_LABEL(name), GTK_JUSTIFY_CENTER);
        /* Avoid changing the column count when a star is added. The label
         * still expands to the entire width assigned to its button. */
        gtk_label_set_max_width_chars(GTK_LABEL(name), kind == APPS_GRID ? 8 : 12);
        gtk_label_set_line_wrap(GTK_LABEL(name), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(name), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(GTK_LABEL(name), 2);
    }
    gtk_container_add(GTK_CONTAINER(b), line);
    if (kind == APPS_GRID) {
        g_object_set_data(G_OBJECT(b), "caption", name);
        g_object_set_data(G_OBJECT(b), "app-icon", icon);
        g_signal_connect(b, "button-press-event", G_CALLBACK(tile_click), a);
    }
    bind_button(a, b, icon, name, app, kind);
    g_signal_connect(b, "clicked", G_CALLBACK(launch_button), a);
    return b;
}

static void
toggle_favorite(Alba *a, AlbaApp *app)
{
    GPtrArray *ids = a->prefs.favorites;
    gint pos = alba_position(ids, app->id);
    if (pos < 0)
        g_ptr_array_add(ids, g_strdup(app->id));
    else
        g_ptr_array_remove_index(ids, pos);
    alba_favorite_changed(a, app);
    alba_save_ids(a, TRUE);
}

static GPtrArray *
installed(Alba *a, GPtrArray *ids)
{
    GPtrArray *out = g_ptr_array_new();
    for (guint i = 0; i < ids->len; i++) {
        AlbaApp *app = g_hash_table_lookup(a->catalog->by_id, ids->pdata[i]);
        if (app)
            g_ptr_array_add(out, app);
    }
    return out;
}

static void
edit_mode(GtkButton *button, Alba *a)
{
    a->editing = !a->editing;
    a->home_valid = FALSE;
    alba_refresh(a);
    gtk_widget_grab_focus(a->search);
}

static void
edit_favorite(GtkButton *button, Alba *a)
{
    AlbaApp *app = g_object_get_data(G_OBJECT(button), "app");
    gint direction = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "direction"));
    GPtrArray *ids = a->prefs.favorites;
    gint i = alba_position(ids, app->id);
    if (i < 0)
        return;
    if (!direction) {
        toggle_favorite(a, app);
    } else {
        for (gint j = i + direction; j >= 0 && j < (gint)ids->len; j += direction) {
            if (g_hash_table_contains(a->catalog->by_id, ids->pdata[j])) {
                gpointer tmp = ids->pdata[i];
                ids->pdata[i] = ids->pdata[j];
                ids->pdata[j] = tmp;
                alba_save_ids(a, TRUE);
                break;
            }
        }
    }
    alba_refresh(a);
}

static void
edit_row(Alba *a, AlbaApp *app, guint pos, guint total)
{
    GtkWidget *line = pack(a->home, box(GTK_ORIENTATION_HORIZONTAL, 4, 0), FALSE);
    add_class(line, "alba-favorite-editor");
    GtkWidget *icon = gtk_image_new_from_gicon(alba_display_icon(a, app), GTK_ICON_SIZE_LARGE_TOOLBAR);
    pack(line, icon, FALSE);
    GtkWidget *name = pack(line, label(app->name, NULL), TRUE);
    truncate_label(name);
    const gchar *icons[] = {"go-up-symbolic", "go-down-symbolic", "list-remove-symbolic"};
    const gchar *tips[] = {_("Move up"), _("Move down"), _("Remove from favorites")};
    const gint directions[] = {-1, 1, 0};
    for (gint i = a->prefs.alphabetical ? 2 : 0; i < 3; i++) {
        GtkWidget *b = flat_button(icons[i], tips[i], G_CALLBACK(edit_favorite), a);
        gtk_widget_set_sensitive(b, !((i == 0 && pos == 0) || (i == 1 && pos + 1 == total)));
        g_object_set_data(G_OBJECT(b), "app", app);
        g_object_set_data(G_OBJECT(b), "direction", GINT_TO_POINTER(directions[i]));
        pack(line, b, FALSE);
    }
}

static void
more_clicked(GtkButton *button, Alba *a)
{
    select_page(a, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "page")));
    gtk_widget_grab_focus(a->search);
}

static GtkWidget *
home_heading(Alba *a, const gchar *text, const gchar *action_text, GCallback callback)
{
    GtkWidget *line = pack(a->home, box(GTK_ORIENTATION_HORIZONTAL, 5, 0), FALSE);
    GtkWidget *h = pack(line, label(text, "heading"), TRUE);
    truncate_label(h);
    GtkWidget *b = pack(line, gtk_button_new_with_label(action_text), FALSE);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    g_signal_connect(b, "clicked", callback, a);
    return b;
}

static GPtrArray *
recent_apps(Alba *a)
{
    if (!a->recent_apps)
        a->recent_apps = installed(a, a->prefs.recent);
    return a->recent_apps;
}

static void
fill_home(Alba *a)
{
    if (a->home_valid && !a->editing) {
        gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "home");
        return;
    }
    a->home_valid = !a->editing;
    a->first = NULL;
    destroy_children(a->home);
    g_autoptr(GPtrArray) favs = installed(a, a->prefs.favorites);
    GPtrArray *recent = recent_apps(a);
    /* Sort the displayed copy, keeping the user's manual order intact. */
    if (a->prefs.alphabetical)
        g_ptr_array_sort(favs, alba_alphabetical);
    if (!favs->len)
        a->editing = FALSE;
    GtkWidget *edit = home_heading(a, _("Favorites"), a->editing ? _("Done") : _("Edit"), G_CALLBACK(edit_mode));
    gtk_widget_set_name(edit, "alba-edit-favorites");
    if (a->editing) {
        for (guint i = 0; i < favs->len; i++)
            edit_row(a, favs->pdata[i], i, favs->len);
    } else if (favs->len) {
        home_items(a, favs, FAVORITES_GRID);
    } else {
        GtkWidget *hint = pack(a->home, label(_("Select an app and press Ctrl+D to add a favorite."), "dim-label"), FALSE);
        gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(hint), 24);
        gtk_widget_set_margin_bottom(hint, 12);
    }
    if (!a->editing) {
        GPtrArray *source = recent->len ? recent : a->catalog->apps;
        g_autoptr(GPtrArray) shortcuts = g_ptr_array_sized_new(3);
        for (guint i = 0; i < source->len && shortcuts->len < 3; i++) {
            AlbaApp *app = source->pdata[i];
            if (recent->len || alba_position(a->prefs.favorites, app->id) < 0)
                g_ptr_array_add(shortcuts, app);
        }
        if (shortcuts->len) {
            GtkWidget *sep = pack(a->home, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
            gtk_widget_set_margin_top(sep, 9);
            gtk_widget_set_margin_bottom(sep, 5);
            GtkWidget *more = home_heading(a, recent->len ? _("Recent") : _("More apps"),
                                           _("See all"), G_CALLBACK(more_clicked));
            gtk_widget_set_name(more, "alba-show-all");
            g_object_set_data(G_OBJECT(more), "page", GINT_TO_POINTER(recent->len ? RECENT : ALL));
            home_items(a, shortcuts, HOME_SHORTCUTS);
        }
    }
    gtk_widget_show_all(a->home);
    gtk_widget_set_visible(edit, favs->len != 0);
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "home");
}

static void
toggle_row(Alba *a, GtkTreeModel *model, GtkTreeIter *iter)
{
    AlbaApp *app = NULL;
    gtk_tree_model_get(model, iter, APP, &app, -1);
    toggle_favorite(a, app);
}

static void
launch_path(Alba *a, GtkTreeModel *model, GtkTreePath *path)
{
    GtkTreeIter iter;
    if (model && gtk_tree_model_get_iter(model, &iter, path)) {
        AlbaApp *app = NULL;
        gtk_tree_model_get(model, &iter, APP, &app, -1);
        launch(a, app);
    }
}

static void
activate(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *col, Alba *a)
{
    GtkTreeModel *model = gtk_tree_view_get_model(view);
    GtkTreeIter iter;
    if (model && col == a->star_column && gtk_tree_model_get_iter(model, &iter, path)) {
        toggle_row(a, model, &iter);
        gtk_tree_view_set_cursor(view, path, gtk_tree_view_get_column(view, 0), FALSE);
    } else {
        launch_path(a, model, path);
    }
}

static void
clear_recent(GtkButton *button, Alba *a)
{
    g_ptr_array_set_size(a->prefs.recent, 0);
    alba_save_ids(a, FALSE);
    alba_refresh(a);
}

static void
grid_activated(GtkIconView *view, GtkTreePath *path, Alba *a)
{
    launch_path(a, gtk_icon_view_get_model(view), path);
}

static gboolean
grid_click(GtkIconView *view, GdkEventButton *event, Alba *a)
{
    if (event->button != GDK_BUTTON_SECONDARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;
    g_autoptr(GtkTreePath) path = gtk_icon_view_get_path_at_pos(view, event->x, event->y);
    GtkTreeIter iter;
    GtkTreeModel *model = gtk_icon_view_get_model(view);
    if (path && model && gtk_tree_model_get_iter(model, &iter, path)) {
        gtk_icon_view_set_cursor(view, path, NULL, FALSE);
        toggle_row(a, model, &iter);
    }
    return TRUE;
}

/* GtkIconView lays out its cells in the default size-allocate handler.
 * Changing item-width afterwards invalidates the cells it just placed.
 * Set the width before chaining up so the first draw uses the final grid. */
typedef struct {
    GtkIconView parent;
    GtkCellRenderer *text;
    StyleMemo memo; /* see alba_grid_style_updated() */
} AlbaGrid;

typedef GtkIconViewClass AlbaGridClass;
G_DEFINE_TYPE(AlbaGrid, alba_grid, GTK_TYPE_ICON_VIEW)

static void
alba_grid_width(GtkWidget *widget, gint available)
{
    GtkIconView *view = GTK_ICON_VIEW(widget);
    /* The 108 px target includes item padding. */
    gint gap = gtk_icon_view_get_column_spacing(view);
    gint room = available - 2 * gtk_icon_view_get_margin(view) + gap;
    gint slots = MAX(1, room / (108 + gap));
    gint width = MAX(60, room / slots - gap - 2 * gtk_icon_view_get_item_padding(view));
    if (gtk_icon_view_get_item_width(view) != width) {
        gtk_icon_view_set_item_width(view, width);
        g_object_set(((AlbaGrid *)widget)->text, "wrap-width", width - 4, NULL);
    }
}

static void
alba_grid_size_allocate(GtkWidget *widget, GtkAllocation *allocation)
{
    alba_grid_width(widget, allocation->width);
    GTK_WIDGET_CLASS(alba_grid_parent_class)->size_allocate(widget, allocation);
}

static void
favorite_selection_changed(GtkIconView *view, Alba *a)
{
    /* The viewport scrolls all of Home. Moving the cursor within an
     * embedded icon view does not move that outer adjustment by itself. */
    g_autoptr(GtkTreePath) path = NULL;
    GdkRectangle rect;
    gint y;
    if (gtk_widget_has_focus(GTK_WIDGET(view)) &&
        gtk_icon_view_get_cursor(view, &path, NULL) &&
        gtk_icon_view_get_cell_rect(view, path, NULL, &rect) &&
        gtk_widget_translate_coordinates(GTK_WIDGET(view), gtk_widget_get_parent(a->home),
                                         0, rect.y, NULL, &y)) {
        GtkAdjustment *v = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(a->home_scroll));
        gdouble top = gtk_adjustment_get_value(v) + y;
        gtk_adjustment_clamp_page(v, top, top + rect.height);
    }
}

static void
alba_grid_width_for_height(GtkWidget *widget, gint height, gint *minimum, gint *natural)
{
    /* Home scrolls vertically as a whole. GtkViewport asks how wide the
     * grid must be for a short allocation, which otherwise forces all
     * favorites onto one line. Allow wrapping down to a single column. */
    GTK_WIDGET_CLASS(alba_grid_parent_class)->get_preferred_width(widget, minimum, natural);
}

/* See backdrop_only(). */
static void
alba_grid_style_updated(GtkWidget *widget)
{
    if (backdrop_only(widget, &((AlbaGrid *)widget)->memo))
        gtk_widget_queue_draw(widget);
    else
        GTK_WIDGET_CLASS(alba_grid_parent_class)->style_updated(widget);
}

static void
alba_grid_class_init(AlbaGridClass *klass)
{
    GTK_WIDGET_CLASS(klass)->size_allocate = alba_grid_size_allocate;
    GTK_WIDGET_CLASS(klass)->get_preferred_width_for_height = alba_grid_width_for_height;
    GTK_WIDGET_CLASS(klass)->style_updated = alba_grid_style_updated;
}

static void
alba_grid_init(AlbaGrid *grid)
{
}

/* GtkCellRendererPixbuf takes a stock size, not a pixel size. Register once
 * per requested size (24..64) so GTK retains theme, scale and symbolic support. */
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static GtkIconSize
favorite_icon_size(gint pixels)
{
    gchar name[32];
    g_snprintf(name, sizeof name, "alba-favorite-%d", pixels);
    GtkIconSize size = gtk_icon_size_from_name(name);
    return size ? size : gtk_icon_size_register(name, pixels, pixels);
}
G_GNUC_END_IGNORE_DEPRECATIONS

static GtkWidget *
new_grid(Alba *a, GridKind kind)
{
    if (a->prefs.render_profile == ALBA_CUSTOMIZABLE) {
        GtkWidget *flow = gtk_flow_box_new();
        GtkFlowBox *view = GTK_FLOW_BOX(flow);
        gtk_flow_box_set_selection_mode(view, GTK_SELECTION_NONE);
        gtk_flow_box_set_homogeneous(view, TRUE);
        gtk_flow_box_set_min_children_per_line(view, 1);
        gtk_flow_box_set_max_children_per_line(view, kind == HOME_SHORTCUTS ? 1 : 32);
        gtk_flow_box_set_row_spacing(view, a->prefs.spacing);
        gtk_flow_box_set_column_spacing(view, a->prefs.spacing);
        gtk_widget_set_valign(flow, GTK_ALIGN_START);
        return flow;
    }

    GtkIconView *view = g_object_new(alba_grid_get_type(), NULL);
    gtk_icon_view_set_activate_on_single_click(view, TRUE);
    gtk_icon_view_set_row_spacing(view, a->prefs.spacing);
    gtk_icon_view_set_column_spacing(view, a->prefs.spacing);
    gtk_icon_view_set_tooltip_column(view, TIP);
    GtkCellLayout *cells = GTK_CELL_LAYOUT(view);
    GtkIconSize size = kind == FAVORITES_GRID ? favorite_icon_size(a->prefs.tile_size) : app_icon_size(a);
    GtkCellRenderer *icon = alba_icon_cell(size, 0, 0);
    gtk_cell_layout_pack_start(cells, icon, FALSE);
    gtk_cell_layout_add_attribute(cells, icon, "gicon", ICON);
    GtkCellRenderer *text = gtk_cell_renderer_text_new();
    ((AlbaGrid *)view)->text = text;
    g_object_set(text, "alignment", PANGO_ALIGN_CENTER, "xalign", 0.5f, "yalign", 0.0f,
                 "wrap-mode", PANGO_WRAP_WORD_CHAR, "width-chars", 1, NULL);
    if (kind == FAVORITES_GRID) {
        gint width = 108 - 2 * gtk_icon_view_get_item_padding(view);
        gtk_icon_view_set_item_width(view, width);
        g_object_set(text, "wrap-width", width - 4, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        gtk_cell_renderer_text_set_fixed_height_from_font(GTK_CELL_RENDERER_TEXT(text), 2);
    }
    gtk_cell_layout_pack_start(cells, text, TRUE);
    gtk_cell_layout_add_attribute(cells, text, "text", TEXT);
    g_signal_connect(view, "item-activated", G_CALLBACK(grid_activated), a);
    if (kind == APPS_GRID)
        g_signal_connect(view, "button-press-event", G_CALLBACK(grid_click), a);
    else
        g_signal_connect(view, "selection-changed", G_CALLBACK(favorite_selection_changed), a);
    return GTK_WIDGET(view);
}

/* Home shortcuts in the lightweight profile. Their cells have no CSS nodes,
 * so the list reads the vertical padding of its rows from gtk.css:
 *   treeview#alba-quick { -AlbaQuickList-row-padding: 2; }
 * -1 keeps the padding derived from the Spacing preference. */
typedef GtkTreeView AlbaQuickList;
typedef GtkTreeViewClass AlbaQuickListClass;
G_DEFINE_TYPE(AlbaQuickList, alba_quick_list, GTK_TYPE_TREE_VIEW)

static gboolean
set_cell_ypad(GtkCellRenderer *cell, gint ypad)
{
    gint xpad, old, width, height;
    gtk_cell_renderer_get_padding(cell, &xpad, &old);
    if (old == ypad)
        return FALSE;
    gtk_cell_renderer_get_fixed_size(cell, &width, &height);
    if (height >= 0)
        gtk_cell_renderer_set_fixed_size(cell, width, height - 2 * old + 2 * ypad);
    gtk_cell_renderer_set_padding(cell, xpad, ypad);
    return TRUE;
}

static void
quick_list_padding(GtkWidget *widget)
{
    GtkCellRenderer *icon = g_object_get_data(G_OBJECT(widget), "alba-icon");
    GtkCellRenderer *text = g_object_get_data(G_OBJECT(widget), "alba-text");
    if (!icon || !text)
        return;
    gint spacing = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "alba-spacing"));
    gint padding;
    gtk_widget_style_get(widget, "row-padding", &padding, NULL);
    gboolean changed = set_cell_ypad(icon, padding < 0 ? spacing : padding);
    changed |= set_cell_ypad(text, padding < 0 ? spacing + 2 : padding);
    /* Drop the cached row heights. There are three rows at most. */
    if (changed)
        gtk_tree_view_columns_autosize(GTK_TREE_VIEW(widget));
}

static void
alba_quick_list_style_updated(GtkWidget *widget)
{
    GTK_WIDGET_CLASS(alba_quick_list_parent_class)->style_updated(widget);
    quick_list_padding(widget);
}

static void
alba_quick_list_class_init(AlbaQuickListClass *klass)
{
    GtkWidgetClass *widget = GTK_WIDGET_CLASS(klass);
    widget->style_updated = alba_quick_list_style_updated;
    gtk_widget_class_install_style_property(widget,
        g_param_spec_int("row-padding", "Row padding", "Vertical padding of each Home shortcut row",
                         -1, 32, -1, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));
}

static void
alba_quick_list_init(AlbaQuickList *list)
{
}

/* In fixed height mode GTK sizes every row like the first one, instead of
 * measuring all rows whenever the list gets a model: on every key typed in
 * the search. Give each row the height of the tallest one in the catalog,
 * measured once per catalog and font, so no name or description is cut. */
static void
fit_rows(Alba *a)
{
    if (a->row_height > 0 || !a->catalog)
        return;
    GtkCellRenderer *text = g_object_get_data(G_OBJECT(a->list), "alba-row-text");
    gtk_cell_renderer_set_fixed_size(text, -1, -1);
    gint tallest = 1;
    for (guint i = 0; i < a->catalog->apps->len; i++) {
        g_autofree gchar *markup = alba_list_markup(a, a->catalog->apps->pdata[i]);
        gint height;
        g_object_set(text, "markup", markup, NULL);
        gtk_cell_renderer_get_preferred_height(text, a->list, NULL, &height);
        tallest = MAX(tallest, height);
    }
    g_object_set(text, "markup", NULL, NULL);
    gtk_cell_renderer_set_fixed_size(text, -1, tallest);
    a->row_height = tallest;
    /* Drop the row height kept for the previous font or catalog. */
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(a->list), FALSE);
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(a->list), TRUE);
}

/* Measure again only for another font or resolution, not on :backdrop. */
static void
list_style(GtkWidget *list, Alba *a)
{
    GtkStyleContext *style = gtk_widget_get_style_context(list);
    PangoFontDescription *description = NULL;
    gtk_style_context_get(style, gtk_style_context_get_state(style), "font", &description, NULL);
    g_autofree gchar *name = description ? pango_font_description_to_string(description) : NULL;
    g_clear_pointer(&description, pango_font_description_free);
    g_autofree gchar *font = g_strdup_printf("%s@%g", name ? name : "",
                                             gdk_screen_get_resolution(gtk_widget_get_screen(list)));
    if (g_strcmp0(font, a->row_font) == 0)
        return;
    g_free(a->row_font);
    a->row_font = g_steal_pointer(&font);
    a->row_height = 0;
    if (gtk_tree_view_get_model(GTK_TREE_VIEW(list)))
        fit_rows(a);
}

static GtkWidget *
new_list(Alba *a, gboolean shortcuts)
{
    GtkTreeView *view = GTK_TREE_VIEW(shortcuts ? g_object_new(alba_quick_list_get_type(), NULL)
                                                : gtk_tree_view_new());
    gtk_tree_view_set_headers_visible(view, FALSE);
    gtk_tree_view_set_enable_search(view, FALSE);
    gtk_tree_view_set_activate_on_single_click(view, TRUE);
    gtk_tree_view_set_tooltip_column(view, TIP);
    gtk_tree_selection_set_mode(gtk_tree_view_get_selection(view), GTK_SELECTION_BROWSE);

    GtkTreeViewColumn *main = gtk_tree_view_column_new();
    gtk_tree_view_column_set_expand(main, TRUE);
    gtk_tree_view_column_set_sizing(main, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(main, 100);
    gtk_tree_view_column_set_spacing(main, 10);
    GtkCellRenderer *icon = alba_icon_cell(app_icon_size(a), 6, a->prefs.spacing);
    gtk_tree_view_column_pack_start(main, icon, FALSE);
    gtk_tree_view_column_add_attribute(main, icon, "gicon", ICON);
    GtkCellRenderer *text = gtk_cell_renderer_text_new();
    g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END, "ypad", a->prefs.spacing + 2, "width-chars", 1, NULL);
    gtk_tree_view_column_pack_start(main, text, TRUE);
    gtk_tree_view_column_add_attribute(main, text, "markup", TEXT);
    gtk_tree_view_append_column(view, main);

    g_signal_connect(view, "row-activated", G_CALLBACK(activate), a);
    if (shortcuts) {
        g_object_set_data(G_OBJECT(view), "alba-icon", icon);
        g_object_set_data(G_OBJECT(view), "alba-text", text);
        g_object_set_data(G_OBJECT(view), "alba-spacing", GINT_TO_POINTER(a->prefs.spacing));
        return GTK_WIDGET(view);
    }

    GtkCellRenderer *star = gtk_cell_renderer_pixbuf_new();
    g_object_set(star, "stock-size", GTK_ICON_SIZE_MENU, NULL);
    gint width, height;
    if (gtk_icon_size_lookup(GTK_ICON_SIZE_MENU, &width, &height))
        gtk_cell_renderer_set_fixed_size(star, width, height);
    a->star_column = gtk_tree_view_column_new_with_attributes(_("Favorite"), star, "icon-name", STAR, NULL);
    gtk_tree_view_column_set_sizing(a->star_column, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(a->star_column, 46);
    gtk_tree_view_append_column(view, a->star_column);
    g_object_set_data(G_OBJECT(view), "alba-row-text", text);
    gtk_tree_view_set_fixed_height_mode(view, TRUE);
    g_signal_connect_after(view, "style-updated", G_CALLBACK(list_style), a);
    return GTK_WIDGET(view);
}

static void
fill_flow(Alba *a, GtkWidget *grid, GPtrArray *apps, GridKind kind)
{
    /* The advanced profile has one results grid. Rebind its buttons in
     * display order and hide the surplus instead of destroying it, so going
     * from a category to All and back neither creates nor destroys hundreds
     * of buttons. The pool never outgrows the largest page, All, and closing
     * the menu still drops it unless All is the first page. */
    guint i = 0;
    if (kind == APPS_GRID && a->flow_apps) {
        GPtrArray *shown = a->flow_apps;
        g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(grid));
        for (GList *l = children; l; l = l->next, i++) {
            if (i >= apps->len) {
                gtk_widget_hide(l->data);
                continue;
            }
            GtkWidget *button = gtk_bin_get_child(GTK_BIN(l->data));
            if (i >= shown->len || apps->pdata[i] != shown->pdata[i])
                bind_button(a, button, g_object_get_data(G_OBJECT(button), "app-icon"),
                            g_object_get_data(G_OBJECT(button), "caption"), apps->pdata[i], kind);
            gtk_widget_show(l->data);
        }
    }
    for (; i < apps->len; i++) {
        GtkWidget *button = app_button(a, apps->pdata[i], kind);
        gtk_flow_box_insert(GTK_FLOW_BOX(grid), button, -1);
        /* One focus stop per tile. The button handles launch and CSS states. */
        GtkWidget *child = gtk_widget_get_parent(button);
        gtk_widget_set_can_focus(child, FALSE);
        gtk_widget_show_all(child);
    }
}

static void
home_items(Alba *a, GPtrArray *apps, GridKind kind)
{
    gboolean quick = kind == HOME_SHORTCUTS;
    GtkWidget *items = quick && a->prefs.render_profile == ALBA_LIGHTWEIGHT
        ? new_list(a, TRUE) : new_grid(a, kind);
    gtk_widget_set_name(items, quick ? "alba-quick" : "alba-favorites");
    pack(a->home, items, FALSE);
    if (quick && GTK_IS_TREE_VIEW(items))
        quick_list_padding(items); /* Named and anchored: gtk.css applies now. */
    if (!a->first)
        a->first = items;
    if (GTK_IS_FLOW_BOX(items)) {
        fill_flow(a, items, apps, kind);
        return;
    }
    if (quick)
        add_class(items, "quick");
    g_autoptr(GtkListStore) store = alba_new_store();
    for (guint i = 0; i < apps->len; i++) {
        AlbaApp *app = apps->pdata[i];
        g_autofree gchar *title = quick ? g_markup_escape_text(app->name, -1) : NULL;
        g_autofree gchar *tip = *app->description
            ? g_markup_printf_escaped("%s\n%s", app->name, app->description)
            : g_markup_escape_text(app->name, -1);
        gtk_list_store_insert_with_values(store, NULL, -1, APP, app, ICON, alba_display_icon(a, app),
                                          TEXT, quick ? title : alba_tile_caption(app), TIP, tip, -1);
    }
    if (quick)
        gtk_tree_view_set_model(GTK_TREE_VIEW(items), GTK_TREE_MODEL(store));
    else
        gtk_icon_view_set_model(GTK_ICON_VIEW(items), GTK_TREE_MODEL(store));
}

static void
build_list(Alba *a)
{
    GtkWidget *page = box(GTK_ORIENTATION_VERTICAL, 4, 0);
    gtk_widget_set_name(page, "alba-results");
    GtkWidget *bar = pack(page, box(GTK_ORIENTATION_HORIZONTAL, 8, 10), FALSE);
    gtk_widget_set_margin_start(bar, 6);
    a->title = pack(bar, label(NULL, "heading"), TRUE);
    truncate_label(a->title);
    a->count = pack(bar, label(NULL, "dim-label"), FALSE);
    gtk_widget_set_name(a->count, "alba-count");
    a->clear = pack(bar, flat_button("edit-clear-all-symbolic", _("Clear history"),
                                      G_CALLBACK(clear_recent), a), FALSE);
    gtk_widget_set_name(a->clear, "alba-clear-history");
    a->list = new_list(a, FALSE);
    gtk_widget_set_name(a->list, "alba-applications");
    a->list_scroll = pack(page, scroll(a->list), TRUE);
    if (a->prefs.grid) {
        a->grid = new_grid(a, APPS_GRID);
        gtk_widget_set_name(a->grid, "alba-grid");
        a->grid_scroll = pack(page, scroll(a->grid), TRUE);
    }
    gtk_stack_add_named(GTK_STACK(a->pages), page, "list");

    a->empty = box(GTK_ORIENTATION_VERTICAL, 12, 12);
    gtk_widget_set_name(a->empty, "alba-empty");
    gtk_widget_set_valign(a->empty, GTK_ALIGN_CENTER);
    pack(a->empty, symbol("system-search-symbolic", 36), FALSE);
    a->empty_text = pack(a->empty, label("", "dim-label"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(a->empty_text), 0.5);
    gtk_label_set_line_wrap(GTK_LABEL(a->empty_text), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(a->empty_text), 24);
    gtk_label_set_justify(GTK_LABEL(a->empty_text), GTK_JUSTIFY_CENTER);
    gtk_stack_add_named(GTK_STACK(a->pages), a->empty, "empty");
}

static void
empty_page(Alba *a, const gchar *message)
{
    gtk_label_set_text(GTK_LABEL(a->empty_text), message);
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "empty");
}

/* One visible grid and up to five inactive ones. Each GtkIconView has
 * two renderers, not a widget per app. Reuse the least recently used view
 * on overflow, keeping its previous category's much cheaper model. */
enum { MAX_ICON_VIEWS = 6 };

static GtkWidget *
take_icon_view(Alba *a, GtkTreeModel *model)
{
    for (GList *l = a->icon_views.head; l; l = l->next) {
        GtkWidget *sw = l->data;
        GtkWidget *view = gtk_bin_get_child(GTK_BIN(sw));
        if (gtk_icon_view_get_model(GTK_ICON_VIEW(view)) == model) {
            g_queue_delete_link(&a->icon_views, l);
            return sw;
        }
    }
    if (a->icon_views.length >= MAX_ICON_VIEWS - 1)
        return g_queue_pop_tail(&a->icon_views);
    GtkWidget *view = new_grid(a, APPS_GRID);
    gtk_widget_set_name(view, "alba-grid");
    gtk_widget_show(view);
    return pack(gtk_widget_get_parent(a->grid_scroll), scroll(view), TRUE);
}

static void
show_icon_model(Alba *a, GtkTreeModel *model)
{
    GtkTreeModel *current = gtk_icon_view_get_model(GTK_ICON_VIEW(a->grid));
    if (current && current != model) {
        GtkWidget *next = take_icon_view(a, model);
        gtk_widget_hide(a->grid_scroll);
        g_queue_push_head(&a->icon_views, a->grid_scroll);
        a->grid_scroll = next;
        a->grid = gtk_bin_get_child(GTK_BIN(next));
    }
    GtkIconView *icons = GTK_ICON_VIEW(a->grid);
    if (gtk_icon_view_get_model(icons) != model) {
        /* Avoid a redundant unconstrained first pass when the page already
         * has an allocation. The grid still uses its own final allocation. */
        gint width = gtk_widget_get_allocated_width(a->pages);
        if (width > 1 && gtk_icon_view_get_item_width(icons) < 0)
            alba_grid_width(a->grid, width);
        gtk_icon_view_set_model(icons, model);
    }
    gtk_icon_view_unselect_all(icons);
    gtk_widget_show(a->grid_scroll);
    reset_scroll(a->grid_scroll);
}

static void
fill_list(Alba *a, const gchar *title, GPtrArray *apps, gboolean recent, gboolean searching)
{
    GtkTreeView *view = GTK_TREE_VIEW(a->list);
    gboolean grid = a->grid && !searching && !recent;
    if (!apps->len) {
        empty_page(a, recent ? _("No recent launches yet.") : _("No matches. Try another name or keyword."));
        return;
    }
    gtk_label_set_text(GTK_LABEL(a->title), title);
    g_autofree gchar *count = g_strdup_printf("%u", apps->len);
    gtk_label_set_text(GTK_LABEL(a->count), count);
    gtk_widget_set_visible(a->count, a->prefs.show_count);
    gtk_widget_set_visible(a->clear, recent);
    gtk_widget_set_visible(a->list_scroll, !grid);
    if (a->grid && (!grid || GTK_IS_FLOW_BOX(a->grid)))
        gtk_widget_set_visible(a->grid_scroll, grid);
    if (grid && GTK_IS_FLOW_BOX(a->grid)) {
        if (a->flow_apps != apps) {
            fill_flow(a, a->grid, apps, APPS_GRID);
            a->flow_apps = apps;
        }
        gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "list");
        reset_scroll(a->grid_scroll);
        return;
    }
    GtkTreeModel *model = GTK_TREE_MODEL(alba_model_for(a, apps, grid));
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "list");
    if (grid) {
        show_icon_model(a, model);
        return;
    }
    fit_rows(a);
    if (gtk_tree_view_get_model(view) != model)
        gtk_tree_view_set_model(view, model);
    GtkTreeIter iter;
    if (gtk_tree_model_get_iter_first(model, &iter)) {
        g_autoptr(GtkTreePath) first = gtk_tree_model_get_path(model, &iter);
        gtk_tree_view_set_cursor(view, first, gtk_tree_view_get_column(view, 0), FALSE);
        if (!searching)
            gtk_tree_selection_unselect_all(gtk_tree_view_get_selection(view));
        gtk_tree_view_scroll_to_cell(view, first, NULL, TRUE, 0, 0);
    }
}

void
alba_refresh(Alba *a)
{
    if (!a->window)
        return;
    if (!a->catalog || !a->catalog->apps->len) {
        empty_page(a, _("No applications found. Check the Xfce menu configuration."));
        return;
    }
    /* A query is transient. Never accumulate search results by term. */
    alba_forget_model(a, &a->matches);
    g_autoptr(AlbaQuery) query = alba_query_new(gtk_entry_get_text(GTK_ENTRY(a->search)));
    if (*query->text) {
        a->matches = alba_search(a->catalog, query);
        fill_list(a, _("Search results"), a->matches, FALSE, TRUE);
    } else if (a->page == HOME) {
        fill_home(a);
    } else if (a->page == RECENT && a->prefs.remember) {
        GPtrArray *recent = recent_apps(a);
        fill_list(a, _("Recent"), recent, TRUE, FALSE);
    } else if (a->page >= CATEGORY && (guint)(a->page - CATEGORY) < a->catalog->categories->len) {
        AlbaCategory *cat = a->catalog->categories->pdata[a->page - CATEGORY];
        fill_list(a, cat->name, cat->apps, FALSE, FALSE);
    } else {
        fill_list(a, _("All applications"), a->catalog->apps, FALSE, FALSE);
    }
}

static void
search_changed(GtkEditable *entry, Alba *a)
{
    gtk_widget_set_visible(a->hint, !*gtk_entry_get_text(GTK_ENTRY(entry)));
    if (!a->syncing) {
        a->editing = FALSE;
        alba_refresh(a);
    }
}

static GtkTreeModel *
items_model(GtkWidget *items)
{
    return GTK_IS_ICON_VIEW(items) ? gtk_icon_view_get_model(GTK_ICON_VIEW(items))
                                   : gtk_tree_view_get_model(GTK_TREE_VIEW(items));
}

static gboolean
focus_item(GtkWidget *items, gboolean last)
{
    if (GTK_IS_FLOW_BOX(items)) {
        GtkFlowBoxChild *child;
        if (last) {
            /* Skip the hidden buttons kept for reuse after the last one. */
            g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(items));
            GList *l = g_list_last(children);
            while (l && !gtk_widget_get_visible(l->data))
                l = l->prev;
            if (!l)
                return FALSE;
            child = l->data;
        } else {
            child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(items), 0);
        }
        if (!child)
            return FALSE;
        gtk_widget_grab_focus(gtk_bin_get_child(GTK_BIN(child)));
        return TRUE;
    }
    GtkTreeModel *model = items_model(items);
    gint n = model ? gtk_tree_model_iter_n_children(model, NULL) : 0;
    if (!n)
        return FALSE;
    g_autoptr(GtkTreePath) path = gtk_tree_path_new_from_indices(last ? n - 1 : 0, -1);
    gtk_widget_grab_focus(items);
    if (GTK_IS_ICON_VIEW(items)) {
        gtk_icon_view_set_cursor(GTK_ICON_VIEW(items), path, NULL, FALSE);
        gtk_icon_view_select_path(GTK_ICON_VIEW(items), path);
        gtk_icon_view_scroll_to_path(GTK_ICON_VIEW(items), path, FALSE, 0, 0);
    } else {
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(items), path, NULL, FALSE);
    }
    return TRUE;
}

static void
launch_first(Alba *a, GtkWidget *items)
{
    if (GTK_IS_FLOW_BOX(items)) {
        GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(items), 0);
        if (child)
            gtk_button_clicked(GTK_BUTTON(gtk_bin_get_child(GTK_BIN(child))));
        return;
    }
    g_autoptr(GtkTreePath) path = gtk_tree_path_new_first();
    launch_path(a, items_model(items), path);
}

static gboolean
key_pressed(GtkWidget *window, GdkEventKey *event, Alba *a)
{
    guint key = event->keyval;
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(window));
    gboolean entry = focus == a->search;
    gboolean list = gtk_stack_get_visible_child_name(GTK_STACK(a->pages)) &&
                    g_str_equal(gtk_stack_get_visible_child_name(GTK_STACK(a->pages)), "list");
    GtkTreeView *view = GTK_TREE_VIEW(a->list);
    gboolean grid = list && a->grid && gtk_widget_get_visible(a->grid_scroll);
    GtkTreeSelection *selection = gtk_tree_view_get_selection(view);
    GtkTreeModel *model = gtk_tree_view_get_model(view);
    if (key == GDK_KEY_Escape) {
        if (*gtk_entry_get_text(GTK_ENTRY(a->search))) {
            gtk_entry_set_text(GTK_ENTRY(a->search), "");
            gtk_widget_grab_focus(a->search);
        } else {
            alba_close(a);
        }
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && (key == GDK_KEY_f || key == GDK_KEY_l)) {
        gtk_widget_grab_focus(a->search);
        gtk_editable_select_region(GTK_EDITABLE(a->search), 0, -1);
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && key == GDK_KEY_d && list) {
        GtkTreeIter iter;
        if (grid && GTK_IS_FLOW_BOX(a->grid)) {
            GtkWidget *child = gtk_container_get_focus_child(GTK_CONTAINER(a->grid));
            if (child)
                toggle_button_favorite(a, gtk_bin_get_child(GTK_BIN(child)));
        } else if (grid) {
            g_autoptr(GtkTreePath) path = NULL;
            GtkIconView *icons = GTK_ICON_VIEW(a->grid);
            model = gtk_icon_view_get_model(icons);
            if (gtk_icon_view_get_cursor(icons, &path, NULL) &&
                gtk_icon_view_path_is_selected(icons, path) &&
                gtk_tree_model_get_iter(model, &iter, path))
                toggle_row(a, model, &iter);
        } else if (gtk_tree_selection_get_selected(selection, NULL, &iter)) {
            toggle_row(a, model, &iter);
        }
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && key >= GDK_KEY_1 && key <= GDK_KEY_3) {
        if (key != GDK_KEY_3 || a->prefs.remember)
            select_page(a, key - GDK_KEY_1);
        gtk_widget_grab_focus(a->search);
        return TRUE;
    }
    if (entry && !mods && (key == GDK_KEY_Down || key == GDK_KEY_Up)) {
        if (list) {
            if (grid)
                return focus_item(a->grid, key == GDK_KEY_Up);
            GtkTreeIter it;
            gint n = gtk_tree_model_iter_n_children(model, NULL);
            if (!n)
                return TRUE;
            gint pos = -1;
            if (gtk_tree_selection_get_selected(selection, NULL, &it)) {
                g_autoptr(GtkTreePath) path = gtk_tree_model_get_path(model, &it);
                pos = gtk_tree_path_get_indices(path)[0];
            }
            pos = key == GDK_KEY_Down ? (pos + 1) % n : (pos <= 0 ? n - 1 : pos - 1);
            g_autoptr(GtkTreePath) path = gtk_tree_path_new_from_indices(pos, -1);
            gtk_tree_view_set_cursor(view, path, gtk_tree_view_get_column(view, 0), FALSE);
            gtk_tree_view_scroll_to_cell(view, path, NULL, FALSE, 0, 0);
        } else if (a->first && gtk_widget_get_mapped(a->first)) {
            focus_item(a->first, key == GDK_KEY_Up);
        }
        return TRUE;
    }
    if (entry && (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter)) {
        if (grid) {
            launch_first(a, a->grid);
        } else if (list) {
            GtkTreeIter it;
            if (gtk_tree_selection_get_selected(selection, NULL, &it) ||
                gtk_tree_model_get_iter_first(model, &it)) {
                AlbaApp *app = NULL;
                gtk_tree_model_get(model, &it, APP, &app, -1);
                launch(a, app);
            }
        } else if (a->first && gtk_widget_get_mapped(a->first)) {
            launch_first(a, a->first);
        }
        return TRUE;
    }
    if (!entry && !(mods & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)) &&
        ((key != GDK_KEY_space && g_unichar_isprint(gdk_keyval_to_unicode(key))) || key == GDK_KEY_BackSpace)) {
        gtk_widget_grab_focus(a->search);
        gtk_editable_set_position(GTK_EDITABLE(a->search), -1);
        return gtk_widget_event(a->search, (GdkEvent *)event);
    }
    return FALSE;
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

static void
hidden(GtkWidget *window, Alba *a)
{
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

static void
preferences(GtkButton *button, Alba *a)
{
    alba_settings_show(a);
}

static const struct {
    const gchar *title, *icon, *program;
} parts[N_PARTS] = {
    [PART_AVATAR]      = { N_("Avatar"), "avatar-default-symbolic", NULL },
    [PART_USER]        = { N_("User name"), NULL, NULL },
    [PART_FOLDER]      = { N_("Home folder"), "user-home-symbolic", NULL },
    [PART_SETTINGS]    = { N_("Xfce Settings"), "preferences-system-symbolic", "xfce4-settings-manager" },
    [PART_LOCK]        = { N_("Lock screen"), "system-lock-screen-symbolic", "xflock4" },
    [PART_SESSION]     = { N_("Session options"), "system-shutdown-symbolic", "xfce4-session-logout" },
    [PART_PREFERENCES] = { N_("Alba preferences"), "preferences-other-symbolic", NULL }
};

const gchar *
alba_component_title(gint id)
{
    return _(parts[id].title);
}

static GtkWidget *
component(Alba *a, gint id)
{
    const gchar *icon = parts[id].icon;
    const gchar *program = parts[id].program;
    if (!a) {
        GtkWidget *w = icon ? symbol(icon, 16) : label(_("User"), NULL);
        gtk_widget_set_tooltip_text(w, alba_component_title(id));
        return w;
    }
    if (id == PART_AVATAR)
        return symbol(icon, 22);
    if (id == PART_USER) {
        const gchar *name = g_get_real_name();
        if (!name || !*name || g_str_equal(name, "Unknown"))
            name = g_get_user_name();
        GtkWidget *user = label(name, NULL);
        gtk_label_set_ellipsize(GTK_LABEL(user), PANGO_ELLIPSIZE_END);
        a->user = user;
        gtk_widget_set_tooltip_text(user, name);
        return user;
    }
    if (id == PART_PREFERENCES && !a->can_configure)
        return NULL;
    g_autofree gchar *path = program ? g_find_program_in_path(program) : NULL;
    if (program && !path)
        return NULL;
    GtkWidget *b = flat_button(icon, alba_component_title(id),
                               id == PART_PREFERENCES ? G_CALLBACK(preferences) : G_CALLBACK(quick_action), a);
    g_object_set_data(G_OBJECT(b), "program", (gpointer)program);
    return b;
}

static void
name_component(GtkWidget *w, const gchar *suffix)
{
    g_autofree gchar *name = g_strconcat("alba-", suffix, NULL);
    gtk_widget_set_name(w, name);
}

/* Never allocate a group for hidden or unavailable components. */
static GtkWidget *
group(Alba *a, const Preferences *p, gint place)
{
    GtkWidget *row = NULL;
    gint previous = -1;
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p->placement.order[i];
        if (p->placement.place[id] != place || !p->visible[id])
            continue;
        GtkWidget *w = component(a, id);
        if (!w)
            continue;
        if (!row) {
            row = box(GTK_ORIENTATION_HORIZONTAL, place >= SEARCH_LEFT ? 4 : 6, 0);
            if (a)
                name_component(row, alba_place_names[place]);
        }
        /* Preserve the original footer separator only at the shortcut/session boundary. */
        if (a && place == BOTTOM_RIGHT && (previous == PART_FOLDER || previous == PART_SETTINGS) &&
            (id == PART_LOCK || id == PART_SESSION)) {
            GtkWidget *sep = pack(row, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
            gtk_widget_set_margin_top(sep, 6);
            gtk_widget_set_margin_bottom(sep, 6);
        }
        if (a)
            name_component(w, alba_part_names[id]);
        pack(row, w, FALSE);
        previous = id;
    }
    return row;
}

static GtkWidget *
component_bar(Alba *a, const Preferences *p, gint first)
{
    GtkWidget *left = group(a, p, first);
    GtkWidget *center = group(a, p, first + 1);
    GtkWidget *right = group(a, p, first + 2);
    if (!left && !center && !right)
        return NULL;
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 6, 0);
    if (left)
        pack(row, left, FALSE);
    if (center)
        gtk_box_set_center_widget(GTK_BOX(row), center);
    if (right)
        gtk_box_pack_end(GTK_BOX(row), right, FALSE, TRUE, 0);
    if (!a)
        return row;

    gboolean top = first == TOP_LEFT;
    gtk_widget_set_name(row, top ? "alba-top" : "alba-bottom");
    GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 0, 9);
    gtk_widget_set_name(bar, top ? "alba-top-bar" : "alba-footer");
    add_class(bar, "bar");
    gtk_widget_set_margin_start(bar, 7);
    if (center || top)
        gtk_widget_set_margin_end(bar, 7);
    pack(bar, row, TRUE);
    return bar;
}

static GtkWidget *
search_field(Alba *a)
{
    GtkWidget *field = gtk_overlay_new();
    gtk_widget_set_name(field, "alba-search-field");
    a->search = gtk_search_entry_new();
    gtk_widget_set_name(a->search, "alba-search");
    gtk_container_add(GTK_CONTAINER(field), a->search);
    /* Leave room for adjacent actions even at the minimum window width. */
    gtk_entry_set_width_chars(GTK_ENTRY(a->search), 13);
    gtk_entry_set_max_length(GTK_ENTRY(a->search), 160);
    /* GtkEntry normally hides its placeholder when focused. The search box
     * starts focused, so let a pass-through label describe the empty field. */
    a->hint = label(_("Search applications…"), "dim-label");
    gtk_widget_set_name(a->hint, "alba-search-hint");
    gtk_widget_set_margin_start(a->hint, 36);
    gtk_widget_set_margin_end(a->hint, 12);
    truncate_label(a->hint);
    gtk_overlay_add_overlay(GTK_OVERLAY(field), a->hint);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(field), a->hint, TRUE);
    atk_object_set_name(gtk_widget_get_accessible(a->search), _("Search applications"));
    return field;
}

static GtkWidget *
search_bar(Alba *a, const Preferences *p)
{
    GtkWidget *left = group(a, p, SEARCH_LEFT);
    GtkWidget *right = group(a, p, SEARCH_RIGHT);
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, left ? 6 : 10, 0);
    if (left)
        pack(row, left, FALSE);
    pack(row, a ? search_field(a) : label(_("Search applications…"), "dim-label"), TRUE);
    if (p->side == SIDE_HIDDEN) {
        GtkWidget *toggle = a ? flat_button("go-home-symbolic", _("Home"), G_CALLBACK(switch_page), a)
                              : symbol("go-home-symbolic", 16);
        pack(row, toggle, FALSE);
        if (a) {
            a->switch_page = toggle;
            gtk_widget_set_name(toggle, "alba-switch-page");
        }
    }
    if (right)
        pack(row, right, FALSE);
    if (!a)
        return row;
    gtk_widget_set_name(row, "alba-search-container");
    GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 0, 12);
    gtk_widget_set_name(bar, "alba-header");
    add_class(bar, "bar");
    pack(bar, row, TRUE);
    return bar;
}

/* A non-resizable GtkWindow asks for the natural width. Constrain only the
 * name, and only as much as needed, if the bar holding it would widen it. */
static void
fit_user(GtkWidget *user, GtkWidget *bar, gint width)
{
    gtk_label_set_max_width_chars(GTK_LABEL(user), -1);
    for (gint chars = 32; chars >= 2; chars /= 2) {
        gint natural;
        gtk_widget_get_preferred_width(bar, NULL, &natural);
        if (natural <= width)
            break;
        gtk_label_set_max_width_chars(GTK_LABEL(user), chars);
    }
}

/* The diagram and the real menu use the same ordering and packing rules.
 * In the diagram only lightweight labels and icons stand in for controls. */
static void
arrange(Alba *a, const Preferences *p, GtkWidget *root, GtkWidget *body)
{
    GtkWidget *top = component_bar(a, p, TOP_LEFT);
    GtkWidget *bottom = component_bar(a, p, BOTTOM_LEFT);
    GtkWidget *search = search_bar(a, p);
    GtkWidget *rows[] = { top, p->bottom ? body : search, p->bottom ? search : body, bottom };
    gboolean previous = FALSE;
    for (guint i = 0; i < G_N_ELEMENTS(rows); i++) {
        if (!rows[i])
            continue;
        if (previous)
            pack(root, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
        pack(root, rows[i], rows[i] == body);
        if (a && a->user && gtk_widget_is_ancestor(a->user, rows[i])) {
            gtk_widget_show_all(rows[i]);
            fit_user(a->user, rows[i], p->width);
        }
        previous = TRUE;
    }
    /* Keep painted scrollers away from exposed window corners. */
    if (a && (p->bottom ? !top : !bottom)) {
        gtk_widget_set_margin_start(body, 10);
        gtk_widget_set_margin_end(body, 10);
        if (p->bottom)
            gtk_widget_set_margin_top(body, 12);
        else
            gtk_widget_set_margin_bottom(body, 12);
    }
}

GtkWidget *
alba_components_preview(const Preferences *p)
{
    GtkWidget *root = box(GTK_ORIENTATION_VERTICAL, 3, 7);
    GtkWidget *body = gtk_label_new(_("Applications"));
    add_class(body, "dim-label");
    arrange(NULL, p, root, body);
    return root;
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
    arrange(a, &a->prefs, root, body);
    a->nav = gtk_list_box_new();
    gtk_widget_set_name(a->nav, "alba-navigation");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(a->nav), GTK_SELECTION_SINGLE);
    gtk_list_box_set_header_func(GTK_LIST_BOX(a->nav), nav_header, a, NULL);
    add_class(a->nav, "nav");
    add_class(a->nav, "sidebar");
    a->sidebar = pack(body, scroll(a->nav), FALSE);
    GtkWidget *divider = pack(body, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
    a->pages = pack(body, gtk_stack_new(), TRUE);
    if (a->prefs.side == SIDE_RIGHT) {
        gtk_box_reorder_child(GTK_BOX(body), a->pages, 0);
        gtk_box_reorder_child(GTK_BOX(body), a->sidebar, 2);
    } else if (a->prefs.side == SIDE_HIDDEN) {
        gtk_widget_set_no_show_all(a->sidebar, TRUE);
        gtk_widget_set_no_show_all(divider, TRUE);
    }
    /* Never measure an inactive catalog when opening Home. */
    gtk_stack_set_homogeneous(GTK_STACK(a->pages), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(a->pages), GTK_STACK_TRANSITION_TYPE_NONE);
    a->home = box(GTK_ORIENTATION_VERTICAL, a->prefs.spacing, 12);
    gtk_widget_set_name(a->home, "alba-home");
    gtk_widget_set_margin_start(a->home, 5);
    gtk_widget_set_margin_end(a->home, 5);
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
    if (a->user) {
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
    if (a->window) {
        alba_close(a);
        gtk_widget_destroy(a->window);
        a->window = NULL;
        a->nav_valid = a->home_valid = FALSE;
        a->row_height = 0;
        g_clear_pointer(&a->row_font, g_free);
        a->first = NULL;
        a->grid = a->grid_scroll = a->switch_page = a->user = NULL;
        a->flow_apps = NULL;
        g_queue_clear(&a->icon_views);
        alba_forget_model(a, &a->matches);
        alba_forget_model(a, &a->recent_apps);
    }
}
