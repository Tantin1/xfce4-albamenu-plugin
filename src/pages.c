/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Side navigation, the result pages and the search. */
#include "menu-private.h"

/* Next to the search, an icon for the other page. Below the list, like a
 * classic start menu: forward to All from Home, back to Home from any other
 * page. */
static void
update_switch(Alba *a)
{
    if (!a->switch_page)
        return;
    gboolean home = a->page == HOME;
    GtkImage *image = g_object_get_data(G_OBJECT(a->switch_page), "image");
    GtkLabel *text = g_object_get_data(G_OBJECT(a->switch_page), "label");
    const gchar *name = home ? _("All applications") : text ? _("Back") : _("Home");
    if (text) {
        gtk_label_set_text(text, name);
        gtk_image_set_from_icon_name(image, home ? "go-next-symbolic" : "go-previous-symbolic", GTK_ICON_SIZE_BUTTON);
        gtk_box_reorder_child(GTK_BOX(gtk_widget_get_parent(GTK_WIDGET(image))), GTK_WIDGET(image), home ? 1 : 0);
    } else {
        gtk_image_set_from_icon_name(image, home ? "view-app-grid-symbolic" : "go-home-symbolic",
                                     GTK_ICON_SIZE_BUTTON);
        gtk_widget_set_tooltip_text(a->switch_page, name);
    }
    atk_object_set_name(gtk_widget_get_accessible(a->switch_page), name);
}

void
select_page(Alba *a, gint page)
{
    GtkListBoxRow *row = page == FILES_PAGE ? NULL : gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), page);
    if (!row && page != FILES_PAGE)
        return;
    a->page = page;
    update_switch(a);
    a->editing = FALSE;
    a->syncing = TRUE;
    if (row)
        gtk_list_box_select_row(GTK_LIST_BOX(a->nav), row);
    else
        gtk_list_box_unselect_all(GTK_LIST_BOX(a->nav));
    for (gint i = 0; i < 2; i++)
        if (a->views[i])
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->views[i]), page == (i ? FILES_PAGE : RECENT));
    gtk_entry_set_text(GTK_ENTRY(a->search), "");
    a->syncing = FALSE;
    alba_refresh(a);
}

void
switch_page(GtkButton *button, Alba *a)
{
    select_page(a, a->page == HOME ? ALL : HOME);
    gtk_widget_grab_focus(a->search);
}

GtkWidget *
switch_button(Alba *a, gboolean bottom)
{
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_widget_set_name(b, "alba-switch-page");
    GtkWidget *image = gtk_image_new();
    if (bottom) {
        GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 8, 0);
        GtkWidget *text = pack(line, label(NULL, NULL), FALSE);
        pack(line, image, FALSE);
        gtk_container_add(GTK_CONTAINER(b), line);
        g_object_set_data(G_OBJECT(b), "label", text);
        add_class(b, "switch-bottom");
    } else {
        gtk_container_add(GTK_CONTAINER(b), image);
    }
    g_object_set_data(G_OBJECT(b), "image", image);
    g_signal_connect(b, "clicked", G_CALLBACK(switch_page), a);
    return b;
}

/* Recent applications and files: pressed shows them, released goes Home. */
void
view_toggled(GtkToggleButton *button, Alba *a)
{
    if (a->syncing)
        return;
    gint page = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "page"));
    select_page(a, gtk_toggle_button_get_active(button) ? page : HOME);
    gtk_widget_grab_focus(a->search);
}

void
nav_activated(GtkListBox *list, GtkListBoxRow *row, Alba *a)
{
    if (a->syncing || !row)
        return;
    select_page(a, gtk_list_box_row_get_index(row));
    gtk_widget_grab_focus(a->search);
}

static void
nav_row(Alba *a, const gchar *id, const gchar *title, const gchar *icon, gboolean compact)
{
    GtkWidget *row = gtk_list_box_row_new();
    if (id)
        gtk_widget_set_name(row, id);
    else
        add_class(row, "alba-category");
    GtkWidget *line = box(GTK_ORIENTATION_HORIZONTAL, 10, 0);
    if (a->prefs.category_icons) {
        GtkIconTheme *theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(a->nav));
        const gchar *name = (icon && *icon) ? icon : "applications-other";
        g_autofree gchar *symbolic = g_strconcat(name, "-symbolic", NULL);
        if (gtk_icon_theme_has_icon(theme, symbolic))
            name = symbolic;
        else if (!gtk_icon_theme_has_icon(theme, name))
            name = "folder-symbolic";
        pack(line, alba_nav_icon(name, a->prefs.category_size), FALSE);
    }
    if (!compact) {
        GtkWidget *title_label = pack(line, label(title, NULL), TRUE);
        truncate_label(title_label);
    }
    gtk_widget_set_tooltip_text(row, title);
    atk_object_set_name(gtk_widget_get_accessible(row), title);
    gtk_container_add(GTK_CONTAINER(row), line);
    gtk_container_add(GTK_CONTAINER(a->nav), row);
}

void
nav_header(GtkListBoxRow *row, GtkListBoxRow *previous, gpointer data)
{
    Alba *a = data;
    if (gtk_list_box_row_get_index(row) != CATEGORY)
        return;
    GtkWidget *header = a->compact ? gtk_separator_new(GTK_ORIENTATION_HORIZONTAL)
                                   : label(_("Categories"), "section");
    add_class(header, "dim-label");
    gtk_widget_set_margin_start(header, 10);
    gtk_widget_set_margin_end(header, 8);
    gtk_widget_set_margin_top(header, 18);
    gtk_widget_set_margin_bottom(header, 6);
    gtk_list_box_row_set_header(row, header);
    gtk_widget_show(header);
}

void
build_nav(Alba *a, gboolean compact)
{
    if (a->nav_valid && a->compact == compact)
        return;
    a->compact = compact;
    a->nav_valid = TRUE;
    destroy_children(a->nav);
    nav_row(a, "alba-nav-home", _("Home"), "go-home", compact);
    nav_row(a, "alba-nav-all", _("All apps"), "view-app-grid", compact);
    nav_row(a, "alba-nav-recent", _("Recent"), "document-open-recent", compact);
    if (a->catalog) {
        for (guint i = 0; i < a->catalog->categories->len; i++) {
            AlbaCategory *cat = g_ptr_array_index(a->catalog->categories, i);
            nav_row(a, NULL, cat->name, cat->icon, compact);
        }
    }
    gtk_widget_show_all(a->nav);
    gtk_widget_set_visible(GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->nav), RECENT)),
                           a->prefs.remember);
}

static void
clear_recent(GtkButton *button, Alba *a)
{
    g_ptr_array_set_size(a->prefs.recent, 0);
    alba_save_ids(a, FALSE);
    alba_refresh(a);
}

void
build_list(Alba *a)
{
    GtkWidget *page = box(GTK_ORIENTATION_VERTICAL, 4, 0);
    gtk_widget_set_name(page, "alba-results");
    GtkWidget *bar = pack(page, box(GTK_ORIENTATION_HORIZONTAL, 8, 10), FALSE);
    gtk_widget_set_margin_start(bar, 6);
    a->title = pack(bar, label(NULL, "heading"), TRUE);
    truncate_label(a->title);
    a->count = pack(bar, label(NULL, "dim-label"), FALSE);
    gtk_widget_set_name(a->count, "alba-count");
    a->clear = pack(bar, flat_button("edit-clear-all-symbolic", _("Clear history"),
                                      G_CALLBACK(clear_recent), a), FALSE);
    gtk_widget_set_name(a->clear, "alba-clear-history");
    a->list = new_list(a, FALSE);
    gtk_widget_set_name(a->list, "alba-applications");
    a->list_scroll = pack(page, scroll(a->list), TRUE);
    if (a->prefs.grid) {
        a->grid = new_grid(a, APPS_GRID);
        gtk_widget_set_name(a->grid, "alba-grid");
        a->grid_scroll = pack(page, scroll(a->grid), TRUE);
    }
    gtk_stack_add_named(GTK_STACK(a->pages), page, "list");

    a->empty = box(GTK_ORIENTATION_VERTICAL, 12, 12);
    gtk_widget_set_name(a->empty, "alba-empty");
    gtk_widget_set_valign(a->empty, GTK_ALIGN_CENTER);
    pack(a->empty, symbol("system-search-symbolic", 36), FALSE);
    a->empty_text = pack(a->empty, label("", "dim-label"), FALSE);
    gtk_label_set_xalign(GTK_LABEL(a->empty_text), 0.5);
    gtk_label_set_line_wrap(GTK_LABEL(a->empty_text), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(a->empty_text), 24);
    gtk_label_set_justify(GTK_LABEL(a->empty_text), GTK_JUSTIFY_CENTER);
    gtk_stack_add_named(GTK_STACK(a->pages), a->empty, "empty");
}

static void
empty_page(Alba *a, const gchar *message)
{
    gtk_label_set_text(GTK_LABEL(a->empty_text), message);
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "empty");
}

/* One visible grid and up to five inactive ones. Each GtkIconView has
 * two renderers, not a widget per app. Reuse the least recently used view
 * on overflow, keeping its previous category's much cheaper model. */
enum { MAX_ICON_VIEWS = 6 };

static GtkWidget *
take_icon_view(Alba *a, GtkTreeModel *model)
{
    for (GList *l = a->icon_views.head; l; l = l->next) {
        GtkWidget *sw = l->data;
        GtkWidget *view = gtk_bin_get_child(GTK_BIN(sw));
        if (gtk_icon_view_get_model(GTK_ICON_VIEW(view)) == model) {
            g_queue_delete_link(&a->icon_views, l);
            return sw;
        }
    }
    if (a->icon_views.length >= MAX_ICON_VIEWS - 1)
        return g_queue_pop_tail(&a->icon_views);
    GtkWidget *view = new_grid(a, APPS_GRID);
    gtk_widget_set_name(view, "alba-grid");
    gtk_widget_show(view);
    return pack(gtk_widget_get_parent(a->grid_scroll), scroll(view), TRUE);
}

static void
show_icon_model(Alba *a, GtkTreeModel *model)
{
    GtkTreeModel *current = gtk_icon_view_get_model(GTK_ICON_VIEW(a->grid));
    if (current && current != model) {
        GtkWidget *next = take_icon_view(a, model);
        gtk_widget_hide(a->grid_scroll);
        g_queue_push_head(&a->icon_views, a->grid_scroll);
        a->grid_scroll = next;
        a->grid = gtk_bin_get_child(GTK_BIN(next));
    }
    GtkIconView *icons = GTK_ICON_VIEW(a->grid);
    if (gtk_icon_view_get_model(icons) != model) {
        /* Avoid a redundant unconstrained first pass when the page already
         * has an allocation. The grid still uses its own final allocation. */
        gint width = gtk_widget_get_allocated_width(a->pages);
        if (width > 1 && gtk_icon_view_get_item_width(icons) < 0)
            alba_grid_width(a->grid, width);
        gtk_icon_view_set_model(icons, model);
    }
    gtk_icon_view_unselect_all(icons);
    gtk_widget_show(a->grid_scroll);
    reset_scroll(a->grid_scroll);
}

/* Title, count and which of list or grid the results page shows. */
static void
list_header(Alba *a, const gchar *title, guint n, gboolean clearable, gboolean grid)
{
    gtk_label_set_text(GTK_LABEL(a->title), title);
    g_autofree gchar *count = g_strdup_printf("%u", n);
    gtk_label_set_text(GTK_LABEL(a->count), count);
    gtk_widget_set_visible(a->count, a->prefs.show_count);
    gtk_widget_set_visible(a->clear, clearable);
    gtk_widget_set_visible(a->list_scroll, !grid);
    if (a->grid && (!grid || GTK_IS_FLOW_BOX(a->grid)))
        gtk_widget_set_visible(a->grid_scroll, grid);
}

/* The list on a model, with the cursor on its first row. */
static void
list_rows(Alba *a, GtkTreeModel *model, gboolean searching)
{
    GtkTreeView *view = GTK_TREE_VIEW(a->list);
    fit_rows(a);
    if (gtk_tree_view_get_model(view) != model)
        gtk_tree_view_set_model(view, model);
    GtkTreeIter iter;
    if (gtk_tree_model_get_iter_first(model, &iter)) {
        g_autoptr(GtkTreePath) first = gtk_tree_model_get_path(model, &iter);
        gtk_tree_view_set_cursor(view, first, gtk_tree_view_get_column(view, 0), FALSE);
        if (!searching)
            gtk_tree_selection_unselect_all(gtk_tree_view_get_selection(view));
        gtk_tree_view_scroll_to_cell(view, first, NULL, TRUE, 0, 0);
    }
}

static void
fill_list(Alba *a, const gchar *title, GPtrArray *apps, gboolean recent, gboolean searching)
{
    gboolean grid = a->grid && !searching && !recent;
    if (!apps->len) {
        empty_page(a, recent ? _("No recent launches yet.") : _("No matches. Try another name or keyword."));
        return;
    }
    list_header(a, title, apps->len, recent, grid);
    if (grid && GTK_IS_FLOW_BOX(a->grid)) {
        if (a->flow_apps != apps) {
            fill_flow(a, a->grid, apps, APPS_GRID);
            a->flow_apps = apps;
        }
        gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "list");
        reset_scroll(a->grid_scroll);
        return;
    }
    GtkTreeModel *model = GTK_TREE_MODEL(alba_model_for(a, apps, grid));
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "list");
    if (grid) {
        show_icon_model(a, model);
        return;
    }
    list_rows(a, model, searching);
}

/* Read again on every visit: the list belongs to every application. */
static void
fill_files(Alba *a)
{
    g_clear_object(&a->files);
    a->files = recent_files_store(a);
    GtkTreeModel *model = GTK_TREE_MODEL(a->files);
    gint n = gtk_tree_model_iter_n_children(model, NULL);
    if (!n) {
        empty_page(a, _("No recent files."));
        return;
    }
    list_header(a, _("Recent files"), n, FALSE, FALSE);
    gtk_stack_set_visible_child_name(GTK_STACK(a->pages), "list");
    list_rows(a, model, FALSE);
}

void
alba_refresh(Alba *a)
{
    if (!a->window)
        return;
    /* A query is transient. Never accumulate search results by term. */
    alba_forget_model(a, &a->matches);
    g_autoptr(AlbaQuery) query = alba_query_new(gtk_entry_get_text(GTK_ENTRY(a->search)));
    if (!*query->text && a->page == FILES_PAGE) {
        fill_files(a); /* Files do not need the catalog. */
        return;
    }
    if (!a->catalog || !a->catalog->apps->len) {
        empty_page(a, _("No applications found. Check the Xfce menu configuration."));
        return;
    }
    if (*query->text) {
        a->matches = alba_search(a->catalog, query);
        fill_list(a, _("Search results"), a->matches, FALSE, TRUE);
    } else if (a->page == HOME) {
        fill_home(a);

    } else if (a->page == RECENT && a->prefs.remember) {
        GPtrArray *recent = recent_apps(a);
        fill_list(a, _("Recent"), recent, TRUE, FALSE);
    } else if (a->page >= CATEGORY && (guint)(a->page - CATEGORY) < a->catalog->categories->len) {
        AlbaCategory *cat = a->catalog->categories->pdata[a->page - CATEGORY];
        fill_list(a, cat->name, cat->apps, FALSE, FALSE);
    } else {
        fill_list(a, _("All applications"), a->catalog->apps, FALSE, FALSE);
    }
}

void
search_changed(GtkEditable *entry, Alba *a)
{
    gtk_widget_set_visible(a->hint, !*gtk_entry_get_text(GTK_ENTRY(entry)));
    if (!a->syncing) {
        a->editing = FALSE;
        alba_refresh(a);
    }
}
