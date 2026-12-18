/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"
#include <string.h>

GIcon *
alba_display_icon(Alba *a, AlbaApp *app)
{
    /* catalog.c creates named icons or local files. Share both successful
     * and failed lookups until the catalog or icon theme is replaced. */
    if (!a->resolved_icons)
        a->resolved_icons = g_hash_table_new_full(g_icon_hash, (GEqualFunc)g_icon_equal,
                                                  g_object_unref, g_object_unref);
    GIcon *icon = g_hash_table_lookup(a->resolved_icons, app->icon);
    if (icon)
        return icon;

    icon = app->icon;
    if (G_IS_THEMED_ICON(icon)) {
        const gchar *name = g_themed_icon_get_names(G_THEMED_ICON(icon))[0];
        GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->window));
        if (!gtk_icon_theme_has_icon(theme, name))
            icon = a->fallback;
    } else if (G_IS_FILE_ICON(icon)) {
        const gchar *path = g_file_peek_path(g_file_icon_get_file(G_FILE_ICON(icon)));
        if (path && !g_file_test(path, G_FILE_TEST_IS_REGULAR))
            icon = a->fallback;
    }
    if (g_hash_table_size(a->resolved_icons) < 1024)
        g_hash_table_insert(a->resolved_icons, g_object_ref(app->icon), g_object_ref(icon));
    return icon;
}

/* Prefer an unambiguous product name in a small tile when the translated
 * desktop name is long, e.g. "Administrador de archivos Thunar". */
const gchar *
alba_tile_caption(AlbaApp *app)
{
    const gchar *last = strrchr(app->name, ' ');
    if (last && g_utf8_strlen(app->name, -1) > 16 && g_utf8_strlen(last + 1, -1) >= 4) {
        g_autofree gchar *suffix = g_strconcat(last + 1, ".desktop", NULL);
        gsize n = strlen(app->id), m = strlen(suffix);
        if (n >= m && (n == m || app->id[n-m-1] == '.') &&
            g_ascii_strcasecmp(app->id + n - m, suffix) == 0)
            return last + 1;
    }
    return app->name;
}

static const gchar *
star_name(Alba *a, AlbaApp *app)
{
    return alba_position(a->prefs.favorites, app->id) < 0 ? "non-starred-symbolic" : "starred-symbolic";
}

gchar *
alba_grid_caption(Alba *a, AlbaApp *app)
{
    return g_strconcat(alba_position(a->prefs.favorites, app->id) < 0 ? "" : "★ ",
                       alba_tile_caption(app), NULL);
}

GtkListStore *
alba_new_store(void)
{
    return gtk_list_store_new(N_COLS, G_TYPE_POINTER, G_TYPE_ICON, G_TYPE_STRING,
                              G_TYPE_STRING, G_TYPE_STRING);
}

gchar *
alba_list_markup(Alba *a, AlbaApp *app)
{
    if (a->prefs.descriptions && *app->description)
        return g_markup_printf_escaped("<b>%s</b>\n<small>%s</small>", app->name, app->description);
    return g_markup_escape_text(app->name, -1);
}

/* A source has a single presentation for the lifetime of the menu:
 * category/All follow the view setting, recent and search are always lists.
 * Build off-view, on first use only. The hash owns the initial store ref. */
GtkListStore *
alba_model_for(Alba *a, GPtrArray *apps, gboolean grid)
{
    if (!a->models)
        a->models = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_object_unref);
    GtkListStore *store = g_hash_table_lookup(a->models, apps);
    if (store)
        return store;

    store = alba_new_store();
    for (guint i = 0; i < apps->len; i++) {
        AlbaApp *app = apps->pdata[i];
        g_autofree gchar *markup = grid ? alba_grid_caption(a, app) : alba_list_markup(a, app);
        g_autofree gchar *tip = g_markup_printf_escaped("%s\n%s", app->name,
                                                         grid ? _("Toggle favorite with right-click or Ctrl+D")
                                                              : _("Toggle favorite with Ctrl+D"));
        gtk_list_store_insert_with_values(store, NULL, -1,
            APP, app, ICON, alba_display_icon(a, app), TEXT, markup, STAR, grid ? NULL : star_name(a, app), TIP, tip, -1);
    }
    g_hash_table_insert(a->models, apps, store);
    return store;
}

/* Only for owned, temporary sources. Drop the key before freeing the array. */
void
alba_forget_model(Alba *a, GPtrArray **source)
{
    if (*source && a->models) {
        GtkListStore *store = g_hash_table_lookup(a->models, *source);
        if (a->window && store &&
            gtk_tree_view_get_model(GTK_TREE_VIEW(a->list)) == GTK_TREE_MODEL(store))
            gtk_tree_view_set_model(GTK_TREE_VIEW(a->list), NULL);
        g_hash_table_remove(a->models, *source);
    }
    g_clear_pointer(source, g_ptr_array_unref);
}

void
alba_clear_models(Alba *a)
{
    g_clear_pointer(&a->resolved_icons, g_hash_table_unref);
    g_clear_pointer(&a->models, g_hash_table_unref);
    g_clear_pointer(&a->recent_apps, g_ptr_array_unref);
    g_clear_pointer(&a->matches, g_ptr_array_unref);
}

/* An app may be present in All, several categories and the current search.
 * The source order is exactly the store order. Change only its row. */
void
alba_update_models(Alba *a, AlbaApp *app)
{
    if (!a->models)
        return;
    GHashTableIter pages;
    gpointer source, value;
    g_hash_table_iter_init(&pages, a->models);
    while (g_hash_table_iter_next(&pages, &source, &value)) {
        guint pos;
        GtkTreeIter iter;
        if (!g_ptr_array_find(source, app, &pos) ||
            !gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(value), &iter, NULL, pos))
            continue;
        if (a->prefs.grid && source != a->matches && source != a->recent_apps) {
            g_autofree gchar *caption = alba_grid_caption(a, app);
            gtk_list_store_set(value, &iter, TEXT, caption, -1);
        } else {
            gtk_list_store_set(value, &iter, STAR, star_name(a, app), -1);
        }
    }
}
