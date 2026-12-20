/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Shared by the files that build the menu window. Not part of alba.h:
 * the plugin, the settings dialog and the tests do not need it. All menu
 * state lives in Alba. The module exports only the panel entry points. */
#pragma once
#include "alba.h"

typedef enum { APPS_GRID, FAVORITES_GRID, HOME_SHORTCUTS } GridKind;

/* Home lists span the whole width. Titles, hints and the favorites editor
 * start where the icons of the rows do: in the lightweight list, half the
 * tree view's horizontal separator (10) plus the icon cell's padding (6); in
 * the advanced list, the button border (1) plus its CSS padding (10). */
enum { HOME_INSET = 11 };

/* The recent files page. Not a row of the side navigation, whose indices
 * are the other pages. */
#define FILES_PAGE (-1)

/* Recent files rows add the file's URI to the application list columns. */
enum { URI = N_COLS, N_FILE_COLS };

/* See backdrop_only() in widgets.c. */
typedef struct {
    GtkStateFlags state;
    const gchar *font; /* interned */
    gdouble opacity;
} StyleMemo;

static inline void
add_class(GtkWidget *w, const gchar *name)
{
    gtk_style_context_add_class(gtk_widget_get_style_context(w), name);
}

static inline GtkWidget *
pack(GtkWidget *box, GtkWidget *w, gboolean expand)
{
    gtk_box_pack_start(GTK_BOX(box), w, expand, TRUE, 0);
    return w;
}

static inline GtkWidget *
box(GtkOrientation orientation, gint spacing, gint border)
{
    GtkWidget *w = gtk_box_new(orientation, spacing);
    gtk_container_set_border_width(GTK_CONTAINER(w), border);
    return w;
}

static inline void
truncate_label(GtkWidget *w)
{
    gtk_label_set_ellipsize(GTK_LABEL(w), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(w), 1);
    gtk_label_set_max_width_chars(GTK_LABEL(w), 1);
}

static inline void
reset_scroll(GtkWidget *sw)
{
    GtkAdjustment *v = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw));
    gtk_adjustment_set_value(v, gtk_adjustment_get_lower(v));
}

/* ALBA_DEBUG=1 in the panel's environment: trace openings, drags and focus
 * on stderr, each line with the seconds since the first one. */
gboolean alba_debugging(void);
gdouble alba_debug_time(void);
#define ALBA_DEBUG(...) G_STMT_START { if (alba_debugging()) { \
    g_printerr("alba %8.3f: ", alba_debug_time()); g_printerr(__VA_ARGS__); } } G_STMT_END

/* widgets.c: building blocks */
gboolean backdrop_only(GtkWidget *widget, StyleMemo *memo);
GtkWidget *label(const gchar *title, const gchar *css);
GtkWidget *symbol(const gchar *name, gint size);
GtkWidget *flat_button(const gchar *name, const gchar *tip, GCallback handler, Alba *a);
GtkWidget *scroll(GtkWidget *child);
void destroy_children(GtkWidget *w);

/* views.c: application lists, grids and buttons */
GtkWidget *new_list(Alba *a, gboolean shortcuts);
GtkWidget *new_grid(Alba *a, GridKind kind);
void alba_grid_width(GtkWidget *widget, gint available);
void fit_rows(Alba *a);
void fill_flow(Alba *a, GtkWidget *grid, GPtrArray *apps, GridKind kind);
void quick_list_padding(GtkWidget *widget);
void toggle_row(Alba *a, GtkTreeModel *model, GtkTreeIter *iter);
void activate_iter(Alba *a, GtkTreeModel *model, GtkTreeIter *iter);
void toggle_button_favorite(Alba *a, GtkWidget *b);
gboolean focus_item(GtkWidget *items, gboolean last);
void launch_first(Alba *a, GtkWidget *items);
gboolean items_menu(Alba *a, GtkWidget *items);

/* home.c: Home, favorites and their edit mode */
void fill_home(Alba *a);
void toggle_favorite(Alba *a, AlbaApp *app);
GPtrArray *recent_apps(Alba *a);
void edit_favorites(Alba *a, gboolean on);
gboolean can_move_favorite(Alba *a, AlbaApp *app, gint direction);
void move_favorite(Alba *a, AlbaApp *app, gint direction);
void place_favorite(Alba *a, const gchar *id, const gchar *target, gboolean after);

/* drag.c: drag and drop */
void drag_items(Alba *a, GtkWidget *items, gboolean favorites);
void drag_button(Alba *a, GtkWidget *button, gboolean favorite);

/* pages.c: navigation, result pages and search */
void build_nav(Alba *a, gboolean compact);
void nav_header(GtkListBoxRow *row, GtkListBoxRow *previous, gpointer data);
void nav_activated(GtkListBox *list, GtkListBoxRow *row, Alba *a);
void build_list(Alba *a);
void select_page(Alba *a, gint page);
void switch_page(GtkButton *button, Alba *a);
GtkWidget *switch_button(Alba *a, gboolean bottom);
void view_toggled(GtkToggleButton *button, Alba *a);
void search_changed(GtkEditable *entry, Alba *a);

/* files.c: recent files */
gboolean recent_files_enabled(GtkWidget *widget);
GtkListStore *recent_files_store(Alba *a);

/* keys.c */
gboolean key_pressed(GtkWidget *window, GdkEventKey *event, Alba *a);

/* components.c: bars, components and their placement */
GtkWidget *arrange(Alba *a, const Preferences *p, GtkWidget *root, GtkWidget *body);
void fit_user(GtkWidget *user, GtkWidget *bar, gint width);

/* menu.c: the window */
void launch(Alba *a, AlbaApp *app);
void quick_action(GtkButton *button, Alba *a);
void open_uri(Alba *a, const gchar *uri);
void show_message(Alba *a, const gchar *title, const gchar *detail);
void drag_shield(Alba *a, gboolean dragging);

/* actions.c: the context menu of an application */
void app_menu(Alba *a, AlbaApp *app, GtkWidget *widget, const GdkRectangle *rect);
void close_app_menu(Alba *a);
