#include "wifi.h"
#include "glib.h"
#include <stdio.h>
#include "../../app.h"
#include "gtk/gtk.h"

static const char *signal_icon(int strength) {
  if (strength >= 75) return "network-wireless-signal-excellent-symbolic";
  if (strength >= 50) return "network-wireless-signal-good-symbolic";
  if (strength >= 25) return "network-wireless-signal-ok-symbolic";
  return "network-wireless-signal-weak-symbolic";
}

static void on_nmcli_done(GObject *source, GAsyncResult *res, gpointer user_data) {
  GtkWidget* icon = GTK_WIDGET(user_data);

  gchar *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), res, &out, NULL, NULL);
  g_object_unref(source);

  gchar *ssid = NULL;
  int strength = 0;
  gboolean active = FALSE;

  if (out) {
    gchar **lines = g_strsplit(out, "\n", -1);
    for (int i = 0; lines[i]; i++) {
      if (!g_str_has_prefix(lines[i], "yes:")) continue;

      // "yes:<ssid>:<signal>" - ssid may itself contain escaped colons
      gchar *sig_sep = strrchr(lines[i], ':');
      if (!sig_sep) continue;

      *sig_sep = '\0';
      strength = atoi(sig_sep + 1);
      ssid = g_strdup(lines[i] + strlen("yes:"));
      active = TRUE;
      break;
    }
    g_strfreev(lines);
  }
  g_free(out);

  if (active) {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), signal_icon(strength));
    gtk_widget_set_tooltip_text(icon, ssid);
    gtk_widget_add_css_class(icon, "wifi-active");
    gtk_widget_remove_css_class(icon, "wifi-inactive");
  } else {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), "network-wireless-offline-symbolic");
    gtk_widget_set_tooltip_text(icon, "Not connected");
    gtk_widget_add_css_class(icon, "wifi-inactive");
    gtk_widget_remove_css_class(icon, "wifi-active");
  }

  g_free(ssid);
  g_object_unref(icon);
}

gboolean update_wifi(gpointer user_data){
  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "nmcli", "-t", "-f", "ACTIVE,SSID,SIGNAL", "dev", "wifi", NULL);
  if (!proc) {
    return G_SOURCE_CONTINUE;
  }

  // hold a ref so the icon outlives the call if its monitor goes away
  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_nmcli_done,
                                      g_object_ref(user_data));

  return G_SOURCE_CONTINUE;
}

void open_wifi_manager(GtkButton* self, gpointer user_data) {
  log_msg("Calling network manager!\n");
  g_spawn_command_line_async("ghostty --class=wifi.popup -e wifitui", NULL);
}

int setup_wifi(GtkWidget *root_box){
  GtkWidget *wifi_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);

  GtkGesture* click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  wifi_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), wifi_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(open_wifi_manager),  NULL);
  gtk_widget_add_controller(wifi_box, GTK_EVENT_CONTROLLER(click_gest));

  gtk_box_append(GTK_BOX(root_box), wifi_box);
  gtk_widget_add_css_class(wifi_box, "box-module");

  GtkWidget *wifi_icon = gtk_image_new_from_icon_name("network-wireless-offline-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(wifi_icon), 16);
  gtk_widget_add_css_class(wifi_icon, "wifi_icon");
  gtk_box_append(GTK_BOX(wifi_box), wifi_icon);

  int timeout_id = g_timeout_add(3000, update_wifi, wifi_icon);
  update_wifi(wifi_icon);

  return timeout_id;
}
