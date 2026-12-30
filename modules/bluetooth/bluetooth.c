#include "bluetooth.h"
#include "bluetooth_popover.h"
#include "glib.h"
#include <stdio.h>
#include "../../app.h"
#include "gtk/gtk.h"

// fires once bluetoothctl subprocess is finished - parse output here
static void on_bluetoothctl_done(GObject *source, GAsyncResult *res, gpointer user_data) {
  GtkWidget* icon = GTK_WIDGET(user_data);

  gchar *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), res, &out, NULL, NULL);
  g_object_unref(source);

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

  //unref icon that was passed in from update_bt
  g_object_unref(icon);
}

gboolean update_bt(gpointer user_data){
  //spawn new asnyc child process
  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "bluetoothctl", "devices", "Connected", NULL);
  if (!proc) {
    return G_SOURCE_CONTINUE;
  }

  // g_subprocess_comm - communicate with sub process until its done
  // calls ReadyCallback once ready with result
    
  // hold a ref on user_data (icon) so the icon 
  // outlives the call if its monitor goes away
  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_bluetoothctl_done,
                                      g_object_ref(user_data));

  return G_SOURCE_CONTINUE;
}

static void on_bt_released(GtkGestureClick *g, int n, double x, double y, gpointer popover) {
  switch (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g))) {
    case GDK_BUTTON_PRIMARY:
      gtk_popover_popup(GTK_POPOVER(popover));
      break;
    case GDK_BUTTON_SECONDARY:
      g_spawn_command_line_async("blueman-manager", NULL);
      break;
  }
}

int setup_bt(GtkWidget *root_box){
  GtkWidget *bt_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
  gtk_box_append(GTK_BOX(root_box), bt_box);
  gtk_widget_add_css_class(bt_box, "box-module");

  GtkWidget *popover = bluetooth_popover_new(root_box);

  GtkGesture* click_gest = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gest), 0);  // 0 = any button (l + r)
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  bt_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), bt_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_bt_released),     popover);
  gtk_widget_add_controller(bt_box, GTK_EVENT_CONTROLLER(click_gest));

  GtkWidget *bt_icon = gtk_image_new_from_icon_name("bluetooth-active-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(bt_icon), 14);
  gtk_widget_add_css_class(bt_icon, "bt_icon");
  gtk_box_append(GTK_BOX(bt_box), bt_icon);

  int timeout_id = g_timeout_add(3000, update_bt, bt_icon);
  update_bt(bt_icon);

  return timeout_id;
}
