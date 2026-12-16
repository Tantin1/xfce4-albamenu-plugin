/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "catalog.h"
#include <string.h>

static void
app_free(gpointer data)
{
    AlbaApp *a = data;
    g_free(a->id);
    g_free(a->name);
    g_free(a->path);
    g_free(a->description);
    g_free(a->sort_key);
    g_free(a->index.name);
    g_free(a->index.aliases);
    g_free(a->index.details);
    g_clear_object(&a->icon);
    g_free(a);
}

static void
category_free(gpointer data)
{
    AlbaCategory *cat = data;
    g_free(cat->name);
    g_free(cat->icon);
    g_ptr_array_unref(cat->apps);
    g_free(cat);
}

void
alba_catalog_free(AlbaCatalog *c)
{
    if (!c)
        return;
    /* Garcon can share cached items between different generations. Disconnect
     * only this generation's signals, before releasing the menu tree. */
    g_clear_object(&c->watch);
    g_clear_object(&c->root);
    g_hash_table_unref(c->by_id);
    g_ptr_array_unref(c->categories);
    g_ptr_array_unref(c->apps);
    g_free(c);
}

static void
invalidate(GObject *source, GObject *watch)
{
    AlbaCatalog *c = g_object_get_data(watch, "catalog");
    if (c->changed)
        c->changed(c->owner);
}

static void
directory_changed(GarconMenu *menu, GarconMenuDirectory *old,
                  GarconMenuDirectory *current, GObject *watch)
{
    invalidate(G_OBJECT(menu), watch);
}

gint
alba_alphabetical(gconstpointer lhs, gconstpointer rhs)
{
    const AlbaApp *a = *(AlbaApp *const *)lhs;
    const AlbaApp *b = *(AlbaApp *const *)rhs;
    gint diff = strcmp(a->sort_key, b->sort_key);
    return diff ? diff : strcmp(a->id, b->id);
}

static gint
ranked(gconstpointer lhs, gconstpointer rhs)
{
    const AlbaApp *a = *(AlbaApp *const *)lhs;
    const AlbaApp *b = *(AlbaApp *const *)rhs;
    return a->score == b->score ? alba_alphabetical(lhs, rhs) : b->score - a->score;
}

static GIcon *
app_icon(const gchar *source)
{
    if (source && g_path_is_absolute(source)) {
        g_autoptr(GFile) file = g_file_new_for_path(source);
        return g_file_icon_new(file);
    }
    g_autofree gchar *name = g_strdup(source && *source ? source : "application-x-executable");
    gchar *ext = strrchr(name, '.');
    if (ext && (g_str_equal(ext, ".png") || g_str_equal(ext, ".svg") || g_str_equal(ext, ".xpm")))
        *ext = '\0';
    /* Look up the application's own name through the full theme hierarchy
     * before falling back. A second name here can mask hicolor icons. */
    return g_themed_icon_new(name);
}

static AlbaApp *
add_item(AlbaCatalog *c, GarconMenuItem *item)
{
    const gchar *id = garcon_menu_item_get_desktop_id(item);
    const gchar *name = garcon_menu_item_get_name(item);
    if (!id || !*id || !name || !*name)
        return NULL;
    AlbaApp *a = g_hash_table_lookup(c->by_id, id);
    if (a)
        return a;

    g_autoptr(GFile) file = garcon_menu_item_get_file(item);
    if (!file || !g_file_is_native(file))
        return NULL;
    const gchar *generic = garcon_menu_item_get_generic_name(item);
    const gchar *comment = garcon_menu_item_get_comment(item);
    a = g_new0(AlbaApp, 1);
    a->id = g_strdup(id);
    a->name = g_strdup(name);
    a->path = g_file_get_path(file);
    a->description = g_strdup(comment && *comment ? comment : (generic ? generic : ""));
    a->icon = app_icon(garcon_menu_item_get_icon_name(item));
    a->sort_key = g_utf8_collate_key_for_filename(a->name, -1);
    a->index.name = alba_normalize(name);
    a->index.details = alba_normalize(comment);

    /* Index the executable name, never the argument string. GIO handles Exec
     * field codes and quoting at launch time. */
    g_autoptr(GString) aliases = g_string_new(generic);
    g_string_append_printf(aliases, " %s", id);
    if (g_str_has_suffix(aliases->str, ".desktop"))
        g_string_truncate(aliases, aliases->len - strlen(".desktop"));
    const gchar *command = garcon_menu_item_get_command(item);
    g_auto(GStrv) argv = NULL;
    if (command && g_shell_parse_argv(command, NULL, &argv, NULL)) {
        g_autofree gchar *binary = g_path_get_basename(argv[0]);
        g_string_append_printf(aliases, " %s", binary);
    }
    for (GList *kw = garcon_menu_item_get_keywords(item); kw; kw = kw->next)
        g_string_append_printf(aliases, " %s", (gchar *)kw->data);
    a->index.aliases = alba_normalize(aliases->str);
    g_hash_table_insert(c->by_id, a->id, a);
    g_ptr_array_add(c->apps, a);
    g_signal_connect_object(item, "changed", G_CALLBACK(invalidate), c->watch, 0);
    return a;
}

static void
walk(AlbaCatalog *c, GarconMenu *menu, AlbaCategory *group, guint depth)
{
    if (depth > 64)
        return;
    g_signal_connect_object(menu, "directory-changed", G_CALLBACK(directory_changed), c->watch, 0);
    g_autoptr(GList) elements = garcon_menu_get_elements(menu);
    for (GList *p = elements; p; p = p->next) {
        GarconMenuElement *el = p->data;
        if (!garcon_menu_element_get_visible(el))
            continue;
        if (GARCON_IS_MENU_ITEM(el)) {
            AlbaApp *a = add_item(c, GARCON_MENU_ITEM(el));
            if (a && group && !g_ptr_array_find(group->apps, a, NULL))
                g_ptr_array_add(group->apps, a);
        } else if (GARCON_IS_MENU(el)) {
            if (group) {
                walk(c, GARCON_MENU(el), group, depth + 1);
                continue;
            }
            AlbaCategory *cat = g_new0(AlbaCategory, 1);
            cat->name = g_strdup(garcon_menu_element_get_name(el));
            cat->icon = g_strdup(garcon_menu_element_get_icon_name(el));
            cat->apps = g_ptr_array_new();
            walk(c, GARCON_MENU(el), cat, depth + 1);
            if (cat->name && cat->apps->len) {
                g_ptr_array_sort(cat->apps, alba_alphabetical);
                g_ptr_array_add(c->categories, cat);
            } else {
                category_free(cat);
            }
        }
    }
}

AlbaCatalog *
alba_catalog_load(const gchar *menu_file, void (*changed)(gpointer),
                  gpointer owner, GError **error)
{
    GarconMenu *root = menu_file ? garcon_menu_new_for_path(menu_file) : garcon_menu_new_applications();
    if (!root) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "xfce-applications.menu");
        return NULL;
    }
    if (!garcon_menu_load(root, NULL, error)) {
        g_object_unref(root);
        return NULL;
    }
    AlbaCatalog *c = g_new0(AlbaCatalog, 1);
    c->apps = g_ptr_array_new_with_free_func(app_free);
    c->categories = g_ptr_array_new_with_free_func(category_free);
    c->by_id = g_hash_table_new(g_str_hash, g_str_equal);
    c->root = root;
    c->watch = g_object_new(G_TYPE_OBJECT, NULL);
    c->changed = changed;
    c->owner = owner;
    g_object_set_data(c->watch, "catalog", c);
    g_signal_connect_object(root, "reload-required", G_CALLBACK(invalidate), c->watch, 0);
    walk(c, root, NULL, 0);
    g_ptr_array_sort(c->apps, alba_alphabetical);
    return c;
}

GPtrArray *
alba_search(AlbaCatalog *c, const AlbaQuery *query)
{
    GPtrArray *matches = g_ptr_array_new();
    for (guint i = 0; i < c->apps->len; i++) {
        AlbaApp *a = g_ptr_array_index(c->apps, i);
        a->score = alba_score(&a->index, query);
        if (a->score >= 0)
            g_ptr_array_add(matches, a);
    }
    g_ptr_array_sort(matches, ranked);
    return matches;
}
