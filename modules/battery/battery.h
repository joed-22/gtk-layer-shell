#include "glib.h"
#include <gtk/gtk.h>

typedef struct {
    GtkWidget *label;
    GtkWidget *icon;
} BatteryWidget;

gboolean update_battery(gpointer user_data);
int setup_battery(GtkWidget *root_box);
