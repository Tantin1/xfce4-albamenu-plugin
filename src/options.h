/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <glib.h>

#define ALBA_PANEL_ICON "view-app-grid-symbolic"

enum { HOME, ALL, RECENT, CATEGORY };
enum { ALBA_LIGHTWEIGHT, ALBA_CUSTOMIZABLE };
enum { SIDE_LEFT, SIDE_RIGHT, SIDE_HIDDEN };
enum { ALBA_ICON, ALBA_TEXT, ALBA_BOTH };
typedef struct {
    gchar *icon, *label;
    gint mode, size, padding, gap;
    gboolean automatic;
} ButtonPrefs;

/* Append new parts and places: settings store names, the form uses indices. */
enum {
    PART_AVATAR, PART_USER, PART_FOLDER, PART_SETTINGS, PART_LOCK, PART_SESSION,
    PART_PREFERENCES, PART_DOCUMENTS, PART_PICTURES, PART_MUSIC, PART_VIDEOS,
    PART_DOWNLOADS, PART_COMPUTER, PART_RUN, PART_RECENT_APPS, PART_RECENT_FILES, N_PARTS
};
enum {
    TOP_LEFT, TOP_CENTER, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_CENTER, BOTTOM_RIGHT,
    SEARCH_LEFT, SEARCH_RIGHT, COLUMN, N_PLACES
};

typedef struct {
    gint place[N_PARTS]; /* Indexed by component. Visibility is kept separately. */
    gint order[N_PARTS]; /* Component IDs, from left to right within each place. */
} Placement;

extern const Placement alba_traditional;
extern const gchar *const alba_part_names[N_PARTS];
extern const gchar *const alba_place_names[N_PLACES];
gchar *alba_placement_encode(const Placement *layout);
gboolean alba_placement_decode(const gchar *text, Placement *out);

typedef struct {
    gint width, height, tile_size, start;
    gboolean descriptions, remember, compact;
    gint app_size, category_size, spacing, side, recent_limit, render_profile;
    gboolean grid, bottom, category_icons, show_count, alphabetical;
    gboolean favorites_list, home_recent, switch_bottom, home_titles;
    gboolean visible[N_PARTS];
    Placement placement;
    ButtonPrefs panel;
    GPtrArray *favorites, *recent;
} Preferences;

typedef enum {
    WIDTH, HEIGHT, TILE_SIZE, START, DESCRIPTIONS, REMEMBER, COMPACT,
    APP_SIZE, CATEGORY_SIZE, SPACING, SIDE, RECENT_LIMIT, GRID, BOTTOM,
    CATEGORY_ICONS, SHOW_COUNT, ALPHABETICAL, MODE, AUTOMATIC, SIZE, PADDING, GAP,
    RENDER_PROFILE, FAVORITES_LIST, HOME_RECENT, SWITCH_BOTTOM, HOME_TITLES,
    FIRST_PART, N_OPTIONS = FIRST_PART + N_PARTS
} OptionId;

/* Profiles carry a format version. Options added later name the version
 * that introduced them: older profiles lack them and get their default. */
#define ALBA_PROFILE_VERSION 5

typedef struct {
    const gchar *key;
    gsize offset;
    gint initial, min, max;
    gboolean boolean;
    gint since; /* first profile version with this key */
} Option;

extern const Option alba_options[N_OPTIONS];
gint alba_neighbor(const Preferences *p, gint index, gint step);
gint *alba_value(Preferences *p, OptionId id);
void alba_settings_clear(Preferences *p);
GKeyFile *alba_profile_export(Preferences *p);
gboolean alba_profile_import(GKeyFile *file, Preferences *out);
