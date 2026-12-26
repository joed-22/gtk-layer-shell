#include "sound_popover.h"
#include "../../app.h"
#include <json-glib/json-glib.h>

// one row in the popover: an output, a microphone, or an app playing sound
typedef struct {
  const char *type;   // "sink" (output), "source" (input) or "sink-input" (app), the words pactl uses
  char *name;         // pactl's id, ex: "alsa_output.pci-0000..."
  char *desc;         // readable name, ex: "MOMENTUM 4"
  int volume;         // percent
  gboolean muted;
  int index;          // pactl's number for it, ex: 60 in "Event 'change' on sink #60"

  // this row's widgets, so we can update them later
  GtkWidget *radio;
  GtkWidget *mute_button;
  GtkWidget *slider;
  GtkWidget *volume_label;

  gboolean updating;  // TRUE while we set the widgets ourselves, so callbacks don't call pactl
  gint64 last_used;   // when the user last moved the slider or clicked mute (microseconds)
  gboolean in_list;   // was it in the latest pactl output? if not, the row gets removed
} Row;

// row_volume reads the first channel's volume, ex: "volume": {"front-left": {"value_percent": "65%"}}
static int row_volume(JsonObject *json) {
  JsonObject *channels = json_object_get_object_member(json, "volume");
  GList *names = json_object_get_members(channels);  // "front-left", "front-right", or just "mono"
  if (!names) return 0;

  // grab first channel
  JsonObject *channel = json_object_get_object_member(channels, names->data);
  g_list_free(names);

  return atoi(json_object_get_string_member(channel, "value_percent"));  // atoi stops at the '%'
}

static Row *device_new(JsonObject *json, const char *type) {
  Row *row        = g_new0(Row, 1);
  row->type       = type;
  row->name       = g_strdup(json_object_get_string_member(json, "name"));
  row->desc       = g_strdup(json_object_get_string_member(json, "description"));
  row->volume     = row_volume(json);
  row->muted      = json_object_get_boolean_member(json, "mute");
  row->index      = json_object_get_int_member(json, "index");
  return row;
}

static Row *app_new(JsonObject *json) {
  JsonObject *properties = json_object_get_object_member(json, "properties");
  const char *app_name = json_object_get_string_member_with_default(properties, "application.name", "Unknown app");

  Row *row    = g_new0(Row, 1);
  row->type   = "sink-input";
  row->index  = json_object_get_int_member(json, "index");
  row->name   = g_strdup_printf("%d", row->index);  // pactl commands take the index for apps, not a name
  row->desc   = g_strdup(app_name);
  row->volume = row_volume(json);
  row->muted  = json_object_get_boolean_member(json, "mute");
  return row;
}

static void row_free(gpointer data) {
  Row *row = data;
  g_free(row->name);
  g_free(row->desc);
  g_free(row);
}

// ex: run_pactl("set-sink-volume", name, "65%"). value can be NULL if the command doesn't need one
static void run_pactl(const char *command, const char *name, const char *value) {
  GSubprocess *proc = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL,
      "pactl", command, name, value, NULL);
  if (proc) g_object_unref(proc);
}

// device item clicked - make that device the default
static void on_default_toggled(GtkCheckButton *radio, gpointer user_data) {
  Row *row = user_data;
  if (row->updating) return;
  if (!gtk_check_button_get_active(radio)) return;  // the row being switched off fires too
  char *command = g_strdup_printf("set-default-%s", row->type);  // ex: "set-default-source" / "-sink"
  run_pactl(command, row->name, NULL);
  g_free(command);
}

// the number at the end of a slider, ex: "65"
static void set_volume_label(GtkWidget *label, int volume) {
  char *text = g_strdup_printf("%d", volume);
  gtk_label_set_text(GTK_LABEL(label), text);
  g_free(text);
}

// slider moved: set that row's volume
static void on_volume_changed(GtkRange *slider, gpointer user_data) {
  Row *row = user_data;
  int volume = (int)gtk_range_get_value(slider);
  set_volume_label(row->volume_label, volume);
  if (row->updating) return;
  row->last_used = g_get_monotonic_time();

  char *percent = g_strdup_printf("%d%%", volume);  // ex: "65%"
  char *command = g_strdup_printf("set-%s-volume", row->type);
  run_pactl(command, row->name, percent);
  g_free(command);
  g_free(percent);
}

static const char *mute_icon(const char *type, gboolean muted) {
  if (g_str_equal(type, "source"))
    return muted ? "microphone-sensitivity-muted-symbolic" : "microphone-sensitivity-high-symbolic";
  return muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic";
}

// mute button clicked: mute or unmute that row, and swap the icon
static void on_mute_toggled(GtkToggleButton *button, gpointer user_data) {
  Row *row = user_data;
  gboolean muted = gtk_toggle_button_get_active(button);
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(row->type, muted));
  if (row->updating) return;
  row->last_used = g_get_monotonic_time();

  char *command = g_strdup_printf("set-%s-mute", row->type);
  run_pactl(command, row->name, muted ? "1" : "0");
  g_free(command);
}

// device or app name, long ones are cut off with "..."
static GtkWidget *name_label_new(const char *name) {
  GtkWidget *label = gtk_label_new(name);
  gtk_label_set_xalign(GTK_LABEL(label), 0);
  gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars(GTK_LABEL(label), 1);  // don't widen the popover for a long name...
  gtk_widget_set_hexpand(label, TRUE);                 // ...just fill the row
  return label;
}

static GtkWidget *radio_new(Row *row, GtkCheckButton **prev_radio) {
  GtkWidget *name_label = name_label_new(row->desc);
  GtkWidget *radio = gtk_check_button_new();
  gtk_check_button_set_child(GTK_CHECK_BUTTON(radio), name_label);
  gtk_widget_add_css_class(radio, "sound-device");

  // join the radio button group of the prev list item
  gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), *prev_radio);
  *prev_radio = GTK_CHECK_BUTTON(radio);

  g_signal_connect(radio, "toggled", G_CALLBACK(on_default_toggled), row);
  return radio;
}

static GtkWidget *mute_button_new(Row *row) {
  GtkWidget *button = gtk_toggle_button_new();  // pressed in = muted
  gtk_widget_add_css_class(button, "sound-mute");
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(row->type, row->muted));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button), row->muted);
  g_signal_connect(button, "toggled", G_CALLBACK(on_mute_toggled), row);
  return button;
}

// React to mouse scrolls. Will fire "value-changed", so on_volume_changed sets the volume
static gboolean slider_scroll(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer slider) {
  double volume = gtk_range_get_value(GTK_RANGE(slider));

  double change = scroll_sign(controller) * (2*dy - 2*dx);

  gtk_range_set_value(GTK_RANGE(slider), volume + change);  // GTK keeps range within 0-100

  return GDK_EVENT_STOP;  // handled, so the slider's built-in scrolling doesn't move it too
}

static GtkWidget *slider_new(Row *row) {
  GtkWidget *slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
  gtk_widget_add_css_class(slider, "sound-slider");

  gtk_range_set_value(GTK_RANGE(slider), row->volume);

  gtk_widget_set_hexpand(slider, TRUE);  // take all the width the mute button doesnt use

  g_signal_connect(slider, "value-changed", G_CALLBACK(on_volume_changed), row);

  // GtkEventController *scroll = gtk_event_controller_scroll_new(
  //     GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES | GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);  // discrete = whole steps, so a touchpad doesn't jump
  // g_signal_connect(scroll, "scroll", G_CALLBACK(slider_scroll), slider);
  // gtk_widget_add_controller(slider, scroll);

  return slider;
}

static GtkWidget *volume_label_new(Row *row) {
  GtkWidget *label = gtk_label_new("");
  gtk_widget_add_css_class(label, "sound-volume");
  gtk_label_set_width_chars(GTK_LABEL(label), 3);  // room for "100", so the slider keeps its size
  gtk_label_set_xalign(GTK_LABEL(label), 1);       // right-align
  set_volume_label(label, row->volume);
  return label;
}

// one list item: radio on top, mute button + slider under it
static GtkWidget *row_widget_new(Row *row, GtkCheckButton **prev_radio) {
  GtkWidget *volume_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  GtkWidget *mute_button = mute_button_new(row);
  GtkWidget *slider = slider_new(row);
  GtkWidget *volume_label = volume_label_new(row);
  gtk_box_append(GTK_BOX(volume_row), mute_button);
  gtk_box_append(GTK_BOX(volume_row), slider);
  gtk_box_append(GTK_BOX(volume_row), volume_label);

  GtkWidget *sound_row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_add_css_class(sound_row,  "sound-row");

  // Add title for apps, radio button for dev lists
  if (g_str_equal(row->type, "sink-input")) {
    GtkWidget *title = name_label_new(row->desc);
    gtk_widget_add_css_class(title, "sound-app");
    gtk_box_append(GTK_BOX(sound_row), title);
  } else {
    GtkWidget *radio = radio_new(row, prev_radio);
    row->radio = radio;
    gtk_box_append(GTK_BOX(sound_row), radio);
  }

  gtk_box_append(GTK_BOX(sound_row), volume_row);

  row->mute_button  = mute_button;
  row->slider       = slider;
  row->volume_label = volume_label;

  GtkEventController *scroll = gtk_event_controller_scroll_new(
      GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES | GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);  // discrete = whole steps, so a touchpad doesn't jump
  gtk_event_controller_set_propagation_phase(scroll, GTK_PHASE_CAPTURE);
  g_signal_connect(scroll, "scroll", G_CALLBACK(slider_scroll), slider);
  gtk_widget_add_controller(sound_row, scroll);

  g_object_set_data_full(G_OBJECT(sound_row), "row", row, row_free);  // item owns row: freed together
  return sound_row;
}

// find the row with this index, NULL if there isn't one
static Row *find_row(GtkWidget *list_box, int index) {
  GtkWidget *item = gtk_widget_get_first_child(list_box);
  while (item) {
    Row *row = g_object_get_data(G_OBJECT(item), "row");
    if (row && row->index == index) return row;  // the "Nothing playing" label has no row
    item = gtk_widget_get_next_sibling(item);
  }
  return NULL;
}

// show the row's new volume and mute in its existing widgets
static void row_update(Row *row, JsonObject *json) {
  // the user is using this row right now: don't pull the slider out from under them
  gint64 since_used = g_get_monotonic_time() - row->last_used;
  if (since_used < 500 * 1000) return;  // 500 ms

  row->volume = row_volume(json);
  row->muted  = json_object_get_boolean_member(json, "mute");

  row->updating = TRUE;
  gtk_range_set_value(GTK_RANGE(row->slider), row->volume);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(row->mute_button), row->muted);
  row->updating = FALSE;
}

// popover "show" -> clear rows from last time the popover opened
static void clear_rows(GtkWidget *popover, gpointer list_box) {
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(list_box)))
    gtk_box_remove(GTK_BOX(list_box), child);
}

// runs when pactl finishes: output is just the default device's name. Turn on its radio
static void on_default_done(GObject *src, GAsyncResult *res, gpointer list_box) {
  char *default_name = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &default_name, NULL, NULL);
  if (!default_name) { g_object_unref(list_box); return; }
  g_strchomp(default_name);  // drop the newline at the end

  GtkWidget *item = gtk_widget_get_first_child(list_box);
  while (item) {
    Row *row = g_object_get_data(G_OBJECT(item), "row");
    if (g_str_equal(row->name, default_name)) {
      row->updating = TRUE;
      gtk_check_button_set_active(GTK_CHECK_BUTTON(row->radio), TRUE);  // turns the others off too
      row->updating = FALSE;
      break;
    }
    item = gtk_widget_get_next_sibling(item);
  }

  g_free(default_name);
  g_object_unref(list_box);
}

// ask pactl which sink or source is the default
static void fetch_default(GtkWidget *list_box) {
  const char *type = g_object_get_data(G_OBJECT(list_box), "type");
  char *command = g_strdup_printf("get-default-%s", type);  // ex: "get-default-sink"

  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "pactl", command, NULL);
  g_free(command);
  if (!proc) return;

  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_default_done, g_object_ref(list_box));
  g_object_unref(proc);
}

// before reading new pactl output: mark every row as not seen yet
static void mark_rows_unseen(GtkWidget *list_box) {
  GtkWidget *item = gtk_widget_get_first_child(list_box);
  while (item) {
    Row *row = g_object_get_data(G_OBJECT(item), "row");
    if (row) row->in_list = FALSE;
    item = gtk_widget_get_next_sibling(item);
  }
}

// after reading it: remove rows pactl didn't list, ex: an app that stopped
static void remove_unseen_rows(GtkWidget *list_box) {
  GtkWidget *item = gtk_widget_get_first_child(list_box);
  while (item) {
    GtkWidget *next = gtk_widget_get_next_sibling(item);  // get it now, item may be gone below
    Row *row = g_object_get_data(G_OBJECT(item), "row");
    gboolean is_seen = row && row->in_list;               // "Nothing playing" label has no row, so it goes too
    if (!is_seen) gtk_box_remove(GTK_BOX(list_box), item);
    item = next;
  }
}

// TRUE if nothing is plugged into the device's active port, ex: the headphone jack's mic
static gboolean is_unplugged(JsonObject *device_json) {
  const char *active_port = json_object_get_string_member_with_default(device_json, "active_port", NULL);
  if (!active_port) return FALSE;  // no ports, ex: some virtual devices

  JsonArray *ports = json_object_get_array_member(device_json, "ports");
  for (guint i = 0; i < json_array_get_length(ports); i++) {
    JsonObject *port = json_array_get_object_element(ports, i);
    const char *port_name    = json_object_get_string_member(port, "name");
    const char *availability = json_object_get_string_member(port, "availability");

    // built-in speaker and mic say "availability unknown", so only hide on a clear "not available"
    if (g_str_equal(port_name, active_port)) return g_str_equal(availability, "not available");
  }
  return FALSE;
}

// runs when pactl finishes: make the rows match its output (update, add and remove)
static void on_rows_done(GObject *src, GAsyncResult *res, gpointer list_box) {
  char *pactl_output = NULL;
  const char *type = g_object_get_data(G_OBJECT(list_box), "type");
  gboolean is_app_list = g_str_equal(type, "sink-input");

  //put pactl cmd output to "pactl_output"
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &pactl_output, NULL, NULL);
  if (!pactl_output) { g_object_unref(list_box); return; }

  GtkCheckButton *prev_radio = g_object_get_data(G_OBJECT(list_box), "first_radio");  // each new radio joins the previous one's group

  // parse pactl devices json output:
  JsonParser *parser = json_parser_new();
  if (json_parser_load_from_data(parser, pactl_output, -1, NULL)) { // -1 -> data is null-terminated
    JsonArray *rows_json = json_node_get_array(json_parser_get_root(parser));

    mark_rows_unseen(list_box);

    // for each device in pactl json output
    for (guint i = 0; i < json_array_get_length(rows_json); i++) {
      JsonObject *row_json = json_array_get_object_element(rows_json, i);
      const char *name = json_object_get_string_member_with_default(row_json, "name", ""); // app list has no name field
      if (g_str_has_suffix(name, ".monitor")) continue;  // records what an output plays, not a real mic
      if (!is_app_list && is_unplugged(row_json)) continue;

      // if we already have a row for it, just update that
      int index = json_object_get_int_member(row_json, "index");
      Row *existing = find_row(list_box, index);
      if (existing) {
        existing->in_list = TRUE;
        row_update(existing, row_json);
        prev_radio = GTK_CHECK_BUTTON(existing->radio);
        continue;
      }

      // Otherwise create new row
      Row *row;
      if (is_app_list) {
        row = app_new(row_json);
      }
      else {
        row = device_new(row_json, type);
      }
      row->in_list = TRUE;
      GtkWidget *row_widget = row_widget_new(row, &prev_radio);
      gtk_box_append(GTK_BOX(list_box), row_widget);
    }

    remove_unseen_rows(list_box);
  }

  // rows exist now, so mark the default one
  if (!is_app_list) {
    fetch_default(list_box);  
  }

  // Handle an empty app list
  gboolean is_empty = gtk_widget_get_first_child(list_box) == NULL;
  if (is_app_list && is_empty) {
    GtkWidget *empty_label = gtk_label_new("Nothing playing");
    gtk_widget_add_css_class(empty_label, "sound-empty");
    gtk_box_append(GTK_BOX(list_box), empty_label);
  }

  g_object_unref(parser);
  g_free(pactl_output);
  g_object_unref(list_box);
}

// popover "show" -> ask pactl for sinks or sources
static void fetch_rows(GtkWidget *popover, gpointer list_box) {
  const char *type = g_object_get_data(G_OBJECT(list_box), "type");

  char *list_name = g_strdup_printf("%ss", type);  // ex: "sinks"

  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "pactl", "-f", "json", "list", list_name, NULL);
  g_free(list_name);
  if (!proc) return;

  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_rows_done,
      g_object_ref(list_box));
  g_object_unref(proc);
}

// empty box that fetch_rows fills
// type = "sink" or "source" or "sink-input" -- used for `pactl list <type>` call
static GtkWidget *row_list_new(const char *type) {
  GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  g_object_set_data(G_OBJECT(list_box), "type", (gpointer)type);

  // hidden radio that starts the list's group. Without it, a single device has no group and a click would untick it
  GtkWidget *first_radio = gtk_check_button_new();
  g_object_ref_sink(first_radio);
  g_object_set_data_full(G_OBJECT(list_box), "first_radio", first_radio, g_object_unref);
  return list_box;
}

// runs once per line that pactl subscribe prints, ex: "Event 'change' on sink #60"
static void on_sound_event(GObject *src, GAsyncResult *res, gpointer popover) {
  GDataInputStream *lines = G_DATA_INPUT_STREAM(src);
  char *line = g_data_input_stream_read_line_finish_utf8(lines, res, NULL, NULL);
  if (!line) { g_object_unref(lines); g_object_unref(popover); return; }  // pactl was stopped, no more lines

  // ex: "Event 'new' on sink-input #236160". %*s skips the action, we handle new/change/remove the same way
  char type[16];
  int num_parsed = sscanf(line, "Event %*s on %15s", type); //returns number of input items matched

  if (num_parsed == 1 && (g_str_equal(type, "server") || g_str_equal(type, "card"))) {
    // server: default device changed. card: something was plugged in or out
    GtkWidget *output_list = g_object_get_data(G_OBJECT(popover), "sink");
    GtkWidget *input_list  = g_object_get_data(G_OBJECT(popover), "source");
    fetch_rows(popover, output_list);  // also fetches the default
    fetch_rows(popover, input_list);
  } else if (num_parsed == 1) {
    GtkWidget *list_box = g_object_get_data(G_OBJECT(popover), type);  // NULL for types without a list, ex: "client"
    if (list_box) fetch_rows(popover, list_box);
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
  GtkWidget *output_list = row_list_new("sink");
  GtkWidget *input_list  = row_list_new("source");
  GtkWidget *app_list    = row_list_new("sink-input");

  // stack holds the pages and shows one at a time
  GtkWidget *tab_pages = gtk_stack_new();
  gtk_stack_add_titled(GTK_STACK(tab_pages), output_list, "output", "Output");
  gtk_stack_add_titled(GTK_STACK(tab_pages), input_list,  "input",  "Input");
  gtk_stack_add_titled(GTK_STACK(tab_pages), app_list,    "apps",   "Apps");
  gtk_stack_set_vhomogeneous(GTK_STACK(tab_pages), FALSE);  // height fits the current page/tab, not bound to the tallest

  // row of tab buttons, one per page
  GtkWidget *tab_buttons = gtk_stack_switcher_new();
  gtk_widget_add_css_class(tab_buttons, "sound-tabs");
  gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(tab_buttons), GTK_STACK(tab_pages));

  GtkWidget *popover_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_size_request(popover_content, 320, -1);  // fixed width, so it doesn't grow when the rows arrive
  gtk_box_append(GTK_BOX(popover_content), tab_buttons);
  gtk_box_append(GTK_BOX(popover_content), tab_pages);

  // Create popover 
  // on open -> clear then request both device lists
  GtkWidget *popover = module_popover_new(parent, popover_content);
  g_signal_connect(popover, "show", G_CALLBACK(clear_rows), output_list);
  g_signal_connect(popover, "show", G_CALLBACK(clear_rows), input_list);
  g_signal_connect(popover, "show", G_CALLBACK(clear_rows), app_list);

  g_signal_connect(popover, "show", G_CALLBACK(fetch_rows), output_list);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_rows), input_list);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_rows), app_list);

  // so on_sound_event can find the list for an event's type
  g_object_set_data(G_OBJECT(popover), "sink", output_list);
  g_object_set_data(G_OBJECT(popover), "source", input_list);
  g_object_set_data(G_OBJECT(popover), "sink-input", app_list);

  // while open -> watch for sound changes made outside the popover
  g_signal_connect(popover, "show", G_CALLBACK(start_watching), NULL);
  g_signal_connect(popover, "hide", G_CALLBACK(stop_watching), NULL);

  return popover;
}
