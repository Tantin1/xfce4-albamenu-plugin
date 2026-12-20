/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dialog.h"
#include <exo/exo.h>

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
    ButtonPrefs b = form_draft(f).panel;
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
        form_set_value(f, i, alba_options[i].initial);
    f->updating = FALSE;
    alba_update_button(f->a);
}

void
form_button_tab(GtkWidget *g, Form *f)
{
    GtkWidget *sample = form_field(g, 0, _("Preview"), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8));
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
    f->input[MODE] = form_field(g, 1, _("_Show"), form_choices((const gchar *[]){
        _("Icon only"), _("Text only"), _("Icon and text"), NULL }));
    f->choose = form_field(g, 2, _("_Icon"), gtk_button_new_with_mnemonic(_("_Choose icon…")));
    g_signal_connect(f->choose, "clicked", G_CALLBACK(choose_icon), f);

    GtkWidget *sizing = form_field(g, 3, _("Icon si_ze (px)"), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10));
    f->input[AUTOMATIC] = form_choices((const gchar *[]){ _("Automatic"), _("Manual"), NULL });
    gtk_box_pack_start(GTK_BOX(sizing), f->input[AUTOMATIC], TRUE, TRUE, 0);
    f->input[SIZE] = form_number(SIZE);
    gtk_widget_set_no_show_all(f->input[SIZE], TRUE);
    gtk_box_pack_end(GTK_BOX(sizing), f->input[SIZE], FALSE, FALSE, 0);
    f->label = form_field(g, 4, _("_Text"), gtk_entry_new());
    gtk_entry_set_max_length(GTK_ENTRY(f->label), 48);
    gtk_entry_set_placeholder_text(GTK_ENTRY(f->label), "Alba");
    form_spin(f, PADDING, g, 5, _("Side _padding (px)"));
    form_spin(f, GAP, g, 6, _("Icon–text _gap (px)"));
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
