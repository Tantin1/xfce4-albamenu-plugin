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
    GtkWidget *edit = home_heading(a, _("Favorites"), a->editing ? _("Done") : _("Edit"), G_CALLBACK(edit_mode));
    gtk_widget_set_name(edit, "alba-edit-favorites");
    if (a->editing) {
        for (guint i = 0; i < favs->len; i++)
            edit_row(a, favs->pdata[i], i, favs->len);
    } else if (favs->len && a->prefs.favorites_list) {
        /* Rows like the Home shortcuts, one per favorite. */
        home_items(a, favs, HOME_SHORTCUTS, "alba-favorites");
    } else if (favs->len) {
        home_items(a, favs, FAVORITES_GRID, "alba-favorites");
    } else {
        GtkWidget *hint = pack(a->home, label(_("Select an app and press Ctrl+D to add a favorite."), "dim-label"), FALSE);
        gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(hint), 24);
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
            GtkWidget *more = home_heading(a, recent->len ? _("Recent") : _("More apps"),
                                           _("See all"), G_CALLBACK(more_clicked));
            gtk_widget_set_name(more, "alba-show-all");
            g_object_set_data(G_OBJECT(more), "page", GINT_TO_POINTER(recent->len ? RECENT : ALL));
            home_items(a, shortcuts, HOME_SHORTCUTS, "alba-quick");
        }
    }
    gtk_widget_show_all(a->home);
    gtk_widget_set_visible(edit, favs->len != 0);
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
