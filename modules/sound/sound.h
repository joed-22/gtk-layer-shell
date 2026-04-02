#include "glib.h"
#include <gtk/gtk.h>

gboolean update_sound(gpointer user_data);
gboolean sound_scroll(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer data);
int setup_sound(GtkWidget *root_box);
