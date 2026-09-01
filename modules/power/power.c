#include "power.h"
#include "glib.h"
#include "../../app.h"

#define WLOGOUT_BUTTONS      3
#define WLOGOUT_PER_ROW      3
#define WLOGOUT_CELL         160

void power_menu(GtkButton* self, gpointer user_data) {
  GError *error = NULL;

  int mon_w = 1280, mon_h = 800;
  GtkNative *native = gtk_widget_get_native(GTK_WIDGET(self));
  GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
  GdkMonitor *monitor = surface
    ? gdk_display_get_monitor_at_surface(app_ctx.gdk_display, surface)
    : NULL;
  if (monitor) {
    GdkRectangle geo;
    gdk_monitor_get_geometry(monitor, &geo);
    mon_w = geo.width;
    mon_h = geo.height;
  } else {
    log_msg("wlogout: no monitor for power button, using %dx%d\n", mon_w, mon_h);
  }

  int cols = WLOGOUT_PER_ROW;
  int rows = (WLOGOUT_BUTTONS + cols - 1) / cols;

  int margin_x = (mon_w - cols * WLOGOUT_CELL) / 2;
  int margin_y = (mon_h - rows * WLOGOUT_CELL) / 2;
  if (margin_x < 0) margin_x = 0;
  if (margin_y < 0) margin_y = 0;

  char *cmd = g_strdup_printf(
      "wlogout --buttons-per-row %d "
      "--margin-left %d --margin-right %d --margin-top %d --margin-bottom %d",
      cols, margin_x, margin_x, margin_y, margin_y);

  g_spawn_command_line_async(cmd, &error);
  g_free(cmd);

  if (error) {
    log_msg("Failed to launch wlogout: %s\n", error->message);
    g_error_free(error);
  }
}


int setup_power(GtkWidget *root_box) {
  GtkWidget *power_btn = gtk_button_new_with_label("󰐥");
  gtk_button_set_can_shrink(GTK_BUTTON(power_btn), TRUE);
  gtk_widget_set_focusable(power_btn, FALSE);
  gtk_widget_add_css_class(power_btn, "power-btn");

  g_signal_connect(power_btn, "clicked", G_CALLBACK(power_menu), NULL);

  gtk_box_append(GTK_BOX(root_box), power_btn);

  return 0;
}
