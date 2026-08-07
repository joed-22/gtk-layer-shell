#include "sound.h"
#include "gdk/gdk.h"
#include "glib.h"
#include "gtk/gtk.h"
#include <stdio.h>
#include <unistd.h>
#include "../../app.h"

#define WP_OUTPUT_OFFSET 7

static struct {
  float volume;
  gboolean muted;
} ctx = {0};

static float get_sound_volume() {
  char wpctl_output[32];

  FILE *fp = popen("wpctl get-volume @DEFAULT_AUDIO_SINK@", "r");
  if (fp) {
    // "Volume: 0.75
    fgets(wpctl_output, sizeof(wpctl_output), fp);
    pclose(fp);
  }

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

gboolean update_sound(gpointer user_data) {
  GtkWidget *label = GTK_WIDGET(user_data);
  float volume = get_sound_volume();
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
  snprintf(volume_str, sizeof(volume_str), "%d", volume_percent);

  ctx.volume = volume;

  gtk_label_set_text(GTK_LABEL(label), volume_str);

  return G_SOURCE_CONTINUE;
}


void open_sound_mixer(GtkButton* self, gpointer user_data) {
  log_msg("Calling pavucontrol!\n");
  g_spawn_command_line_async("pavucontrol", NULL);
}


int setup_sound(GtkWidget *root_box) {
  GtkWidget *sound_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);

  GtkGesture* click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  sound_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), sound_box);
  g_signal_connect(click_gest, "released", G_CALLBACK(open_sound_mixer),   NULL);
  gtk_widget_add_controller(sound_box, GTK_EVENT_CONTROLLER(click_gest));

  gtk_box_append(GTK_BOX(root_box), sound_box);
  gtk_widget_add_css_class(sound_box, "box-module");

  GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  g_signal_connect(scroll, "scroll", G_CALLBACK(sound_scroll), NULL);
  gtk_widget_add_controller(sound_box, scroll);
  GtkWidget *sound_label = gtk_label_new("0");
  gtk_widget_add_css_class(sound_label, "sound-label");
  gtk_box_append(GTK_BOX(sound_box), sound_label);

  int timeout_id = g_timeout_add(250, update_sound, sound_label);
  update_sound(sound_label);

  GtkWidget *sound_icon = gtk_image_new_from_icon_name("audio-volume-high-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(sound_icon), 16);
  gtk_widget_add_css_class(sound_icon, "sound-icon");
  gtk_box_append(GTK_BOX(sound_box), sound_icon);

  return timeout_id;
}
