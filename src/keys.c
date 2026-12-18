/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keyboard handling of the menu window. */
#include "menu-private.h"

gboolean
key_pressed(GtkWidget *window, GdkEventKey *event, Alba *a)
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
    if (key == GDK_KEY_Escape) {
        if (*gtk_entry_get_text(GTK_ENTRY(a->search))) {
            gtk_entry_set_text(GTK_ENTRY(a->search), "");
            gtk_widget_grab_focus(a->search);
        } else {
            alba_close(a);
        }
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
