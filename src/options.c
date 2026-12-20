/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"
#include <string.h>

/* One set of keys, defaults and bounds for Xfconf, controls and profiles.
 * gboolean is a gint. Strings and the two private ID lists stay separate. */
#define NUMBER(key, field, initial, min, max) \
    { "/" key, G_STRUCT_OFFSET(Preferences, field), initial, min, max, FALSE, 1 }
#define FLAG(key, field, initial) \
    { "/" key, G_STRUCT_OFFSET(Preferences, field), initial, 0, 1, TRUE, 1 }
#define FLAG_SINCE(version, key, field, initial) \
    { "/" key, G_STRUCT_OFFSET(Preferences, field), initial, 0, 1, TRUE, version }

const Option alba_options[N_OPTIONS] = {
    [WIDTH]          = NUMBER("width", width, 680, 460, 1100),
    [HEIGHT]         = NUMBER("height", height, 570, 360, 900),
    [TILE_SIZE]      = NUMBER("tile-size", tile_size, 40, 24, 64),
    [START]          = NUMBER("start", start, HOME, HOME, RECENT),
    [DESCRIPTIONS]   = FLAG("descriptions", descriptions, TRUE),
    [REMEMBER]       = FLAG("remember", remember, TRUE),
    [COMPACT]        = FLAG("compact", compact, FALSE),
    [APP_SIZE]       = NUMBER("app-size", app_size, 2, 0, 3),
    [CATEGORY_SIZE]  = NUMBER("category-size", category_size, 18, 12, 32),
    [SPACING]        = NUMBER("spacing", spacing, 4, 0, 12),
    [SIDE]           = NUMBER("side", side, SIDE_LEFT, SIDE_LEFT, SIDE_HIDDEN),
    [RECENT_LIMIT]   = NUMBER("recent-limit", recent_limit, 12, 1, 50),
    [GRID]           = FLAG("grid", grid, FALSE),
    [BOTTOM]         = FLAG("search-bottom", bottom, FALSE),
    [CATEGORY_ICONS] = FLAG("category-icons", category_icons, TRUE),
    [SHOW_COUNT]     = FLAG("show-count", show_count, TRUE),
    [ALPHABETICAL]   = FLAG("alphabetical", alphabetical, FALSE),
    [MODE]           = NUMBER("button-mode", panel.mode, ALBA_ICON, ALBA_ICON, ALBA_BOTH),
    [AUTOMATIC]      = FLAG("button-auto", panel.automatic, TRUE),
    [SIZE]           = NUMBER("button-size", panel.size, 24, 8, 128),
    [PADDING]        = NUMBER("button-padding", panel.padding, 0, 0, 48),
    [GAP]            = NUMBER("button-gap", panel.gap, 6, 0, 32),
    [RENDER_PROFILE] = NUMBER("render-profile", render_profile, ALBA_LIGHTWEIGHT,
                              ALBA_LIGHTWEIGHT, ALBA_CUSTOMIZABLE),
    [FAVORITES_LIST] = FLAG_SINCE(4, "favorites-list", favorites_list, FALSE),
    [HOME_RECENT]    = FLAG_SINCE(4, "home-recent", home_recent, TRUE),
    [SWITCH_BOTTOM]  = FLAG_SINCE(4, "switch-bottom", switch_bottom, FALSE),
    [HOME_TITLES]    = FLAG_SINCE(5, "home-titles", home_titles, TRUE),
    [FIRST_PART + PART_AVATAR]      = FLAG("show-avatar", visible[PART_AVATAR], TRUE),
    [FIRST_PART + PART_USER]        = FLAG("show-name", visible[PART_USER], TRUE),
    [FIRST_PART + PART_FOLDER]      = FLAG("show-folder", visible[PART_FOLDER], TRUE),
    [FIRST_PART + PART_SETTINGS]    = FLAG("show-settings", visible[PART_SETTINGS], TRUE),
    [FIRST_PART + PART_LOCK]        = FLAG("show-lock", visible[PART_LOCK], TRUE),
    [FIRST_PART + PART_SESSION]     = FLAG("show-session", visible[PART_SESSION], TRUE),
    [FIRST_PART + PART_PREFERENCES] = FLAG_SINCE(2, "show-preferences", visible[PART_PREFERENCES], TRUE),
    /* Hidden until chosen: existing menus look the same. */
    [FIRST_PART + PART_DOCUMENTS]   = FLAG_SINCE(3, "show-documents", visible[PART_DOCUMENTS], FALSE),
    [FIRST_PART + PART_PICTURES]    = FLAG_SINCE(3, "show-pictures", visible[PART_PICTURES], FALSE),
    [FIRST_PART + PART_MUSIC]       = FLAG_SINCE(3, "show-music", visible[PART_MUSIC], FALSE),
    [FIRST_PART + PART_VIDEOS]      = FLAG_SINCE(3, "show-videos", visible[PART_VIDEOS], FALSE),
    [FIRST_PART + PART_DOWNLOADS]   = FLAG_SINCE(3, "show-downloads", visible[PART_DOWNLOADS], FALSE),
    [FIRST_PART + PART_COMPUTER]    = FLAG_SINCE(3, "show-computer", visible[PART_COMPUTER], FALSE),
    [FIRST_PART + PART_RUN]         = FLAG_SINCE(3, "show-run", visible[PART_RUN], FALSE),
    [FIRST_PART + PART_RECENT_APPS] = FLAG_SINCE(4, "show-recent-apps", visible[PART_RECENT_APPS], FALSE),
    [FIRST_PART + PART_RECENT_FILES] = FLAG_SINCE(4, "show-recent-files", visible[PART_RECENT_FILES], FALSE)
};

/* Stable tokens double as CSS names after the "alba-" prefix. */
const gchar *const alba_part_names[N_PARTS] = {
    "avatar", "user", "home-folder", "settings", "lock", "session", "preferences",
    "documents", "pictures", "music", "videos", "downloads", "computer", "run",
    "recent-apps", "recent-files"
};
const gchar *const alba_place_names[N_PLACES] = {
    "top-left", "top-center", "top-right", "bottom-left", "bottom-center", "bottom-right",
    "search-left", "search-right", "column"
};
const Placement alba_traditional = {
    .place = { BOTTOM_LEFT, BOTTOM_LEFT, BOTTOM_RIGHT, BOTTOM_RIGHT, BOTTOM_RIGHT,
               BOTTOM_RIGHT, SEARCH_RIGHT, COLUMN, COLUMN, COLUMN, COLUMN, COLUMN,
               COLUMN, COLUMN, COLUMN, COLUMN },
    .order = { PART_AVATAR, PART_USER, PART_FOLDER, PART_SETTINGS, PART_LOCK,
               PART_SESSION, PART_PREFERENCES, PART_DOCUMENTS, PART_PICTURES,
               PART_MUSIC, PART_VIDEOS, PART_DOWNLOADS, PART_COMPUTER, PART_RUN,
               PART_RECENT_APPS, PART_RECENT_FILES }
};

gchar *
alba_placement_encode(const Placement *layout)
{
    GString *s = g_string_new(NULL);
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = layout->order[i];
        g_string_append_printf(s, "%s%s=%s", i ? "," : "", alba_part_names[id],
                               alba_place_names[layout->place[id]]);
    }
    return g_string_free(s, FALSE);
}

/* Position in order[] for a part the text did not mention: after the part
 * it follows in the traditional layout, or before the one it precedes, if
 * that part is still in the same place. Otherwise last. */
static gint
default_slot(const Placement *layout, gint count, gint id)
{
    gint k = 0;
    while (alba_traditional.order[k] != id)
        k++;
    for (gint step = -1; step <= 1; step += 2) {
        for (gint j = k + step; j >= 0 && j < N_PARTS; j += step) {
            gint other = alba_traditional.order[j];
            if (alba_traditional.place[other] != alba_traditional.place[id])
                continue;
            for (gint i = 0; i < count; i++)
                if (layout->order[i] == other && layout->place[other] == layout->place[id])
                    return step < 0 ? i + 1 : i;
        }
    }
    return count;
}

/* Every listed part must be known, valid and listed once. Parts missing from
 * the text, such as those added after it was saved, keep their traditional
 * place, so older settings and profiles stay valid. */
gboolean
alba_placement_decode(const gchar *text, Placement *out)
{
    if (!text)
        return FALSE;
    g_auto(GStrv) fields = g_strsplit(text, ",", N_PARTS + 1);
    gint count = g_strv_length(fields);
    if (count < 1 || count > N_PARTS)
        return FALSE;
    Placement layout;
    gboolean seen[N_PARTS] = { FALSE };
    for (gint i = 0; i < count; i++) {
        g_auto(GStrv) pair = g_strsplit(fields[i], "=", 2);
        if (!pair[0] || !pair[1])
            return FALSE;
        gint id = 0, place = 0;
        while (id < N_PARTS && !g_str_equal(pair[0], alba_part_names[id]))
            id++;
        while (place < N_PLACES && !g_str_equal(pair[1], alba_place_names[place]))
            place++;
        if (id == N_PARTS || seen[id] || place == N_PLACES)
            return FALSE;
        seen[id] = TRUE;
        layout.order[i] = id;
        layout.place[id] = place;
    }
    for (gint k = 0; k < N_PARTS; k++) {
        gint id = alba_traditional.order[k];
        if (seen[id])
            continue;
        layout.place[id] = alba_traditional.place[id];
        gint at = default_slot(&layout, count, id);
        memmove(&layout.order[at + 1], &layout.order[at], (count - at) * sizeof layout.order[0]);
        layout.order[at] = id;
        count++;
    }
    *out = layout;
    return TRUE;
}

gint *
alba_value(Preferences *p, OptionId id)
{
    return &G_STRUCT_MEMBER(gint, p, alba_options[id].offset);
}

void
alba_settings_clear(Preferences *p)
{
    g_clear_pointer(&p->panel.icon, g_free);
    g_clear_pointer(&p->panel.label, g_free);
    g_clear_pointer(&p->favorites, g_ptr_array_unref);
    g_clear_pointer(&p->recent, g_ptr_array_unref);
}

GKeyFile *
alba_profile_export(Preferences *p)
{
    GKeyFile *file = g_key_file_new();
    g_autofree gchar *components = alba_placement_encode(&p->placement);
    g_key_file_set_integer(file, "Alba", "version", ALBA_PROFILE_VERSION);
    g_key_file_set_string(file, "Alba", "components", components);
    g_key_file_set_string(file, "Alba", "icon", p->panel.icon);
    g_key_file_set_string(file, "Alba", "label", p->panel.label);
    for (guint i = 0; i < N_OPTIONS; i++) {
        const Option *o = &alba_options[i];
        gint value = *alba_value(p, i);
        if (o->boolean)
            g_key_file_set_boolean(file, "Alba", o->key + 1, value);
        else
            g_key_file_set_integer(file, "Alba", o->key + 1, value);
    }
    return file;
}

/* Parse into an empty draft. Never partially apply a damaged profile. */
gboolean
alba_profile_import(GKeyFile *file, Preferences *out)
{
    gint version = g_key_file_get_integer(file, "Alba", "version", NULL);
    if (version < 1 || version > ALBA_PROFILE_VERSION)
        return FALSE;
    Preferences draft = { .placement = alba_traditional };
    if (version >= 2) {
        g_autofree gchar *components = g_key_file_get_string(file, "Alba", "components", NULL);
        if (!alba_placement_decode(components, &draft.placement))
            return FALSE;
    }
    g_autofree gchar *icon = g_key_file_get_string(file, "Alba", "icon", NULL);
    g_autofree gchar *label = g_key_file_get_string(file, "Alba", "label", NULL);
    if (!icon || !label || g_utf8_strlen(label, -1) > 48)
        return FALSE;
    for (guint i = 0; i < N_OPTIONS; i++) {
        const Option *o = &alba_options[i];
        /* Older INI files used individual favorite buttons. Keep .tile styling. */
        if (i == RENDER_PROFILE && !g_key_file_has_key(file, "Alba", o->key + 1, NULL)) {
            draft.render_profile = ALBA_CUSTOMIZABLE;
            continue;
        }
        if (version < o->since && !g_key_file_has_key(file, "Alba", o->key + 1, NULL)) {
            *alba_value(&draft, i) = o->initial;
            continue;
        }
        g_autoptr(GError) error = NULL;
        gint value = o->boolean ? g_key_file_get_boolean(file, "Alba", o->key + 1, &error)
                                : g_key_file_get_integer(file, "Alba", o->key + 1, &error);
        if (error || value < o->min || value > o->max)
            return FALSE;
        *alba_value(&draft, i) = value;
    }
    draft.panel.icon = g_steal_pointer(&icon);
    draft.panel.label = g_steal_pointer(&label);
    *out = draft;
    return TRUE;
}

/* Return a slot in order[], skipping hidden and unrelated components. */
gint
alba_neighbor(const Preferences *p, gint index, gint step)
{
    if (index < 0 || index >= N_PARTS || (step != 1 && step != -1))
        return -1;
    const Placement *layout = &p->placement;
    gint id = layout->order[index];
    if (p->visible[id]) {
        for (gint j = index + step; j >= 0 && j < N_PARTS; j += step) {
            gint other = layout->order[j];
            if (p->visible[other] && layout->place[id] == layout->place[other])
                return j;
        }
    }
    return -1;
}
