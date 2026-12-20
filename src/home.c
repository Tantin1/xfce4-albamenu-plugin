/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Home: favorites, their edit mode and the recent shortcuts. */
#include "menu-private.h"

static void home_items(Alba *a, GPtrArray *apps, GridKind kind, const gchar *name);

void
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
    a->home_valid = FALSE;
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

/* Edit mode lists the favorites with buttons to move and remove them. */
void
edit_favorites(Alba *a, gboolean on)
{
    if (a->page != HOME)
        select_page(a, HOME);
    a->editing = on;
    a->home_valid = FALSE;
    alba_refresh(a);
    gtk_widget_grab_focus(a->search);
}

static void
edit_mode(GtkButton *button, Alba *a)
{
    edit_favorites(a, !a->editing);
}

/* The slot of the next favorite still installed in that direction, or -1.
 * Uninstalled favorites keep their slots. */
static gint
neighbor_slot(Alba *a, gint i, gint direction)
{
    GPtrArray *ids = a->prefs.favorites;
    for (gint j = i + direction; j >= 0 && j < (gint)ids->len; j += direction)
        if (g_hash_table_contains(a->catalog->by_id, ids->pdata[j]))
            return j;
    return -1;
}

gboolean
can_move_favorite(Alba *a, AlbaApp *app, gint direction)
{
    gint i = alba_position(a->prefs.favorites, app->id);
    return i >= 0 && !a->prefs.alphabetical && neighbor_slot(a, i, direction) >= 0;
}

/* Move a favorite next to another one, or last without one. */
void
place_favorite(Alba *a, const gchar *id, const gchar *target, gboolean after)
{
    GPtrArray *ids = a->prefs.favorites;
    gint from = alba_position(ids, id);
    if (from < 0)
        return;
    gpointer moving = g_ptr_array_steal_index(ids, from);
    gint to = target ? alba_position(ids, target) : -1;
    to = to < 0 ? (gint)ids->len : to + (after ? 1 : 0);
    g_ptr_array_insert(ids, to, moving);
    alba_save_ids(a, TRUE);
    a->home_valid = FALSE;
}

void
move_favorite(Alba *a, AlbaApp *app, gint direction)
{
    GPtrArray *ids = a->prefs.favorites;
    gint i = alba_position(ids, app->id);
    gint j = i < 0 ? -1 : neighbor_slot(a, i, direction);
    if (j < 0)
        return;
    gpointer tmp = ids->pdata[i];
    ids->pdata[i] = ids->pdata[j];
    ids->pdata[j] = tmp;
    alba_save_ids(a, TRUE);
    a->home_valid = FALSE;
}

static void
edit_favorite(GtkButton *button, Alba *a)
{
    AlbaApp *app = g_object_get_data(G_OBJECT(button), "app");
    gint direction = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "direction"));
    if (alba_position(a->prefs.favorites, app->id) < 0)
        return;
    if (direction)
        move_favorite(a, app, direction);
    else
        toggle_favorite(a, app);
    alba_refresh(a);
}

static void
edit_row(Alba *a, AlbaApp *app, guint pos, guint total)
{
    GtkWidget *line = pack(a->home, box(GTK_ORIENTATION_HORIZONTAL, 4, 0), FALSE);
    add_class(line, "alba-favorite-editor");
    gtk_widget_set_margin_start(line, HOME_INSET);
    gtk_widget_set_margin_end(line, HOME_INSET);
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
    add_class(line, "home-heading");
    gtk_widget_set_margin_start(line, HOME_INSET);
    GtkWidget *h = pack(line, label(text, "heading"), TRUE);
    truncate_label(h);
    if (!action_text) {
        /* Keep the height of a title with a button. */
        gtk_widget_set_margin_top(h, 6);
        gtk_widget_set_margin_bottom(h, 6);
        return NULL;
    }
    GtkWidget *b = pack(line, gtk_button_new_with_label(action_text), FALSE);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    g_signal_connect(b, "clicked", callback, a);
    return b;
}

GPtrArray *
recent_apps(Alba *a)
{
    if (!a->recent_apps)
        a->recent_apps = installed(a, a->prefs.recent);
    return a->recent_apps;
}

void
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
    /* Favorites are arranged from their context menu, which also opens the
     * edit mode. Its title and Done button show even without titles. */
    if (a->editing) {
        GtkWidget *done = home_heading(a, _("Favorites"), _("Done"), G_CALLBACK(edit_mode));
        gtk_widget_set_name(done, "alba-edit-favorites");
    } else if (a->prefs.home_titles) {
        home_heading(a, _("Favorites"), NULL, NULL);
    }
    if (a->editing) {
        for (guint i = 0; i < favs->len; i++)
            edit_row(a, favs->pdata[i], i, favs->len);
    } else if (favs->len && a->prefs.favorites_list) {
        /* Rows like the Home shortcuts, one per favorite. */
        home_items(a, favs, HOME_SHORTCUTS, "alba-favorites");
    } else if (favs->len) {
        home_items(a, favs, FAVORITES_GRID, "alba-favorites");
    } else {
        GtkWidget *hint = pack(a->home, label(_("Right-click an app and choose Add to favorites, or select it and press Ctrl+D."), "dim-label"), FALSE);
        gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(hint), 24);
        gtk_widget_set_margin_start(hint, HOME_INSET);
        gtk_widget_set_margin_end(hint, HOME_INSET);
        gtk_widget_set_margin_bottom(hint, 12);
    }
    if (!a->editing && a->prefs.home_recent) {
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
            if (a->prefs.home_titles) {
                GtkWidget *more = home_heading(a, recent->len ? _("Recent") : _("More apps"),
                                               _("See all"), G_CALLBACK(more_clicked));
                gtk_widget_set_name(more, "alba-show-all");
                g_object_set_data(G_OBJECT(more), "page", GINT_TO_POINTER(recent->len ? RECENT : ALL));
            }
            home_items(a, shortcuts, HOME_SHORTCUTS, "alba-quick");
        }
    }
    gtk_widget_show_all(a->home);
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "home");
}

static void
home_items(Alba *a, GPtrArray *apps, GridKind kind, const gchar *name)
{
    gboolean quick = kind == HOME_SHORTCUTS;
    GtkWidget *items = quick && a->prefs.render_profile == ALBA_LIGHTWEIGHT
        ? new_list(a, TRUE) : new_grid(a, kind);
    gtk_widget_set_name(items, name);
    pack(a->home, items, FALSE);
    if (quick && GTK_IS_TREE_VIEW(items))
        quick_list_padding(items); /* Named and anchored: gtk.css applies now. */
    if (!a->first)
        a->first = items;
    gboolean favorites = g_str_equal(name, "alba-favorites");
    if (GTK_IS_FLOW_BOX(items)) {
        if (quick)
            add_class(items, "home-list");
        fill_flow(a, items, apps, kind);
        if (favorites) {
            g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(items));
            for (GList *l = children; l; l = l->next)
                drag_button(a, gtk_bin_get_child(GTK_BIN(l->data)), TRUE);
        }
        return;
    }
    if (favorites)
        drag_items(a, items, TRUE);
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
