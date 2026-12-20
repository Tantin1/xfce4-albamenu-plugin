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
/* Parts added in profile versions 3 and 4, in their traditional place. */
#define TAIL ",documents=column,pictures=column,music=column,videos=column,downloads=column," \
             "computer=column,run=column,recent-apps=column,recent-files=column"
static const gchar split_full[] =
    "user=top-center,session=top-right,avatar=top-left,settings=search-left,"
    "home-folder=search-left,preferences=search-right,lock=search-right" TAIL;

static void
placement(void)
{
    Placement layout = alba_traditional;
    g_assert_true(alba_placement_decode(split, &layout));
    g_assert_cmpint(layout.place[PART_USER], ==, TOP_CENTER);
    g_assert_cmpint(layout.order[3], ==, PART_SETTINGS);
    const gchar *bad[] = { NULL, "", "user", "user=", "=top-left", "user=top-left,",
        "user=top-left,user=top-right", "user=top-center,other=top-left",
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
    g_assert_cmpstr(encoded, ==, split_full);
    g_assert_true(alba_placement_decode(split_full, &layout));
    g_autofree gchar *again = alba_placement_encode(&layout);
    g_assert_cmpstr(again, ==, split_full);
}

/* The text as saved before a part existed. */
static gchar *
without(const gchar *text, const gchar *part)
{
    g_auto(GStrv) fields = g_strsplit(text, ",", -1);
    g_autoptr(GPtrArray) kept = g_ptr_array_new();
    for (gchar **f = fields; *f; f++)
        if (!g_str_has_prefix(*f, part) || (*f)[strlen(part)] != '=')
            g_ptr_array_add(kept, *f);
    g_ptr_array_add(kept, NULL);
    gchar *shorter = g_strjoinv(",", (gchar **)kept->pdata);
    g_assert_cmpstr(shorter, !=, text);
    return shorter;
}

static void
assert_without(const gchar *text, const gchar *part, const gchar *expected)
{
    g_autofree gchar *shorter = without(text, part);
    Placement layout;
    g_assert_true(alba_placement_decode(shorter, &layout));
    g_autofree gchar *encoded = alba_placement_encode(&layout);
    g_assert_cmpstr(encoded, ==, expected);
}

/* Same places, and the same order within each place. */
static void
assert_same_layout(const Placement *a, const Placement *b)
{
    for (gint place = 0; place < N_PLACES; place++) {
        gint i = 0, j = 0;
        for (;;) {
            while (i < N_PARTS && a->place[a->order[i]] != place)
                i++;
            while (j < N_PARTS && b->place[b->order[j]] != place)
                j++;
            if (i == N_PARTS || j == N_PARTS)
                break;
            g_assert_cmpint(a->order[i++], ==, b->order[j++]);
        }
        g_assert_true(i == N_PARTS && j == N_PARTS);
    }
}

static void
missing_parts(void)
{
    /* With the traditional layout every part returns to its slot in its place. */
    g_autofree gchar *traditional = alba_placement_encode(&alba_traditional);
    for (gint id = 0; id < N_PARTS; id++) {
        g_autofree gchar *shorter = without(traditional, alba_part_names[id]);
        Placement layout;
        g_assert_true(alba_placement_decode(shorter, &layout));
        assert_same_layout(&layout, &alba_traditional);
    }
    /* Next to a neighbor that stayed in its traditional place. */
    assert_without("avatar=top-left,user=bottom-left,home-folder=bottom-right,settings=bottom-right,"
                   "session=bottom-right,preferences=search-right,lock=search-left",
                   "user",
                   "avatar=top-left,home-folder=bottom-right,settings=bottom-right,session=bottom-right,"
                   "preferences=search-right,lock=search-left,user=bottom-left" TAIL);
    assert_without("avatar=top-left,user=bottom-left,home-folder=top-right,settings=bottom-right,"
                   "lock=bottom-right,session=bottom-right,preferences=search-right",
                   "settings",
                   "avatar=top-left,user=bottom-left,home-folder=top-right,settings=bottom-right,"
                   "lock=bottom-right,session=bottom-right,preferences=search-right" TAIL);
    /* No neighbor left in its place: last. */
    assert_without(split, "lock", "user=top-center,session=top-right,avatar=top-left,"
                   "settings=search-left,home-folder=search-left,preferences=search-right,lock=bottom-right" TAIL);
    /* New parts keep their slot, and missing ones join their neighbors. */
    assert_without(split_full, "music", split_full);
    assert_without("run=top-left,documents=column,pictures=column,videos=column", "videos",
                   "run=top-left,documents=column,pictures=column,music=column,videos=column,"
                   "downloads=column,computer=column,recent-apps=column,recent-files=column,"
                   "avatar=bottom-left,user=bottom-left,home-folder=bottom-right,settings=bottom-right,"
                   "lock=bottom-right,session=bottom-right,preferences=search-right");
    Placement layout;
    g_assert_true(alba_placement_decode("user=top-center", &layout));
    g_assert_cmpint(layout.place[PART_USER], ==, TOP_CENTER);
    g_assert_cmpint(layout.place[PART_AVATAR], ==, BOTTOM_LEFT);
    g_assert_cmpint(layout.place[PART_PREFERENCES], ==, SEARCH_RIGHT);
    gboolean listed[N_PARTS] = { FALSE };
    for (gint i = 0; i < N_PARTS; i++) {
        g_assert_false(listed[layout.order[i]]);
        listed[layout.order[i]] = TRUE;
    }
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
    g_assert_cmpstr(s, ==, split_full);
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
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.placement.place[PART_AVATAR], ==, TOP_CENTER);
    g_assert_cmpint(imported.placement.place[PART_LOCK], ==, BOTTOM_RIGHT);
    alba_settings_clear(&imported);
    g_key_file_set_string(file, "Alba", "components", "avatar=top-center,avatar=top-left");
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_remove_key(file, "Alba", "components", NULL);
    g_assert_false(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.placement.place[PART_AVATAR], ==, TOP_CENTER); /* untouched */
    /* A key from version 2 is required in version 2 profiles. */
    g_key_file_set_string(file, "Alba", "components", split);
    g_key_file_remove_key(file, "Alba", "show-preferences", NULL);
    g_assert_false(alba_profile_import(file, &imported));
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
    /* Version 2: without the parts added in 3, which stay hidden in the column. */
    g_key_file_set_integer(file, "Alba", "version", 2);
    g_key_file_set_string(file, "Alba", "components", split);
    g_key_file_set_boolean(file, "Alba", "show-preferences", TRUE);
    for (gint id = PART_DOCUMENTS; id < N_PARTS; id++)
        g_key_file_remove_key(file, "Alba", alba_options[FIRST_PART + id].key + 1, NULL);
    g_assert_true(alba_profile_import(file, &imported));
    for (gint id = PART_DOCUMENTS; id < N_PARTS; id++) {
        g_assert_false(imported.visible[id]);
        g_assert_cmpint(imported.placement.place[id], ==, COLUMN);
    }
    g_assert_cmpint(imported.placement.place[PART_SESSION], ==, TOP_RIGHT);
    alba_settings_clear(&imported);
    g_key_file_set_integer(file, "Alba", "version", 3);
    g_assert_false(alba_profile_import(file, &imported));
    /* Version 3: with its parts, without the options of version 4. */
    for (gint id = PART_DOCUMENTS; id <= PART_RUN; id++)
        g_key_file_set_boolean(file, "Alba", alba_options[FIRST_PART + id].key + 1, TRUE);
    const OptionId newer[] = { FAVORITES_LIST, HOME_RECENT, SWITCH_BOTTOM,
                               FIRST_PART + PART_RECENT_APPS, FIRST_PART + PART_RECENT_FILES };
    for (guint i = 0; i < G_N_ELEMENTS(newer); i++) {
        g_assert_cmpint(alba_options[newer[i]].since, ==, 4);
        g_key_file_set_boolean(file, "Alba", alba_options[newer[i]].key + 1, !alba_options[newer[i]].initial);
    }
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_cmpint(imported.home_recent, !=, alba_options[HOME_RECENT].initial); /* present: read */
    alba_settings_clear(&imported);
    for (guint i = 0; i < G_N_ELEMENTS(newer); i++)
        g_key_file_remove_key(file, "Alba", alba_options[newer[i]].key + 1, NULL);
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_true(imported.visible[PART_RUN]);
    g_assert_true(imported.home_recent);
    g_assert_false(imported.favorites_list);
    g_assert_false(imported.switch_bottom);
    g_assert_false(imported.visible[PART_RECENT_APPS]);
    g_assert_false(imported.visible[PART_RECENT_FILES]);
    g_assert_cmpint(imported.placement.place[PART_RECENT_FILES], ==, COLUMN);
    alba_settings_clear(&imported);
    g_key_file_set_integer(file, "Alba", "version", 4);
    g_assert_false(alba_profile_import(file, &imported));
    /* Version 4: with its options, without the titles option of version 5. */
    for (guint i = 0; i < G_N_ELEMENTS(newer); i++)
        g_key_file_set_boolean(file, "Alba", alba_options[newer[i]].key + 1, alba_options[newer[i]].initial);
    g_key_file_set_boolean(file, "Alba", "home-titles", FALSE);
    g_assert_cmpint(alba_options[HOME_TITLES].since, ==, 5);
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_false(imported.home_titles);
    alba_settings_clear(&imported);
    g_key_file_remove_key(file, "Alba", "home-titles", NULL);
    g_assert_true(alba_profile_import(file, &imported));
    g_assert_true(imported.home_titles);
    alba_settings_clear(&imported);
    g_key_file_set_integer(file, "Alba", "version", 5);
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_set_integer(file, "Alba", "version", ALBA_PROFILE_VERSION + 1);
    g_assert_false(alba_profile_import(file, &imported));
    g_key_file_set_integer(file, "Alba", "version", 0);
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
    g_test_add_func("/alba/components/missing", missing_parts);
    g_test_add_func("/alba/components/order", order);
    g_test_add_func("/alba/components/profiles", component_profiles);
    return g_test_run();
}
