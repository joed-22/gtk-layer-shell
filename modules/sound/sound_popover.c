#include "sound_popover.h"
#include "../../app.h"
#include <json-glib/json-glib.h>

// one device in the popover
typedef struct {
  const char *type;   // "sink" (output) or "source" (input), the words pactl uses
  char *name;         // pactl's id, ex: "alsa_output.pci-0000..."
  char *desc;         // readable name, ex: "MOMENTUM 4"
  int volume;         // percent
  gboolean muted;
  gboolean is_default;
  int index;          // pactl's number for it, ex: 60 in "Event 'change' on sink #60"

  // this device's widgets, so we can update them later
  GtkWidget *radio;
  GtkWidget *mute_button;
  GtkWidget *slider;

  gboolean updating;  // TRUE while we set the widgets ourselves, so callbacks don't call pactl
  gint64 last_used;   // when the user last moved the slider or clicked mute (microseconds)
} Device;

// device_volume reads the first channel's volume, ex: "volume": {"front-left": {"value_percent": "65%"}}
static int device_volume(JsonObject *json) {
  JsonObject *channels = json_object_get_object_member(json, "volume");
  GList *names = json_object_get_members(channels);  // "front-left", "front-right", or just "mono"
  if (!names) return 0;

  // grab first channel
  JsonObject *channel = json_object_get_object_member(channels, names->data);
  g_list_free(names);

  return atoi(json_object_get_string_member(channel, "value_percent"));  // atoi stops at the '%'
}

static Device *device_new(JsonObject *json, const char *type, const char *default_name) {
  Device *device     = g_new0(Device, 1);
  device->type       = type;
  device->name       = g_strdup(json_object_get_string_member(json, "name"));
  device->desc       = g_strdup(json_object_get_string_member(json, "description"));
  device->volume     = device_volume(json);
  device->muted      = json_object_get_boolean_member(json, "mute");
  device->is_default = g_str_equal(device->name, default_name);
  device->index      = json_object_get_int_member(json, "index");
  return device;
}

static void device_free(gpointer data) {
  Device *device = data;
  g_free(device->name);
  g_free(device->desc);
  g_free(device);
}

// ex: run_pactl("set-sink-volume", name, "65%"). value can be NULL if the command doesn't need one
static void run_pactl(const char *command, const char *name, const char *value) {
  GSubprocess *proc = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL,
      "pactl", command, name, value, NULL);
  if (proc) g_object_unref(proc);
}

// device item clicked - make that device the default
static void on_default_toggled(GtkCheckButton *radio, gpointer user_data) {
  Device *device = user_data;
  if (!gtk_check_button_get_active(radio)) return;  // the row being switched off fires too
  char *command = g_strdup_printf("set-default-%s", device->type);  // ex: "set-default-source" / "-sink"
  run_pactl(command, device->name, NULL);
  g_free(command);
}

// slider moved: set that device's volume
static void on_volume_changed(GtkRange *slider, gpointer user_data) {
  Device *device = user_data;
  if (device->updating) return;
  device->last_used = g_get_monotonic_time();

  char *percent = g_strdup_printf("%d%%", (int)gtk_range_get_value(slider));  // ex: "65%"
  char *command = g_strdup_printf("set-%s-volume", device->type);
  run_pactl(command, device->name, percent);
  g_free(command);
  g_free(percent);
}

static const char *mute_icon(const char *type, gboolean muted) {
  if (g_str_equal(type, "source"))
    return muted ? "microphone-sensitivity-muted-symbolic" : "microphone-sensitivity-high-symbolic";
  return muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic";
}

// mute button clicked: mute or unmute that device, and swap the icon
static void on_mute_toggled(GtkToggleButton *button, gpointer user_data) {
  Device *device = user_data;
  gboolean muted = gtk_toggle_button_get_active(button);
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(device->type, muted));
  if (device->updating) return;
  device->last_used = g_get_monotonic_time();

  char *command = g_strdup_printf("set-%s-mute", device->type);
  run_pactl(command, device->name, muted ? "1" : "0");
  g_free(command);
}

static GtkWidget *radio_new(Device *device, GtkCheckButton **prev_radio) {
  GtkWidget *radio = gtk_check_button_new_with_label(device->desc);

  // join the radio button group of the prev list item
  gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), *prev_radio); // NULL for the first row - no group yet
  *prev_radio = GTK_CHECK_BUTTON(radio);

  gtk_check_button_set_active(GTK_CHECK_BUTTON(radio), device->is_default);
  g_signal_connect(radio, "toggled", G_CALLBACK(on_default_toggled), device);
  return radio;
}

static GtkWidget *mute_button_new(Device *device) {
  GtkWidget *button = gtk_toggle_button_new();  // pressed in = muted
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(device->type, device->muted));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button), device->muted);
  g_signal_connect(button, "toggled", G_CALLBACK(on_mute_toggled), device);
  return button;
}

static GtkWidget *slider_new(Device *device) {
  GtkWidget *slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
  gtk_range_set_value(GTK_RANGE(slider), device->volume);
  gtk_widget_set_hexpand(slider, TRUE);  // take all the width the mute button doesnt use
  g_signal_connect(slider, "value-changed", G_CALLBACK(on_volume_changed), device);
  return slider;
}

// one list item: radio on top, mute button + slider under it
static GtkWidget *device_widget_new(Device *device, GtkCheckButton **prev_radio) {
  GtkWidget *volume_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  GtkWidget *mute_button = mute_button_new(device);
  GtkWidget *slider = slider_new(device);
  gtk_box_append(GTK_BOX(volume_row), mute_button);
  gtk_box_append(GTK_BOX(volume_row), slider);

  GtkWidget *item = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *radio_toggle_btn = radio_new(device, prev_radio);
  gtk_box_append(GTK_BOX(item), radio_toggle_btn);
  gtk_box_append(GTK_BOX(item), volume_row);

  device->radio       = radio_toggle_btn;
  device->mute_button = mute_button;
  device->slider      = slider;

  g_object_set_data_full(G_OBJECT(item), "device", device, device_free);  // item owns device: freed together
  return item;
}

// find the row with this index, NULL if there isn't one
static Device *find_device(GtkWidget *list_box, int index) {
  GtkWidget *item = gtk_widget_get_first_child(list_box);
  while (item) {
    Device *device = g_object_get_data(G_OBJECT(item), "device");
    if (device->index == index) return device;
    item = gtk_widget_get_next_sibling(item);
  }
  return NULL;
}

// show the device's new volume and mute in its existing widgets
static void device_update(Device *device, JsonObject *json) {
  // the user is using this row right now: don't pull the slider out from under them
  gint64 since_used = g_get_monotonic_time() - device->last_used;
  if (since_used < 500 * 1000) return;  // 500 ms

  device->volume = device_volume(json);
  device->muted  = json_object_get_boolean_member(json, "mute");

  device->updating = TRUE;
  gtk_range_set_value(GTK_RANGE(device->slider), device->volume);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(device->mute_button), device->muted);
  device->updating = FALSE;
}

// popover "show" -> clear rows from last time the popover opened
static void clear_devices(GtkWidget *popover, gpointer list_box) {
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(list_box)))
    gtk_box_remove(GTK_BOX(list_box), child);
}

// runs when pactl finishes: parse output, update the rows we have and add the ones we don't
static void on_devices_done(GObject *src, GAsyncResult *res, gpointer list_box) {
  char *pactl_output = NULL;
  const char *type = g_object_get_data(G_OBJECT(list_box), "type");

  //put pactl cmd output to "pactl_output"
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &pactl_output, NULL, NULL);
  if (!pactl_output) { g_object_unref(list_box); return; }

  // parse out default device name from first line. everything after is json device list
  char *json = strchr(pactl_output, '\n');
  if (!json) { g_free(pactl_output); g_object_unref(list_box); return; }
  *json++ = '\0';  // end the name here, step past the newline
  const char *default_name = pactl_output;  // now just line 1

  GtkCheckButton *prev_radio = NULL;  // keep a ptr to previous list item, so we can join as radio group later

  // parse pactl devices json output:
  JsonParser *parser = json_parser_new();
  if (json_parser_load_from_data(parser, json, -1, NULL)) { // -1 -> data is null-terminated
    JsonArray *devices = json_node_get_array(json_parser_get_root(parser));

    // for each device in pactl json output
    for (guint i = 0; i < json_array_get_length(devices); i++) {
      JsonObject *device_json = json_array_get_object_element(devices, i);
      const char *name = json_object_get_string_member(device_json, "name");
      if (g_str_has_suffix(name, ".monitor")) continue;  // records what an output plays, not a real mic

      // already have a row for it: just update that
      int index = json_object_get_int_member(device_json, "index");
      Device *existing = find_device(list_box, index);
      if (existing) {
        device_update(existing, device_json);
        prev_radio = GTK_CHECK_BUTTON(existing->radio);
        continue;
      }

      Device *device = device_new(device_json, type, default_name);
      GtkWidget *device_widget = device_widget_new(device, &prev_radio);
      gtk_box_append(GTK_BOX(list_box), device_widget);
    }
  }

  g_object_unref(parser);
  g_free(pactl_output);
  g_object_unref(list_box);
}

// popover "show" -> ask pactl for sinks or sources
static void fetch_devices(GtkWidget *popover, gpointer list_box) {
  const char *type = g_object_get_data(G_OBJECT(list_box), "type");
  char *command = g_strdup_printf("pactl get-default-%s; pactl -f json list %ss", type, type);

  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "sh", "-c", command, NULL); // sh -c run both commands as one process, still only one callback.
  g_free(command);
  if (!proc) return;

  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_devices_done,
      g_object_ref(list_box));
  g_object_unref(proc);
}

// empty box that fetch_devices fills. type = "sink" or "source"
static GtkWidget *device_list_new(const char *type) {
  GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  g_object_set_data(G_OBJECT(list_box), "type", (gpointer)type);
  return list_box;
}

// runs once per line that pactl subscribe prints, ex: "Event 'change' on sink #60"
static void on_sound_event(GObject *src, GAsyncResult *res, gpointer popover) {
  GDataInputStream *lines = G_DATA_INPUT_STREAM(src);
  char *line = g_data_input_stream_read_line_finish_utf8(lines, res, NULL, NULL);
  if (!line) { g_object_unref(lines); g_object_unref(popover); return; }  // pactl was stopped, no more lines

  // only care about changes to an output or input, ex: "Event 'change' on sink #225019"
  char type[16];
  int index;
  int num_parsed = sscanf(line, "Event 'change' on %15s #%d", type, &index); //returns number of input items matched
  gboolean is_device = num_parsed == 2 && (g_str_equal(type, "sink") || g_str_equal(type, "source"));

  if (is_device) {
    GtkWidget *list_box = g_object_get_data(G_OBJECT(popover), type);  // "sink" or "source"
    fetch_devices(popover, list_box);
  }
  g_free(line);

  // wait for the next line
  g_data_input_stream_read_line_async(lines, G_PRIORITY_DEFAULT, NULL, on_sound_event, popover);
}

// popover "show" -> start pactl subscribe, it keeps running and prints a line per change
static void start_watching(GtkWidget *popover, gpointer user_data) {
  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "pactl", "subscribe", NULL);
  if (!proc) return;

  // popover keeps proc, so stop_watching can find it
  g_object_set_data_full(G_OBJECT(popover), "watcher", proc, g_object_unref);

  // wrap pactl's output so we can read it line by line
  GInputStream *output = g_subprocess_get_stdout_pipe(proc);
  GDataInputStream *lines = g_data_input_stream_new(output);
  g_data_input_stream_read_line_async(lines, G_PRIORITY_DEFAULT, NULL, on_sound_event,
      g_object_ref(popover));  // keep popover alive while we wait for lines
}

// popover "hide" -> stop pactl subscribe
static void stop_watching(GtkWidget *popover, gpointer user_data) {
  GSubprocess *proc = g_object_get_data(G_OBJECT(popover), "watcher");
  if (!proc) return;

  g_subprocess_force_exit(proc);
  g_object_set_data(G_OBJECT(popover), "watcher", NULL);  // drops our reference
}

GtkWidget *sound_popover_new(GtkWidget *parent) {
  // Hanging popover on click - one tab per device list
  GtkWidget *output_list = device_list_new("sink");
  GtkWidget *input_list  = device_list_new("source");

  // stack holds the pages and shows one at a time
  GtkWidget *tab_pages = gtk_stack_new();
  gtk_stack_add_titled(GTK_STACK(tab_pages), output_list, "output", "Output");
  gtk_stack_add_titled(GTK_STACK(tab_pages), input_list,  "input",  "Input");
  gtk_stack_set_vhomogeneous(GTK_STACK(tab_pages), FALSE);  // height fits the current page/tab, not bound to the tallest

  // row of tab buttons, one per page
  GtkWidget *tab_buttons = gtk_stack_switcher_new();
  gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(tab_buttons), GTK_STACK(tab_pages));

  GtkWidget *popover_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_append(GTK_BOX(popover_content), tab_buttons);
  gtk_box_append(GTK_BOX(popover_content), tab_pages);

  // Create popover 
  // on open -> request both device lists
  GtkWidget *popover = module_popover_new(parent, popover_content);
  g_signal_connect(popover, "show", G_CALLBACK(clear_devices), output_list);
  g_signal_connect(popover, "show", G_CALLBACK(clear_devices), input_list);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_devices), output_list);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_devices), input_list);

  // so on_sound_event can find the list for an event's type
  g_object_set_data(G_OBJECT(popover), "sink", output_list);
  g_object_set_data(G_OBJECT(popover), "source", input_list);

  // while open -> watch for sound changes made outside the popover
  g_signal_connect(popover, "show", G_CALLBACK(start_watching), NULL);
  g_signal_connect(popover, "hide", G_CALLBACK(stop_watching), NULL);

  return popover;
}
