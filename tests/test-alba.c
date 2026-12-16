/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "catalog.h"
#include "options.h"
#include <glib/gstdio.h>

static void
normalize(void)
{
    g_autofree gchar *s = alba_normalize("  ÉDItor\tde_imágenes...  ");
    g_assert_cmpstr(s, ==, "editor de imagenes");
    g_autofree gchar *wide = alba_normalize("メモ  Привет  ＴＥＳＴ");
    g_assert_cmpstr(wide, ==, "メモ привет test");
    g_autofree gchar *invalid = alba_normalize("\xff");
    g_assert_true(g_utf8_validate(invalid, -1, NULL));
}

static void
rank(void)
{
    g_autoptr(AlbaQuery) q = alba_query_new("EDItor");
    AlbaIndex i[] = {
        {"editor", "", ""}, {"editor de texto", "", ""},
        {"mi editor", "", ""}, {"mieditor", "", ""},
        {"mousepad", "editor", ""}, {"ejemplo", "", "editor"}
    };
    for (guint j = 1; j < G_N_ELEMENTS(i); j++)
        g_assert_cmpint(alba_score(&i[j-1], q), >, alba_score(&i[j], q));
    g_autoptr(AlbaQuery) q2 = alba_query_new("texto EDÍ");
    g_assert_cmpint(alba_score(&i[1], q2), >, 0);
    g_assert_cmpint(alba_score(&i[0], q2), ==, -1);
    g_autoptr(AlbaQuery) q3 = alba_query_new("   ");
    g_assert_cmpint(alba_score(&i[1], q3), ==, 0);
}

static void
recent(void)
{
    g_autoptr(GPtrArray) ids = g_ptr_array_new_with_free_func(g_free);
    alba_remember(ids, "one", 2);
    alba_remember(ids, "two", 2);
    alba_remember(ids, "one", 2);
    g_assert_cmpuint(ids->len, ==, 2);
    g_assert_cmpint(alba_position(ids, "one"), ==, 0);
    alba_remember(ids, "three", 2);
    g_assert_cmpint(alba_position(ids, "two"), ==, -1);
    g_assert_cmpint(alba_position(ids, "one"), ==, 1);
    alba_remember(ids, "four", 0);
    g_assert_cmpuint(ids->len, ==, 0);
}

static void
profile(void)
{
    Preferences p = { .placement = alba_traditional }, imported = {0};
    p.panel.icon = g_strdup("/tmp/ícono de prueba.svg");
    p.panel.label = g_strdup("Menú & más");
    p.favorites = g_ptr_array_new();
    p.recent = g_ptr_array_new();
    g_ptr_array_add(p.favorites, "private.desktop");
    g_ptr_array_add(p.recent, "private.desktop");
    for (guint i = 0; i < N_OPTIONS; i++) {
        const Option *o = &alba_options[i];
        g_assert_nonnull(o->key);
        g_assert_cmpint(o->initial, >=, o->min);
        g_assert_cmpint(o->initial, <=, o->max);
        for (guint j = 0; j < i; j++) {
            g_assert_cmpstr(o->key, !=, alba_options[j].key);
            g_assert_cmpuint(o->offset, !=, alba_options[j].offset);
        }
        *alba_value(&p, i) = o->max;
    }
    g_autoptr(GKeyFile) file = alba_profile_export(&p);
    g_autofree gchar *data = g_key_file_to_data(file, NULL, NULL);
    g_assert_null(strstr(data, "private.desktop"));
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_cmpstr(imported.panel.label, ==, p.panel.label);
    g_assert_cmpstr(imported.panel.icon, ==, p.panel.icon);
    for (guint i = 0; i < N_OPTIONS; i++)
        g_assert_cmpint(*alba_value(&imported, i), ==, alba_options[i].max);
    alba_settings_clear(&imported);
    imported.width = 680;
    g_key_file_set_integer(file, "Alba", "button-gap", 33);
    g_assert_false(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.width, ==, 680);
    g_assert_null(imported.panel.icon);
    g_key_file_set_integer(file, "Alba", "button-gap", 0);
    g_key_file_set_value(file, "Alba", "grid", "invalid");
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_set_boolean(file, "Alba", "grid", FALSE);
    g_key_file_remove_key(file, "Alba", "remember", NULL);
    g_assert_false(alba_profile_import(file, &imported));
    alba_settings_clear(&p);
}

static const gchar split[] =
    "user=top-center,session=top-right,avatar=top-left,settings=search-left,"
    "home-folder=search-left,preferences=search-right,lock=search-right";

static void
placement(void)
{
    Placement layout = alba_traditional;
    g_assert_true(alba_placement_decode(split, &layout));
    g_assert_cmpint(layout.place[PART_USER], ==, TOP_CENTER);
    g_assert_cmpint(layout.order[3], ==, PART_SETTINGS);
    const gchar *bad[] = { NULL, "", "user=top-center",
        "user,user=top-left,lock=search-left,session=bottom-left,avatar=top-left,"
        "home-folder=search-right,settings=top-right" };
    for (guint i = 0; i < G_N_ELEMENTS(bad); i++)
        g_assert_false(alba_placement_decode(bad[i], &layout));
    const gchar *first[] = { "user=unknown", "avatar=top-center", "other=top-left", ",user=top-left" };
    for (guint i = 0; i < G_N_ELEMENTS(first); i++) {
        g_autofree gchar *s = g_strconcat(first[i], strchr(split, ','), NULL);
        g_assert_false(alba_placement_decode(s, &layout));
    }
    g_autofree gchar *encoded = alba_placement_encode(&layout);
    g_assert_cmpstr(encoded, ==, split);
}

static void
order(void)
{
    Preferences p = { .placement = alba_traditional };
    for (gint i = 0; i < N_PARTS; i++)
        p.visible[i] = TRUE;
    g_assert_cmpint(alba_neighbor(&p, 1, 1), ==, -1);
    g_assert_cmpint(alba_neighbor(&p, 2, 1), ==, 3);
    p.visible[PART_SETTINGS] = FALSE;
    p.placement.place[PART_LOCK] = TOP_CENTER;
    g_assert_cmpint(alba_neighbor(&p, 2, 1), ==, 5);
    g_assert_cmpint(alba_neighbor(&p, 5, -1), ==, 2);
    g_assert_cmpint(alba_neighbor(&p, 3, -1), ==, -1);
    g_assert_cmpint(alba_neighbor(&p, 5, 1), ==, -1);
}

static void
component_profiles(void)
{
    Preferences p = {0}, imported = {0};
    for (guint i = 0; i < N_OPTIONS; i++)
        *alba_value(&p, i) = alba_options[i].initial;
    p.panel.icon = ALBA_PANEL_ICON;
    p.panel.label = "";
    p.bottom = TRUE;
    p.visible[PART_USER] = p.visible[PART_PREFERENCES] = FALSE;
    g_assert_true(alba_placement_decode(split, &p.placement));
    g_autoptr(GKeyFile) file = alba_profile_export(&p);
    g_assert_true(alba_profile_import(file, &imported));
    g_autofree gchar *s = alba_placement_encode(&imported.placement);
    g_assert_cmpstr(s, ==, split);
    g_assert_false(imported.visible[PART_PREFERENCES]);
    g_assert_false(imported.visible[PART_USER]);
    alba_settings_clear(&imported);

    g_assert_cmpint(alba_options[RENDER_PROFILE].initial, ==, ALBA_LIGHTWEIGHT);
    g_assert_cmpint(g_key_file_get_integer(file, "Alba", "render-profile", NULL), ==, ALBA_LIGHTWEIGHT);
    g_key_file_set_integer(file, "Alba", "render-profile", 2);
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_set_value(file, "Alba", "render-profile", "invalid");
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_remove_key(file, "Alba", "render-profile", NULL);
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.render_profile, ==, ALBA_CUSTOMIZABLE);
    alba_settings_clear(&imported);

    g_key_file_set_string(file, "Alba", "components", "avatar=top-center");
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_remove_key(file, "Alba", "components", NULL);
    g_assert_false(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.placement.place[PART_AVATAR], ==, TOP_LEFT);
    g_key_file_remove_key(file, "Alba", "show-preferences", NULL);
    g_key_file_set_integer(file, "Alba", "version", 1);
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_true(imported.bottom);
    g_assert_cmpint(imported.render_profile, ==, ALBA_CUSTOMIZABLE);
    g_assert_true(imported.visible[PART_PREFERENCES]);
    g_assert_false(imported.visible[PART_USER]);
    g_assert_cmpint(imported.placement.place[PART_AVATAR], ==, BOTTOM_LEFT);
    g_assert_cmpint(imported.placement.place[PART_PREFERENCES], ==, SEARCH_RIGHT);
    alba_settings_clear(&imported);
    g_key_file_set_integer(file, "Alba", "version", 3);
    g_assert_false(alba_profile_import(file, &imported));
}

static void
catalog(void)
{
    g_autoptr(GError) err = NULL;
    g_autofree gchar *dir = g_dir_make_tmp("alba-XXXXXX", &err);
    g_assert_no_error(err);
    g_autofree gchar *path = g_build_filename(dir, "alba.menu", NULL);
    g_autofree gchar *xml = g_markup_printf_escaped(
        "<Menu><Name>Test</Name><AppDir>%s</AppDir>"
        "<Menu><Name>Uno</Name><Include><All/></Include></Menu>"
        "<Menu><Name>Dos</Name><Menu><Name>Sub</Name>"
        "<Include><Category>Utility</Category></Include></Menu></Menu></Menu>", dir);
    g_assert_true(g_file_set_contents(path, xml, -1, &err));
    const gchar *flags[] = {"", "OnlyShowIn=XFCE;", "NoDisplay=true", "Hidden=true",
                             "NotShowIn=XFCE;", "OnlyShowIn=KDE;", "TryExec=/__not_alba__"};
    for (guint i = 0; i < G_N_ELEMENTS(flags); i++) {
        g_autofree gchar *desktop = g_strdup_printf("%s/app%u.desktop", dir, i);
        g_autofree gchar *data = g_strdup_printf(
            "[Desktop Entry]\nType=Application\nName=Álbum %u\nExec=/bin/true %%U\n"
            "Categories=Utility;\nKeywords=Foto;Dibujo;\n%s\n", i, flags[i]);
        g_assert_true(g_file_set_contents(desktop, data, -1, &err));
    }
    g_autoptr(AlbaCatalog) c = alba_catalog_load(path, NULL, NULL, &err);
    g_assert_no_error(err);
    g_assert_nonnull(c);
    g_assert_cmpuint(c->apps->len, ==, 2);
    g_assert_cmpuint(c->categories->len, ==, 2);
    g_assert_cmpuint(((AlbaCategory *)c->categories->pdata[1])->apps->len, ==, 2);
    g_autoptr(AlbaQuery) q = alba_query_new("album dibujo 1");
    g_autoptr(GPtrArray) results = alba_search(c, q);
    g_assert_cmpuint(results->len, ==, 1);
    g_assert_cmpstr(((AlbaApp *)results->pdata[0])->id, ==, "app1.desktop");
    for (guint i = 0; i < G_N_ELEMENTS(flags); i++) {
        g_autofree gchar *desktop = g_strdup_printf("%s/app%u.desktop", dir, i);
        g_remove(desktop);
    }
    g_remove(path);
    g_rmdir(dir);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    garcon_set_environment(GARCON_ENVIRONMENT_XFCE);
    g_test_add_func("/alba/normalization", normalize);
    g_test_add_func("/alba/ranking", rank);
    g_test_add_func("/alba/history", recent);
    g_test_add_func("/alba/garcon", catalog);
    g_test_add_func("/alba/profile", profile);
    g_test_add_func("/alba/components/placement", placement);
    g_test_add_func("/alba/components/order", order);
    g_test_add_func("/alba/components/profiles", component_profiles);
    return g_test_run();
}
