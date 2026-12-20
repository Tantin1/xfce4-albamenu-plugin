/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The context menu of an application: favorites, desktop, panel, editor.
 *
 * It is a GtkPopover inside the menu window, not a GtkMenu. A GtkMenu takes
 * its own seat grab, which on X11 breaks the one the panel holds for the
 * window, and on Wayland moves the focus the panel watches to hide it. */
#include "menu-private.h"
#include <glib/gstdio.h>
#include <libxfce4util/libxfce4util.h>
#include <sys/stat.h>
#include <unistd.h>

enum { ADD_FAVORITE, REMOVE_FAVORITE, MOVE_UP, MOVE_DOWN, ARRANGE, TO_DESKTOP, TO_PANEL, EDIT, N_ACTIONS };

/* A folder that is not home itself, or NULL. */
static const gchar *
desktop_dir(void)
{
    const gchar *dir = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
    if (!dir || g_str_equal(dir, g_get_home_dir()) || !g_file_test(dir, G_FILE_TEST_IS_DIR))
        return NULL;
    return dir;
}

static void
spawn(Alba *a, const gchar *program, const gchar *option, const gchar *path)
{
    gchar *argv[] = { (gchar *)program, (gchar *)(option ? option : path), (gchar *)(option ? path : NULL), NULL };
    g_autoptr(GError) error = NULL;
    alba_close(a);
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error))
        show_message(a, _("Could not start the application"), error->message);
}

/* A launcher on the desktop must be executable, and trusted where the file
 * system keeps metadata, or xfdesktop asks before running it. */
static void
to_desktop(Alba *a, AlbaApp *app)
{
    g_autofree gchar *name = g_path_get_basename(app->path);
    g_autofree gchar *target = g_build_filename(desktop_dir(), name, NULL);
    g_autoptr(GFile) source = g_file_new_for_path(app->path);
    g_autoptr(GFile) copy = g_file_new_for_path(target);
    g_autoptr(GError) error = NULL;
    alba_close(a);
    if (!g_file_copy(source, copy, G_FILE_COPY_TARGET_DEFAULT_PERMS, NULL, NULL, NULL, &error)) {
        show_message(a, _("Could not add the launcher to the desktop"), error->message);
        return;
    }
    GStatBuf st;
    if (g_stat(target, &st) == 0)
        g_chmod(target, st.st_mode | S_IXUSR);
    if (xfce_g_file_metadata_is_supported(copy))
        xfce_g_file_set_trusted(copy, TRUE, NULL, NULL);
}

/* System launchers are read-only: edit a copy in the user's applications
 * folder, which overrides the original with the same ID. */
static void
edit_launcher(Alba *a, AlbaApp *app)
{
    g_autofree gchar *path = g_strdup(app->path);
    if (access(path, W_OK) != 0) {
        g_autofree gchar *dir = g_build_filename(g_get_user_data_dir(), "applications", NULL);
        g_free(path);
        path = g_build_filename(dir, app->id, NULL);
        if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
            g_autoptr(GFile) source = g_file_new_for_path(app->path);
            g_autoptr(GFile) copy = g_file_new_for_path(path);
            g_autoptr(GError) error = NULL;
            g_mkdir_with_parents(dir, 0700);
            if (!g_file_copy(source, copy, G_FILE_COPY_TARGET_DEFAULT_PERMS, NULL, NULL, NULL, &error)) {
                alba_close(a);
                show_message(a, _("Could not edit the launcher"), error->message);
                return;
            }
        }
    }
    spawn(a, "exo-desktop-item-edit", NULL, path);
}

static void
chosen(GtkButton *button, Alba *a)
{
    gint action = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "action"));
    const gchar *id = g_object_get_data(G_OBJECT(button), "id");
    /* The catalog may have been reloaded while the menu was open. */
    AlbaApp *app = a->catalog ? g_hash_table_lookup(a->catalog->by_id, id) : NULL;
    if (a->popover)
        gtk_popover_popdown(GTK_POPOVER(a->popover));
    if (!app)
        return;
    switch (action) {
    case ADD_FAVORITE:
    case REMOVE_FAVORITE:
        toggle_favorite(a, app);
        break;
    case MOVE_UP:
    case MOVE_DOWN:
        move_favorite(a, app, action == MOVE_UP ? -1 : 1);
        break;
    case ARRANGE:
        edit_favorites(a, TRUE);
        return;
    case TO_DESKTOP:
        to_desktop(a, app);
        return;
    case TO_PANEL:
        spawn(a, "xfce4-panel", "--add=launcher", app->path);
        return;
    case EDIT:
        edit_launcher(a, app);
        return;
    }
    /* Home shows favorites: rebuild it when they change. */
    if (a->page == HOME && !*gtk_entry_get_text(GTK_ENTRY(a->search)))
        alba_refresh(a);
}

static void
item(Alba *a, GtkWidget *list, AlbaApp *app, gint action, const gchar *text, gboolean sensitive)
{
    static const gchar *const names[N_ACTIONS] = {
        "alba-add-favorite", "alba-remove-favorite", "alba-move-up", "alba-move-down",
        "alba-arrange-favorites", "alba-to-desktop", "alba-to-panel", "alba-edit-launcher"
    };
    GtkWidget *b = g_object_new(GTK_TYPE_MODEL_BUTTON, "text", text, NULL);
    gtk_widget_set_name(b, names[action]);
    gtk_widget_set_sensitive(b, sensitive);
    g_object_set_data(G_OBJECT(b), "action", GINT_TO_POINTER(action));
    g_object_set_data_full(G_OBJECT(b), "id", g_strdup(app->id), g_free);
    g_signal_connect(b, "clicked", G_CALLBACK(chosen), a);
    gtk_container_add(GTK_CONTAINER(list), b);
}

static gboolean
destroy_later(gpointer popover)
{
    gtk_widget_destroy(popover);
    g_object_unref(popover);
    return G_SOURCE_REMOVE;
}

static void
forget(GtkWidget *popover, Alba *a)
{
    if (a->popover == popover)
        a->popover = NULL;
}

/* Not from within its own signal: destroy it once that returns. */
static void
closed(GtkPopover *popover, Alba *a)
{
    if (a->popover == GTK_WIDGET(popover))
        a->popover = NULL;
    g_idle_add(destroy_later, g_object_ref(popover));
}

void
close_app_menu(Alba *a)
{
    GtkWidget *popover = g_steal_pointer(&a->popover);
    if (popover) {
        g_signal_handlers_disconnect_by_func(popover, closed, a);
        gtk_widget_destroy(popover);
    }
}

/* Point at rect, in the coordinates of widget, or at all of it. */
void
app_menu(Alba *a, AlbaApp *app, GtkWidget *widget, const GdkRectangle *rect)
{
    if (!app)
        return;
    close_app_menu(a);
    GtkWidget *popover = a->popover = gtk_popover_new(widget);
    gtk_widget_set_name(popover, "alba-app-menu");
    if (rect)
        gtk_popover_set_pointing_to(GTK_POPOVER(popover), rect);
    GtkWidget *list = box(GTK_ORIENTATION_VERTICAL, 0, 6);
    gtk_container_add(GTK_CONTAINER(popover), list);
    gboolean favorite = alba_position(a->prefs.favorites, app->id) >= 0;
    if (favorite) {
        item(a, list, app, REMOVE_FAVORITE, _("Remove from favorites"), TRUE);
        if (!a->prefs.alphabetical) {
            item(a, list, app, MOVE_UP, _("Move up"), can_move_favorite(a, app, -1));
            item(a, list, app, MOVE_DOWN, _("Move down"), can_move_favorite(a, app, 1));
            item(a, list, app, ARRANGE, _("Arrange favorites…"), TRUE);
        }
    } else {
        item(a, list, app, ADD_FAVORITE, _("Add to favorites"), TRUE);
    }
    gboolean desktop = desktop_dir() != NULL;
    g_autofree gchar *panel = g_find_program_in_path("xfce4-panel");
    g_autofree gchar *editor = g_find_program_in_path("exo-desktop-item-edit");
    if (desktop || panel || editor)
        pack(list, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
    if (desktop)
        item(a, list, app, TO_DESKTOP, _("Add to desktop"), TRUE);
    if (panel)
        item(a, list, app, TO_PANEL, _("Add to panel"), TRUE);
    if (editor)
        item(a, list, app, EDIT, _("Edit launcher…"), TRUE);
    g_signal_connect(popover, "closed", G_CALLBACK(closed), a);
    /* Rebuilding the page destroys it with the row it points at. */
    g_signal_connect(popover, "destroy", G_CALLBACK(forget), a);
    gtk_widget_show_all(list);
    gtk_popover_popup(GTK_POPOVER(popover));
}
