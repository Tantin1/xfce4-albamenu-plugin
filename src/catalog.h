/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include "ranking.h"
#include <garcon/garcon.h>
#include <gio/gdesktopappinfo.h>

typedef struct {
    gchar *id, *name, *description, *path, *sort_key;
    GIcon *icon;
    AlbaIndex index;
    gint score;
} AlbaApp;

typedef struct {
    gchar *name, *icon;
    GPtrArray *apps; /* borrowed elements */
} AlbaCategory;

typedef struct {
    GPtrArray *apps, *categories;
    GHashTable *by_id;
    GarconMenu *root;
    GObject *watch;
    void (*changed)(gpointer);
    gpointer owner;
} AlbaCatalog;

AlbaCatalog *alba_catalog_load(const gchar *menu_file, void (*changed)(gpointer),
                               gpointer owner, GError **error);
gint alba_alphabetical(gconstpointer lhs, gconstpointer rhs);
GPtrArray *alba_search(AlbaCatalog *catalog, const AlbaQuery *query);
void alba_catalog_free(AlbaCatalog *catalog);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(AlbaCatalog, alba_catalog_free)
