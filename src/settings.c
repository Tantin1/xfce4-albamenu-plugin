/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "alba.h"
#include <exo/exo.h>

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

typedef struct {
    Alba *a;
    GtkWidget *input[N_OPTIONS], *label, *choose, *actual, *preset, *summary;
    GtkWidget *diagram, *move[N_PARTS][2];
    Placement placement;
    AlbaButton preview;
    gchar *icon;
    gboolean updating, saved;
} Form;

static GtkWidget *
field(GtkWidget *grid, gint row, const gchar *title, GtkWidget *control)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(title);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), control);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_widget_set_hexpand(l, TRUE);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), control, 1, row, 1, 1);
    return control;
}

/* Let the page scroll past controls without changing their values. */
static gboolean
scroll_control(GtkWidget *w, GdkEventScroll *event, gpointer data)
{
    if (gtk_widget_has_focus(w))
        return FALSE;
    gtk_propagate_event(gtk_widget_get_parent(w), (GdkEvent *)event);
    return TRUE;
}

static GtkWidget *
number(OptionId id)
{
    const Option *o = &alba_options[id];
    GtkWidget *s = gtk_spin_button_new_with_range(o->min, o->max, 1);
    gtk_widget_set_halign(s, GTK_ALIGN_END);
    g_signal_connect(s, "scroll-event", G_CALLBACK(scroll_control), NULL);
    return s;
}

static void
spin(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *text)
{
    f->input[id] = field(grid, row, text, number(id));
}

static void
check(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *title)
{
    f->input[id] = gtk_check_button_new_with_mnemonic(title);
    gtk_grid_attach(GTK_GRID(grid), f->input[id], 0, row, 2, 1);
}

static GtkWidget *
choices(const gchar *const *labels)
{
    GtkWidget *combo = gtk_combo_box_text_new();
    for (guint i = 0; labels[i]; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), labels[i]);
    g_signal_connect(combo, "scroll-event", G_CALLBACK(scroll_control), NULL);
    return combo;
}

static GtkWidget *
note(GtkWidget *g, gint row, const gchar *text, gboolean heading)
{
    GtkWidget *l = gtk_label_new(NULL);
    if (heading) {
        g_autofree gchar *markup = g_markup_printf_escaped("<b>%s</b>", text);
        gtk_label_set_markup(GTK_LABEL(l), markup);
        if (row)
            gtk_widget_set_margin_top(l, 8);
    } else {
        gtk_label_set_text(GTK_LABEL(l), text);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "dim-label");
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 44);
    }
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_grid_attach(GTK_GRID(g), l, 0, row, 2, 1);
    return l;
}

static GtkWidget *
tab(GtkWidget *stack, const gchar *name)
{
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g), 10);
    gtk_grid_set_column_spacing(GTK_GRID(g), 16);
    gtk_container_set_border_width(GTK_CONTAINER(g), 18);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), g);
    gtk_stack_add_titled(GTK_STACK(stack), scroll, name, name);
    return g;
}

static gint
value(Form *f, OptionId id)
{
    GtkWidget *w = f->input[id];
    if (GTK_IS_SPIN_BUTTON(w))
        return gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w));
    if (GTK_IS_TOGGLE_BUTTON(w))
        return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w));
    gint index = gtk_combo_box_get_active(GTK_COMBO_BOX(w));
    if (id >= FIRST_PART)
        return index >= 0 && index < N_PLACES;
    return id == AUTOMATIC ? !index : index;
}

static void
set_value(Form *f, OptionId id, gint v)
{
    GtkWidget *w = f->input[id];
    if (id >= FIRST_PART)
        gtk_combo_box_set_active(GTK_COMBO_BOX(w), v ? f->placement.place[id - FIRST_PART] : N_PLACES);
    else if (GTK_IS_SPIN_BUTTON(w))
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(w), v);
    else if (GTK_IS_TOGGLE_BUTTON(w))
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), v);
    else
        gtk_combo_box_set_active(GTK_COMBO_BOX(w), id == AUTOMATIC ? !v : v);
}

/* The form owns the two strings until it is closed. */
static Preferences
draft(Form *f)
{
    Preferences p = {0};
    p.placement = f->placement;
    p.panel.icon = f->icon;
    p.panel.label = (gchar *)gtk_entry_get_text(GTK_ENTRY(f->label));
    for (guint i = 0; i < N_OPTIONS; i++)
        *alba_value(&p, i) = value(f, i);
    return p;
}

void
alba_update_button(Alba *a)
{
    Form *f = a->dialog ? g_object_get_data(G_OBJECT(a->dialog), "alba-form") : NULL;
    if (!f) {
        alba_button_render(a, &a->prefs.panel, NULL);
        return;
    }
    if (f->updating)
        return;
    ButtonPrefs b = draft(f).panel;
    gint pixels = alba_button_render(a, &b, &f->preview);
    gboolean icon = b.mode != ALBA_TEXT;
    gtk_widget_set_sensitive(f->choose, icon);
    gtk_widget_set_sensitive(f->input[AUTOMATIC], icon);
    gtk_widget_set_visible(f->input[SIZE], !b.automatic);
    gtk_widget_set_sensitive(f->input[SIZE], icon);
    gtk_widget_set_sensitive(f->label, b.mode != ALBA_ICON);
    gtk_widget_set_sensitive(f->input[GAP], b.mode == ALBA_BOTH);
    g_autofree gchar *actual = g_strdup_printf("%d px", pixels);
    gtk_label_set_text(GTK_LABEL(f->actual), icon ? actual : "");
}

static void
button_edited(GtkWidget *widget, Form *f)
{
    if (!f->updating)
        alba_update_button(f->a);
}

static void
icon_chosen(GtkDialog *dialog, gint response, Form *f)
{
    if (response == GTK_RESPONSE_ACCEPT) {
        gchar *name = exo_icon_chooser_dialog_get_icon(EXO_ICON_CHOOSER_DIALOG(dialog));
        if (name) {
            g_free(f->icon);
            f->icon = name;
            gtk_widget_set_tooltip_text(f->choose, f->icon);
            alba_update_button(f->a);
        }
    }
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

static void
choose_icon(GtkButton *button, Form *f)
{
    if (!gtk_widget_get_sensitive(f->choose)) {
        gtk_widget_grab_focus(f->label);
        return;
    }
    GtkWidget *d = exo_icon_chooser_dialog_new(_("Choose an icon"), GTK_WINDOW(f->a->dialog),
                                                _("_Cancel"), GTK_RESPONSE_CANCEL,
                                                _("_Select"), GTK_RESPONSE_ACCEPT, NULL);
    gtk_window_set_modal(GTK_WINDOW(d), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(d), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_ACCEPT);
    exo_icon_chooser_dialog_set_icon(EXO_ICON_CHOOSER_DIALOG(d), f->icon);
    g_signal_connect(d, "response", G_CALLBACK(icon_chosen), f);
    gtk_widget_show(d);
}

static void
reset_button(GtkButton *button, Form *f)
{
    f->updating = TRUE;
    g_free(f->icon);
    f->icon = g_strdup(ALBA_PANEL_ICON);
    gtk_widget_set_tooltip_text(f->choose, f->icon);
    gtk_entry_set_text(GTK_ENTRY(f->label), "");
    for (guint i = MODE; i <= GAP; i++)
        set_value(f, i, alba_options[i].initial);
    f->updating = FALSE;
    alba_update_button(f->a);
}

static void
button_tab(GtkWidget *g, Form *f)
{
    GtkWidget *sample = field(g, 0, _("Preview"), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_box_pack_start(GTK_BOX(sample), frame, TRUE, TRUE, 0);
    GtkWidget *preview = alba_button_new(&f->preview, TRUE);
    gtk_widget_set_halign(preview, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(preview, GTK_ALIGN_CENTER);
    gtk_widget_set_can_focus(preview, FALSE);
    g_signal_connect(preview, "clicked", G_CALLBACK(choose_icon), f);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_container_add(GTK_CONTAINER(scroll), preview);
    gtk_container_add(GTK_CONTAINER(frame), scroll);
    f->actual = gtk_label_new(NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(f->actual), "dim-label");
    gtk_box_pack_end(GTK_BOX(sample), f->actual, FALSE, FALSE, 0);
    f->input[MODE] = field(g, 1, _("_Show"), choices((const gchar *[]){
        _("Icon only"), _("Text only"), _("Icon and text"), NULL }));
    f->choose = field(g, 2, _("_Icon"), gtk_button_new_with_mnemonic(_("_Choose icon…")));
    g_signal_connect(f->choose, "clicked", G_CALLBACK(choose_icon), f);

    GtkWidget *sizing = field(g, 3, _("Icon si_ze (px)"), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10));
    f->input[AUTOMATIC] = choices((const gchar *[]){ _("Automatic"), _("Manual"), NULL });
    gtk_box_pack_start(GTK_BOX(sizing), f->input[AUTOMATIC], TRUE, TRUE, 0);
    f->input[SIZE] = number(SIZE);
    gtk_widget_set_no_show_all(f->input[SIZE], TRUE);
    gtk_box_pack_end(GTK_BOX(sizing), f->input[SIZE], FALSE, FALSE, 0);
    f->label = field(g, 4, _("_Text"), gtk_entry_new());
    gtk_entry_set_max_length(GTK_ENTRY(f->label), 48);
    gtk_entry_set_placeholder_text(GTK_ENTRY(f->label), "Alba");
    spin(f, PADDING, g, 5, _("Side _padding (px)"));
    spin(f, GAP, g, 6, _("Icon–text _gap (px)"));
    GtkWidget *controls[] = { f->input[SIZE], f->input[PADDING], f->input[GAP] };
    for (guint i = 0; i < G_N_ELEMENTS(controls); i++) {
        gtk_spin_button_set_increments(GTK_SPIN_BUTTON(controls[i]), 1, 4);
        g_signal_connect(controls[i], "value-changed", G_CALLBACK(button_edited), f);
    }
    g_signal_connect(f->input[MODE], "changed", G_CALLBACK(button_edited), f);
    g_signal_connect(f->label, "changed", G_CALLBACK(button_edited), f);
    g_signal_connect(f->input[AUTOMATIC], "changed", G_CALLBACK(button_edited), f);
    GtkWidget *reset = gtk_button_new_with_mnemonic(_("_Reset panel button"));
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), reset, 0, 7, 2, 1);
    g_signal_connect(reset, "clicked", G_CALLBACK(reset_button), f);
}

static void
forget(GtkButton *button, Form *f)
{
    g_ptr_array_set_size(f->a->prefs.recent, 0);
    alba_save_ids(f->a, FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(button), FALSE);
}

static void
dialog_gone(GtkWidget *dialog, Alba *a)
{
    Form *f = g_object_get_data(G_OBJECT(dialog), "alba-form");
    g_free(f->icon);
    a->dialog = NULL;
    if (!f->saved)
        alba_update_button(a);
    xfce_panel_plugin_unblock_menu(a->plugin);
}

/* Presets only change ordinary settings. No second source of layout state. */
static const struct {
    gint start, side;
    gboolean grid;
    const gchar *summary;
} layouts[] = {
    { ALL, SIDE_LEFT, FALSE, N_("Opens the application list with categories on the left.") },
    { ALL, SIDE_LEFT, TRUE, N_("Opens the application grid. Home shows your favorite tiles.") },
    { ALL, SIDE_HIDDEN, FALSE, N_("Hides the sidebar. Use the button next to search to switch between Home and All apps.") },
    { HOME, SIDE_LEFT, FALSE, N_("Opens Home with favorites in a grid and recent applications in a list.") }
};

static void
optional_row(GtkWidget *w, gint index, const gchar *text, gboolean visible)
{
    GtkComboBox *combo = GTK_COMBO_BOX(w);
    gboolean present = gtk_tree_model_iter_n_children(gtk_combo_box_get_model(combo), NULL) > index;
    if (present && !visible)
        gtk_combo_box_text_remove(GTK_COMBO_BOX_TEXT(w), index);
    else if (!present && visible)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), text);
}

static void
update_form(GtkWidget *widget, Form *f)
{
    if (f->updating)
        return;
    f->updating = TRUE;
    gboolean remember = value(f, REMEMBER);
    if (!remember && value(f, START) == RECENT)
        set_value(f, START, HOME);
    optional_row(f->input[START], RECENT, _("Recent"), remember);
    gtk_widget_set_sensitive(f->input[RECENT_LIMIT], remember);
    gboolean visible = value(f, SIDE) != SIDE_HIDDEN;
    gboolean icons = visible && value(f, CATEGORY_ICONS);
    gtk_widget_set_sensitive(f->input[CATEGORY_ICONS], visible);
    gtk_widget_set_sensitive(f->input[COMPACT], icons);
    gtk_widget_set_sensitive(f->input[CATEGORY_SIZE], icons);

    guint i;
    for (i = 0; i < G_N_ELEMENTS(layouts); i++)
        if (layouts[i].start == value(f, START) && layouts[i].side == value(f, SIDE) &&
            layouts[i].grid == value(f, GRID))
            break;
    gboolean custom = i == G_N_ELEMENTS(layouts);
    optional_row(f->preset, G_N_ELEMENTS(layouts), _("Custom"), custom);
    gtk_combo_box_set_active(GTK_COMBO_BOX(f->preset), i);
    gtk_label_set_text(GTK_LABEL(f->summary), custom
        ? _("Your own combination of start page, sidebar position and application view.")
        : _(layouts[i].summary));
    f->updating = FALSE;
}

static void
refresh_components(GtkWidget *widget, Form *f)
{
    if (f->updating)
        return;
    for (gint id = 0; id < N_PARTS; id++) {
        gint index = gtk_combo_box_get_active(GTK_COMBO_BOX(f->input[FIRST_PART + id]));
        if (index >= 0 && index < N_PLACES)
            f->placement.place[id] = index;
    }
    Preferences p = draft(f);
    gtk_widget_set_sensitive(f->input[SWITCH_BOTTOM], p.side == SIDE_HIDDEN);
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p.placement.order[i];
        for (gint side = 0; side < 2; side++) {
            gint j = alba_neighbor(&p, i, side ? 1 : -1);
            gtk_widget_set_sensitive(f->move[id][side], j >= 0);
        }
    }
    GtkWidget *old = gtk_bin_get_child(GTK_BIN(f->diagram));
    if (old)
        gtk_widget_destroy(old);
    gtk_container_add(GTK_CONTAINER(f->diagram), alba_components_preview(&p));
    gtk_widget_show_all(f->diagram);
}

static void
choose_layout(GtkComboBox *combo, Form *f)
{
    if (f->updating)
        return;
    guint i = gtk_combo_box_get_active(combo);
    if (i < G_N_ELEMENTS(layouts)) {
        f->updating = TRUE;
        set_value(f, START, layouts[i].start);
        set_value(f, SIDE, layouts[i].side);
        set_value(f, GRID, layouts[i].grid);
        f->updating = FALSE;
    }
    update_form(NULL, f);
    refresh_components(NULL, f);
}

static void
move_part(GtkButton *button, Form *f)
{
    Preferences p = draft(f);
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p.placement.order[i];
        if (GTK_WIDGET(button) != f->move[id][0] && GTK_WIDGET(button) != f->move[id][1])
            continue;
        gint j = alba_neighbor(&p, i, GTK_WIDGET(button) == f->move[id][0] ? -1 : 1);
        if (j >= 0) {
            f->placement.order[i] = p.placement.order[j];
            f->placement.order[j] = id;
            refresh_components(NULL, f);
        }
        return;
    }
}

static void
reset_components(GtkButton *button, Form *f)
{
    f->updating = TRUE;
    f->placement = alba_traditional;
    set_value(f, BOTTOM, FALSE);
    set_value(f, SWITCH_BOTTOM, FALSE);
    for (gint i = FIRST_PART; i < N_OPTIONS; i++)
        set_value(f, i, alba_options[i].initial);
    f->updating = FALSE;
    refresh_components(NULL, f);
}

static void
components_tab(GtkWidget *g, Form *f)
{
    const gchar *positions[] = {
        _("Top left"), _("Top center"), _("Top right"),
        _("Bottom left"), _("Bottom center"), _("Bottom right"),
        _("Left of search"), _("Right of search"), _("Right column"), _("Not shown"), NULL
    };
    gtk_grid_set_row_spacing(GTK_GRID(g), 5);
    gtk_grid_set_column_spacing(GTK_GRID(g), 10);
    f->diagram = gtk_frame_new(NULL);
    /* Keep the controls still as the preview gains or loses a row. */
    gtk_widget_set_size_request(f->diagram, -1, 110);
    gtk_grid_attach(GTK_GRID(g), f->diagram, 0, 0, 3, 1);
    f->input[BOTTOM] = field(g, 1, _("Search bar"), choices((const gchar *[]){ _("Top"), _("Bottom"), NULL }));
    g_signal_connect(f->input[BOTTOM], "changed", G_CALLBACK(refresh_components), f);
    f->input[SWITCH_BOTTOM] = field(g, 2, _("Home and All button"), choices((const gchar *[]){
        _("Next to search"), _("Below the list"), NULL }));
    gtk_widget_set_tooltip_text(f->input[SWITCH_BOTTOM], _("Shown when the categories are hidden."));
    g_signal_connect(f->input[SWITCH_BOTTOM], "changed", G_CALLBACK(refresh_components), f);
    g_signal_connect(f->input[SIDE], "changed", G_CALLBACK(refresh_components), f);
    for (gint id = 0; id < N_PARTS; id++) {
        const gchar *title = alba_component_title(id);
        GtkWidget *combo = field(g, id + 3, title, choices(positions));
        f->input[FIRST_PART + id] = combo;
        g_signal_connect(combo, "changed", G_CALLBACK(refresh_components), f);
        GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(buttons), "linked");
        gtk_grid_attach(GTK_GRID(g), buttons, 2, id + 3, 1, 1);
        for (gint side = 0; side < 2; side++) {
            const gchar *icon = side ? "go-next-symbolic" : "go-previous-symbolic";
            GtkWidget *b = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_MENU);
            g_autofree gchar *tip = g_strdup_printf(side ? _("Move %s right") : _("Move %s left"), title);
            gtk_widget_set_tooltip_text(b, tip);
            atk_object_set_name(gtk_widget_get_accessible(b), tip);
            gtk_container_add(GTK_CONTAINER(buttons), b);
            f->move[id][side] = b;
            g_signal_connect(b, "clicked", G_CALLBACK(move_part), f);
        }
    }
    GtkWidget *reset = gtk_button_new_with_mnemonic(_("_Reset component layout"));
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), reset, 0, N_PARTS + 3, 3, 1);
    g_signal_connect(reset, "clicked", G_CALLBACK(reset_components), f);
    note(g, N_PARTS + 4, _("Arrows change the order within a position. Only installed actions appear in the menu."), FALSE);
}

static void
load_form(Form *f, Preferences *p)
{
    f->updating = TRUE;
    g_free(f->icon);
    f->placement = p ? p->placement : alba_traditional;
    f->icon = g_strdup(p ? p->panel.icon : ALBA_PANEL_ICON);
    gtk_widget_set_tooltip_text(f->choose, f->icon);
    gtk_entry_set_text(GTK_ENTRY(f->label), p ? p->panel.label : "");
    /* A previous draft with history disabled may have removed this row. */
    optional_row(f->input[START], RECENT, _("Recent"), TRUE);
    for (guint i = 0; i < N_OPTIONS; i++)
        set_value(f, i, p ? *alba_value(p, i) : alba_options[i].initial);
    f->updating = FALSE;
    update_form(NULL, f);
    refresh_components(NULL, f);
    alba_update_button(f->a);
}

static void
appearance_tab(GtkWidget *g, Form *f)
{
    f->preset = field(g, 0, _("_Layout"), choices((const gchar *[]){
        _("Classic"), _("Modern"), _("Minimal"), _("Hybrid"), NULL }));
    f->summary = note(g, 1, "", FALSE);
    f->input[GRID] = field(g, 2, _("Applications"), choices((const gchar *[]){ _("List"), _("Grid"), NULL }));
    f->input[SIDE] = field(g, 3, _("Categories"), choices((const gchar *[]){
        _("Left"), _("Right"), _("Hidden"), NULL }));
    f->input[RENDER_PROFILE] = field(g, 4, _("_Rendering profile"), choices((const gchar *[]){
        _("Lightweight"), _("Advanced customization"), NULL }));
    gtk_widget_set_tooltip_text(f->input[RENDER_PROFILE],
        _("Lightweight shares cell renderers. Advanced customization gives each tile and Home shortcut its own CSS elements."));
    note(g, 5, _("Size and spacing"), TRUE);
    GtkWidget *pair = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(pair, GTK_ALIGN_END);
    f->input[WIDTH] = number(WIDTH);
    f->input[HEIGHT] = number(HEIGHT);
    gtk_container_add(GTK_CONTAINER(pair), f->input[WIDTH]);
    gtk_container_add(GTK_CONTAINER(pair), gtk_label_new("×"));
    gtk_container_add(GTK_CONTAINER(pair), f->input[HEIGHT]);
    atk_object_set_name(gtk_widget_get_accessible(f->input[WIDTH]), _("Width"));
    atk_object_set_name(gtk_widget_get_accessible(f->input[HEIGHT]), _("Height"));
    field(g, 6, _("Width × height (px)"), pair);
    f->input[APP_SIZE] = field(g, 7, _("Application icons"), choices((const gchar *[]){
        _("Small"), _("Medium"), _("Large"), _("Extra large"), NULL }));
    spin(f, TILE_SIZE, g, 8, _("_Favorite icon size (px)"));
    spin(f, CATEGORY_SIZE, g, 9, _("Category icons (px)"));
    spin(f, SPACING, g, 10, _("Item spacing (px)"));
    note(g, 11, _("Details"), TRUE);
    check(f, DESCRIPTIONS, g, 12, _("Show application _descriptions in lists"));
    check(f, SHOW_COUNT, g, 13, _("Show application count"));
    check(f, CATEGORY_ICONS, g, 14, _("Show category icons"));
    check(f, COMPACT, g, 15, _("Show only _icons in the sidebar"));
    g_signal_connect(f->preset, "changed", G_CALLBACK(choose_layout), f);
    g_signal_connect(f->input[SIDE], "changed", G_CALLBACK(update_form), f);
    g_signal_connect(f->input[GRID], "changed", G_CALLBACK(update_form), f);
    g_signal_connect(f->input[CATEGORY_ICONS], "toggled", G_CALLBACK(update_form), f);
}

static void
behavior_tab(GtkWidget *g, Form *f)
{
    f->input[START] = field(g, 0, _("Start _page"), choices((const gchar *[]){
        _("Home"), _("All applications"), _("Recent"), NULL }));
    f->input[ALPHABETICAL] = field(g, 1, _("Favorite order"), choices((const gchar *[]){
        _("Manual"), _("Alphabetical"), NULL }));
    note(g, 2, _("Switch back to manual order to recover your arrangement."), FALSE);
    f->input[FAVORITES_LIST] = field(g, 3, _("Favorites in Home"), choices((const gchar *[]){
        _("Grid"), _("List"), NULL }));
    check(f, HOME_RECENT, g, 4, _("Show recent applications in Home"));
    check(f, HOME_TITLES, g, 5, _("Show section titles in Home"));
    note(g, 6, _("History"), TRUE);
    check(f, REMEMBER, g, 7, _("_Remember applications launched from Alba"));
    spin(f, RECENT_LIMIT, g, 8, _("Recent applications"));
    note(g, 9, _("Only application IDs are stored. Saving a smaller limit removes the oldest entries. Turning history off clears it when you save."), FALSE);
    GtkWidget *clear = gtk_button_new_with_mnemonic(_("_Clear history now"));
    gtk_widget_set_halign(clear, GTK_ALIGN_START);
    gtk_widget_set_sensitive(clear, f->a->prefs.recent->len != 0);
    gtk_grid_attach(GTK_GRID(g), clear, 0, 10, 2, 1);
    g_signal_connect(clear, "clicked", G_CALLBACK(forget), f);
    g_signal_connect(f->input[REMEMBER], "toggled", G_CALLBACK(update_form), f);
    g_signal_connect(f->input[START], "changed", G_CALLBACK(update_form), f);
}

static void
profile_response(GtkDialog *dialog, gint response, Form *f)
{
    if (response == GTK_RESPONSE_ACCEPT) {
        GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
        g_autofree gchar *path = gtk_file_chooser_get_filename(chooser);
        g_autoptr(GError) error = NULL;
        gboolean save = gtk_file_chooser_get_action(chooser) == GTK_FILE_CHOOSER_ACTION_SAVE;
        gboolean ok = FALSE;
        if (path && save) {
            Preferences p = draft(f);
            g_autoptr(GKeyFile) file = alba_profile_export(&p);
            ok = g_key_file_save_to_file(file, path, &error);
        } else if (path) {
            g_autoptr(GKeyFile) file = g_key_file_new();
            Preferences p = {0};
            ok = g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, &error) &&
                 alba_profile_import(file, &p);
            if (ok) {
                load_form(f, &p);
                alba_settings_clear(&p);
            }
        }
        if (!ok) {
            GtkWidget *message = gtk_message_dialog_new(GTK_WINDOW(f->a->dialog),
                GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                "%s", save ? _("Could not export preferences") : _("Could not import preferences"));
            gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(message), "%s",
                error ? error->message : _("Invalid or incompatible Alba profile."));
            g_signal_connect_swapped(message, "response", G_CALLBACK(gtk_widget_destroy), message);
            gtk_widget_show(message);
        }
    }
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

static void
choose_profile(GtkButton *button, Form *f)
{
    gboolean save = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "save"));
    GtkWidget *d = gtk_file_chooser_dialog_new(save ? _("Export preferences") : _("Import preferences"),
        GTK_WINDOW(f->a->dialog), save ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN,
        _("_Cancel"), GTK_RESPONSE_CANCEL, save ? _("_Export") : _("_Import"), GTK_RESPONSE_ACCEPT, NULL);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(d), TRUE);
    gtk_window_set_modal(GTK_WINDOW(d), TRUE);
    gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(d), TRUE);
    if (save) {
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "alba.ini");
    }
    g_signal_connect(d, "response", G_CALLBACK(profile_response), f);
    gtk_widget_show(d);
}

static void
reset_all(GtkButton *button, Form *f)
{
    load_form(f, NULL);
}

static void
advanced_tab(GtkWidget *g, Form *f)
{
    note(g, 0, _("Preferences files"), TRUE);
    note(g, 1, _("Export the current settings to an INI file. Favorites, launch history and custom image files are not included."), FALSE);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_grid_attach(GTK_GRID(g), row, 0, 2, 2, 1);
    GtkWidget *open = gtk_button_new_with_mnemonic(_("_Import…"));
    GtkWidget *save = gtk_button_new_with_mnemonic(_("_Export…"));
    gtk_container_add(GTK_CONTAINER(row), open);
    gtk_container_add(GTK_CONTAINER(row), save);
    g_object_set_data(G_OBJECT(save), "save", GINT_TO_POINTER(TRUE));
    g_signal_connect(open, "clicked", G_CALLBACK(choose_profile), f);
    g_signal_connect(save, "clicked", G_CALLBACK(choose_profile), f);
    note(g, 3, _("Defaults"), TRUE);
    GtkWidget *reset = gtk_button_new_with_mnemonic(_("_Reset all preferences"));
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), reset, 0, 4, 2, 1);
    g_signal_connect(reset, "clicked", G_CALLBACK(reset_all), f);
    note(g, 5, _("Review imported or reset settings before saving. Check the history limit in Behavior. Cancel discards these changes."), FALSE);
}

static void
save_dialog(GtkDialog *dialog, gint response, Form *f)
{
    XfconfChannel *ch = f->a->channel;
    if (response == GTK_RESPONSE_OK && ch) {
        Preferences p = draft(f);
        f->saved = TRUE;
        g_autofree gchar *components = alba_placement_encode(&p.placement);
        xfconf_channel_set_string(ch, "/components", components);
        xfconf_channel_set_string(ch, "/icon", p.panel.icon);
        xfconf_channel_set_string(ch, "/label", p.panel.label);
        for (guint i = 0; i < N_OPTIONS; i++) {
            const Option *o = &alba_options[i];
            gint v = *alba_value(&p, i);
            if (o->boolean)
                xfconf_channel_set_bool(ch, o->key, v);
            else
                xfconf_channel_set_int(ch, o->key, v);
        }
    }
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

void
alba_settings_show(Alba *a)
{
    alba_close(a);
    if (a->dialog) {
        gtk_window_present(GTK_WINDOW(a->dialog));
        return;
    }
    if (!a->channel || xfce_panel_plugin_get_locked(a->plugin))
        return;
    xfce_panel_plugin_block_menu(a->plugin);
    Form *f = g_new0(Form, 1);
    f->a = a;
    f->updating = TRUE;
    a->dialog = gtk_dialog_new_with_buttons(_("Alba Menu"), NULL, 0,
                                             _("_Cancel"), GTK_RESPONSE_CANCEL,
                                             _("_Save"), GTK_RESPONSE_OK, NULL);
    gtk_window_set_icon_name(GTK_WINDOW(a->dialog), ALBA_PANEL_ICON);
    gtk_window_set_default_size(GTK_WINDOW(a->dialog), 800, 590);
    gtk_dialog_set_default_response(GTK_DIALOG(a->dialog), GTK_RESPONSE_OK);
    xfce_panel_plugin_take_window(a->plugin, GTK_WINDOW(a->dialog));
    g_signal_connect(a->dialog, "response", G_CALLBACK(save_dialog), f);
    g_signal_connect(a->dialog, "destroy", G_CALLBACK(dialog_gone), a);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(a->dialog));
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(content), row, TRUE, TRUE, 0);
    GtkWidget *stack = gtk_stack_new();
    GtkWidget *sidebar = gtk_stack_sidebar_new();
    gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(sidebar), GTK_STACK(stack));
    gtk_box_pack_start(GTK_BOX(row), sidebar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), stack, TRUE, TRUE, 0);
    button_tab(tab(stack, _("Panel button")), f);
    appearance_tab(tab(stack, _("Appearance")), f);
    behavior_tab(tab(stack, _("Behavior")), f);
    components_tab(tab(stack, _("Component layout")), f);
    advanced_tab(tab(stack, _("Advanced")), f);
    g_object_set_data_full(G_OBJECT(a->dialog), "alba-form", f, g_free);
    load_form(f, &a->prefs);
    gtk_widget_show_all(a->dialog);
}
