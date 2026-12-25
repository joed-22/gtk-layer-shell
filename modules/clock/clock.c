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

// jump the calendar back to today every time the popover opens
static void on_calendar_shown(GtkWidget *popover, gpointer user_data) {
  GtkWidget *calendar = GTK_WIDGET(user_data);
  GDateTime *now = g_date_time_new_now_local();
  gtk_calendar_set_date(GTK_CALENDAR(calendar), now);
  g_date_time_unref(now);
}

int setup_clock(GtkWidget *root_box) {
  GtkWidget *clock_label = gtk_label_new("00:00");
  gtk_widget_add_css_class(clock_label, "clock-label");

  GtkWidget *calendar = gtk_calendar_new();
  gtk_widget_add_css_class(calendar, "clock-calendar");

  GtkWidget *popover = gtk_popover_new();
  gtk_popover_set_child(GTK_POPOVER(popover), calendar);
  gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
  gtk_popover_set_offset(GTK_POPOVER(popover), 0, 4);  // px right, px down: past the section's margin, to just under the bar
  gtk_widget_add_css_class(popover, "clock-popover");
  g_signal_connect(popover, "show", G_CALLBACK(on_calendar_shown), calendar);

  GtkWidget *clock_btn = gtk_menu_button_new();
  gtk_menu_button_set_child(GTK_MENU_BUTTON(clock_btn), clock_label);
  gtk_menu_button_set_popover(GTK_MENU_BUTTON(clock_btn), popover);
  gtk_widget_set_focusable(clock_btn, FALSE);
  gtk_widget_add_css_class(clock_btn, "clock-btn");

  gtk_box_append(GTK_BOX(root_box), clock_btn);
  int update_id = g_timeout_add_seconds(1, update_clock, clock_label);
  update_clock(clock_label);

  return update_id;
}
