/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Bar components, their placement and the preview in Properties. */
#include "menu-private.h"

static void
preferences(GtkButton *button, Alba *a)
{
    alba_settings_show(a);
}

/* A part runs a program, opens a location (folder >= 0, or the home folder
 * and Computer, which are special cases), shows a page of recent items or
 * is avatar, name or preferences. In the column, group separates identity,
 * places, tools, session, preferences and recent items. */
static const struct {
    const gchar *title, *icon, *program, *argument;
    gint folder, group;
} parts[N_PARTS] = {
    [PART_AVATAR]      = { N_("Avatar"), "avatar-default-symbolic", NULL, NULL, -1, 0 },
    [PART_USER]        = { N_("User name"), NULL, NULL, NULL, -1, 0 },
    [PART_FOLDER]      = { N_("Home folder"), "user-home-symbolic", NULL, NULL, -1, 1 },
    [PART_SETTINGS]    = { N_("Xfce Settings"), "preferences-system-symbolic", "xfce4-settings-manager", NULL, -1, 2 },
    [PART_LOCK]        = { N_("Lock screen"), "system-lock-screen-symbolic", "xflock4", NULL, -1, 3 },
    [PART_SESSION]     = { N_("Session options"), "system-shutdown-symbolic", "xfce4-session-logout", NULL, -1, 3 },
    [PART_PREFERENCES] = { N_("Alba preferences"), "preferences-other-symbolic", NULL, NULL, -1, 4 },
    [PART_DOCUMENTS]   = { N_("Documents"), "folder-documents-symbolic", NULL, NULL, G_USER_DIRECTORY_DOCUMENTS, 1 },
    [PART_PICTURES]    = { N_("Pictures"), "folder-pictures-symbolic", NULL, NULL, G_USER_DIRECTORY_PICTURES, 1 },
    [PART_MUSIC]       = { N_("Music"), "folder-music-symbolic", NULL, NULL, G_USER_DIRECTORY_MUSIC, 1 },
    [PART_VIDEOS]      = { N_("Videos"), "folder-videos-symbolic", NULL, NULL, G_USER_DIRECTORY_VIDEOS, 1 },
    [PART_DOWNLOADS]   = { N_("Downloads"), "folder-download-symbolic", NULL, NULL, G_USER_DIRECTORY_DOWNLOAD, 1 },
    [PART_COMPUTER]    = { N_("Computer"), "computer-symbolic", NULL, NULL, -1, 1 },
    [PART_RUN]         = { N_("Run program…"), "system-run-symbolic", "xfce4-appfinder", "--collapsed", -1, 2 },
    [PART_RECENT_APPS] = { N_("Recent applications"), "document-open-recent-symbolic", NULL, NULL, -1, 5 },
    [PART_RECENT_FILES] = { N_("Recent files"), "folder-recent-symbolic", NULL, NULL, -1, 5 }
};

const gchar *
alba_component_title(gint id)
{
    return _(parts[id].title);
}

/* Unset XDG folders and those that point at home are not shown. Computer
 * needs GVfs. */
static gchar *
part_uri(gint id)
{
    if (id == PART_FOLDER)
        return g_filename_to_uri(g_get_home_dir(), NULL, NULL);
    if (id == PART_COMPUTER) {
        const gchar *const *schemes = g_vfs_get_supported_uri_schemes(g_vfs_get_default());
        return schemes && g_strv_contains(schemes, "computer") ? g_strdup("computer:///") : NULL;
    }
    if (parts[id].folder < 0)
        return NULL;
    const gchar *dir = g_get_user_special_dir(parts[id].folder);
    if (!dir || g_str_equal(dir, g_get_home_dir()) || !g_file_test(dir, G_FILE_TEST_IS_DIR))
        return NULL;
    return g_filename_to_uri(dir, NULL, NULL);
}

/* Themed with fallbacks: folder-download-symbolic, then folder-download,
 * then folder, so a theme without the specific icon still shows one. */
static GtkWidget *
part_image(gint id, gint pixels)
{
    g_autoptr(GIcon) icon = g_themed_icon_new_with_default_fallbacks(parts[id].icon);
    GtkWidget *image = gtk_image_new_from_gicon(icon, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(image), pixels);
    return image;
}

/* A flat icon in a bar, an icon and its title in the column. A recent
 * items part toggles, to show which page is open. */
static GtkWidget *
part_button(Alba *a, gint id, gboolean column, GCallback handler)
{
    const gchar *title = alba_component_title(id);
    gboolean view = id == PART_RECENT_APPS || id == PART_RECENT_FILES;
    GtkWidget *b = view ? gtk_toggle_button_new() : gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    if (column) {
        GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 10, 0);
        pack(line, part_image(id, 16), FALSE);
        GtkWidget *name = pack(line, label(title, NULL), TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 20);
        gtk_container_add(GTK_CONTAINER(b), line);
        add_class(b, "column-item");
    } else {
        gtk_container_add(GTK_CONTAINER(b), part_image(id, 18));
    }
    if (!column)
        gtk_widget_set_tooltip_text(b, title);
    atk_object_set_name(gtk_widget_get_accessible(b), title);
    g_signal_connect(b, view ? "toggled" : "clicked", handler, a);
    return b;
}

/* History off, or recent files off in the desktop settings: no button. */
static GtkWidget *
view_part(Alba *a, gint id, gboolean column)
{
    gboolean files = id == PART_RECENT_FILES;
    if (files ? !recent_files_enabled(a->button) : !a->prefs.remember)
        return NULL;
    GtkWidget *b = part_button(a, id, column, G_CALLBACK(view_toggled));
    g_object_set_data(G_OBJECT(b), "page", GINT_TO_POINTER(files ? FILES_PAGE : RECENT));
    a->views[files] = b;
    return b;
}

static GtkWidget *
component(Alba *a, gint id, gboolean column)
{
    const gchar *icon = parts[id].icon;
    const gchar *program = parts[id].program;
    if (!a) {
        GtkWidget *w = icon ? part_image(id, 16) : label(_("User"), NULL);
        gtk_widget_set_tooltip_text(w, alba_component_title(id));
        return w;
    }
    if (id == PART_AVATAR) {
        GtkWidget *avatar = column ? part_image(id, 48) : symbol(icon, 22);
        if (column)
            gtk_widget_set_margin_bottom(avatar, 4);
        return avatar;
    }
    if (id == PART_USER) {
        const gchar *name = g_get_real_name();
        if (!name || !*name || g_str_equal(name, "Unknown"))
            name = g_get_user_name();
        GtkWidget *user = label(name, NULL);
        gtk_label_set_ellipsize(GTK_LABEL(user), PANGO_ELLIPSIZE_END);
        if (column) {
            gtk_label_set_xalign(GTK_LABEL(user), 0.5);
            gtk_label_set_max_width_chars(GTK_LABEL(user), 18);
        }
        a->user = user;
        gtk_widget_set_tooltip_text(user, name);
        return user;
    }
    if (id == PART_PREFERENCES)
        return a->can_configure ? part_button(a, id, column, G_CALLBACK(preferences)) : NULL;
    if (id == PART_RECENT_APPS || id == PART_RECENT_FILES)
        return view_part(a, id, column);
    g_autofree gchar *path = program ? g_find_program_in_path(program) : NULL;
    g_autofree gchar *uri = program ? NULL : part_uri(id);
    if (program ? !path : !uri)
        return NULL;
    GtkWidget *b = part_button(a, id, column, G_CALLBACK(quick_action));
    g_object_set_data(G_OBJECT(b), "program", (gpointer)program);
    g_object_set_data(G_OBJECT(b), "argument", (gpointer)parts[id].argument);
    g_object_set_data_full(G_OBJECT(b), "uri", g_steal_pointer(&uri), g_free);
    return b;
}

static void
name_component(GtkWidget *w, const gchar *suffix)
{
    g_autofree gchar *name = g_strconcat("alba-", suffix, NULL);
    gtk_widget_set_name(w, name);
}

/* Never allocate a group for hidden or unavailable components. */
static GtkWidget *
group(Alba *a, const Preferences *p, gint place)
{
    GtkWidget *row = NULL;
    gint previous = -1;
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p->placement.order[i];
        if (p->placement.place[id] != place || !p->visible[id])
            continue;
        GtkWidget *w = component(a, id, FALSE);
        if (!w)
            continue;
        if (!row) {
            row = box(GTK_ORIENTATION_HORIZONTAL, place >= SEARCH_LEFT ? 4 : 6, 0);
            if (a)
                name_component(row, alba_place_names[place]);
        }
        /* Preserve the original footer separator only at the shortcut/session boundary. */
        if (a && place == BOTTOM_RIGHT && previous >= 0 &&
            (parts[previous].group == 1 || parts[previous].group == 2) && parts[id].group == 3) {
            GtkWidget *sep = pack(row, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
            gtk_widget_set_margin_top(sep, 6);
            gtk_widget_set_margin_bottom(sep, 6);
        }
        if (a)
            name_component(w, alba_part_names[id]);
        pack(row, w, FALSE);
        previous = id;
    }
    return row;
}

/* The column lists its components from top to bottom, with a separator
 * where places, tools, session actions and preferences meet. The diagram in
 * Properties shows them as rows of three icons to stay short. */
static GtkWidget *
column(Alba *a, const Preferences *p)
{
    GtkWidget *col = NULL;
    gint previous = -1, count = 0;
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p->placement.order[i];
        if (p->placement.place[id] != COLUMN || !p->visible[id])
            continue;
        GtkWidget *w = component(a, id, TRUE);
        if (!w)
            continue;
        if (!a) {
            if (!col) {
                col = gtk_grid_new();
                gtk_grid_set_row_spacing(GTK_GRID(col), 3);
                gtk_grid_set_column_spacing(GTK_GRID(col), 3);
                gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
            }
            gtk_grid_attach(GTK_GRID(col), w, count % 3, count / 3, 1, 1);
            count++;
            continue;
        }
        if (!col) {
            col = box(GTK_ORIENTATION_VERTICAL, 2, 8);
            name_component(col, "column");
            add_class(col, "column");
        }
        gint kind = parts[id].group;
        if (previous > 0 && kind != previous) {
            GtkWidget *sep = pack(col, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
            gtk_widget_set_margin_top(sep, 4);
            gtk_widget_set_margin_bottom(sep, 4);
        } else if (previous == 0 && kind != 0) {
            gtk_widget_set_margin_top(w, 8);
        }
        name_component(w, alba_part_names[id]);
        pack(col, w, FALSE);
        previous = kind;
    }
    return col;
}

static GtkWidget *
component_bar(Alba *a, const Preferences *p, gint first)
{
    GtkWidget *left = group(a, p, first);
    GtkWidget *center = group(a, p, first + 1);
    GtkWidget *right = group(a, p, first + 2);
    if (!left && !center && !right)
        return NULL;
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 6, 0);
    if (left)
        pack(row, left, FALSE);
    if (center)
        gtk_box_set_center_widget(GTK_BOX(row), center);
    if (right)
        gtk_box_pack_end(GTK_BOX(row), right, FALSE, TRUE, 0);
    if (!a)
        return row;

    gboolean top = first == TOP_LEFT;
    gtk_widget_set_name(row, top ? "alba-top" : "alba-bottom");
    GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 0, 9);
    gtk_widget_set_name(bar, top ? "alba-top-bar" : "alba-footer");
    add_class(bar, "bar");
    gtk_widget_set_margin_start(bar, 7);
    if (center || top)
        gtk_widget_set_margin_end(bar, 7);
    pack(bar, row, TRUE);
    return bar;
}

static GtkWidget *
search_field(Alba *a)
{
    GtkWidget *field = gtk_overlay_new();
    gtk_widget_set_name(field, "alba-search-field");
    a->search = gtk_search_entry_new();
    gtk_widget_set_name(a->search, "alba-search");
    gtk_container_add(GTK_CONTAINER(field), a->search);
    /* Leave room for adjacent actions even at the minimum window width. */
    gtk_entry_set_width_chars(GTK_ENTRY(a->search), 13);
    gtk_entry_set_max_length(GTK_ENTRY(a->search), 160);
    /* GtkEntry normally hides its placeholder when focused. The search box
     * starts focused, so let a pass-through label describe the empty field. */
    a->hint = label(_("Search applications…"), "dim-label");
    gtk_widget_set_name(a->hint, "alba-search-hint");
    gtk_widget_set_margin_start(a->hint, 36);
    gtk_widget_set_margin_end(a->hint, 12);
    truncate_label(a->hint);
    gtk_overlay_add_overlay(GTK_OVERLAY(field), a->hint);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(field), a->hint, TRUE);
    atk_object_set_name(gtk_widget_get_accessible(a->search), _("Search applications"));
    return field;
}

static GtkWidget *
search_bar(Alba *a, const Preferences *p)
{
    GtkWidget *left = group(a, p, SEARCH_LEFT);
    GtkWidget *right = group(a, p, SEARCH_RIGHT);
    GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, left ? 6 : 10, 0);
    if (left)
        pack(row, left, FALSE);
    pack(row, a ? search_field(a) : label(_("Search applications…"), "dim-label"), TRUE);
    if (p->side == SIDE_HIDDEN && !p->switch_bottom) {
        GtkWidget *toggle = a ? switch_button(a, FALSE) : symbol("go-home-symbolic", 16);
        pack(row, toggle, FALSE);
        if (a)
            a->switch_page = toggle;
    }
    if (right)
        pack(row, right, FALSE);
    if (!a)
        return row;
    gtk_widget_set_name(row, "alba-search-container");
    GtkWidget *bar = box(GTK_ORIENTATION_HORIZONTAL, 0, 12);
    gtk_widget_set_name(bar, "alba-header");
    add_class(bar, "bar");
    pack(bar, row, TRUE);
    return bar;
}

/* A non-resizable GtkWindow asks for the natural width. Constrain only the
 * name, and only as much as needed, if the bar holding it would widen it. */
void
fit_user(GtkWidget *user, GtkWidget *bar, gint width)
{
    gtk_label_set_max_width_chars(GTK_LABEL(user), -1);
    for (gint chars = 32; chars >= 2; chars /= 2) {
        gint natural;
        gtk_widget_get_preferred_width(bar, NULL, &natural);
        if (natural <= width)
            break;
        gtk_label_set_max_width_chars(GTK_LABEL(user), chars);
    }
}

/* The diagram and the real menu use the same ordering and packing rules.
 * In the diagram only lightweight labels and icons stand in for controls.
 * The menu packs the returned column after the applications in body, once
 * it holds them; the diagram shows it here. */
GtkWidget *
arrange(Alba *a, const Preferences *p, GtkWidget *root, GtkWidget *body)
{
    GtkWidget *top = component_bar(a, p, TOP_LEFT);
    GtkWidget *bottom = component_bar(a, p, BOTTOM_LEFT);
    GtkWidget *search = search_bar(a, p);
    GtkWidget *side = column(a, p);
    GtkWidget *middle = body;
    if (side && !a) {
        middle = box(GTK_ORIENTATION_HORIZONTAL, 6, 0);
        pack(middle, body, TRUE);
        pack(middle, gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE);
        pack(middle, side, FALSE);
        side = NULL;
    }
    GtkWidget *rows[] = { top, p->bottom ? middle : search, p->bottom ? search : middle, bottom };
    gboolean previous = FALSE;
    for (guint i = 0; i < G_N_ELEMENTS(rows); i++) {
        if (!rows[i])
            continue;
        if (previous)
            pack(root, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE);
        pack(root, rows[i], rows[i] == middle);
        if (a && a->user && gtk_widget_is_ancestor(a->user, rows[i])) {
            gtk_widget_show_all(rows[i]);
            fit_user(a->user, rows[i], p->width);
        }
        previous = TRUE;
    }
    /* Keep painted scrollers away from exposed window corners. */
    if (a && (p->bottom ? !top : !bottom)) {
        gtk_widget_set_margin_start(body, 10);
        gtk_widget_set_margin_end(body, 10);
        if (p->bottom)
            gtk_widget_set_margin_top(body, 12);
        else
            gtk_widget_set_margin_bottom(body, 12);
    }
    return side;
}

GtkWidget *
alba_components_preview(const Preferences *p)
{
    GtkWidget *root = box(GTK_ORIENTATION_VERTICAL, 3, 7);
    GtkWidget *body = gtk_label_new(_("Applications"));
    add_class(body, "dim-label");
    if (p->side == SIDE_HIDDEN && p->switch_bottom) {
        GtkWidget *apps = body;
        body = box(GTK_ORIENTATION_VERTICAL, 2, 0);
        pack(body, apps, TRUE);
        GtkWidget *bottom = pack(body, symbol("go-next-symbolic", 16), FALSE);
        gtk_widget_set_halign(bottom, GTK_ALIGN_START);
        gtk_widget_set_tooltip_text(bottom, _("All applications"));
    }
    arrange(NULL, p, root, body);
    return root;
}
