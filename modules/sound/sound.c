#include "sound.h"
#include "gdk/gdk.h"
#include "glib.h"
#include "gtk/gtk.h"
#include <stdio.h>
#include <unistd.h>
#include "../../app.h"
#include <json-glib/json-glib.h>

#define WP_OUTPUT_OFFSET 7

static struct {
  float volume;
  gboolean muted;
} ctx = {0};

static float parse_sound_volume(const char *wpctl_output) {
  float vol = 0.0f;
  sscanf(wpctl_output, "Volume: %f", &vol);

  // ex output: "Volume: 0.75"   or    "[MUTED]"   -- when muted. return negative value so we know
  return (strstr(wpctl_output, "MUTED")) ? -vol : vol;
}

static int change_volume(float change) {
  // wpctl set-volume @DEFAULT_SINK@ 5%+

  // char *direction;
  // if (change > 0) {
  //   direction = "+";
  // } else {
  //   direction = "-";
  //   change = -change;
  // }
  

  ctx.volume += change;

  if (ctx.volume > 1.0) {
    ctx.volume = 1.0;
  }

  if (ctx.volume < 0.0) {
    ctx.volume = 0.0;
  }

  char cmd[64];
  snprintf(cmd, sizeof(cmd), "wpctl set-volume @DEFAULT_AUDIO_SINK@ %f", ctx.volume);
  GError *error = NULL;
  g_spawn_command_line_async(cmd, &error);
  if (error) {
    log_msg("Failed to set wpctl volume: %s\n", error->message);
    g_error_free(error);
  }
  return 0;
}

gboolean sound_scroll(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer data) {
  if (dy > 0) {
    change_volume(-0.05);
  } else if (dy < 0) {
    change_volume(0.05);
  }

  return GDK_EVENT_PROPAGATE;
}

static void on_wpctl_done(GObject *source, GAsyncResult *res, gpointer user_data) {
  GtkWidget *label = GTK_WIDGET(user_data);

  gchar *out = NULL;
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), res, &out, NULL, NULL);
  g_object_unref(source);

  if (!out) {
    g_object_unref(label);
    return;
  }

  // "Volume: 0.75"
  float volume = parse_sound_volume(out);
  g_free(out);
  // if (volume == 0) {
  //   symbol = "";
  // } else if (volume < 0) {
  //   symbol = "";
  //   volume = -volume;
  // } else if (volume >= 50) {
  //   symbol = "󰕾";
  // } else if (volume < 50) {
  //   symbol = "";
  // }

  gchar volume_str[32];
  int volume_percent = (int)(volume*100);
  if (volume_percent < 0) {
    volume_percent = 0;
  }
  snprintf(volume_str, sizeof(volume_str), "%d", volume_percent);

  ctx.volume = volume;

  gtk_label_set_text(GTK_LABEL(label), volume_str);

  g_object_unref(label);
}

gboolean update_sound(gpointer user_data) {
  // spawn async child proc
  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@", NULL);
  if (!proc) {
    return G_SOURCE_CONTINUE;
  }

  // hold a ref so the label (user_data) outlives the call if its monitor goes away
  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_wpctl_done,
                                      g_object_ref(user_data));

  return G_SOURCE_CONTINUE;
}

static void on_sound_released(GtkGestureClick *g, int n, double x, double y, gpointer popover) {
  switch (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g))) {
    case GDK_BUTTON_PRIMARY:
      gtk_popover_popup(GTK_POPOVER(popover));
      break;
    case GDK_BUTTON_SECONDARY:
      g_spawn_command_line_async("pavucontrol", NULL);
      break;
  }
}

// one sink output device in the popover
typedef struct {
  char *name;         // pactl's id, ex: "alsa_output.pci-0000..."
  char *desc;         // readable name, ex: "MOMENTUM 4"
  int volume;         // percent
  gboolean muted;
  gboolean is_default;
} Sink;

// sink_volume reads the first channel's volume, ex: "volume": {"front-left": {"value_percent": "65%"}}
static int sink_volume(JsonObject *json) {
  JsonObject *channels = json_object_get_object_member(json, "volume");
  GList *names = json_object_get_members(channels);  // "front-left", "front-right", or just "mono"
  if (!names) return 0;

  // grab first channel
  JsonObject *channel = json_object_get_object_member(channels, names->data);
  g_list_free(names);

  return atoi(json_object_get_string_member(channel, "value_percent"));  // atoi stops at the '%'
}

static Sink *sink_new(JsonObject *json, const char *default_name) {
  Sink *sink = g_new0(Sink, 1);
  sink->name       = g_strdup(json_object_get_string_member(json, "name"));
  sink->desc       = g_strdup(json_object_get_string_member(json, "description"));
  sink->volume     = sink_volume(json);
  sink->muted      = json_object_get_boolean_member(json, "mute");
  sink->is_default = g_str_equal(sink->name, default_name);
  return sink;
}

static void sink_free(gpointer data) {
  Sink *sink = data;
  g_free(sink->name);
  g_free(sink->desc);
  g_free(sink);
}

// ex: run_pactl("set-sink-volume", name, "65%"). value can be NULL if the command doesn't need one
static void run_pactl(const char *command, const char *name, const char *value) {
  GSubprocess *proc = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL,
      "pactl", command, name, value, NULL);
  if (proc) g_object_unref(proc);
}

// output item clicked - make that sink the default output
static void on_output_toggled(GtkCheckButton *radio, gpointer user_data) {
  Sink *sink = user_data;
  if (!gtk_check_button_get_active(radio)) return;  // the row being switched off fires too
  run_pactl("set-default-sink", sink->name, NULL);
}

// slider moved: set that sink's volume
static void on_volume_changed(GtkRange *slider, gpointer user_data) {
  Sink *sink = user_data;
  char *percent = g_strdup_printf("%d%%", (int)gtk_range_get_value(slider));  // ex: "65%"
  run_pactl("set-sink-volume", sink->name, percent);
  g_free(percent);
}

static const char *mute_icon(gboolean muted) {
  return muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic";
}

// mute button clicked: mute or unmute that sink, and swap the icon
static void on_mute_toggled(GtkToggleButton *button, gpointer user_data) {
  Sink *sink = user_data;
  gboolean muted = gtk_toggle_button_get_active(button);
  run_pactl("set-sink-mute", sink->name, muted ? "1" : "0");
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(muted));
}

static GtkWidget *radio_new(Sink *sink, GtkCheckButton **prev_radio) {
  GtkWidget *radio = gtk_check_button_new_with_label(sink->desc);

  // join the radio button group of the prev list item
  gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), *prev_radio); // NULL for the first row - no group yet
  *prev_radio = GTK_CHECK_BUTTON(radio);

  gtk_check_button_set_active(GTK_CHECK_BUTTON(radio), sink->is_default);
  g_signal_connect(radio, "toggled", G_CALLBACK(on_output_toggled), sink);
  return radio;
}

static GtkWidget *mute_button_new(Sink *sink) {
  GtkWidget *button = gtk_toggle_button_new();  // pressed in = muted
  gtk_button_set_icon_name(GTK_BUTTON(button), mute_icon(sink->muted));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button), sink->muted);
  g_signal_connect(button, "toggled", G_CALLBACK(on_mute_toggled), sink);
  return button;
}

static GtkWidget *slider_new(Sink *sink) {
  GtkWidget *slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
  gtk_range_set_value(GTK_RANGE(slider), sink->volume);
  gtk_widget_set_hexpand(slider, TRUE);  // take all the width the mute button doesnt use
  g_signal_connect(slider, "value-changed", G_CALLBACK(on_volume_changed), sink);
  return slider;
}

// one list item: radio on top, mute button + slider under it
static GtkWidget *sink_widget_new(Sink *sink, GtkCheckButton **prev_radio) {
  GtkWidget *volume_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  GtkWidget *mute_button = mute_button_new(sink);
  GtkWidget *slider = slider_new(sink);
  gtk_box_append(GTK_BOX(volume_row), mute_button);
  gtk_box_append(GTK_BOX(volume_row), slider);

  GtkWidget *item = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *radio_toggle_btn = radio_new(sink, prev_radio);
  gtk_box_append(GTK_BOX(item), radio_toggle_btn);
  gtk_box_append(GTK_BOX(item), volume_row);

  g_object_set_data_full(G_OBJECT(item), "sink", sink, sink_free);  // item owns sink: freed together
  return item;
}

// runs when pactl finishes: parse output and rebuild the list of output devices
static void on_sinks_done(GObject *src, GAsyncResult *res, gpointer list_box) {
  char *pactl_output = NULL;

  //put pactl cmd output to "pactl_output"
  g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &pactl_output, NULL, NULL);
  if (!pactl_output) { g_object_unref(list_box); return; }

  // clear rows from last time the popover opened
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(list_box)))
    gtk_box_remove(GTK_BOX(list_box), child);

  // parse out default sink name from first line. everything after is json sinks list
  char *json = strchr(pactl_output, '\n');
  if (!json) { g_free(pactl_output); g_object_unref(list_box); return; }
  *json++ = '\0';  // end the name here, step past the newline
  const char *default_name = pactl_output;  // now just line 1

  GtkCheckButton *prev_radio = NULL;  // keep a ptr to previous list item, so we can join as radio group later

  // parse pactl sinks json output:
  JsonParser *parser = json_parser_new();
  if (json_parser_load_from_data(parser, json, -1, NULL)) { // -1 -> data is null-terminated
    JsonArray *sinks = json_node_get_array(json_parser_get_root(parser));

    for (guint i = 0; i < json_array_get_length(sinks); i++) {
      JsonObject *sink_json = json_array_get_object_element(sinks, i);
      Sink *sink = sink_new(sink_json, default_name);
      GtkWidget *sink_widget = sink_widget_new(sink, &prev_radio);
      gtk_box_append(GTK_BOX(list_box), sink_widget);
    }
  }

  g_object_unref(parser);
  g_free(pactl_output);
  g_object_unref(list_box);
}

// popover "show" -> ask pactl for sinks
static void fetch_sinks(GtkWidget *popover, gpointer list_box) {
  GSubprocess *proc = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL,
      "sh", "-c", "pactl get-default-sink; pactl -f json list sinks", NULL); // sh -c run both commands as one process, still only one callback.
  if (!proc) return;

  g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_sinks_done,
      g_object_ref(list_box));
  g_object_unref(proc);
}

int setup_sound(GtkWidget *root_box) {
  GtkWidget *sound_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);

  // Hanging popover on click. Created with title label and list box
  GtkWidget *popover_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *output_heading  = gtk_label_new("Output");
  gtk_label_set_xalign(GTK_LABEL(output_heading), 0); //left-align 
  gtk_box_append(GTK_BOX(popover_content), output_heading);
  GtkWidget *output_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_box_append(GTK_BOX(popover_content), output_list);

  // Create popover - on open: request audio sinks
  GtkWidget *popover = module_popover_new(sound_box, popover_content);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_sinks), output_list);

  GtkGesture* click_gest = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gest), 0);  // 0 = any button (l + r)
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  sound_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), sound_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_sound_released),   popover);
  gtk_widget_add_controller(sound_box, GTK_EVENT_CONTROLLER(click_gest));

  gtk_box_append(GTK_BOX(root_box), sound_box);
  gtk_widget_add_css_class(sound_box, "box-module");

  GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  g_signal_connect(scroll, "scroll", G_CALLBACK(sound_scroll), NULL);
  gtk_widget_add_controller(sound_box, scroll);

  GtkWidget *sound_icon = gtk_image_new_from_icon_name("audio-volume-high-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(sound_icon), 14);
  gtk_widget_add_css_class(sound_icon, "sound-icon");
  gtk_box_append(GTK_BOX(sound_box), sound_icon);

  GtkWidget *sound_label = gtk_label_new("0");
  gtk_widget_add_css_class(sound_label, "sound-label");
  gtk_box_append(GTK_BOX(sound_box), sound_label);

  int timeout_id = g_timeout_add(250, update_sound, sound_label);
  update_sound(sound_label);

  return timeout_id;
}
