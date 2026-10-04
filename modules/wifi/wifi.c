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

static void update_icon(GtkWidget *icon, gboolean isActive, int signal_strength, const char *ssid) {
  if (isActive) {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), signal_icon(signal_strength));
    gtk_widget_set_tooltip_text(icon, ssid ? ssid : "Connected");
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
static char *ap_ssid(NMAccessPoint *ap) {
  GBytes *raw = nm_access_point_get_ssid(ap);
  return raw ? nm_utils_ssid_to_utf8(g_bytes_get_data(raw, NULL), g_bytes_get_size(raw)) : NULL;
}

static void on_ap_strength_changed(NMAccessPoint *ap, GParamSpec *pspec, gpointer user_data)
{
    GtkWidget *icon = GTK_WIDGET(user_data);
    char *ssid = ap_ssid(ap);
    update_icon(icon, true, nm_access_point_get_strength(ap), ssid);
    g_free(ssid);
}

static void watch_active_ap(NMDeviceWifi *wifi_device, GtkWidget *icon)
{
    // the AP this icon already holds a handler on. Stored per icon (one per bar), with a ref
    // so the pointer stays valid until we disconnect from it.
    NMAccessPoint *watched = g_object_get_data(G_OBJECT(icon), "watched-ap");
    NMAccessPoint *ap = nm_device_wifi_get_active_access_point(wifi_device);

    // NM keeps old AP objects alive and still updating their strength while the
    // BSS stays visible, so a leftover handler would repaint with the wrong network
    if (watched && watched != ap) {
        g_signal_handlers_disconnect_by_func(watched, G_CALLBACK(on_ap_strength_changed), icon);
        g_object_set_data(G_OBJECT(icon), "watched-ap", NULL);  // drops the ref
        watched = NULL;
    }

    if (!ap || nm_device_get_state(NM_DEVICE(wifi_device)) != NM_DEVICE_STATE_ACTIVATED) {
        update_icon(icon, false, 0, NULL);  // not connected to any AP
        return;
    }

    char *ssid = ap_ssid(ap);
    update_icon(icon, true, nm_access_point_get_strength(ap), ssid);
    g_free(ssid);

    if (watched != ap) {
        // _object variant: auto-disconnects when icon is destroyed
        g_signal_connect_object(ap, "notify::strength", G_CALLBACK(on_ap_strength_changed), icon, 0);
        g_object_set_data_full(G_OBJECT(icon), "watched-ap", g_object_ref(ap), g_object_unref);
    }
}

static void on_active_ap_changed(NMDeviceWifi *wifi_device, GParamSpec *pspec, gpointer user_data)
{
    watch_active_ap(wifi_device, GTK_WIDGET(user_data));
}

/* NM Client Signals */
static NMDeviceWifi *wifi_dev;  // set in setup_nm_client

static void on_nm_state_changed(NMClient *client, GParamSpec *pspec, gpointer user_data){
  GtkWidget* icon = GTK_WIDGET(user_data);

  // nm_client_get_state() is machine-wide: ethernet or wg0 being up would light
  // the wifi icon. Ask the wifi device, and read the real strength off its AP.
  if (wifi_dev) watch_active_ap(wifi_dev, icon);
  else          update_icon(icon, false, 0, NULL);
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
  g_signal_connect_object(client, "notify::state", G_CALLBACK(on_nm_state_changed), icon, 0);

  // Wi-Fi signal strength, if a Wi-Fi device exists
  const GPtrArray *devices = nm_client_get_devices(client);
  for (guint i = 0; i < devices->len; i++) {
    NMDevice *device = g_ptr_array_index(devices, i);
    if (NM_IS_DEVICE_WIFI(device)) {
      NMDeviceWifi *wifi = NM_DEVICE_WIFI(device);
      wifi_dev = wifi;
      watch_active_ap(wifi, icon);  // subscribes to the current AP's "notify::strength"
      g_signal_connect_object(wifi, "notify::active-access-point", //watch for AP changes to re-sub when needed
                              G_CALLBACK(on_active_ap_changed), icon, 0);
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
  gtk_image_set_pixel_size(GTK_IMAGE(wifi_icon), 14);
  gtk_widget_add_css_class(wifi_icon, "wifi_icon");
  gtk_box_append(GTK_BOX(wifi_box), wifi_icon);

  setup_nm_client(wifi_icon);
}
