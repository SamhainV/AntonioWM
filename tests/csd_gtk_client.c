#include <gtk/gtk.h>

static void menu_position(GtkWidget *button, GtkAllocation *allocation, gpointer parent)
{
    gint x, y;
    GdkWindow *window = gtk_widget_get_window(GTK_WIDGET(parent));
    if (window && gtk_widget_translate_coordinates(button, GTK_WIDGET(parent),
            allocation->width / 2, allocation->height / 2, &x, &y)) {
        gulong point = (gulong)x | ((gulong)y << 16);
        gdk_property_change(window, gdk_atom_intern_static_string("_AWM_TEST_MENU_POINT"),
            gdk_atom_intern_static_string("CARDINAL"), 32, GDK_PROP_MODE_REPLACE,
            (const guchar *)&point, 1);
    }
}

static void dialog(GtkButton *button, gpointer parent)
{
    GtkWidget *child = gtk_message_dialog_new(GTK_WINDOW(parent),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_INFO,
        GTK_BUTTONS_CLOSE, "Temporary CSD test dialog");
    (void)button;
    gtk_dialog_run(GTK_DIALOG(child));
    gtk_widget_destroy(child);
}
int main(int argc, char **argv)
{
    GtkWidget *window, *header, *button, *menu_button, *menu;
    gtk_init(&argc, &argv);
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_wmclass(GTK_WINDOW(window), "awm-csd-gtk", "AwmCsdGtk");
    gtk_window_set_default_size(GTK_WINDOW(window), 650, 400);
    header = gtk_header_bar_new();
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Temporary GTK CSD test");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    button = gtk_button_new_with_label("Dialog");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), button);
    g_signal_connect(button, "clicked", G_CALLBACK(dialog), window);
    menu_button = gtk_menu_button_new();
    gtk_button_set_label(GTK_BUTTON(menu_button), "Menu");
    menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_menu_item_new_with_label("Temporary item"));
    gtk_widget_show_all(menu);
    gtk_menu_button_set_popup(GTK_MENU_BUTTON(menu_button), menu);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), menu_button);
    gtk_window_set_titlebar(GTK_WINDOW(window), header);
    g_signal_connect_after(menu_button, "size-allocate", G_CALLBACK(menu_position), window);
    gtk_container_add(GTK_CONTAINER(window), gtk_label_new("Isolated GTK3 regression fixture"));
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_show_all(window); gtk_main(); return 0;
}
