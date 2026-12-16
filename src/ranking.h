/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <glib.h>

typedef struct {
    gchar *name, *aliases, *details;
} AlbaIndex;

typedef struct {
    gchar *text;
    gchar **terms;
} AlbaQuery;

gchar *alba_normalize(const gchar *text);
AlbaQuery *alba_query_new(const gchar *text);
void alba_query_free(AlbaQuery *query);
gint alba_score(const AlbaIndex *index, const AlbaQuery *query);
gint alba_position(GPtrArray *ids, const gchar *id);
void alba_remember(GPtrArray *ids, const gchar *id, guint limit);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(AlbaQuery, alba_query_free)
