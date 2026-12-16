/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ranking.h"
#include <string.h>

/* Index once per catalogue generation. Keep non-Latin scripts and symbols. */
gchar *
alba_normalize(const gchar *text)
{
    g_autofree gchar *valid = g_utf8_make_valid(text ? text : "", -1);
    g_autofree gchar *folded = g_utf8_casefold(valid, -1);
    g_autofree gchar *decomposed = g_utf8_normalize(folded, -1, G_NORMALIZE_NFKD);
    GString *result = g_string_sized_new(strlen(folded));
    gboolean pending = FALSE;
    for (const gchar *p = decomposed; *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if (g_unichar_type(c) == G_UNICODE_NON_SPACING_MARK)
            continue;
        if (g_unichar_isspace(c) || c == '-' || c == '_' || c == '.' || c == '/') {
            pending = result->len != 0;
            continue;
        }
        if (pending)
            g_string_append_c(result, ' ');
        pending = FALSE;
        g_string_append_unichar(result, c);
    }
    return g_string_free(result, FALSE);
}

AlbaQuery *
alba_query_new(const gchar *text)
{
    AlbaQuery *q = g_new0(AlbaQuery, 1);
    q->text = alba_normalize(text);
    q->terms = g_strsplit(q->text, " ", -1);
    return q;
}

void
alba_query_free(AlbaQuery *q)
{
    g_free(q->text);
    g_strfreev(q->terms);
    g_free(q);
}

/* All words must match. A name always wins over a match in a comment. */
gint
alba_score(const AlbaIndex *idx, const AlbaQuery *q)
{
    if (!q->text[0])
        return 0;
    if (g_str_equal(idx->name, q->text))
        return 1000000;
    gint score = g_str_has_prefix(idx->name, q->text) ? 10000 : 0;
    for (gchar **t = q->terms; *t; t++) {
        const gchar *hit = strstr(idx->name, *t);
        if (hit)
            score += hit == idx->name ? 100 : (hit[-1] == ' ' ? 75 : 50);
        else if (strstr(idx->aliases, *t))
            score += 30;
        else if (strstr(idx->details, *t))
            score += 5;
        else
            return -1;
    }
    return score;
}

gint
alba_position(GPtrArray *ids, const gchar *id)
{
    guint pos;
    return g_ptr_array_find_with_equal_func(ids, id, g_str_equal, &pos) ? (gint)pos : -1;
}

void
alba_remember(GPtrArray *ids, const gchar *id, guint limit)
{
    gchar *copy = g_strdup(id);
    gint pos = alba_position(ids, id);
    if (pos >= 0)
        g_ptr_array_remove_index(ids, pos);
    g_ptr_array_insert(ids, 0, copy);
    if (ids->len > limit)
        g_ptr_array_set_size(ids, limit);
}
