/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include "config.h"
#include "catalog.h"
#include <gtk/gtk.h>
#include <libxfce4panel/libxfce4panel.h>
#include <xfconf/xfconf.h>
#include <glib/gi18n-lib.h>

#include "options.h"

typedef struct {
    GtkWidget *box, *image, *label;
} AlbaButton;

typedef struct {
    XfcePanelPlugin *plugin;
    XfconfChannel *channel;
    Preferences prefs;
    AlbaCatalog *catalog;
    guint reload_id, settings_id, lists_id;
    gboolean dirty, syncing, editing, lists_dirty, home_valid, nav_valid, compact, can_configure;
    gint row_height;  /* tallest list row of the catalog, 0 if not measured */
    gchar *row_font;  /* font and resolution it was measured with */
    gboolean translucent, reshape; /* ARGB window; its style now needs the other visual */
    gint page;
    AlbaButton face;
    gdouble grid_fill;
    GtkWidget *button, *dialog, *window, *search, *user, *column;
    GtkWidget *views[2];   /* Recent applications and files in a bar or the column */
    GtkListStore *files;   /* recent files shown, until the next visit or close */
    GtkWidget *popover;    /* the open context menu */
    gboolean dropped_out;  /* the current drag gave its launcher to another program */
    gboolean dragging;     /* a drag started in the menu is under way */
    GtkWidget *column_last; /* weak: last focused item of the column */
    GtkWidget *column_from; /* weak: where the column was entered from */
    guint drop_id;         /* rebuild of Home after a favorite was dropped */
    GtkWidget *nav, *sidebar, *pages, *home, *home_scroll, *hint;
    GIcon *fallback;
    GHashTable *resolved_icons; /* requested GIcon -> resolved GIcon */
    GtkWidget *backdrop;
    GtkWidget *list, *title, *count, *empty, *empty_text, *first, *clear;
    GtkWidget *grid, *grid_scroll, *list_scroll, *switch_page;
    GtkTreeViewColumn *star_column;
    /* Model keys are the source arrays, valid for one catalog.
     * No model owns an AlbaApp. */
    GHashTable *models;
    GQueue icon_views;
    GPtrArray *recent_apps, *matches;
    GPtrArray *flow_apps; /* borrowed, at most one populated applications grid */
    GtkCssProvider *style, *hover;
    gchar *hover_theme; /* theme the hover fallback was chosen for */
} Alba;

enum { APP, ICON, TEXT, STAR, TIP, N_COLS };
GtkListStore *alba_new_store(void);
GtkListStore *alba_model_for(Alba *a, GPtrArray *apps, gboolean grid);
void alba_forget_model(Alba *a, GPtrArray **source);
void alba_clear_models(Alba *a);
void alba_update_models(Alba *a, AlbaApp *app);
GtkWidget *alba_nav_icon(const gchar *name, gint pixels);
GtkCellRenderer *alba_icon_cell(GtkIconSize size, gint xpad, gint ypad);
void alba_clear_file_icons(GtkWidget *window);
GIcon *alba_display_icon(Alba *a, AlbaApp *app);
const gchar *alba_tile_caption(AlbaApp *app);
gchar *alba_grid_caption(Alba *a, AlbaApp *app);
gchar *alba_list_markup(Alba *a, AlbaApp *app);
void alba_favorite_changed(Alba *a, AlbaApp *app);
void alba_icons_changed(Alba *a);
void alba_sync_lists(Alba *a);
void alba_settings_load(Alba *a);
void alba_settings_show(Alba *a);
GtkWidget *alba_components_preview(const Preferences *prefs);
const gchar *alba_component_title(gint id);
void alba_save_ids(Alba *a, gboolean favorites);
GtkWidget *alba_button_new(AlbaButton *view, gboolean preview);
gint alba_button_render(Alba *a, const ButtonPrefs *p, AlbaButton *preview);
void alba_update_button(Alba *a);
void alba_open(Alba *a);
void alba_close(Alba *a);
void alba_refresh(Alba *a);
void alba_destroy_menu(Alba *a);
void alba_resize(Alba *a);
void alba_schedule_reload(gpointer data);
