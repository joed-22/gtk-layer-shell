#ifndef BATTERY_POPOVER_H
#define BATTERY_POPOVER_H

#include <gtk/gtk.h>

// popover with the charge header and history chart, hanging from parent
GtkWidget *battery_popover_new(GtkWidget *parent);

#endif
