#include "clock.h"
#include "gtk/gtk.h"

gboolean update_clock(gpointer user_data) {
  GtkWidget *label = GTK_WIDGET(user_data);
  GDateTime *now = g_date_time_new_now_local();
  gchar *date_time_str = g_date_time_format(now, "%a %m/%-d/%y - %I:%M");
  gtk_label_set_text(GTK_LABEL(label), date_time_str);
  g_free(date_time_str);
  g_date_time_unref(now);
  return G_SOURCE_CONTINUE;
}

int setup_clock(GtkWidget *root_box) {
  GtkWidget *clock_label = gtk_label_new("00:00");
  gtk_widget_add_css_class(clock_label, "clock-label");

  gtk_box_append(GTK_BOX(root_box), clock_label);
  int update_id = g_timeout_add_seconds(1, update_clock, clock_label);
  update_clock(clock_label);

  return update_id;
}
