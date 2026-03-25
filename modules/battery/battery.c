#include "battery.h"
#include "glib.h"
#include "gtk/gtk.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>

#define BATTERY_CAPACITY_PATH "/sys/class/power_supply/BAT0/capacity"
#define BATTERY_STATUS_PATH "/sys/class/power_supply/BAT0/status"

#define CHARGING "Charging"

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

gboolean update_battery(gpointer user_data) {
  GtkWidget *label = GTK_WIDGET(user_data);
  char *symbol = "󰁹";
  int capacity = get_battery_capacity();
  int is_charging = get_battery_status();
  if (is_charging) {
    symbol = "󰂄";
  }
  gchar capacity_str[32];
  snprintf(capacity_str, sizeof(capacity_str), "%s %d%%", symbol, capacity);

  gtk_label_set_text(GTK_LABEL(label), capacity_str);
  return G_SOURCE_CONTINUE;
}
