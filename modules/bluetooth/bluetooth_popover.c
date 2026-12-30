#include "bluetooth_popover.h"
#include "../../app.h"

// one paired device
typedef struct {
  GDBusProxy *proxy;  // our handle to the device in BlueZ: read its properties, call its methods
  char *name;         // ex: "MOMENTUM 4"
  gboolean connected;
} Device;

static gboolean get_bool(GDBusProxy *proxy, const char *property) {
  GVariant *value = g_dbus_proxy_get_cached_property(proxy, property);
  if (!value) return FALSE;

  gboolean result = g_variant_get_boolean(value);
  g_variant_unref(value);
  return result;
}

static char *get_string(GDBusProxy *proxy, const char *property) {
  GVariant *value = g_dbus_proxy_get_cached_property(proxy, property);
  if (!value) return g_strdup("");

  char *result = g_variant_dup_string(value, NULL);
  g_variant_unref(value);
  return result;
}

static Device *device_new(GDBusProxy *proxy) {
  Device *device = g_new0(Device, 1);
  device->proxy     = g_object_ref(proxy);
  device->name      = get_string(proxy, "Alias");
  device->connected = get_bool(proxy, "Connected");
  return device;
}

static void device_free(gpointer data) {
  Device *device = data;
  g_object_unref(device->proxy);
  g_free(device->name);
  g_free(device);
}

// one list item: name on the left, "Connected" on the right
static GtkWidget *device_tile_new(Device *device) {
  GtkWidget *name_label = gtk_label_new(device->name);
  gtk_label_set_xalign(GTK_LABEL(name_label), 0);
  gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_hexpand(name_label, TRUE);  // push the status to the right edge

  GtkWidget *status_label = gtk_label_new(device->connected ? "Connected" : "");
  gtk_widget_add_css_class(status_label, "bt-status");

  GtkWidget *tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_add_css_class(tile, "bt-device");
  if (device->connected) gtk_widget_add_css_class(tile, "connected");
  gtk_box_append(GTK_BOX(tile), name_label);
  gtk_box_append(GTK_BOX(tile), status_label);

  g_object_set_data_full(G_OBJECT(tile), "device", device, device_free);  // tile owns device: freed together
  return tile;
}

static int compare_names(gconstpointer a, gconstpointer b) {
  const Device *device_a = a;
  const Device *device_b = b;
  return g_utf8_collate(device_a->name, device_b->name);
}

// every paired device BlueZ knows, sorted by name
static GList *get_paired_devices(GDBusObjectManager *bluez) {
  GList *devices = NULL;
  GList *objects = g_dbus_object_manager_get_objects(bluez);

  for (GList *item = objects; item; item = item->next) {
    GDBusInterface *interface = g_dbus_object_get_interface(item->data, "org.bluez.Device1");
    if (!interface) continue;  // not a device, ex: the bluetooth adapter itself

    GDBusProxy *proxy = G_DBUS_PROXY(interface);
    if (get_bool(proxy, "Paired")) {
      devices = g_list_prepend(devices, device_new(proxy));
    }
    g_object_unref(interface);
  }

  g_list_free_full(objects, g_object_unref);
  return g_list_sort(devices, compare_names);
}

// make the tiles match what BlueZ has right now
static void fill_devices(GtkWidget *device_list) {
  GDBusObjectManager *bluez = g_object_get_data(G_OBJECT(device_list), "bluez");
  if (!bluez) return;  // not connected to BlueZ yet

  // clear tiles from last time
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(device_list)))
    gtk_box_remove(GTK_BOX(device_list), child);

  GList *devices = get_paired_devices(bluez);
  for (GList *item = devices; item; item = item->next) {
    GtkWidget *tile = device_tile_new(item->data);
    gtk_box_append(GTK_BOX(device_list), tile);
  }
  g_list_free(devices);  // only the list, the tiles own the devices now
}

// popover "show" -> refresh the tiles
static void on_popover_shown(GtkWidget *popover, gpointer device_list) {
  fill_devices(device_list);
}

// runs once we're connected to BlueZ
static void on_bluez_ready(GObject *src, GAsyncResult *res, gpointer device_list) {
  GError *error = NULL;
  GDBusObjectManager *bluez = g_dbus_object_manager_client_new_for_bus_finish(res, &error);

  if (bluez) {
    // Save bluez dbus manager to device_list widget
    g_object_set_data_full(G_OBJECT(device_list), "bluez", bluez, g_object_unref);
    fill_devices(device_list);
  } else {
    log_msg("Failed to connect to BlueZ: %s\n", error->message);
    g_error_free(error);
  }
  g_object_unref(device_list);
}

GtkWidget *bluetooth_popover_new(GtkWidget *parent) {
  GtkWidget *heading = gtk_label_new("Bluetooth");
  GtkWidget *device_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

  GtkWidget *popover_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_size_request(popover_content, 320, -1);
  gtk_box_append(GTK_BOX(popover_content), heading);
  gtk_box_append(GTK_BOX(popover_content), device_list);

  // connect to BlueZ once. It keeps a local copy of every device and keeps it up to date
  g_dbus_object_manager_client_new_for_bus(
      G_BUS_TYPE_SYSTEM, G_DBUS_OBJECT_MANAGER_CLIENT_FLAGS_NONE,
      "org.bluez", "/",         // who to talk to, and "/" = everything it has
      NULL, NULL, NULL, NULL,   // no custom proxy types, not cancellable
      on_bluez_ready, g_object_ref(device_list));

  GtkWidget *popover = module_popover_new(parent, popover_content);
  g_signal_connect(popover, "show", G_CALLBACK(on_popover_shown), device_list);
  return popover;
}
