#include "wifi.h"
#include "glib.h"
#include <stdio.h>
#include "../../app.h"
#include "gtk/gtk.h"
#include <NetworkManager.h>

static void open_wifi_manager(GtkButton* self, gpointer user_data) {
  log_msg("Calling network manager!\n");
  g_spawn_command_line_async("ghostty --class=wifi.popup -e wifitui", NULL);
}

/* Icon */
static const char *signal_icon(int strength) {
  if (strength >= 75) return "network-wireless-signal-excellent-symbolic";
  if (strength >= 50) return "network-wireless-signal-good-symbolic";
  if (strength >= 25) return "network-wireless-signal-ok-symbolic";
  return "network-wireless-signal-weak-symbolic";
}
static void update_icon(GtkWidget *icon, gboolean isActive, int signal_strength) {
  if (isActive) {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), signal_icon(signal_strength));
    gtk_widget_set_tooltip_text(icon, "ssid");
    gtk_widget_add_css_class(icon, "wifi-active");
    gtk_widget_remove_css_class(icon, "wifi-inactive");
  } else {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), "network-wireless-offline-symbolic");
    gtk_widget_set_tooltip_text(icon, "Not connected");
    gtk_widget_add_css_class(icon, "wifi-inactive");
    gtk_widget_remove_css_class(icon, "wifi-active");
  }
}

/* AP Signals */
static void on_ap_strength_changed(NMAccessPoint *ap, GParamSpec *pspec, gpointer user_data)
{
    GtkWidget *icon = GTK_WIDGET(user_data);
    update_icon(icon, true, nm_access_point_get_strength(ap));
}

static void watch_active_ap(NMDeviceWifi *wifi_device, GtkWidget *icon)
{
    NMAccessPoint *ap = nm_device_wifi_get_active_access_point(wifi_device);
    if (!ap) {
        update_icon(icon, false, 0);  // not connected to any AP
        return;
    }

    update_icon(icon, true, nm_access_point_get_strength(ap));
    g_signal_connect(ap, "notify::strength", G_CALLBACK(on_ap_strength_changed), icon);
}

static void on_active_ap_changed(NMDeviceWifi *wifi_device, GParamSpec *pspec, gpointer user_data)
{
    watch_active_ap(wifi_device, GTK_WIDGET(user_data));
}

/* NM Client Signals */
static void on_nm_state_changed(NMClient *client, GParamSpec *pspec, gpointer user_data){
  NMState state = nm_client_get_state(client);
  GtkWidget* icon = GTK_WIDGET(user_data);

  gboolean active = (state == NM_STATE_CONNECTED_GLOBAL ||
                          state == NM_STATE_CONNECTED_SITE ||
                          state == NM_STATE_CONNECTED_LOCAL);

  update_icon(icon, active, 100);
}

NMClient *setup_nm_client(GtkWidget *icon) {
  GError *error = NULL;
  NMClient *client = nm_client_new(NULL, &error);
  if (!client) {
    g_warning("Failed to connect to NetworkManager: %s", error->message);
    g_error_free(error);
    return NULL;
  }

  // Fires on any overall state transition, including connected <-> disconnected
  g_signal_connect(client, "notify::state", G_CALLBACK(on_nm_state_changed), icon);

  // Wi-Fi signal strength, if a Wi-Fi device exists
  const GPtrArray *devices = nm_client_get_devices(client);
  for (guint i = 0; i < devices->len; i++) {
    NMDevice *device = g_ptr_array_index(devices, i);
    if (NM_IS_DEVICE_WIFI(device)) {
      NMDeviceWifi *wifi = NM_DEVICE_WIFI(device);
      watch_active_ap(wifi, icon);  // subscribes to the current AP's "notify::strength"
      g_signal_connect(wifi, "notify::active-access-point", //watch for AP changes to re-sub when needed
                        G_CALLBACK(on_active_ap_changed), icon);
      break;
    }
  }

  return client;
}

void setup_wifi(GtkWidget *root_box){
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

  setup_nm_client(wifi_icon);
}
