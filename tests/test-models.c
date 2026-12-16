/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"

/* GtkListStore needs no display. File icons avoid theme lookups in this test. */
static void
assert_text(GtkListStore *store, gint pos, gint column, const gchar *expected)
{
    GtkTreeIter iter;
    g_autofree gchar *text = NULL;
    g_assert_true(gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(store), &iter, NULL, pos));
    gtk_tree_model_get(GTK_TREE_MODEL(store), &iter, column, &text, -1);
    g_assert_cmpstr(text, ==, expected);
}

static void
row_changed(GtkTreeModel *store, GtkTreePath *path, GtkTreeIter *iter, guint *count)
{
    (*count)++;
}

static void
reuse_and_stars(gconstpointer data)
{
    Alba a = {.fallback = g_themed_icon_new("application-x-executable")};
    a.prefs.grid = GPOINTER_TO_INT(data);
    a.prefs.descriptions = TRUE;
    a.prefs.favorites = g_ptr_array_new();
    g_autoptr(GFile) file = g_file_new_for_path("/tmp/alba-icon.svg");
    g_autoptr(GIcon) icon = g_file_icon_new(file);
    AlbaApp one = {.id = "a.desktop", .name = "A", .description = "", .icon = icon};
    AlbaApp two = {.id = "b.desktop", .name = "B & C", .description = "<b>", .icon = icon};
    g_autoptr(GPtrArray) all = g_ptr_array_new();
    g_autoptr(GPtrArray) cat = g_ptr_array_new();
    g_autoptr(GPtrArray) other = g_ptr_array_new();
    g_ptr_array_add(all, &one);
    g_ptr_array_add(all, &two);
    g_ptr_array_add(cat, &two);
    g_ptr_array_add(other, &one);
    g_assert_null(a.models);
    GtkListStore *first = alba_model_for(&a, all, a.prefs.grid);
    GtkListStore *second = alba_model_for(&a, cat, a.prefs.grid);
    GtkListStore *third = alba_model_for(&a, other, a.prefs.grid);
    guint count = 0;
    g_signal_connect(first, "row-changed", G_CALLBACK(row_changed), &count);
    g_signal_connect(second, "row-changed", G_CALLBACK(row_changed), &count);
    g_signal_connect(third, "row-changed", G_CALLBACK(row_changed), &count);
    for (guint i = 0; i < 100; i++) {
        g_assert_true(alba_model_for(&a, all, a.prefs.grid) == first);
        g_assert_true(alba_model_for(&a, cat, a.prefs.grid) == second);
    }
    g_assert_cmpuint(count, ==, 0);
    g_assert_cmpuint(g_hash_table_size(a.models), ==, 3);
    a.matches = g_ptr_array_new();
    g_ptr_array_add(a.matches, &two);
    GtkListStore *search = alba_model_for(&a, a.matches, FALSE);
    assert_text(search, 0, TEXT, "<b>B &amp; C</b>\n<small>&lt;b&gt;</small>");
    g_ptr_array_add(a.prefs.favorites, two.id);
    alba_update_models(&a, &two);
    g_assert_cmpuint(count, ==, 2);
    assert_text(search, 0, STAR, "starred-symbolic");
    assert_text(first, 1, a.prefs.grid ? TEXT : STAR, a.prefs.grid ? "★ B & C" : "starred-symbolic");
    assert_text(second, 0, a.prefs.grid ? TEXT : STAR, a.prefs.grid ? "★ B & C" : "starred-symbolic");
    g_ptr_array_set_size(a.prefs.favorites, 0);
    alba_update_models(&a, &two);
    assert_text(first, 1, a.prefs.grid ? TEXT : STAR, a.prefs.grid ? "B & C" : "non-starred-symbolic");
    g_assert_cmpuint(count, ==, 4);
    alba_clear_models(&a);
    alba_settings_clear(&a.prefs);
    g_object_unref(a.fallback);
}

static void
invalidation(void)
{
    Alba a = {0};
    g_autoptr(GPtrArray) cat = g_ptr_array_new();
    GtkListStore *stable = alba_model_for(&a, cat, FALSE);
    g_object_add_weak_pointer(G_OBJECT(stable), (gpointer *)&stable);
    for (guint i = 0; i < 100; i++) {
        a.matches = g_ptr_array_new();
        a.recent_apps = g_ptr_array_new();
        GtkListStore *search = alba_model_for(&a, a.matches, FALSE);
        GtkListStore *recent = alba_model_for(&a, a.recent_apps, FALSE);
        g_object_add_weak_pointer(G_OBJECT(search), (gpointer *)&search);
        g_object_add_weak_pointer(G_OBJECT(recent), (gpointer *)&recent);
        alba_forget_model(&a, &a.recent_apps);
        g_assert_null(recent);
        g_assert_nonnull(search);
        alba_forget_model(&a, &a.matches);
        g_assert_null(search);
        g_assert_cmpuint(g_hash_table_size(a.models), ==, 1);
        g_assert_true(alba_model_for(&a, cat, FALSE) == stable);
    }
    alba_clear_models(&a);
    g_assert_null(stable);
    g_assert_null(a.models);
    alba_clear_models(&a);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_data_func("/models/grid", GINT_TO_POINTER(TRUE), reuse_and_stars);
    g_test_add_data_func("/models/list", GINT_TO_POINTER(FALSE), reuse_and_stars);
    g_test_add_func("/models/invalidation", invalidation);
    return g_test_run();
}
