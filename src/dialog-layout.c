/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dialog.h"

/* Presets only change ordinary settings. No second source of layout state.
 * The first four set the start page, the sidebar and the application view.
 * Two columns also sets the components and the shape of Home, and leaves the
 * application view as it is. */
enum { TWO_COLUMNS = 4 };
static const struct {
    gint start, side;
    gboolean grid;
    const gchar *summary;
} layouts[] = {
    { ALL, SIDE_LEFT, FALSE, N_("Opens the application list with categories on the left.") },
    { ALL, SIDE_LEFT, TRUE, N_("Opens the application grid. Home shows your favorite tiles.") },
    { ALL, SIDE_HIDDEN, FALSE, N_("Hides the sidebar. Use the button next to search to switch between Home and All apps.") },
    { HOME, SIDE_LEFT, FALSE, N_("Opens Home with favorites in a grid and recent applications in a list.") },
    [TWO_COLUMNS] = { HOME, SIDE_HIDDEN, FALSE, N_("Opens Home with favorites in a list, without recent applications, and the button to all applications below it. The right column holds your folders and recent items. Search goes at the bottom, next to settings, lock and session. The menu is 550 pixels wide.") }
};

/* Two columns: where each shown component goes, from top to bottom and from
 * left to right. Components not listed are hidden. The column holds places
 * and recent items; tools go next to search. */
static const struct {
    gint part, place;
} two_columns[] = {
    { PART_AVATAR, COLUMN }, { PART_USER, COLUMN }, { PART_DOCUMENTS, COLUMN },
    { PART_PICTURES, COLUMN }, { PART_MUSIC, COLUMN }, { PART_DOWNLOADS, COLUMN },
    { PART_FOLDER, COLUMN }, { PART_RECENT_FILES, COLUMN }, { PART_RECENT_APPS, COLUMN },
    { PART_SETTINGS, SEARCH_RIGHT }, { PART_PREFERENCES, SEARCH_RIGHT },
    { PART_LOCK, SEARCH_RIGHT }, { PART_SESSION, SEARCH_RIGHT },
};

/* Narrower than the usual size: a list on the left needs less room than a
 * grid. Not part of matches(): the width can be fine-tuned afterwards. */
enum { TWO_COLUMNS_WIDTH = 550 };

/* Where the form places a component; N_PLACES when it is not shown. */
static gint
shown_at(Form *f, gint part)
{
    gint index = gtk_combo_box_get_active(GTK_COMBO_BOX(f->input[FIRST_PART + part]));
    return index >= 0 && index < N_PLACES ? index : N_PLACES;
}

static gint
two_columns_place(gint part)
{
    for (guint i = 0; i < G_N_ELEMENTS(two_columns); i++)
        if (two_columns[i].part == part)
            return two_columns[i].place;
    return N_PLACES;
}

static gboolean
matches(Form *f, guint i)
{
    if (layouts[i].start != form_value(f, START) || layouts[i].side != form_value(f, SIDE))
        return FALSE;
    if (i != TWO_COLUMNS)
        return layouts[i].grid == form_value(f, GRID);
    if (!form_value(f, BOTTOM) || !form_value(f, SWITCH_BOTTOM) || !form_value(f, FAVORITES_LIST) ||
        form_value(f, HOME_RECENT))
        return FALSE;
    /* The order within a place is the user's to change. */
    for (gint part = 0; part < N_PARTS; part++)
        if (shown_at(f, part) != two_columns_place(part))
            return FALSE;
    return TRUE;
}

static void
set_two_columns(Form *f)
{
    Placement *pl = &f->placement;
    gint order[N_PARTS], n = 0;
    for (guint i = 0; i < G_N_ELEMENTS(two_columns); i++)
        order[n++] = two_columns[i].part;
    for (gint i = 0; i < N_PARTS; i++)
        if (two_columns_place(pl->order[i]) == N_PLACES)
            order[n++] = pl->order[i];
    memcpy(pl->order, order, sizeof order);
    for (gint part = 0; part < N_PARTS; part++) {
        gint place = two_columns_place(part);
        if (place < N_PLACES)
            pl->place[part] = place;
        form_set_value(f, FIRST_PART + part, place < N_PLACES);
    }
    form_set_value(f, BOTTOM, TRUE);
    form_set_value(f, SWITCH_BOTTOM, TRUE);
    form_set_value(f, FAVORITES_LIST, TRUE);
    form_set_value(f, HOME_RECENT, FALSE);
    form_set_value(f, WIDTH, TWO_COLUMNS_WIDTH);
}

/* The traditional components, as Reset component layout leaves them. */
static void
plain_components(Form *f)
{
    f->placement = alba_traditional;
    form_set_value(f, BOTTOM, FALSE);
    form_set_value(f, SWITCH_BOTTOM, FALSE);
    for (gint i = FIRST_PART; i < N_OPTIONS; i++)
        form_set_value(f, i, alba_options[i].initial);
}

void
form_update(GtkWidget *widget, Form *f)
{
    if (f->updating)
        return;
    f->updating = TRUE;
    gboolean remember = form_value(f, REMEMBER);
    if (!remember && form_value(f, START) == RECENT)
        form_set_value(f, START, HOME);
    form_optional_row(f->input[START], RECENT, _("Recent"), remember);
    gtk_widget_set_sensitive(f->input[RECENT_LIMIT], remember);
    gboolean visible = form_value(f, SIDE) != SIDE_HIDDEN;
    gboolean icons = visible && form_value(f, CATEGORY_ICONS);
    gtk_widget_set_sensitive(f->input[CATEGORY_ICONS], visible);
    gtk_widget_set_sensitive(f->input[COMPACT], icons);
    gtk_widget_set_sensitive(f->input[CATEGORY_SIZE], icons);

    guint i;
    for (i = 0; i < G_N_ELEMENTS(layouts); i++)
        if (matches(f, i))
            break;
    gboolean custom = i == G_N_ELEMENTS(layouts);
    form_optional_row(f->preset, G_N_ELEMENTS(layouts), _("Custom"), custom);
    gtk_combo_box_set_active(GTK_COMBO_BOX(f->preset), i);
    gtk_label_set_text(GTK_LABEL(f->summary), custom
        ? _("Your own combination of start page, sidebar, application view and components.")
        : _(layouts[i].summary));
    f->updating = FALSE;
}

/* Arrows follow the order within the place: left to right in the bars, top
 * to bottom in the right column. */
static void
point_arrows(Form *f, gint id, gboolean vertical)
{
    gint state = vertical ? 2 : 1;
    if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(f->move[id][0]), "alba-arrows")) == state)
        return;
    const gchar *title = alba_component_title(id);
    for (gint side = 0; side < 2; side++) {
        GtkWidget *b = f->move[id][side];
        const gchar *icon = vertical ? (side ? "go-down-symbolic" : "go-up-symbolic")
                                     : (side ? "go-next-symbolic" : "go-previous-symbolic");
        g_autofree gchar *tip = g_strdup_printf(vertical ? (side ? _("Move %s down") : _("Move %s up"))
                                                         : (side ? _("Move %s right") : _("Move %s left")),
                                                title);
        gtk_button_set_image(GTK_BUTTON(b), gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_MENU));
        gtk_widget_set_tooltip_text(b, tip);
        atk_object_set_name(gtk_widget_get_accessible(b), tip);
        g_object_set_data(G_OBJECT(b), "alba-arrows", GINT_TO_POINTER(state));
    }
}

void
form_refresh_components(GtkWidget *widget, Form *f)
{
    if (f->updating)
        return;
    for (gint id = 0; id < N_PARTS; id++) {
        gint index = gtk_combo_box_get_active(GTK_COMBO_BOX(f->input[FIRST_PART + id]));
        if (index >= 0 && index < N_PLACES)
            f->placement.place[id] = index;
    }
    Preferences p = form_draft(f);
    gtk_widget_set_sensitive(f->input[SWITCH_BOTTOM], p.side == SIDE_HIDDEN);
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p.placement.order[i];
        point_arrows(f, id, p.visible[id] && p.placement.place[id] == COLUMN);
        for (gint side = 0; side < 2; side++) {
            gint j = alba_neighbor(&p, i, side ? 1 : -1);
            gtk_widget_set_sensitive(f->move[id][side], j >= 0);
        }
    }
    GtkWidget *old = gtk_bin_get_child(GTK_BIN(f->diagram));
    if (old)
        gtk_widget_destroy(old);
    gtk_container_add(GTK_CONTAINER(f->diagram), alba_components_preview(&p));
    gtk_widget_show_all(f->diagram);
    form_update(NULL, f);
}

static void
choose_layout(GtkComboBox *combo, Form *f)
{
    if (f->updating)
        return;
    guint i = gtk_combo_box_get_active(combo);
    if (i < G_N_ELEMENTS(layouts)) {
        /* Leaving Two columns takes back what only it had changed. */
        gboolean was_columns = matches(f, TWO_COLUMNS);
        f->updating = TRUE;
        form_set_value(f, START, layouts[i].start);
        form_set_value(f, SIDE, layouts[i].side);
        if (i == TWO_COLUMNS) {
            set_two_columns(f);
        } else {
            form_set_value(f, GRID, layouts[i].grid);
            if (was_columns) {
                plain_components(f);
                form_set_value(f, FAVORITES_LIST, alba_options[FAVORITES_LIST].initial);
                form_set_value(f, HOME_RECENT, alba_options[HOME_RECENT].initial);
                form_set_value(f, WIDTH, alba_options[WIDTH].initial);
            }
        }
        f->updating = FALSE;
    }
    form_update(NULL, f);
    form_refresh_components(NULL, f);
}

static void
move_part(GtkButton *button, Form *f)
{
    Preferences p = form_draft(f);
    for (gint i = 0; i < N_PARTS; i++) {
        gint id = p.placement.order[i];
        if (GTK_WIDGET(button) != f->move[id][0] && GTK_WIDGET(button) != f->move[id][1])
            continue;
        gint j = alba_neighbor(&p, i, GTK_WIDGET(button) == f->move[id][0] ? -1 : 1);
        if (j >= 0) {
            f->placement.order[i] = p.placement.order[j];
            f->placement.order[j] = id;
            form_refresh_components(NULL, f);
        }
        return;
    }
}

static void
reset_components(GtkButton *button, Form *f)
{
    f->updating = TRUE;
    plain_components(f);
    f->updating = FALSE;
    form_refresh_components(NULL, f);
}

void
form_components_tab(GtkWidget *g, Form *f)
{
    const gchar *positions[] = {
        _("Top left"), _("Top center"), _("Top right"),
        _("Bottom left"), _("Bottom center"), _("Bottom right"),
        _("Left of search"), _("Right of search"), _("Right column"), _("Not shown"), NULL
    };
    gtk_grid_set_row_spacing(GTK_GRID(g), 5);
    gtk_grid_set_column_spacing(GTK_GRID(g), 10);
    f->diagram = gtk_frame_new(NULL);
    /* Keep the controls still as the preview gains or loses a row. */
    gtk_widget_set_size_request(f->diagram, -1, 110);
    gtk_grid_attach(GTK_GRID(g), f->diagram, 0, 0, 3, 1);
    f->input[BOTTOM] = form_field(g, 1, _("Search bar"), form_choices((const gchar *[]){ _("Top"), _("Bottom"), NULL }));
    g_signal_connect(f->input[BOTTOM], "changed", G_CALLBACK(form_refresh_components), f);
    f->input[SWITCH_BOTTOM] = form_field(g, 2, _("Home and All button"), form_choices((const gchar *[]){
        _("Next to search"), _("Below the list"), NULL }));
    gtk_widget_set_tooltip_text(f->input[SWITCH_BOTTOM], _("Shown when the categories are hidden."));
    g_signal_connect(f->input[SWITCH_BOTTOM], "changed", G_CALLBACK(form_refresh_components), f);
    g_signal_connect(f->input[SIDE], "changed", G_CALLBACK(form_refresh_components), f);
    for (gint id = 0; id < N_PARTS; id++) {
        const gchar *title = alba_component_title(id);
        GtkWidget *combo = form_field(g, id + 3, title, form_choices(positions));
        f->input[FIRST_PART + id] = combo;
        g_signal_connect(combo, "changed", G_CALLBACK(form_refresh_components), f);
        GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(buttons), "linked");
        gtk_grid_attach(GTK_GRID(g), buttons, 2, id + 3, 1, 1);
        for (gint side = 0; side < 2; side++) {
            GtkWidget *b = gtk_button_new();
            gtk_button_set_always_show_image(GTK_BUTTON(b), TRUE);
            gtk_container_add(GTK_CONTAINER(buttons), b);
            f->move[id][side] = b;
            g_signal_connect(b, "clicked", G_CALLBACK(move_part), f);
        }
        point_arrows(f, id, FALSE);
    }
    GtkWidget *reset = gtk_button_new_with_mnemonic(_("_Reset component layout"));
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(g), reset, 0, N_PARTS + 3, 3, 1);
    g_signal_connect(reset, "clicked", G_CALLBACK(reset_components), f);
    form_note(g, N_PARTS + 4, _("Arrows change the order within a position. Only installed actions appear in the menu."), FALSE);
}

void
form_appearance_tab(GtkWidget *g, Form *f)
{
    f->preset = form_field(g, 0, _("_Layout"), form_choices((const gchar *[]){
        _("Classic"), _("Modern"), _("Minimal"), _("Hybrid"), _("Two columns"), NULL }));
    f->summary = form_note(g, 1, "", FALSE);
    f->input[GRID] = form_field(g, 2, _("Applications"), form_choices((const gchar *[]){ _("List"), _("Grid"), NULL }));
    f->input[SIDE] = form_field(g, 3, _("Categories"), form_choices((const gchar *[]){
        _("Left"), _("Right"), _("Hidden"), NULL }));
    f->input[RENDER_PROFILE] = form_field(g, 4, _("_Rendering profile"), form_choices((const gchar *[]){
        _("Lightweight"), _("Advanced customization"), NULL }));
    gtk_widget_set_tooltip_text(f->input[RENDER_PROFILE],
        _("Lightweight shares cell renderers. Advanced customization gives each tile and Home shortcut its own CSS elements."));
    form_note(g, 5, _("Size and spacing"), TRUE);
    GtkWidget *pair = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(pair, GTK_ALIGN_END);
    f->input[WIDTH] = form_number(WIDTH);
    f->input[HEIGHT] = form_number(HEIGHT);
    gtk_container_add(GTK_CONTAINER(pair), f->input[WIDTH]);
    gtk_container_add(GTK_CONTAINER(pair), gtk_label_new("×"));
    gtk_container_add(GTK_CONTAINER(pair), f->input[HEIGHT]);
    atk_object_set_name(gtk_widget_get_accessible(f->input[WIDTH]), _("Width"));
    atk_object_set_name(gtk_widget_get_accessible(f->input[HEIGHT]), _("Height"));
    form_field(g, 6, _("Width × height (px)"), pair);
    f->input[APP_SIZE] = form_field(g, 7, _("Application icons"), form_choices((const gchar *[]){
        _("Small"), _("Medium"), _("Large"), _("Extra large"), NULL }));
    form_spin(f, TILE_SIZE, g, 8, _("_Favorite icon size (px)"));
    form_spin(f, CATEGORY_SIZE, g, 9, _("Category icons (px)"));
    form_spin(f, SPACING, g, 10, _("Item spacing (px)"));
    form_note(g, 11, _("Details"), TRUE);
    form_check(f, DESCRIPTIONS, g, 12, _("Show application _descriptions in lists"));
    form_check(f, SHOW_COUNT, g, 13, _("Show application count"));
    form_check(f, CATEGORY_ICONS, g, 14, _("Show category icons"));
    form_check(f, COMPACT, g, 15, _("Show only _icons in the sidebar"));
    g_signal_connect(f->preset, "changed", G_CALLBACK(choose_layout), f);
    g_signal_connect(f->input[SIDE], "changed", G_CALLBACK(form_update), f);
    g_signal_connect(f->input[GRID], "changed", G_CALLBACK(form_update), f);
    g_signal_connect(f->input[CATEGORY_ICONS], "toggled", G_CALLBACK(form_update), f);
}
