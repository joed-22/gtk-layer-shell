#include "glib.h"
#include <gtk/gtk.h>

typedef struct {
    GtkWidget *label;
    GtkWidget *icon;
} BatteryWidget;

int get_battery_capacity(void);  // percent, -1 on error
int get_battery_status(void);    // 1 if charging, 0 if not, -1 on error
gboolean update_battery(gpointer user_data);
int setup_battery(GtkWidget *root_box);
