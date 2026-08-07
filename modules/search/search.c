#include "search.h"
#include "../../app.h"

void open_search(GtkButton* self, gpointer user_data) {
  log_msg("Calling rofi!\n");
  g_spawn_command_line_async("rofi -show drun", NULL);
}

void setup_search(GtkWidget *root_box) {
  GtkWidget *search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);

  GtkGesture* click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  search_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), search_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(open_search), NULL);
  gtk_widget_add_controller(search_box, GTK_EVENT_CONTROLLER(click_gest));

  gtk_box_append(GTK_BOX(root_box), search_box);
  gtk_widget_add_css_class(search_box, "box-module");

  GtkWidget *search_icon = gtk_image_new_from_icon_name("system-search-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(search_icon), 16);
  gtk_widget_add_css_class(search_icon, "search_icon");
  gtk_box_append(GTK_BOX(search_box), search_icon);
}

