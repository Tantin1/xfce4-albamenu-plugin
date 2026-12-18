/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Recent files: GTK's shared list (recently-used.xbel), newest first. */
#include "menu-private.h"
#include <string.h>

enum { MAX_FILES = 40 };

/* The desktop can turn recent files off, or keep none (max age 0). */
gboolean
recent_files_enabled(GtkWidget *widget)
{
    gboolean enabled = TRUE;
    gint age = -1;
    g_object_get(gtk_widget_get_settings(widget), "gtk-recent-files-enabled", &enabled,
                 "gtk-recent-files-max-age", &age, NULL);
    return enabled && age != 0;
}

static gint
newest_first(gconstpointer a, gconstpointer b)
{
    time_t x = gtk_recent_info_get_modified(*(GtkRecentInfo *const *)a);
    time_t y = gtk_recent_info_get_modified(*(GtkRecentInfo *const *)b);
    return x < y ? 1 : x > y ? -1 : 0;
}

/* Where the file is, for the second line and the tooltip: its folder,
 * with the home folder shortened to ~, or the location of a remote file. */
static gchar *
location(GtkRecentInfo *info)
{
    if (gtk_recent_info_is_local(info)) {
        g_autofree gchar *path = g_filename_from_uri(gtk_recent_info_get_uri(info), NULL, NULL);
        g_autofree gchar *dir = path ? g_path_get_dirname(path) : NULL;
        if (dir) {
            g_autofree gchar *shown = g_filename_display_name(dir);
            g_autofree gchar *home = g_filename_display_name(g_get_home_dir());
            gsize n = strlen(home);
            if (g_str_has_prefix(shown, home) && (shown[n] == '/' || !shown[n]))
                return g_strconcat("~", shown + n, NULL);
            return g_steal_pointer(&shown);
        }
    }
    return gtk_recent_info_get_uri_display(info);
}

/* Rows like the application list: same columns, so the same view and fixed
 * row height, plus the URI. Files an application marked private, and local
 * files that no longer exist, are left out. Remote files are not checked:
 * that could block the menu. */
GtkListStore *
recent_files_store(Alba *a)
{
    GtkListStore *store = gtk_list_store_new(N_FILE_COLS, G_TYPE_POINTER, G_TYPE_ICON, G_TYPE_STRING,
                                             G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GList *items = gtk_recent_manager_get_items(gtk_recent_manager_get_default());
    g_autoptr(GPtrArray) sorted = g_ptr_array_new_with_free_func((GDestroyNotify)gtk_recent_info_unref);
    for (GList *l = items; l; l = l->next)
        g_ptr_array_add(sorted, l->data);
    g_list_free(items);
    g_ptr_array_sort(sorted, newest_first);
    guint shown = 0;
    for (guint i = 0; i < sorted->len && shown < MAX_FILES; i++) {
        GtkRecentInfo *info = sorted->pdata[i];
        if (gtk_recent_info_get_private_hint(info) ||
            (gtk_recent_info_is_local(info) && !gtk_recent_info_exists(info)))
            continue;
        const gchar *name = gtk_recent_info_get_display_name(info);
        g_autofree gchar *where = location(info);
        g_autoptr(GIcon) icon = gtk_recent_info_get_gicon(info);
        if (!icon)
            icon = g_themed_icon_new("text-x-generic");
        g_autofree gchar *text = a->prefs.descriptions
            ? g_markup_printf_escaped("<b>%s</b>\n<small>%s</small>", name, where)
            : g_markup_escape_text(name, -1);
        g_autofree gchar *tip = g_markup_printf_escaped("%s\n%s", name, where);
        gtk_list_store_insert_with_values(store, NULL, -1, APP, NULL, ICON, icon, TEXT, text,
                                          STAR, NULL, TIP, tip, URI, gtk_recent_info_get_uri(info), -1);
        shown++;
    }
    return store;
}
