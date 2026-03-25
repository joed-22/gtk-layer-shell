#include "clock.h"
#include "gtk/gtk.h"

gboolean update_clock(gpointer user_data) {
  GtkWidget *label = GTK_WIDGET(user_data);
  GDateTime *now = g_date_time_new_now_local();
  gchar *time_str = g_date_time_format(now, "%I:%M");
  gtk_label_set_text(GTK_LABEL(label), time_str);
  g_free(time_str);
  g_date_time_unref(now);
  return G_SOURCE_CONTINUE;
}

