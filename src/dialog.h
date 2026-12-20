/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The preferences dialog. dialog.c builds the window, the shared controls
 * and the Behavior and Advanced pages; dialog-button.c the Panel button page;
 * dialog-layout.c the Appearance and Component layout pages. */
#pragma once
#include "alba.h"

typedef struct {
    Alba *a;
    GtkWidget *input[N_OPTIONS], *label, *choose, *actual, *preset, *summary;
    GtkWidget *diagram, *move[N_PARTS][2];
    Placement placement;
    AlbaButton preview;
    gchar *icon;
    gboolean updating, saved;
} Form;

/* Controls. Each page is a grid: a title in column 0, its control in 1. */
GtkWidget *form_field(GtkWidget *grid, gint row, const gchar *title, GtkWidget *control);
GtkWidget *form_number(OptionId id);
void form_spin(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *text);
void form_check(Form *f, OptionId id, GtkWidget *grid, gint row, const gchar *title);
GtkWidget *form_choices(const gchar *const *labels);
GtkWidget *form_note(GtkWidget *g, gint row, const gchar *text, gboolean heading);
GtkWidget *form_tab(GtkWidget *stack, const gchar *name);
void form_optional_row(GtkWidget *w, gint index, const gchar *text, gboolean visible);

/* Values as the form shows them, before saving. */
gint form_value(Form *f, OptionId id);
void form_set_value(Form *f, OptionId id, gint v);
Preferences form_draft(Form *f);

/* Pages. */
void form_button_tab(GtkWidget *g, Form *f);
void form_appearance_tab(GtkWidget *g, Form *f);
void form_components_tab(GtkWidget *g, Form *f);

/* Bring dependent controls, the layout name and the preview up to date. */
void form_update(GtkWidget *widget, Form *f);
void form_refresh_components(GtkWidget *widget, Form *f);
