#include "power.h"
#include "glib.h"
#include "../../app.h"

void power_menu(GtkButton* self, gpointer user_data) {
  GError *error = NULL;
  g_spawn_command_line_async("wlogout --buttons-per-row 3 --margin-left 600 --margin-right 600 --margin-top 500 --margin-bottom 500", &error);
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
