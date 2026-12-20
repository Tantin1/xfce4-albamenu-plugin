/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Drag and drop: applications out to the desktop, the panel or a file
 * manager, and favorites reordered within Home.
 *
 * Every drag offers only to copy. A file manager offered to move would move
 * the launcher itself. Reordering is therefore not GTK's row move: the
 * favorite's ID travels as ALBA_FAVORITE within the same widget, and Alba
 * places it.
 *
 * On X11 the panel holds a seat grab for the window, which a drag takes
 * over and releases. After a drag within Alba the grab is taken again, so a
 * click outside still closes the menu. A drop elsewhere closes it. */
#include "menu-private.h"
#include <string.h>
#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

enum { TARGET_URI, TARGET_FAVORITE };

/* A list or grid reorders within itself; buttons, among each other.
 * targets + 1: launchers out only. */
static const GtkTargetEntry targets[] = {
    { "ALBA_FAVORITE", GTK_TARGET_SAME_WIDGET, TARGET_FAVORITE },
    { "text/uri-list", 0, TARGET_URI },
};
static const GtkTargetEntry button_targets[] = {
    { "ALBA_FAVORITE", GTK_TARGET_SAME_APP, TARGET_FAVORITE },
    { "text/uri-list", 0, TARGET_URI },
};

static void
regrab(Alba *a)
{
#ifdef GDK_WINDOWING_X11
    GtkWidget *w = a->window;
    if (!w || !gtk_widget_get_visible(w) || !GDK_IS_X11_DISPLAY(gtk_widget_get_display(w)))
        return;
    gdk_seat_grab(gdk_display_get_default_seat(gtk_widget_get_display(w)), gtk_widget_get_window(w),
                  GDK_SEAT_CAPABILITY_ALL, TRUE, NULL, NULL, NULL, NULL);
#endif
}

static gboolean
refresh_idle(gpointer data)
{
    Alba *a = data;
    a->drop_id = 0;
    a->home_valid = FALSE;
    alba_refresh(a);
    return G_SOURCE_REMOVE;
}

/* Home is rebuilt once the drag is over: its widgets take part in it. */
static void
place(Alba *a, const gchar *id, const gchar *target, gboolean after)
{
    if (id && target && g_str_equal(id, target))
        return;
    place_favorite(a, id, target, after);
    if (!a->drop_id)
        a->drop_id = g_idle_add(refresh_idle, a);
}

static AlbaApp *dragged(Alba *a, GtkWidget *widget);

/* The application's icon, after GTK's default. A list's default is a picture
 * of the whole row, whose transparent Home background shows black where the
 * drag icon has no alpha. Buttons are rebound to other applications. */
static void
began(GtkWidget *widget, GdkDragContext *context, Alba *a)
{
    a->dropped_out = FALSE;
    drag_shield(a, TRUE);
    AlbaApp *app = dragged(a, widget);
    ALBA_DEBUG("drag begins: %s from %s\n", app ? app->id : "(nothing)", G_OBJECT_TYPE_NAME(widget));
    if (app)
        gtk_drag_set_icon_gicon(context, alba_display_icon(a, app), 0, 0);
}

static gboolean
failed(GtkWidget *widget, GdkDragContext *context, GtkDragResult result, Alba *a)
{
    static const gchar *const names[] = { "success", "no target", "user cancelled",
                                          "timeout expired", "grab broken", "error" };
    ALBA_DEBUG("drag failed: %s\n", result < G_N_ELEMENTS(names) ? names[result] : "?");
    return FALSE;
}

static void
ended(GtkWidget *widget, GdkDragContext *context, Alba *a)
{
    ALBA_DEBUG("drag ends: %s\n", a->dropped_out ? "given to another program, closing" : "within Alba");
    drag_shield(a, FALSE);
    if (a->dropped_out)
        alba_close(a);
    else
        regrab(a);
}

/* What is dragged: the application of a button, or of the row or item
 * pressed in a list or grid. */
static AlbaApp *
dragged(Alba *a, GtkWidget *widget)
{
    const gchar *id = g_object_get_data(G_OBJECT(widget), "alba-drag-id");
    if (id)
        return a->catalog ? g_hash_table_lookup(a->catalog->by_id, id) : NULL;
    return g_object_get_data(G_OBJECT(widget), "app");
}

static void
data_get(GtkWidget *widget, GdkDragContext *context, GtkSelectionData *data, guint info, guint time, Alba *a)
{
    AlbaApp *app = dragged(a, widget);
    ALBA_DEBUG("drag data requested: %s\n", info == TARGET_FAVORITE ? "favorite (reorder)" : "uri-list (another program)");
    if (!app)
        return;
    if (info == TARGET_FAVORITE) {
        gtk_selection_data_set(data, gtk_selection_data_get_target(data), 8,
                               (const guchar *)app->id, strlen(app->id));
    } else {
        g_autofree gchar *uri = g_filename_to_uri(app->path, NULL, NULL);
        gchar *uris[] = { uri, NULL };
        if (uri && gtk_selection_data_set_uris(data, uris))
            a->dropped_out = TRUE;
    }
}

static gchar *
received_id(GtkSelectionData *data)
{
    gint length = gtk_selection_data_get_length(data);
    return length > 0 ? g_strndup((const gchar *)gtk_selection_data_get_data(data), length) : NULL;
}

/* Lists and grids: remember the row or item a drag may start from. */
static gboolean
pressed(GtkWidget *widget, GdkEventButton *event, Alba *a)
{
    if (event->button != GDK_BUTTON_PRIMARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;
    g_autoptr(GtkTreePath) path = NULL;
    GtkTreeModel *model = NULL;
    if (GTK_IS_TREE_VIEW(widget)) {
        if (event->window == gtk_tree_view_get_bin_window(GTK_TREE_VIEW(widget)))
            gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(widget), event->x, event->y, &path, NULL, NULL, NULL);
        model = gtk_tree_view_get_model(GTK_TREE_VIEW(widget));
    } else {
        path = gtk_icon_view_get_path_at_pos(GTK_ICON_VIEW(widget), event->x, event->y);
        model = gtk_icon_view_get_model(GTK_ICON_VIEW(widget));
    }
    GtkTreeIter iter;
    AlbaApp *app = NULL;
    if (path && model && gtk_tree_model_get_iter(model, &iter, path))
        gtk_tree_model_get(model, &iter, APP, &app, -1);
    g_object_set_data_full(G_OBJECT(widget), "alba-drag-id", app ? g_strdup(app->id) : NULL, g_free);
    return FALSE;
}

/* A favorite dropped on a row or item: before or after it, or last on the
 * empty part of the view. */
static void
items_received(GtkWidget *widget, GdkDragContext *context, gint x, gint y, GtkSelectionData *data,
               guint info, guint time, Alba *a)
{
    if (info != TARGET_FAVORITE)
        return;
    g_signal_stop_emission_by_name(widget, "drag-data-received");
    g_autoptr(GtkTreePath) path = NULL;
    GtkTreeModel *model;
    gboolean after = FALSE;
    if (GTK_IS_TREE_VIEW(widget)) {
        GtkTreeViewDropPosition pos = GTK_TREE_VIEW_DROP_BEFORE;
        gtk_tree_view_get_dest_row_at_pos(GTK_TREE_VIEW(widget), x, y, &path, &pos);
        after = pos == GTK_TREE_VIEW_DROP_AFTER || pos == GTK_TREE_VIEW_DROP_INTO_OR_AFTER;
        model = gtk_tree_view_get_model(GTK_TREE_VIEW(widget));
    } else {
        GtkIconViewDropPosition pos = GTK_ICON_VIEW_DROP_LEFT;
        gtk_icon_view_get_dest_item_at_pos(GTK_ICON_VIEW(widget), x, y, &path, &pos);
        after = pos == GTK_ICON_VIEW_DROP_RIGHT || pos == GTK_ICON_VIEW_DROP_BELOW;
        model = gtk_icon_view_get_model(GTK_ICON_VIEW(widget));
    }
    GtkTreeIter iter;
    AlbaApp *target = NULL;
    if (path && gtk_tree_model_get_iter(model, &iter, path))
        gtk_tree_model_get(model, &iter, APP, &target, -1);
    g_autofree gchar *id = received_id(data);
    gtk_drag_finish(context, id != NULL, FALSE, time);
    if (id)
        place(a, id, target ? target->id : NULL, target ? after : TRUE);
}

/* A favorite button dropped on another one takes its place: after it if it
 * came from before, before it otherwise. */
static void
button_received(GtkWidget *widget, GdkDragContext *context, gint x, gint y, GtkSelectionData *data,
                guint info, guint time, Alba *a)
{
    AlbaApp *target = g_object_get_data(G_OBJECT(widget), "app");
    g_autofree gchar *id = received_id(data);
    gtk_drag_finish(context, id && target, FALSE, time);
    if (!id || !target)
        return;
    gint from = alba_position(a->prefs.favorites, id), to = alba_position(a->prefs.favorites, target->id);
    place(a, id, target->id, from >= 0 && from < to);
}

static void
connect_source(Alba *a, GtkWidget *widget)
{
    if (g_object_get_data(G_OBJECT(widget), "alba-drag"))
        return;
    g_object_set_data(G_OBJECT(widget), "alba-drag", GINT_TO_POINTER(TRUE));
    g_signal_connect_after(widget, "drag-begin", G_CALLBACK(began), a);
    g_signal_connect(widget, "drag-data-get", G_CALLBACK(data_get), a);
    g_signal_connect(widget, "drag-failed", G_CALLBACK(failed), a);
    g_signal_connect(widget, "drag-end", G_CALLBACK(ended), a);
}

/* Lists and grids of applications. Favorites also reorder, in manual order. */
void
drag_items(Alba *a, GtkWidget *items, gboolean favorites)
{
    gboolean reorder = favorites && !a->prefs.alphabetical;
    const GtkTargetEntry *source = reorder ? targets : targets + 1;
    gint n = reorder ? 2 : 1;
    if (GTK_IS_TREE_VIEW(items)) {
        gtk_tree_view_enable_model_drag_source(GTK_TREE_VIEW(items), GDK_BUTTON1_MASK, source, n, GDK_ACTION_COPY);
        if (reorder)
            gtk_tree_view_enable_model_drag_dest(GTK_TREE_VIEW(items), targets, 1, GDK_ACTION_COPY);
    } else if (GTK_IS_ICON_VIEW(items)) {
        gtk_icon_view_enable_model_drag_source(GTK_ICON_VIEW(items), GDK_BUTTON1_MASK, source, n, GDK_ACTION_COPY);
        if (reorder)
            gtk_icon_view_enable_model_drag_dest(GTK_ICON_VIEW(items), targets, 1, GDK_ACTION_COPY);
    } else {
        return;
    }
    if (!g_object_get_data(G_OBJECT(items), "alba-drag"))
        g_signal_connect(items, "button-press-event", G_CALLBACK(pressed), a);
    if (reorder && !g_object_get_data(G_OBJECT(items), "alba-drop")) {
        g_object_set_data(G_OBJECT(items), "alba-drop", GINT_TO_POINTER(TRUE));
        g_signal_connect(items, "drag-data-received", G_CALLBACK(items_received), a);
    }
    connect_source(a, items);
}

/* Buttons of the advanced profile. */
void
drag_button(Alba *a, GtkWidget *button, gboolean favorite)
{
    gboolean reorder = favorite && !a->prefs.alphabetical;
    gtk_drag_source_set(button, GDK_BUTTON1_MASK, reorder ? button_targets : button_targets + 1,
                        reorder ? 2 : 1, GDK_ACTION_COPY);
    if (reorder && !g_object_get_data(G_OBJECT(button), "alba-drop")) {
        g_object_set_data(G_OBJECT(button), "alba-drop", GINT_TO_POINTER(TRUE));
        gtk_drag_dest_set(button, GTK_DEST_DEFAULT_ALL, button_targets, 1, GDK_ACTION_COPY);
        g_signal_connect(button, "drag-data-received", G_CALLBACK(button_received), a);
    }
    connect_source(a, button);
}
