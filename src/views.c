/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Application lists, grids and buttons, in both rendering profiles. */
#include "menu-private.h"

static void
launch_button(GtkButton *button, Alba *a)
{
    launch(a, g_object_get_data(G_OBJECT(button), "app"));
}

/* Keep the cell renderers theme- and scale-aware. */
static GtkIconSize
app_icon_size(Alba *a)
{
    static const GtkIconSize sizes[] = { GTK_ICON_SIZE_MENU, GTK_ICON_SIZE_LARGE_TOOLBAR,
                                         GTK_ICON_SIZE_DND, GTK_ICON_SIZE_DIALOG };
    return sizes[a->prefs.app_size];
}

void
alba_favorite_changed(Alba *a, AlbaApp *app)
{
    if (!app)
        return;
    alba_update_models(a, app);
    guint index;
    if (a->flow_apps && g_ptr_array_find(a->flow_apps, app, &index)) {
        GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(a->grid), index);
        GtkWidget *button = gtk_bin_get_child(GTK_BIN(child));
        g_autofree gchar *caption = alba_grid_caption(a, app);
        gtk_label_set_text(g_object_get_data(G_OBJECT(button), "caption"), caption);
    }
}

void
toggle_button_favorite(Alba *a, GtkWidget *b)
{
    toggle_favorite(a, g_object_get_data(G_OBJECT(b), "app"));
}

/* Context menus: a right click opens one at the pointer, and the Menu key
 * or Shift+F10 (GtkWidget::popup-menu) at the focused item. */
static gboolean
tile_click(GtkWidget *b, GdkEventButton *event, Alba *a)
{
    if (!gdk_event_triggers_context_menu((GdkEvent *)event))
        return FALSE;
    gtk_widget_grab_focus(b);
    GdkRectangle at = { (gint)event->x, (gint)event->y, 1, 1 };
    app_menu(a, g_object_get_data(G_OBJECT(b), "app"), b, &at);
    return TRUE;
}

static gboolean
tile_popup(GtkWidget *b, Alba *a)
{
    app_menu(a, g_object_get_data(G_OBJECT(b), "app"), b, NULL);
    return TRUE;
}

static void
bind_button(Alba *a, GtkWidget *button, GtkWidget *icon, GtkWidget *name,
            AlbaApp *app, GridKind kind)
{
    g_autofree gchar *caption = kind == APPS_GRID ? alba_grid_caption(a, app) : NULL;
    const gchar *title = caption ? caption : (kind == FAVORITES_GRID ? alba_tile_caption(app) : app->name);
    const gchar *detail = kind == APPS_GRID ? _("Right-click for options. Ctrl+D adds or removes the favorite.")
                                            : app->description;
    g_autofree gchar *tip = *detail ? g_strdup_printf("%s\n%s", app->name, detail) : g_strdup(app->name);
    g_object_set_data(G_OBJECT(button), "app", app);
    GIcon *next = alba_display_icon(a, app);
    GIcon *current = NULL;
    if (gtk_image_get_storage_type(GTK_IMAGE(icon)) == GTK_IMAGE_GICON)
        gtk_image_get_gicon(GTK_IMAGE(icon), &current, NULL);
    if (!current || !g_icon_equal(current, next))
        gtk_image_set_from_gicon(GTK_IMAGE(icon), next, app_icon_size(a));
    gtk_label_set_text(GTK_LABEL(name), title);
    gtk_widget_set_tooltip_text(button, tip);
    atk_object_set_name(gtk_widget_get_accessible(button), app->name);
}

static GtkWidget *
app_button(Alba *a, AlbaApp *app, GridKind kind)
{
    static const gchar *const buttons[] = { "alba-app-tile", "alba-favorite-tile", "alba-quick-tile" };
    static const gchar *const images[] = { "alba-app-icon", "alba-favorite-icon", "alba-quick-icon" };
    static const gchar *const labels[] = { "alba-app-label", "alba-favorite-label", "alba-quick-label" };
    gboolean tile = kind != HOME_SHORTCUTS;
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    add_class(b, buttons[kind]);
    if (kind != APPS_GRID)
        add_class(b, tile ? "tile" : "quick");
    GtkWidget *line = box(tile ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, tile ? 7 : 12, 0);
    GtkWidget *icon = gtk_image_new();
    add_class(icon, images[kind]);
    if (kind == FAVORITES_GRID)
        gtk_image_set_pixel_size(GTK_IMAGE(icon), a->prefs.tile_size);
    pack(line, icon, FALSE);
    /* A plain label: buttons are created and dropped by the hundred, where
     * AlbaLabel's style check costs more than the relayout it avoids. */
    GtkWidget *name = pack(line, gtk_label_new(NULL), TRUE);
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    add_class(name, labels[kind]);
    truncate_label(name);
    if (tile) {
        gtk_widget_set_size_request(b, 100, -1);
        gtk_label_set_xalign(GTK_LABEL(name), 0.5);
        gtk_label_set_yalign(GTK_LABEL(name), 0);
        gtk_label_set_justify(GTK_LABEL(name), GTK_JUSTIFY_CENTER);
        /* Avoid changing the column count when a star is added. The label
         * still expands to the entire width assigned to its button. */
        gtk_label_set_max_width_chars(GTK_LABEL(name), kind == APPS_GRID ? 8 : 12);
        gtk_label_set_line_wrap(GTK_LABEL(name), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(name), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(GTK_LABEL(name), 2);
    }
    gtk_container_add(GTK_CONTAINER(b), line);
    if (kind == APPS_GRID) {
        g_object_set_data(G_OBJECT(b), "caption", name);
        g_object_set_data(G_OBJECT(b), "app-icon", icon);
    }
    g_signal_connect(b, "button-press-event", G_CALLBACK(tile_click), a);
    g_signal_connect(b, "popup-menu", G_CALLBACK(tile_popup), a);
    bind_button(a, b, icon, name, app, kind);
    drag_button(a, b, FALSE);
    g_signal_connect(b, "clicked", G_CALLBACK(launch_button), a);
    return b;
}

void
toggle_row(Alba *a, GtkTreeModel *model, GtkTreeIter *iter)
{
    AlbaApp *app = NULL;
    gtk_tree_model_get(model, iter, APP, &app, -1);
    if (app) /* A recent file is no favorite. */
        toggle_favorite(a, app);
}

/* An application row launches it. A recent file row opens the file. */
void
activate_iter(Alba *a, GtkTreeModel *model, GtkTreeIter *iter)
{
    AlbaApp *app = NULL;
    gtk_tree_model_get(model, iter, APP, &app, -1);
    if (app) {
        launch(a, app);
    } else if (gtk_tree_model_get_n_columns(model) > URI) {
        g_autofree gchar *uri = NULL;
        gtk_tree_model_get(model, iter, URI, &uri, -1);
        if (uri)
            open_uri(a, uri);
    }
}

static void
launch_path(Alba *a, GtkTreeModel *model, GtkTreePath *path)
{
    GtkTreeIter iter;
    if (model && gtk_tree_model_get_iter(model, &iter, path))
        activate_iter(a, model, &iter);
}

static void
activate(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *col, Alba *a)
{
    GtkTreeModel *model = gtk_tree_view_get_model(view);
    GtkTreeIter iter;
    if (model && col == a->star_column && gtk_tree_model_get_iter(model, &iter, path)) {
        toggle_row(a, model, &iter);
        gtk_tree_view_set_cursor(view, path, gtk_tree_view_get_column(view, 0), FALSE);
    } else {
        launch_path(a, model, path);
    }
}

static void
grid_activated(GtkIconView *view, GtkTreePath *path, Alba *a)
{
    launch_path(a, gtk_icon_view_get_model(view), path);
}

static AlbaApp *
app_at(GtkTreeModel *model, GtkTreePath *path)
{
    GtkTreeIter iter;
    AlbaApp *app = NULL;
    if (model && path && gtk_tree_model_get_iter(model, &iter, path))
        gtk_tree_model_get(model, &iter, APP, &app, -1);
    return app;
}

static gboolean
item_menu(Alba *a, GtkIconView *view, GtkTreePath *path)
{
    AlbaApp *app = app_at(gtk_icon_view_get_model(view), path);
    GdkRectangle rect;
    if (!app || !gtk_icon_view_get_cell_rect(view, path, NULL, &rect))
        return FALSE;
    app_menu(a, app, GTK_WIDGET(view), &rect);
    return TRUE;
}

static gboolean
grid_click(GtkIconView *view, GdkEventButton *event, Alba *a)
{
    if (!gdk_event_triggers_context_menu((GdkEvent *)event))
        return FALSE;
    g_autoptr(GtkTreePath) path = gtk_icon_view_get_path_at_pos(view, event->x, event->y);
    if (path) {
        gtk_widget_grab_focus(GTK_WIDGET(view));
        gtk_icon_view_set_cursor(view, path, NULL, FALSE);
        gtk_icon_view_unselect_all(view);
        gtk_icon_view_select_path(view, path);
        item_menu(a, view, path);
    }
    return TRUE;
}

static gboolean
grid_popup(GtkIconView *view, Alba *a)
{
    g_autoptr(GtkTreePath) path = NULL;
    return gtk_icon_view_get_cursor(view, &path, NULL) && item_menu(a, view, path);
}

/* Point at the row, at x if it is known (widget coordinates), or at the
 * start of the row's text. */
static gboolean
row_menu(Alba *a, GtkTreeView *view, GtkTreePath *path, gint x)
{
    AlbaApp *app = app_at(gtk_tree_view_get_model(view), path);
    if (!app)
        return FALSE;
    GdkRectangle rect;
    gint left, top;
    gtk_tree_view_get_cell_area(view, path, gtk_tree_view_get_column(view, 0), &rect);
    gtk_tree_view_convert_bin_window_to_widget_coords(view, rect.x, rect.y, &left, &top);
    GdkRectangle at = { x >= 0 ? x : left + 48, top, 1, rect.height };
    app_menu(a, app, GTK_WIDGET(view), &at);
    return TRUE;
}

static gboolean
list_click(GtkTreeView *view, GdkEventButton *event, Alba *a)
{
    if (!gdk_event_triggers_context_menu((GdkEvent *)event) || event->window != gtk_tree_view_get_bin_window(view))
        return FALSE;
    g_autoptr(GtkTreePath) path = NULL;
    if (!gtk_tree_view_get_path_at_pos(view, event->x, event->y, &path, NULL, NULL, NULL))
        return TRUE;
    gint x, y;
    gtk_tree_view_convert_bin_window_to_widget_coords(view, event->x, event->y, &x, &y);
    gtk_widget_grab_focus(GTK_WIDGET(view));
    gtk_tree_view_set_cursor(view, path, NULL, FALSE);
    row_menu(a, view, path, x);
    return TRUE;
}

static gboolean
list_popup(GtkTreeView *view, Alba *a)
{
    GtkTreeModel *model;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(gtk_tree_view_get_selection(view), &model, &iter))
        return FALSE;
    g_autoptr(GtkTreePath) path = gtk_tree_model_get_path(model, &iter);
    return row_menu(a, view, path, -1);
}

/* For the Menu key while the search keeps the focus. */
gboolean
items_menu(Alba *a, GtkWidget *items)
{
    if (GTK_IS_TREE_VIEW(items))
        return list_popup(GTK_TREE_VIEW(items), a);
    if (GTK_IS_ICON_VIEW(items))
        return grid_popup(GTK_ICON_VIEW(items), a);
    return FALSE;
}

/* GtkIconView lays out its cells in the default size-allocate handler.
 * Changing item-width afterwards invalidates the cells it just placed.
 * Set the width before chaining up so the first draw uses the final grid. */
typedef struct {
    GtkIconView parent;
    GtkCellRenderer *text;
    StyleMemo memo; /* see alba_grid_style_updated() */
} AlbaGrid;

typedef GtkIconViewClass AlbaGridClass;
G_DEFINE_TYPE(AlbaGrid, alba_grid, GTK_TYPE_ICON_VIEW)

void
alba_grid_width(GtkWidget *widget, gint available)
{
    GtkIconView *view = GTK_ICON_VIEW(widget);
    /* The 108 px target includes item padding. */
    gint gap = gtk_icon_view_get_column_spacing(view);
    gint room = available - 2 * gtk_icon_view_get_margin(view) + gap;
    gint slots = MAX(1, room / (108 + gap));
    gint width = MAX(60, room / slots - gap - 2 * gtk_icon_view_get_item_padding(view));
    if (gtk_icon_view_get_item_width(view) != width) {
        gtk_icon_view_set_item_width(view, width);
        g_object_set(((AlbaGrid *)widget)->text, "wrap-width", width - 4, NULL);
    }
}

static void
alba_grid_size_allocate(GtkWidget *widget, GtkAllocation *allocation)
{
    alba_grid_width(widget, allocation->width);
    GTK_WIDGET_CLASS(alba_grid_parent_class)->size_allocate(widget, allocation);
}

static void
favorite_selection_changed(GtkIconView *view, Alba *a)
{
    /* The viewport scrolls all of Home. Moving the cursor within an
     * embedded icon view does not move that outer adjustment by itself. */
    g_autoptr(GtkTreePath) path = NULL;
    GdkRectangle rect;
    gint y;
    if (gtk_widget_has_focus(GTK_WIDGET(view)) &&
        gtk_icon_view_get_cursor(view, &path, NULL) &&
        gtk_icon_view_get_cell_rect(view, path, NULL, &rect) &&
        gtk_widget_translate_coordinates(GTK_WIDGET(view), gtk_widget_get_parent(a->home),
                                         0, rect.y, NULL, &y)) {
        GtkAdjustment *v = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(a->home_scroll));
        gdouble top = gtk_adjustment_get_value(v) + y;
        gtk_adjustment_clamp_page(v, top, top + rect.height);
    }
}

static void
alba_grid_width_for_height(GtkWidget *widget, gint height, gint *minimum, gint *natural)
{
    /* Home scrolls vertically as a whole. GtkViewport asks how wide the
     * grid must be for a short allocation, which otherwise forces all
     * favorites onto one line. Allow wrapping down to a single column. */
    GTK_WIDGET_CLASS(alba_grid_parent_class)->get_preferred_width(widget, minimum, natural);
}

/* See backdrop_only(). */
static void
alba_grid_style_updated(GtkWidget *widget)
{
    if (backdrop_only(widget, &((AlbaGrid *)widget)->memo))
        gtk_widget_queue_draw(widget);
    else
        GTK_WIDGET_CLASS(alba_grid_parent_class)->style_updated(widget);
}

static void
alba_grid_class_init(AlbaGridClass *klass)
{
    GTK_WIDGET_CLASS(klass)->size_allocate = alba_grid_size_allocate;
    GTK_WIDGET_CLASS(klass)->get_preferred_width_for_height = alba_grid_width_for_height;
    GTK_WIDGET_CLASS(klass)->style_updated = alba_grid_style_updated;
}

static void
alba_grid_init(AlbaGrid *grid)
{
}

/* GtkCellRendererPixbuf takes a stock size, not a pixel size. Register once
 * per requested size (24..64) so GTK retains theme, scale and symbolic support. */
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static GtkIconSize
favorite_icon_size(gint pixels)
{
    gchar name[32];
    g_snprintf(name, sizeof name, "alba-favorite-%d", pixels);
    GtkIconSize size = gtk_icon_size_from_name(name);
    return size ? size : gtk_icon_size_register(name, pixels, pixels);
}
G_GNUC_END_IGNORE_DEPRECATIONS

GtkWidget *
new_grid(Alba *a, GridKind kind)
{
    if (a->prefs.render_profile == ALBA_CUSTOMIZABLE) {
        GtkWidget *flow = gtk_flow_box_new();
        GtkFlowBox *view = GTK_FLOW_BOX(flow);
        gtk_flow_box_set_selection_mode(view, GTK_SELECTION_NONE);
        gtk_flow_box_set_homogeneous(view, TRUE);
        gtk_flow_box_set_min_children_per_line(view, 1);
        gtk_flow_box_set_max_children_per_line(view, kind == HOME_SHORTCUTS ? 1 : 32);
        gtk_flow_box_set_row_spacing(view, a->prefs.spacing);
        gtk_flow_box_set_column_spacing(view, a->prefs.spacing);
        gtk_widget_set_valign(flow, GTK_ALIGN_START);
        return flow;
    }

    GtkIconView *view = g_object_new(alba_grid_get_type(), NULL);
    gtk_icon_view_set_activate_on_single_click(view, TRUE);
    gtk_icon_view_set_row_spacing(view, a->prefs.spacing);
    gtk_icon_view_set_column_spacing(view, a->prefs.spacing);
    gtk_icon_view_set_tooltip_column(view, TIP);
    GtkCellLayout *cells = GTK_CELL_LAYOUT(view);
    GtkIconSize size = kind == FAVORITES_GRID ? favorite_icon_size(a->prefs.tile_size) : app_icon_size(a);
    GtkCellRenderer *icon = alba_icon_cell(size, 0, 0);
    gtk_cell_layout_pack_start(cells, icon, FALSE);
    gtk_cell_layout_add_attribute(cells, icon, "gicon", ICON);
    GtkCellRenderer *text = gtk_cell_renderer_text_new();
    ((AlbaGrid *)view)->text = text;
    g_object_set(text, "alignment", PANGO_ALIGN_CENTER, "xalign", 0.5f, "yalign", 0.0f,
                 "wrap-mode", PANGO_WRAP_WORD_CHAR, "width-chars", 1, NULL);
    if (kind == FAVORITES_GRID) {
        gint width = 108 - 2 * gtk_icon_view_get_item_padding(view);
        gtk_icon_view_set_item_width(view, width);
        /* One line, cut with an ellipsis. No height fixed from the font
         * (gtk_cell_renderer_text_set_fixed_height_from_font): GTK 3 takes
         * that measure on the first draw and, in that draw, skips centering,
         * so the first tile's name came out against the left edge. */
        g_object_set(text, "wrap-width", width - 4, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    }
    gtk_cell_layout_pack_start(cells, text, TRUE);
    gtk_cell_layout_add_attribute(cells, text, "text", TEXT);
    g_signal_connect(view, "item-activated", G_CALLBACK(grid_activated), a);
    g_signal_connect(view, "button-press-event", G_CALLBACK(grid_click), a);
    g_signal_connect(view, "popup-menu", G_CALLBACK(grid_popup), a);
    if (kind != APPS_GRID)
        g_signal_connect(view, "selection-changed", G_CALLBACK(favorite_selection_changed), a);
    drag_items(a, GTK_WIDGET(view), FALSE);
    return GTK_WIDGET(view);
}

/* Home shortcuts in the lightweight profile. Their cells have no CSS nodes,
 * so the list reads the vertical padding of its rows from gtk.css:
 *   treeview#alba-quick { -AlbaQuickList-row-padding: 2; }
 * -1 keeps the padding derived from the Spacing preference. */
typedef GtkTreeView AlbaQuickList;
typedef GtkTreeViewClass AlbaQuickListClass;
G_DEFINE_TYPE(AlbaQuickList, alba_quick_list, GTK_TYPE_TREE_VIEW)

static gboolean
set_cell_ypad(GtkCellRenderer *cell, gint ypad)
{
    gint xpad, old, width, height;
    gtk_cell_renderer_get_padding(cell, &xpad, &old);
    if (old == ypad)
        return FALSE;
    gtk_cell_renderer_get_fixed_size(cell, &width, &height);
    if (height >= 0)
        gtk_cell_renderer_set_fixed_size(cell, width, height - 2 * old + 2 * ypad);
    gtk_cell_renderer_set_padding(cell, xpad, ypad);
    return TRUE;
}

void
quick_list_padding(GtkWidget *widget)
{
    GtkCellRenderer *icon = g_object_get_data(G_OBJECT(widget), "alba-icon");
    GtkCellRenderer *text = g_object_get_data(G_OBJECT(widget), "alba-text");
    if (!icon || !text)
        return;
    gint spacing = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "alba-spacing"));
    gint padding;
    gtk_widget_style_get(widget, "row-padding", &padding, NULL);
    gboolean changed = set_cell_ypad(icon, padding < 0 ? spacing : padding);
    changed |= set_cell_ypad(text, padding < 0 ? spacing + 2 : padding);
    /* Drop the cached row heights. There are three rows at most. */
    if (changed)
        gtk_tree_view_columns_autosize(GTK_TREE_VIEW(widget));
}

static void
alba_quick_list_style_updated(GtkWidget *widget)
{
    GTK_WIDGET_CLASS(alba_quick_list_parent_class)->style_updated(widget);
    quick_list_padding(widget);
}

static void
alba_quick_list_class_init(AlbaQuickListClass *klass)
{
    GtkWidgetClass *widget = GTK_WIDGET_CLASS(klass);
    widget->style_updated = alba_quick_list_style_updated;
    gtk_widget_class_install_style_property(widget,
        g_param_spec_int("row-padding", "Row padding", "Vertical padding of each Home shortcut row",
                         -1, 32, -1, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));
}

static void
alba_quick_list_init(AlbaQuickList *list)
{
}

/* In fixed height mode GTK sizes every row like the first one, instead of
 * measuring all rows whenever the list gets a model: on every key typed in
 * the search. Give each row the height of the tallest one in the catalog,
 * measured once per catalog and font, so no name or description is cut. */
void
fit_rows(Alba *a)
{
    if (a->row_height > 0)
        return;
    GtkCellRenderer *text = g_object_get_data(G_OBJECT(a->list), "alba-row-text");
    gtk_cell_renderer_set_fixed_size(text, -1, -1);
    /* Recent files have a second line whenever descriptions are on, even if
     * no application has a description, or there are none. */
    gint tallest = 1;
    guint apps = a->catalog ? a->catalog->apps->len : 0;
    for (guint i = 0; i <= apps; i++) {
        g_autofree gchar *markup = i < apps ? alba_list_markup(a, a->catalog->apps->pdata[i])
            : g_strdup(a->prefs.descriptions ? "<b>Ág</b>\n<small>Ág</small>" : "Ág");
        gint height;
        g_object_set(text, "markup", markup, NULL);
        gtk_cell_renderer_get_preferred_height(text, a->list, NULL, &height);
        tallest = MAX(tallest, height);
    }
    g_object_set(text, "markup", NULL, NULL);
    gtk_cell_renderer_set_fixed_size(text, -1, tallest);
    a->row_height = tallest;
    /* Drop the row height kept for the previous font or catalog. */
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(a->list), FALSE);
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(a->list), TRUE);
}

/* Measure again only for another font or resolution, not on :backdrop. */
static void
list_style(GtkWidget *list, Alba *a)
{
    GtkStyleContext *style = gtk_widget_get_style_context(list);
    PangoFontDescription *description = NULL;
    gtk_style_context_get(style, gtk_style_context_get_state(style), "font", &description, NULL);
    g_autofree gchar *name = description ? pango_font_description_to_string(description) : NULL;
    g_clear_pointer(&description, pango_font_description_free);
    g_autofree gchar *font = g_strdup_printf("%s@%g", name ? name : "",
                                             gdk_screen_get_resolution(gtk_widget_get_screen(list)));
    if (g_strcmp0(font, a->row_font) == 0)
        return;
    g_free(a->row_font);
    a->row_font = g_steal_pointer(&font);
    a->row_height = 0;
    if (gtk_tree_view_get_model(GTK_TREE_VIEW(list)))
        fit_rows(a);
}

GtkWidget *
new_list(Alba *a, gboolean shortcuts)
{
    GtkTreeView *view = GTK_TREE_VIEW(shortcuts ? g_object_new(alba_quick_list_get_type(), NULL)
                                                : gtk_tree_view_new());
    gtk_tree_view_set_headers_visible(view, FALSE);
    gtk_tree_view_set_enable_search(view, FALSE);
    gtk_tree_view_set_activate_on_single_click(view, TRUE);
    gtk_tree_view_set_tooltip_column(view, TIP);
    gtk_tree_selection_set_mode(gtk_tree_view_get_selection(view), GTK_SELECTION_BROWSE);

    GtkTreeViewColumn *main = gtk_tree_view_column_new();
    gtk_tree_view_column_set_expand(main, TRUE);
    gtk_tree_view_column_set_sizing(main, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(main, 100);
    gtk_tree_view_column_set_spacing(main, 10);
    GtkCellRenderer *icon = alba_icon_cell(app_icon_size(a), 6, a->prefs.spacing);
    gtk_tree_view_column_pack_start(main, icon, FALSE);
    gtk_tree_view_column_add_attribute(main, icon, "gicon", ICON);
    GtkCellRenderer *text = gtk_cell_renderer_text_new();
    g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END, "ypad", a->prefs.spacing + 2, "width-chars", 1, NULL);
    gtk_tree_view_column_pack_start(main, text, TRUE);
    gtk_tree_view_column_add_attribute(main, text, "markup", TEXT);
    gtk_tree_view_append_column(view, main);

    g_signal_connect(view, "row-activated", G_CALLBACK(activate), a);
    g_signal_connect(view, "button-press-event", G_CALLBACK(list_click), a);
    g_signal_connect(view, "popup-menu", G_CALLBACK(list_popup), a);
    if (shortcuts) {
        g_object_set_data(G_OBJECT(view), "alba-icon", icon);
        g_object_set_data(G_OBJECT(view), "alba-text", text);
        g_object_set_data(G_OBJECT(view), "alba-spacing", GINT_TO_POINTER(a->prefs.spacing));
        drag_items(a, GTK_WIDGET(view), FALSE);
        return GTK_WIDGET(view);
    }

    GtkCellRenderer *star = gtk_cell_renderer_pixbuf_new();
    g_object_set(star, "stock-size", GTK_ICON_SIZE_MENU, NULL);
    gint width, height;
    if (gtk_icon_size_lookup(GTK_ICON_SIZE_MENU, &width, &height))
        gtk_cell_renderer_set_fixed_size(star, width, height);
    a->star_column = gtk_tree_view_column_new_with_attributes(_("Favorite"), star, "icon-name", STAR, NULL);
    gtk_tree_view_column_set_sizing(a->star_column, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(a->star_column, 46);
    gtk_tree_view_append_column(view, a->star_column);
    g_object_set_data(G_OBJECT(view), "alba-row-text", text);
    gtk_tree_view_set_fixed_height_mode(view, TRUE);
    g_signal_connect_after(view, "style-updated", G_CALLBACK(list_style), a);
    drag_items(a, GTK_WIDGET(view), FALSE);
    return GTK_WIDGET(view);
}

void
fill_flow(Alba *a, GtkWidget *grid, GPtrArray *apps, GridKind kind)
{
    /* The advanced profile has one results grid. Rebind its buttons in
     * display order and hide the surplus instead of destroying it, so going
     * from a category to All and back neither creates nor destroys hundreds
     * of buttons. The pool never outgrows the largest page, All, and lives
     * until the catalog or the menu is rebuilt. See hidden() in menu.c. */
    guint i = 0;
    if (kind == APPS_GRID && a->flow_apps) {
        GPtrArray *shown = a->flow_apps;
        g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(grid));
        for (GList *l = children; l; l = l->next, i++) {
            if (i >= apps->len) {
                gtk_widget_hide(l->data);
                continue;
            }
            GtkWidget *button = gtk_bin_get_child(GTK_BIN(l->data));
            if (i >= shown->len || apps->pdata[i] != shown->pdata[i])
                bind_button(a, button, g_object_get_data(G_OBJECT(button), "app-icon"),
                            g_object_get_data(G_OBJECT(button), "caption"), apps->pdata[i], kind);
            gtk_widget_show(l->data);
        }
    }
    for (; i < apps->len; i++) {
        GtkWidget *button = app_button(a, apps->pdata[i], kind);
        gtk_flow_box_insert(GTK_FLOW_BOX(grid), button, -1);
        /* One focus stop per tile. The button handles launch and CSS states. */
        GtkWidget *child = gtk_widget_get_parent(button);
        gtk_widget_set_can_focus(child, FALSE);
        gtk_widget_show_all(child);
    }
}

static GtkTreeModel *
items_model(GtkWidget *items)
{
    return GTK_IS_ICON_VIEW(items) ? gtk_icon_view_get_model(GTK_ICON_VIEW(items))
                                   : gtk_tree_view_get_model(GTK_TREE_VIEW(items));
}

gboolean
focus_item(GtkWidget *items, gboolean last)
{
    if (GTK_IS_FLOW_BOX(items)) {
        GtkFlowBoxChild *child;
        if (last) {
            /* Skip the hidden buttons kept for reuse after the last one. */
            g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(items));
            GList *l = g_list_last(children);
            while (l && !gtk_widget_get_visible(l->data))
                l = l->prev;
            if (!l)
                return FALSE;
            child = l->data;
        } else {
            child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(items), 0);
        }
        if (!child)
            return FALSE;
        gtk_widget_grab_focus(gtk_bin_get_child(GTK_BIN(child)));
        return TRUE;
    }
    GtkTreeModel *model = items_model(items);
    gint n = model ? gtk_tree_model_iter_n_children(model, NULL) : 0;
    if (!n)
        return FALSE;
    g_autoptr(GtkTreePath) path = gtk_tree_path_new_from_indices(last ? n - 1 : 0, -1);
    gtk_widget_grab_focus(items);
    if (GTK_IS_ICON_VIEW(items)) {
        gtk_icon_view_set_cursor(GTK_ICON_VIEW(items), path, NULL, FALSE);
        gtk_icon_view_select_path(GTK_ICON_VIEW(items), path);
        gtk_icon_view_scroll_to_path(GTK_ICON_VIEW(items), path, FALSE, 0, 0);
    } else {
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(items), path, NULL, FALSE);
    }
    return TRUE;
}

void
launch_first(Alba *a, GtkWidget *items)
{
    if (GTK_IS_FLOW_BOX(items)) {
        GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(items), 0);
        if (child)
            gtk_button_clicked(GTK_BUTTON(gtk_bin_get_child(GTK_BIN(child))));
        return;
    }
    g_autoptr(GtkTreePath) path = gtk_tree_path_new_first();
    launch_path(a, items_model(items), path);
}
