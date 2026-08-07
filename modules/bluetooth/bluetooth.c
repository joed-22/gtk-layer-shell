#include "bluetooth.h"
#include "glib.h"
#include <stdio.h>
#include "../../app.h"
#include "gtk/gtk.h"

gboolean update_bt(gpointer user_data){
  
  GtkWidget* icon = GTK_WIDGET(user_data);

  gchar *out = NULL;
  g_spawn_command_line_sync("bluetoothctl devices Connected", &out, NULL, NULL, NULL);
  // log_msg("resp: %s", out);
  gboolean active = out && strlen(g_strstrip(out)) > 0;
  g_free(out);

  if (active) {
    gtk_widget_add_css_class(icon, "bt-active");
    gtk_widget_remove_css_class(icon, "bt-inactive");
  } else  {
    gtk_widget_add_css_class(icon, "bt-inactive");
    gtk_widget_remove_css_class(icon, "bt-active");
  }

  return G_SOURCE_CONTINUE;
}

void open_bt_manager(GtkButton* self, gpointer user_data) {
  log_msg("Calling bluetooth manager!\n");
  g_spawn_command_line_async("blueman-manager", NULL);
}

int setup_bt(GtkWidget *root_box){
  GtkWidget *bt_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);

  GtkGesture* click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  bt_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), bt_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(open_bt_manager),    NULL);
  gtk_widget_add_controller(bt_box, GTK_EVENT_CONTROLLER(click_gest));

  gtk_box_append(GTK_BOX(root_box), bt_box);
  gtk_widget_add_css_class(bt_box, "box-module");

  GtkWidget *bt_icon = gtk_image_new_from_icon_name("bluetooth-active-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(bt_icon), 16);
  gtk_widget_add_css_class(bt_icon, "bt_icon");
  gtk_box_append(GTK_BOX(bt_box), bt_icon);

  int timeout_id = g_timeout_add(3000, update_bt, bt_icon);
  update_bt(bt_icon);

  return timeout_id;
}
