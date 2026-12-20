/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"

static const gchar *const defaults[] = {
    "thunar.desktop", "xfce4-terminal.desktop", "org.xfce.mousepad.desktop",
    "xfce-settings-manager.desktop", "firefox.desktop", "org.mozilla.firefox.desktop",
    "org.xfce.ristretto.desktop", "galculator.desktop", "xarchiver.desktop",
    "xfce4-taskmanager.desktop", NULL
};

static GPtrArray *
read_ids(XfconfChannel *channel, const gchar *key, guint limit)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    g_auto(GStrv) values = channel ? xfconf_channel_get_string_list(channel, key) : NULL;
    const gchar *const *list = (const gchar *const *)values;
    if (!list && !limit)
        list = defaults;
    /* Read one extra ID to detect when the stored history needs trimming. */
    for (guint i = 0; list && list[i]; i++) {
        if (limit && ids->len > limit)
            break;
        if (*list[i] && alba_position(ids, list[i]) < 0)
            g_ptr_array_add(ids, g_strdup(list[i]));
    }
    return ids;
}

static gboolean
same_ids(GPtrArray *left, GPtrArray *right)
{
    if (left->len != right->len)
        return FALSE;
    for (guint i = 0; i < left->len; i++)
        if (!g_str_equal(left->pdata[i], right->pdata[i]))
            return FALSE;
    return TRUE;
}

static void
refresh_stars(Alba *a, GPtrArray *old)
{
    if (!a->catalog || (!a->models && !a->flow_apps))
        return;
    GPtrArray *lists[] = {old, a->prefs.favorites};
    for (guint side = 0; side < G_N_ELEMENTS(lists); side++) {
        for (guint i = 0; i < lists[side]->len; i++) {
            const gchar *id = lists[side]->pdata[i];
            if (alba_position(lists[1 - side], id) < 0)
                alba_favorite_changed(a, g_hash_table_lookup(a->catalog->by_id, id));
        }
    }
}

/* Xfconf also echoes our own writes. Compare first, so a local favorite
 * edit never rebuilds the active page or loses the keyboard cursor. */
void
alba_sync_lists(Alba *a)
{
    if (!a->lists_dirty || !a->channel)
        return;
    a->lists_dirty = FALSE;
    Preferences *p = &a->prefs;
    g_autoptr(GPtrArray) favorites = read_ids(a->channel, "/favorites", 0);
    g_autoptr(GPtrArray) recent = read_ids(p->remember ? a->channel : NULL,
                                         "/recent", p->recent_limit);
    if (recent->len > (guint)p->recent_limit)
        g_ptr_array_set_size(recent, p->recent_limit);
    gboolean fav_changed = !same_ids(favorites, p->favorites);
    gboolean rec_changed = !same_ids(recent, p->recent);
    if (!fav_changed && !rec_changed)
        return;
    a->home_valid = FALSE;
    if (fav_changed) {
        g_autoptr(GPtrArray) old = p->favorites;
        p->favorites = g_steal_pointer(&favorites);
        refresh_stars(a, old);
    }
    if (rec_changed) {
        g_ptr_array_unref(p->recent);
        p->recent = g_steal_pointer(&recent);
        alba_forget_model(a, &a->recent_apps);
    }
    if (a->window && gtk_widget_get_visible(a->window) && !a->matches &&
        (a->page == HOME || (a->page == RECENT && rec_changed)))
        alba_refresh(a);
}

void
alba_save_ids(Alba *a, gboolean favorites)
{
    a->home_valid = FALSE;
    if (!favorites)
        alba_forget_model(a, &a->recent_apps);
    if (!a->channel)
        return;
    /* The first favorite or launch must not turn a fresh instance into
     * a legacy one on its next load. The panel can still be locked during
     * construction, so persist this choice alongside the first ID edit. */
    const gchar *profile = alba_options[RENDER_PROFILE].key;
    if (!xfconf_channel_has_property(a->channel, profile))
        xfconf_channel_set_int(a->channel, profile, a->prefs.render_profile);
    GPtrArray *ids = favorites ? a->prefs.favorites : a->prefs.recent;
    const gchar *key = favorites ? "/favorites" : "/recent";
    if (!ids->len && !favorites) {
        xfconf_channel_reset_property(a->channel, key, FALSE);
        return;
    }
    /* An empty first string distinguishes an explicitly empty favorites list
     * from an unset property, for which we offer installed defaults. */
    g_autofree const gchar **items = g_new0(const gchar *, MAX(1u, ids->len) + 1);
    items[0] = "";
    for (guint i = 0; i < ids->len; i++)
        items[i] = g_ptr_array_index(ids, i);
    if (!xfconf_channel_set_string_list(a->channel, key, items))
        g_warning("Alba: cannot persist %s", key);
}

void
alba_settings_load(Alba *a)
{
    Preferences *p = &a->prefs;
    XfconfChannel *ch = a->channel;
    gboolean grid = p->grid, descriptions = p->descriptions;
    gint profile = p->render_profile;
    g_autoptr(GPtrArray) old = g_steal_pointer(&p->favorites);
    alba_settings_clear(p);
    a->lists_dirty = FALSE;
    p->panel.icon = ch ? xfconf_channel_get_string(ch, "/icon", ALBA_PANEL_ICON) : g_strdup(ALBA_PANEL_ICON);
    p->panel.label = ch ? xfconf_channel_get_string(ch, "/label", "") : g_strdup("");
    for (guint i = 0; i < N_OPTIONS; i++) {
        const Option *o = &alba_options[i];
        /* Before the mode setting existed, a non-empty label meant both. */
        gint value = i == MODE && *p->panel.label ? ALBA_BOTH : o->initial;
        if (ch)
            value = o->boolean ? xfconf_channel_get_bool(ch, o->key, value)
                               : xfconf_channel_get_int(ch, o->key, value);
        *alba_value(p, i) = CLAMP(value, o->min, o->max);
    }
    p->placement = alba_traditional;
    if (ch) {
        g_autofree gchar *components = xfconf_channel_get_string(ch, "/components", NULL);
        alba_placement_decode(components, &p->placement);
        /* Saved settings or ID lists from before render profiles used .tile. */
        if (!xfconf_channel_has_property(ch, alba_options[RENDER_PROFILE].key) &&
            (components || xfconf_channel_has_property(ch, "/width") ||
             xfconf_channel_has_property(ch, "/tile-size") ||
             xfconf_channel_has_property(ch, "/grid") ||
             xfconf_channel_has_property(ch, "/icon") ||
             xfconf_channel_has_property(ch, "/label") ||
             xfconf_channel_has_property(ch, "/favorites") ||
             xfconf_channel_has_property(ch, "/recent")))
            p->render_profile = ALBA_CUSTOMIZABLE;
    }
    if (!p->remember && p->start == RECENT)
        p->start = HOME;
    p->favorites = read_ids(ch, "/favorites", 0);
    /* Stable stores survive layout-only changes. Renderers and widgets
     * are rebuilt by apply_settings, so icon sizes are picked up there. */
    if (grid != p->grid || profile != p->render_profile || descriptions != p->descriptions)
        alba_clear_models(a);
    else if (old && !same_ids(old, p->favorites))
        refresh_stars(a, old);
    p->recent = read_ids(p->remember ? ch : NULL, "/recent", p->recent_limit);
    if (!p->remember && ch && xfconf_channel_has_property(ch, "/recent"))
        xfconf_channel_reset_property(ch, "/recent", FALSE);
    if (p->recent->len > (guint)p->recent_limit) {
        g_ptr_array_set_size(p->recent, p->recent_limit);
        alba_save_ids(a, FALSE);
    }
}
