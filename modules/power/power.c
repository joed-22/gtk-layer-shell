#include "power.h"
#include "glib.h"

void power_menu(GtkButton* self, gpointer user_data) {
  GError *error = NULL;
  g_spawn_command_line_async("wlogout --buttons-per-row 3 --margin-left 600 --margin-right 600 --margin-top 500 --margin-bottom 500", &error);
  if (error) {
    g_printerr("Failed to launch wlogout: %s\n", error->message);
    g_error_free(error);
  }
}
