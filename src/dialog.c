/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dialog.h"

GtkWidget *
form_field(GtkWidget *grid, gint row, const gchar *title, GtkWidget *control)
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

GtkWidget *
form_number(OptionId id)
{
    const Option *o = &alba_options[id];
    GtkWidget *s = gtk_spin_button_new_with_range(o->min, o->max, 1);
    gtk_widget_set_halign(s, GTK_ALIGN_END);
    g_signal_connect(s, "scroll-event", G_CALLBACK(scroll_control), NULL);
    return s;
}

void
form_spin(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *text)
{
    f->input[id] = form_field(grid, row, text, form_number(id));
}

void
form_check(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *title)
{
    f->input[id] = gtk_check_button_new_with_mnemonic(title);
    gtk_grid_attach(GTK_GRID(grid), f->input[id], 0, row, 2, 1);
}

GtkWidget *
form_choices(const gchar *const *labels)
{
    GtkWidget *combo = gtk_combo_box_text_new();
    for (guint i = 0; labels[i]; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), labels[i]);
    g_signal_connect(combo, "scroll-event", G_CALLBACK(scroll_control), NULL);
    return combo;
}

GtkWidget *
form_note(GtkWidget *g, gint row, const gchar *text, gboolean heading)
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

GtkWidget *
form_tab(GtkWidget *stack, const gchar *name)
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

gint
form_value(Form *f, OptionId id)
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

void
form_set_value(Form *f, OptionId id, gint v)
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
Preferences
form_draft(Form *f)
{
    Preferences p = {0};
    p.placement = f->placement;
    p.panel.icon = f->icon;
    p.panel.label = (gchar *)gtk_entry_get_text(GTK_ENTRY(f->label));
    for (guint i = 0; i < N_OPTIONS; i++)
        *alba_value(&p, i) = form_value(f, i);
    return p;
}
void
form_optional_row(GtkWidget *w, gint index, const gchar *text, gboolean visible)
{
    GtkComboBox *combo = GTK_COMBO_BOX(w);
    gboolean present = gtk_tree_model_iter_n_children(gtk_combo_box_get_model(combo), NULL) > index;
    if (present && !visible)
        gtk_combo_box_text_remove(GTK_COMBO_BOX_TEXT(w), index);
    else if (!present && visible)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), text);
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
    form_optional_row(f->input[START], RECENT, _("Recent"), TRUE);
    for (guint i = 0; i < N_OPTIONS; i++)
        form_set_value(f, i, p ? *alba_value(p, i) : alba_options[i].initial);
    f->updating = FALSE;
    form_update(NULL, f);
    form_refresh_components(NULL, f);
    alba_update_button(f->a);
}

static void
behavior_tab(GtkWidget *g, Form *f)
{
    f->input[START] = form_field(g, 0, _("Start _page"), form_choices((const gchar *[]){
        _("Home"), _("All applications"), _("Recent"), NULL }));
    f->input[ALPHABETICAL] = form_field(g, 1, _("Favorite order"), form_choices((const gchar *[]){
        _("Manual"), _("Alphabetical"), NULL }));
    form_note(g, 2, _("Switch back to manual order to recover your arrangement."), FALSE);
    f->input[FAVORITES_LIST] = form_field(g, 3, _("Favorites in Home"), form_choices((const gchar *[]){
        _("Grid"), _("List"), NULL }));
    form_check(f, HOME_RECENT, g, 4, _("Show recent applications in Home"));
    form_check(f, HOME_TITLES, g, 5, _("Show section titles in Home"));
    form_note(g, 6, _("History"), TRUE);
    form_check(f, REMEMBER, g, 7, _("_Remember applications launched from Alba"));
    form_spin(f, RECENT_LIMIT, g, 8, _("Recent applications"));
    form_note(g, 9, _("Only application IDs are stored. Saving a smaller limit removes the oldest entries. Turning history off clears it when you save."), FALSE);
    GtkWidget *clear = gtk_button_new_with_mnemonic(_("_Clear history now"));
    gtk_widget_set_halign(clear, GTK_ALIGN_START);
    gtk_widget_set_sensitive(clear, f->a->prefs.recent->len != 0);
    gtk_grid_attach(GTK_GRID(g), clear, 0, 10, 2, 1);
    g_signal_connect(clear, "clicked", G_CALLBACK(forget), f);
    g_signal_connect(f->input[REMEMBER], "toggled", G_CALLBACK(form_update), f);
    g_signal_connect(f->input[FAVORITES_LIST], "changed", G_CALLBACK(form_update), f);
    g_signal_connect(f->input[HOME_RECENT], "toggled", G_CALLBACK(form_update), f);
    g_signal_connect(f->input[START], "changed", G_CALLBACK(form_update), f);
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
            Preferences p = form_draft(f);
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
    form_note(g, 0, _("Preferences files"), TRUE);
    form_note(g, 1, _("Export the current settings to an INI file. Favorites, launch history and custom image files are not included."), FALSE);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_grid_attach(GTK_GRID(g), row, 0, 2, 2, 1);
    GtkWidget *open = gtk_button_new_with_mnemonic(_("_Import…"));
    GtkWidget *save = gtk_button_new_with_mnemonic(_("_Export…"));
    gtk_container_add(GTK_CONTAINER(row), open);
    gtk_container_add(GTK_CONTAINER(row), save);
    g_object_set_data(G_OBJECT(save), "save", GINT_TO_POINTER(TRUE));
    g_signal_connect(open, "clicked", G_CALLBACK(choose_profile), f);
    g_signal_connect(save, "clicked", G_CALLBACK(choose_profile), f);
    form_note(g, 3, _("Defaults"), TRUE);
    GtkWidget *reset = gtk_button_new_with_mnemonic(_("_Reset all preferences"));
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), reset, 0, 4, 2, 1);
    g_signal_connect(reset, "clicked", G_CALLBACK(reset_all), f);
    form_note(g, 5, _("Review imported or reset settings before saving. Check the history limit in Behavior. Cancel discards these changes."), FALSE);
}

static void
save_dialog(GtkDialog *dialog, gint response, Form *f)
{
    XfconfChannel *ch = f->a->channel;
    if (response == GTK_RESPONSE_OK && ch) {
        Preferences p = form_draft(f);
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
    form_button_tab(form_tab(stack, _("Panel button")), f);
    form_appearance_tab(form_tab(stack, _("Appearance")), f);
    behavior_tab(form_tab(stack, _("Behavior")), f);
    form_components_tab(form_tab(stack, _("Component layout")), f);
    advanced_tab(form_tab(stack, _("Advanced")), f);
    g_object_set_data_full(G_OBJECT(a->dialog), "alba-form", f, g_free);
    load_form(f, &a->prefs);
    gtk_widget_show_all(a->dialog);
}
