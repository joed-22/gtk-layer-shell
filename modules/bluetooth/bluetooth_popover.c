#include "bluetooth_popover.h"
#include "../../app.h"

// one paired device
typedef struct {
  GDBusProxy *proxy;  // our handle to the device in BlueZ: read its properties, call its methods
  char *name;         // ex: "MOMENTUM 4"
  gboolean connected;
  gboolean busy;      // TRUE while connecting or disconnecting, so extra clicks do nothing
  const char *message;  // shown instead of "Connected", ex: "Connecting…" or "Not reachable". NULL = none

  // this device's widgets, so we can update them later
  GtkWidget *tile;
  GtkWidget *status_label;
  GtkWidget *spinner;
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

// show the device's state on its tile: the text on the right, and blue when connected
static void device_show(Device *device) {
  const char *status = "";
  if (device->message) {
    status = device->message;
  } else if (device->connected) {
    status = "Connected";
  }
  gtk_label_set_text(GTK_LABEL(device->status_label), status);

  gtk_spinner_set_spinning(GTK_SPINNER(device->spinner), device->busy);
  gtk_widget_set_visible(device->spinner, device->busy);

  if (device->connected) {
    gtk_widget_add_css_class(device->tile, "connected");
  } else {
    gtk_widget_remove_css_class(device->tile, "connected");
  }
}

// read the newest state from BlueZ and show it
static void device_update(Device *device) {
  device->connected = get_bool(device->proxy, "Connected");
  if (device->connected && !device->busy) device->message = NULL;  // an old "Not reachable" is no longer true
  device_show(device);
}

// short reason for the tile, the full error goes to the log
static const char *failure_text(GError *error) {
  if (strstr(error->message, "InProgress"))     return "In progress...";  // BlueZ is busy with an earlier try
  if (strstr(error->message, "NotReady"))       return "Bluetooth is off";
  if (strstr(error->message, "timeout"))        return "Not reachable";
  if (strstr(error->message, "abort-by-local")) return "Not reachable";  // BlueZ gave up waiting
  return "Failed";
}

// runs when BlueZ is done connecting or disconnecting
static void on_toggle_done(GObject *src, GAsyncResult *res, gpointer tile) {
  Device *device = g_object_get_data(G_OBJECT(tile), "device");
  GError *error = NULL;
  GVariant *reply = g_dbus_proxy_call_finish(G_DBUS_PROXY(src), res, &error);

  device->busy = FALSE;
  device->message = NULL;

  if (reply) {
    g_variant_unref(reply);
  } else {
    log_msg("Bluetooth: %s: %s\n", device->name, error->message);
    device->message = failure_text(error);
    g_error_free(error);
  }
  device_update(device);
  g_object_unref(tile);
}

// click a tile -> connect, or disconnect if it's already connected
static void on_tile_released(GtkGestureClick *g, int n, double x, double y, gpointer tile) {
  Device *device = g_object_get_data(G_OBJECT(tile), "device");
  if (device->busy) return;
  device->busy = TRUE;

  const char *method = device->connected ? "Disconnect"     : "Connect";
  device->message    = device->connected ? "Disconnecting…" : "Connecting…";
  device_show(device);

  g_dbus_proxy_call(device->proxy, method,
      NULL, G_DBUS_CALL_FLAGS_NONE,     // no arguments, no special flags
      60 * 1000, NULL,                  // give up after 60 s, not cancellable
      on_toggle_done, g_object_ref(tile));  // keep the tile alive until it's done
}

// one list item: name on the left, status on the right
static GtkWidget *device_tile_new(Device *device) {
  GtkWidget *name_label = gtk_label_new(device->name);
  gtk_label_set_xalign(GTK_LABEL(name_label), 0);
  gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_hexpand(name_label, TRUE);  // push the status to the right edge

  GtkWidget *status_label = gtk_label_new("");
  gtk_widget_add_css_class(status_label, "bt-status");

  GtkWidget *spinner = gtk_spinner_new();  // only visible while connecting or disconnecting
  gtk_widget_add_css_class(spinner, "bt-spinner");

  GtkWidget *tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_add_css_class(tile, "bt-device");
  gtk_box_append(GTK_BOX(tile), name_label);
  gtk_box_append(GTK_BOX(tile), status_label);
  gtk_box_append(GTK_BOX(tile), spinner);

  GtkGesture *click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "released", G_CALLBACK(on_tile_released), tile);
  gtk_widget_add_controller(tile, GTK_EVENT_CONTROLLER(click_gest));

  device->tile         = tile;
  device->status_label = status_label;
  device->spinner      = spinner;
  device_show(device);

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

// find the tile for this BlueZ device, NULL if there isn't one
static GtkWidget *find_tile(GtkWidget *device_list, GDBusProxy *proxy) {
  GtkWidget *tile = gtk_widget_get_first_child(device_list);
  while (tile) {
    Device *device = g_object_get_data(G_OBJECT(tile), "device");
    if (device->proxy == proxy) return tile;
    tile = gtk_widget_get_next_sibling(tile);
  }
  return NULL;
}

// remove tiles for devices that aren't paired anymore
static void remove_old_tiles(GtkWidget *device_list, GDBusObjectManager *bluez) {
  GtkWidget *tile = gtk_widget_get_first_child(device_list);
  while (tile) {
    GtkWidget *next = gtk_widget_get_next_sibling(tile);  // get it now, tile may be gone below
    Device *device = g_object_get_data(G_OBJECT(tile), "device");

    const char *path = g_dbus_proxy_get_object_path(device->proxy);
    GDBusInterface *current = g_dbus_object_manager_get_interface(bluez, path, "org.bluez.Device1");
    gboolean is_known = current == G_DBUS_INTERFACE(device->proxy);  // different after BlueZ restarts
    g_clear_object(&current);

    if (!is_known || !get_bool(device->proxy, "Paired")) gtk_box_remove(GTK_BOX(device_list), tile);
    tile = next;
  }
}

// make the tiles match what BlueZ has right now (update, add and remove)
static void update_devices(GtkWidget *device_list) {
  GDBusObjectManager *bluez = g_object_get_data(G_OBJECT(device_list), "bluez");
  if (!bluez) return;  // not connected to BlueZ yet

  remove_old_tiles(device_list, bluez);

  GtkWidget *prev_tile = NULL;  // new tiles go after this one, so the list stays sorted
  GList *devices = get_paired_devices(bluez);
  for (GList *item = devices; item; item = item->next) {
    Device *device = item->data;
    GtkWidget *tile = find_tile(device_list, device->proxy);

    if (tile) {
      device_update(g_object_get_data(G_OBJECT(tile), "device"));
      device_free(device);  // the tile already has its own
    } else {
      tile = device_tile_new(device);
      gtk_box_insert_child_after(GTK_BOX(device_list), tile, prev_tile);
    }
    prev_tile = tile;
  }
  g_list_free(devices);  // only the list, the tiles own the devices now
}

// popover "show" -> forget failures from last time
static void on_popover_shown(GtkWidget *popover, gpointer device_list) {
  GtkWidget *tile = gtk_widget_get_first_child(device_list);
  while (tile) {
    Device *device = g_object_get_data(G_OBJECT(tile), "device");
    if (!device->busy) device->message = NULL;
    device_show(device);
    tile = gtk_widget_get_next_sibling(tile);
  }
}

// runs once we're connected to BlueZ
static void on_bluez_ready(GObject *src, GAsyncResult *res, gpointer device_list) {
  GError *error = NULL;
  GDBusObjectManager *bluez = g_dbus_object_manager_client_new_for_bus_finish(res, &error);

  if (bluez) {
    // Save bluez dbus manager to device_list widget
    g_object_set_data_full(G_OBJECT(device_list), "bluez", bluez, g_object_unref);
    update_devices(device_list);

    // live updates. SWAPPED = device_list is passed first, so these can call update_devices directly
    g_signal_connect_object(bluez, "interface-proxy-properties-changed", G_CALLBACK(update_devices), device_list, G_CONNECT_SWAPPED);
    g_signal_connect_object(bluez, "object-added",   G_CALLBACK(update_devices), device_list, G_CONNECT_SWAPPED);
    g_signal_connect_object(bluez, "object-removed", G_CALLBACK(update_devices), device_list, G_CONNECT_SWAPPED);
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
