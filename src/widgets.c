/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Small building blocks of the menu window: labels, icons, flat buttons. */
#include "menu-private.h"

gboolean
alba_debugging(void)
{
    static gint on = -1;
    if (on < 0)
        on = g_strcmp0(g_getenv("ALBA_DEBUG"), "1") == 0;
    return on;
}

gdouble
alba_debug_time(void)
{
    static gint64 start;
    gint64 now = g_get_monotonic_time();
    if (!start)
        start = now;
    return (now - start) / 1e6;
}

/* GTK 3 measures any widget with text again when only its color changes,
 * and the menu toggles :backdrop twice on every opening, once when shown
 * and once when focused. Each label then resizes its whole branch of the
 * window, and GtkIconView measures and places every item again. When only
 * :backdrop changed and the font and opacity are the same, the layout
 * cannot change: these widgets repaint with the new colors instead. */
gboolean
backdrop_only(GtkWidget *widget, StyleMemo *memo)
{
    GtkStyleContext *style = gtk_widget_get_style_context(widget);
    GtkStateFlags state = gtk_widget_get_state_flags(widget);
    PangoFontDescription *description = NULL;
    gdouble opacity = 1;
    gtk_style_context_get(style, gtk_style_context_get_state(style),
                          "font", &description, "opacity", &opacity, NULL);
    g_autofree gchar *name = description ? pango_font_description_to_string(description) : NULL;
    g_clear_pointer(&description, pango_font_description_free);
    const gchar *font = g_intern_string(name);
    gboolean same = memo->font && font == memo->font && opacity == memo->opacity &&
                    (state ^ memo->state) == GTK_STATE_FLAG_BACKDROP;
    *memo = (StyleMemo){ state, font, opacity };
    return same;
}

typedef struct {
    GtkLabel parent;
    StyleMemo memo;
} AlbaLabel;
typedef GtkLabelClass AlbaLabelClass;
G_DEFINE_TYPE(AlbaLabel, alba_label, GTK_TYPE_LABEL)

static void
alba_label_style_updated(GtkWidget *widget)
{
    if (backdrop_only(widget, &((AlbaLabel *)widget)->memo))
        gtk_widget_queue_draw(widget);
    else
        GTK_WIDGET_CLASS(alba_label_parent_class)->style_updated(widget);
}

static void
alba_label_class_init(AlbaLabelClass *klass)
{
    GTK_WIDGET_CLASS(klass)->style_updated = alba_label_style_updated;
}

static void
alba_label_init(AlbaLabel *label)
{
}

GtkWidget *
label(const gchar *title, const gchar *css)
{
    GtkWidget *w = g_object_new(alba_label_get_type(), "label", title, NULL);
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    if (css)
        add_class(w, css);
    return w;
}

GtkWidget *
symbol(const gchar *name, gint size)
{
    GtkWidget *image = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(image), size);
    return image;
}

GtkWidget *
flat_button(const gchar *name, const gchar *tip, GCallback handler, Alba *a)
{
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_container_add(GTK_CONTAINER(b), symbol(name, 18));
    gtk_widget_set_tooltip_text(b, tip);
    atk_object_set_name(gtk_widget_get_accessible(b), tip);
    g_signal_connect(b, "clicked", handler, a);
    return b;
}

GtkWidget *
scroll(GtkWidget *child)
{
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sw), child);
    return sw;
}

void
destroy_children(GtkWidget *w)
{
    g_autoptr(GList) children = gtk_container_get_children(GTK_CONTAINER(w));
    for (GList *l = children; l; l = l->next)
        gtk_widget_destroy(l->data);
}
