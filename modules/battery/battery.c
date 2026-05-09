#include "battery.h"
#include "glib.h"
#include "gtk/gtk.h"
#include "../../app.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>

#define BATTERY_CAPACITY_PATH "/sys/class/power_supply/BAT0/capacity"
#define BATTERY_STATUS_PATH "/sys/class/power_supply/BAT0/status"

#define CHARGING "Charging"

#define ICON_MAP_MAX 11
const char* icon_map_charging[] = {
  "battery-level-100-charged-symbolic", 
  "battery-level-90-charging-symbolic", 
  "battery-level-80-charging-symbolic",
  "battery-level-70-charging-symbolic", 
  "battery-level-60-charging-symbolic", 
  "battery-level-50-charging-symbolic", 
  "battery-level-40-charging-symbolic", 
  "battery-level-30-charging-symbolic", 
  "battery-level-20-charging-symbolic", 
  "battery-level-10-charging-symbolic", 
  "battery-level-0-charging-symbolic", 
};
const char* icon_map_battery[] = {
  "battery-level-100-plugged-in-symbolic", 
  "battery-level-90-symbolic", 
  "battery-level-80-symbolic",
  "battery-level-70-symbolic", 
  "battery-level-60-symbolic", 
  "battery-level-50-symbolic", 
  "battery-level-40-symbolic", 
  "battery-level-30-symbolic", 
  "battery-level-20-symbolic", 
  "battery-level-10-symbolic", 
  "battery-level-0-symbolic", 
};

//TODO can def do this cleaner with some %
static int get_icon_map_idx(int capacity) {
  if (capacity >= 100) {
    return 0;
  } else if (capacity >= 90) {
    return 1;
  }else if (capacity >= 80) {
    return 2;
  }else if (capacity >= 70) {
    return 3;
  }else if (capacity >= 60) {
    return 4;
  }else if (capacity >= 50) {
    return 5;
  }else if (capacity >= 40) {
    return 6;
  }else if (capacity >= 30) {
    return 7;
  }else if (capacity >= 20) {
    return 8;
  }else if (capacity >= 10) {
    return 9;
  }else if (capacity >= 0) {
    return 10;
  }

  return 0;
}

static int get_battery_capacity() {
  FILE *f;
  int capacity = -1;

  f = fopen(BATTERY_CAPACITY_PATH, "r");
  if (f == NULL) {
    fprintf(stderr, "Error opening battery capacity file: %s\n", strerror(errno));
    return -1;
  }

  if (fscanf(f, "%d", &capacity) != 1) {
    fprintf(stderr, "Error reading capacity value from file.\n");
    fclose(f);
    return -1;
  }
  fclose(f);

  return capacity;
}

// Returns 1 if charging and 0 if not 
static int get_battery_status() {
  FILE *f;
  int capacity = -1;

  f = fopen(BATTERY_STATUS_PATH, "r");
  if (f == NULL) {
    fprintf(stderr, "Error opening battery status file: %s\n", strerror(errno));
    return -1;
  }
  char buffer[64];
  fgets(buffer, sizeof(buffer), f);
  fclose(f);

  if (strstr(buffer, CHARGING)) {
    return 1;
  }
  return 0;
}

static void open_power_stats(GtkButton* self, gpointer user_data) {
  g_spawn_command_line_async("gnome-power-statistics", NULL);
}

gboolean update_battery(gpointer user_data) {
  BatteryWidget *w = user_data;
  GtkWidget *label = w->label;
  GtkWidget *icon = w->icon;

  int is_charging = get_battery_status();
  int capacity = get_battery_capacity();

  gchar capacity_str[32];
  snprintf(capacity_str, sizeof(capacity_str), "%d", capacity);

  if (is_charging) {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), icon_map_charging[get_icon_map_idx(capacity)]);
  } else {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), icon_map_battery[get_icon_map_idx(capacity)]);
  }

  gtk_label_set_text(GTK_LABEL(label), capacity_str);

  return G_SOURCE_CONTINUE;
}

int setup_battery(GtkWidget *root_box) {
  int spacing_bb = 2; // Spacing between children
  GtkWidget *box_battery = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_bb);
  gtk_box_append(GTK_BOX(root_box), box_battery);
  gtk_widget_add_css_class(box_battery, "box-module");

  GtkWidget *battery_label = gtk_label_new("0");
  gtk_widget_add_css_class(battery_label, "battery-label");

  gtk_box_append(GTK_BOX(box_battery), battery_label);

  GtkWidget *battery_icon = gtk_image_new_from_icon_name("battery-level-100-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(battery_icon), 16);
  gtk_widget_add_css_class(battery_icon, "battery-icon");
  gtk_box_append(GTK_BOX(box_battery), battery_icon);

  BatteryWidget *bw = g_new(BatteryWidget, 1);
  bw->label = battery_label;
  bw->icon  = battery_icon;

  GtkGesture *click_gest = gtk_gesture_click_new();
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  box_battery);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), box_battery);
  g_signal_connect(click_gest, "released", G_CALLBACK(open_power_stats), NULL);
  gtk_widget_add_controller(box_battery, GTK_EVENT_CONTROLLER(click_gest));

  int timeout_id = g_timeout_add_seconds(1, update_battery, bw);
  update_battery(bw);

  return timeout_id;
}
