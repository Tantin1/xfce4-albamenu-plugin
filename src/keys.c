/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keyboard handling of the menu window.
 *
 * The window has zones: the search, the categories, the content (the page of
 * applications or files), the right column, the Home/All button and the
 * buttons of the bars. Tab and Shift+Tab go through them in that order, one
 * stop per zone except the bars, where each button is one. Left and Right go
 * to the zone beside, as laid out on screen; within a grid they first move
 * between items. Up and Down stay within the column. */
#include "menu-private.h"
#include <string.h>

typedef enum { ZONE_SEARCH, ZONE_NAV, ZONE_CONTENT, ZONE_COLUMN, ZONE_SWITCH, ZONE_BARS, ZONE_NONE } Zone;

static gboolean
usable(GtkWidget *w)
{
    return w && gtk_widget_is_visible(w) && gtk_widget_is_sensitive(w) && gtk_widget_get_mapped(w);
}

static Zone
zone_of(Alba *a, GtkWidget *focus)
{
    if (!focus)
        return ZONE_NONE;
    if (focus == a->search)
        return ZONE_SEARCH;
    if (a->switch_page && (focus == a->switch_page || gtk_widget_is_ancestor(focus, a->switch_page)))
        return ZONE_SWITCH;
    if (a->column && gtk_widget_is_ancestor(focus, a->column))
        return ZONE_COLUMN;
    if (gtk_widget_is_ancestor(focus, a->nav))
        return ZONE_NAV;
    if (gtk_widget_is_ancestor(focus, a->pages))
        return ZONE_CONTENT;
    return ZONE_BARS;
}

/* The list, grid or button grid that holds the focus in the content. */
static GtkWidget *
items_of(GtkWidget *focus)
{
    for (GtkWidget *w = focus; w; w = gtk_widget_get_parent(w))
        if (GTK_IS_TREE_VIEW(w) || GTK_IS_ICON_VIEW(w) || GTK_IS_FLOW_BOX(w))
            return w;
    return NULL;
}

/* The buttons of the column, top to bottom. */
static GList *
column_items(Alba *a)
{
    GList *items = NULL;
    g_autoptr(GList) children = a->column ? gtk_container_get_children(GTK_CONTAINER(a->column)) : NULL;
    for (GList *l = children; l; l = l->next)
        if (GTK_IS_BUTTON(l->data) && usable(l->data))
            items = g_list_append(items, l->data);
    return items;
}

static void
collect_buttons(GtkWidget *w, gpointer data)
{
    GPtrArray *out = data;
    if (GTK_IS_BUTTON(w)) {
        if (usable(w) && gtk_widget_get_can_focus(w))
            g_ptr_array_add(out, w);
    } else if (GTK_IS_CONTAINER(w) && !GTK_IS_ENTRY(w)) {
        gtk_container_forall(GTK_CONTAINER(w), collect_buttons, out);
    }
}

/* Buttons of the bars and beside the search, top to bottom and left to
 * right, without the Home/All button, which is a zone of its own. */
static GPtrArray *
bar_buttons(Alba *a)
{
    GPtrArray *out = g_ptr_array_new();
    GtkWidget *root = gtk_bin_get_child(GTK_BIN(a->window));
    g_autoptr(GList) rows = gtk_container_get_children(GTK_CONTAINER(root));
    for (GList *l = rows; l; l = l->next)
        if (!gtk_widget_is_ancestor(a->pages, l->data) && l->data != gtk_widget_get_parent(a->pages))
            collect_buttons(l->data, out);
    g_ptr_array_remove(out, a->switch_page);
    return out;
}

static gboolean
nav_shown(Alba *a)
{
    return a->prefs.side != SIDE_HIDDEN && usable(a->nav);
}

static gboolean
enter_nav(Alba *a)
{
    if (!nav_shown(a))
        return FALSE;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(a->nav));
    gtk_widget_grab_focus(row ? GTK_WIDGET(row) : a->nav);
    return TRUE;
}

/* The page shown: its list or grid as it is, or Home's first list. */
static gboolean
enter_content(Alba *a)
{
    const gchar *page = gtk_stack_get_visible_child_name(GTK_STACK(a->pages));
    if (g_strcmp0(page, "list") == 0) {
        gboolean grid = a->grid && gtk_widget_get_visible(a->grid_scroll);
        GtkWidget *items = grid ? a->grid : a->list;
        if (!usable(items))
            return FALSE;
        if (GTK_IS_FLOW_BOX(items) || GTK_IS_ICON_VIEW(items))
            return focus_item(items, FALSE);
        GtkTreeView *view = GTK_TREE_VIEW(items);
        GtkTreeModel *model = gtk_tree_view_get_model(view);
        GtkTreeIter iter;
        if (!model || !gtk_tree_model_get_iter_first(model, &iter))
            return FALSE;
        /* Keep the row the search had selected. */
        GtkTreeModel *m;
        if (!gtk_tree_selection_get_selected(gtk_tree_view_get_selection(view), &m, &iter))
            gtk_tree_model_get_iter_first(model, &iter);
        g_autoptr(GtkTreePath) path = gtk_tree_model_get_path(model, &iter);
        gtk_widget_grab_focus(items);
        gtk_tree_view_set_cursor(view, path, NULL, FALSE);
        return TRUE;
    }
    if (g_strcmp0(page, "home") == 0 && a->first && usable(a->first))
        return focus_item(a->first, FALSE);
    return FALSE;
}

static gboolean
enter_column(Alba *a, gboolean last)
{
    g_autoptr(GList) items = column_items(a);
    if (!items)
        return FALSE;
    GtkWidget *target = a->column_last && g_list_find(items, a->column_last) ? a->column_last
                        : (last ? g_list_last(items)->data : items->data);
    gtk_widget_grab_focus(target);
    return TRUE;
}

static gboolean
enter_zone(Alba *a, Zone zone, gboolean backward)
{
    switch (zone) {
    case ZONE_SEARCH:
        gtk_widget_grab_focus(a->search);
        return TRUE;
    case ZONE_NAV:
        return enter_nav(a);
    case ZONE_CONTENT:
        return enter_content(a);
    case ZONE_COLUMN:
        return enter_column(a, backward);
    case ZONE_SWITCH:
        if (!usable(a->switch_page))
            return FALSE;
        gtk_widget_grab_focus(a->switch_page);
        return TRUE;
    case ZONE_BARS: {
        g_autoptr(GPtrArray) buttons = bar_buttons(a);
        if (!buttons->len)
            return FALSE;
        gtk_widget_grab_focus(buttons->pdata[backward ? buttons->len - 1 : 0]);
        return TRUE;
    }
    default:
        return FALSE;
    }
}

static void
tab(Alba *a, GtkWidget *focus, gboolean backward)
{
    Zone zone = zone_of(a, focus);
    if (zone == ZONE_BARS) {
        g_autoptr(GPtrArray) buttons = bar_buttons(a);
        guint i;
        if (g_ptr_array_find(buttons, focus, &i)) {
            gint next = (gint)i + (backward ? -1 : 1);
            if (next >= 0 && next < (gint)buttons->len) {
                gtk_widget_grab_focus(buttons->pdata[next]);
                return;
            }
        }
    }
    gint step = backward ? -1 : 1;
    for (gint n = 1; n <= ZONE_NONE; n++) {
        Zone next = (Zone)((((gint)(zone == ZONE_NONE ? ZONE_SEARCH : zone) + step * n) % ZONE_NONE + ZONE_NONE) % ZONE_NONE);
        if (enter_zone(a, next, backward))
            return;
    }
}

/* Where a zone sits across the window, to go left or right of another. */
static gint
zone_x(Alba *a, Zone zone)
{
    GtkWidget *w = zone == ZONE_NAV ? a->sidebar : zone == ZONE_COLUMN ? a->column : a->pages;
    if (!w || !usable(w))
        return -1;
    gint x = 0, y;
    gtk_widget_translate_coordinates(w, a->window, 0, 0, &x, &y);
    return x;
}

/* The zone beside: the nearest one to that side among categories, content
 * and column. The search counts as the content. */
static gboolean
beside(Alba *a, Zone from, gboolean right)
{
    if (from == ZONE_SEARCH)
        from = ZONE_CONTENT;
    gint here = zone_x(a, from);
    if (here < 0)
        return FALSE;
    Zone best = ZONE_NONE;
    gint best_x = 0;
    const Zone across[] = { ZONE_NAV, ZONE_CONTENT, ZONE_COLUMN };
    for (guint i = 0; i < G_N_ELEMENTS(across); i++) {
        Zone z = across[i];
        if (z == from || (z == ZONE_NAV && !nav_shown(a)))
            continue;
        gint x = zone_x(a, z);
        if (x < 0 || (right ? x <= here : x >= here))
            continue;
        if (best == ZONE_NONE || (right ? x < best_x : x > best_x)) {
            best = z;
            best_x = x;
        }
    }
    if (best == ZONE_NONE)
        return FALSE;
    /* Coming back from the column returns to where it was entered from. */
    if (from == ZONE_COLUMN && best == ZONE_CONTENT && a->column_from && usable(a->column_from) &&
        zone_of(a, a->column_from) != ZONE_COLUMN) {
        gtk_widget_grab_focus(a->column_from);
        return TRUE;
    }
    return enter_zone(a, best, !right);
}

/* Within a grid, Left and Right move between items until the row ends. */
static gboolean
at_row_end(GtkWidget *items, GtkWidget *focus, gboolean right)
{
    if (GTK_IS_ICON_VIEW(items)) {
        GtkIconView *view = GTK_ICON_VIEW(items);
        g_autoptr(GtkTreePath) path = NULL;
        GtkTreeModel *model = gtk_icon_view_get_model(view);
        if (!model || !gtk_icon_view_get_cursor(view, &path, NULL))
            return TRUE;
        gint i = gtk_tree_path_get_indices(path)[0] + (right ? 1 : -1);
        if (i < 0 || i >= gtk_tree_model_iter_n_children(model, NULL))
            return TRUE;
        g_autoptr(GtkTreePath) next = gtk_tree_path_new_from_indices(i, -1);
        return gtk_icon_view_get_item_row(view, next) != gtk_icon_view_get_item_row(view, path);
    }
    if (GTK_IS_FLOW_BOX(items)) {
        GtkWidget *child = gtk_container_get_focus_child(GTK_CONTAINER(items));
        if (!child)
            return TRUE;
        g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(items));
        GList *l = g_list_find(children, child);
        do
            l = right ? l->next : l->prev;
        while (l && !gtk_widget_get_visible(l->data));
        if (!l)
            return TRUE;
        GtkAllocation here, there;
        gtk_widget_get_allocation(child, &here);
        gtk_widget_get_allocation(l->data, &there);
        return here.y != there.y;
    }
    return TRUE; /* A list has no columns of items. */
}

/* Left and Right across zones. FALSE leaves the key to the focused widget. */
static gboolean
sideways(Alba *a, GtkWidget *focus, gboolean right)
{
    Zone zone = zone_of(a, focus);
    if (zone == ZONE_SEARCH) {
        /* Only past the end of the text, where the key would do nothing. */
        GtkEditable *e = GTK_EDITABLE(a->search);
        gint start, end;
        if (!right || gtk_editable_get_selection_bounds(e, &start, &end) ||
            gtk_editable_get_position(e) < (gint)g_utf8_strlen(gtk_entry_get_text(GTK_ENTRY(a->search)), -1))
            return FALSE;
    } else if (zone == ZONE_CONTENT) {
        GtkWidget *items = items_of(focus);
        if (items && !at_row_end(items, focus, right))
            return FALSE;
    } else if (zone != ZONE_COLUMN && zone != ZONE_NAV) {
        return FALSE;
    }
    if (zone != ZONE_COLUMN)
        g_set_weak_pointer(&a->column_from, focus);
    return beside(a, zone, right);
}

/* Up and Down within the column, without leaving it. */
static void
column_step(Alba *a, GtkWidget *focus, gboolean down)
{
    g_autoptr(GList) items = column_items(a);
    GList *l = g_list_find(items, focus);
    GList *next = l ? (down ? l->next : l->prev) : NULL;
    if (next)
        gtk_widget_grab_focus(next->data);
}

static void
remember_column(Alba *a, GtkWidget *window)
{
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(window));
    if (zone_of(a, focus) == ZONE_COLUMN)
        g_set_weak_pointer(&a->column_last, focus);
}

static gboolean key_pressed_inner(GtkWidget *window, GdkEventKey *event, Alba *a);

gboolean
key_pressed(GtkWidget *window, GdkEventKey *event, Alba *a)
{
    gboolean handled = key_pressed_inner(window, event, a);
    remember_column(a, window);
    return handled;
}

static gboolean
key_pressed_inner(GtkWidget *window, GdkEventKey *event, Alba *a)
{
    guint key = event->keyval;
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(window));
    gboolean entry = focus == a->search;
    gboolean list = gtk_stack_get_visible_child_name(GTK_STACK(a->pages)) &&
                    g_str_equal(gtk_stack_get_visible_child_name(GTK_STACK(a->pages)), "list");
    GtkTreeView *view = GTK_TREE_VIEW(a->list);
    gboolean grid = list && a->grid && gtk_widget_get_visible(a->grid_scroll);
    GtkTreeSelection *selection = gtk_tree_view_get_selection(view);
    GtkTreeModel *model = gtk_tree_view_get_model(view);
    /* An open context menu handles its own keys, Escape included. */
    if (a->popover && gtk_widget_get_visible(a->popover))
        return FALSE;
    if (key == GDK_KEY_Escape) {
        if (a->editing) {
            edit_favorites(a, FALSE);
        } else if (*gtk_entry_get_text(GTK_ENTRY(a->search))) {
            gtk_entry_set_text(GTK_ENTRY(a->search), "");
            gtk_widget_grab_focus(a->search);
        } else {
            alba_close(a);
        }
        return TRUE;
    }
    if ((key == GDK_KEY_Tab || key == GDK_KEY_ISO_Left_Tab) && !(mods & ~GDK_SHIFT_MASK)) {
        tab(a, focus, key == GDK_KEY_ISO_Left_Tab || (mods & GDK_SHIFT_MASK));
        return TRUE;
    }
    if (!mods && (key == GDK_KEY_Left || key == GDK_KEY_Right) && sideways(a, focus, key == GDK_KEY_Right))
        return TRUE;
    if (!mods && (key == GDK_KEY_Up || key == GDK_KEY_Down) && zone_of(a, focus) == ZONE_COLUMN) {
        column_step(a, focus, key == GDK_KEY_Down);
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && (key == GDK_KEY_f || key == GDK_KEY_l)) {
        gtk_widget_grab_focus(a->search);
        gtk_editable_select_region(GTK_EDITABLE(a->search), 0, -1);
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && key == GDK_KEY_d && list) {
        GtkTreeIter iter;
        if (grid && GTK_IS_FLOW_BOX(a->grid)) {
            GtkWidget *child = gtk_container_get_focus_child(GTK_CONTAINER(a->grid));
            if (child)
                toggle_button_favorite(a, gtk_bin_get_child(GTK_BIN(child)));
        } else if (grid) {
            g_autoptr(GtkTreePath) path = NULL;
            GtkIconView *icons = GTK_ICON_VIEW(a->grid);
            model = gtk_icon_view_get_model(icons);
            if (gtk_icon_view_get_cursor(icons, &path, NULL) &&
                gtk_icon_view_path_is_selected(icons, path) &&
                gtk_tree_model_get_iter(model, &iter, path))
                toggle_row(a, model, &iter);
        } else if (gtk_tree_selection_get_selected(selection, NULL, &iter)) {
            toggle_row(a, model, &iter);
        }
        return TRUE;
    }
    if (mods == GDK_CONTROL_MASK && key >= GDK_KEY_1 && key <= GDK_KEY_3) {
        if (key != GDK_KEY_3 || a->prefs.remember)
            select_page(a, key - GDK_KEY_1);
        gtk_widget_grab_focus(a->search);
        return TRUE;
    }
    /* The search keeps the focus on results: open the menu of the selected one. */
    if (entry && list && (key == GDK_KEY_Menu || (key == GDK_KEY_F10 && mods == GDK_SHIFT_MASK))) {
        items_menu(a, grid ? a->grid : GTK_WIDGET(view));
        return TRUE;
    }
    if (entry && !mods && (key == GDK_KEY_Down || key == GDK_KEY_Up)) {
        if (list) {
            if (grid)
                return focus_item(a->grid, key == GDK_KEY_Up);
            GtkTreeIter it;
            gint n = gtk_tree_model_iter_n_children(model, NULL);
            if (!n)
                return TRUE;
            gint pos = -1;
            if (gtk_tree_selection_get_selected(selection, NULL, &it)) {
                g_autoptr(GtkTreePath) path = gtk_tree_model_get_path(model, &it);
                pos = gtk_tree_path_get_indices(path)[0];
            }
            pos = key == GDK_KEY_Down ? (pos + 1) % n : (pos <= 0 ? n - 1 : pos - 1);
            g_autoptr(GtkTreePath) path = gtk_tree_path_new_from_indices(pos, -1);
            gtk_tree_view_set_cursor(view, path, gtk_tree_view_get_column(view, 0), FALSE);
            gtk_tree_view_scroll_to_cell(view, path, NULL, FALSE, 0, 0);
        } else if (a->first && gtk_widget_get_mapped(a->first)) {
            focus_item(a->first, key == GDK_KEY_Up);
        }
        return TRUE;
    }
    if (entry && (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter)) {
        if (grid) {
            launch_first(a, a->grid);
        } else if (list) {
            GtkTreeIter it;
            if (gtk_tree_selection_get_selected(selection, NULL, &it) ||
                gtk_tree_model_get_iter_first(model, &it))
                activate_iter(a, model, &it);
        } else if (a->first && gtk_widget_get_mapped(a->first)) {
            launch_first(a, a->first);
        }
        return TRUE;
    }
    if (!entry && !(mods & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)) &&
        ((key != GDK_KEY_space && g_unichar_isprint(gdk_keyval_to_unicode(key))) || key == GDK_KEY_BackSpace)) {
        gtk_widget_grab_focus(a->search);
        gtk_editable_set_position(GTK_EDITABLE(a->search), -1);
        return gtk_widget_event(a->search, (GdkEvent *)event);
    }
    return FALSE;
}
