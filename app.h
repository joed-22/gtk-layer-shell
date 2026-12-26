#ifndef APP_H
#define APP_H

#include "gdk/gdk.h"
#include "glib.h"
#include "gtk/gtk.h"
#include <time.h>
#include <stdio.h>
#include <stdarg.h>

#define MAX_WINDOWS 3
#define NUM_WORKSPACES 10

typedef struct {
  GtkApplication* gtk_app;
  GdkDisplay* gdk_display;
} App;

extern App app_ctx;

typedef struct {
  int active;
  char desc[256];
  char connector_name[256];
  GtkWindow *window;
  GtkWidget *workspace_buttons[NUM_WORKSPACES];
  guint clock_timeout_id;
  guint battery_timeout_id;
  guint sound_timeout_id;
  guint bt_timeout_id;
} Monitor;

extern Monitor app_monitors[MAX_WINDOWS];

extern GdkMonitor* find_monitor_by_con(const char *connector);

extern void setup_window(GdkMonitor *monitor);

static inline void on_module_pressed(GtkGestureClick *g, int n, double x, double y, gpointer widget) {
  (void)g; (void)n; (void)x; (void)y;
  gtk_widget_add_css_class(GTK_WIDGET(widget), "module-pressed");
}

static inline void on_module_released(GtkGestureClick *g, int n, double x, double y, gpointer widget) {
  (void)g; (void)n; (void)x; (void)y;
  gtk_widget_remove_css_class(GTK_WIDGET(widget), "module-pressed");
}

// Hyprland has natural scroll on for the touchpad but not the mouse, so the same movement gives opposite signs.
// Multiply dx/dy by this and both match: up = +dy, right = -dx
static inline int scroll_sign(GtkEventControllerScroll *scroll) {
  // ask the event itself: with DISCRETE on, gtk_event_controller_scroll_get_unit() says WHEEL for the touchpad too
  GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(scroll));
  gboolean is_mouse_wheel = gdk_scroll_event_get_unit(event) == GDK_SCROLL_UNIT_WHEEL;
  return is_mouse_wheel ? -1 : 1;
}

// create popover for a tray icon. It hangs from the whole bar, so every popover opens in the same corner.
// Not from the section: when that changes width (volume 99 -> 100), GTK mixes its new position with its old width
// and the popover jumps. The bar never changes size
static inline GtkWidget *module_popover_new(GtkWidget *section, GtkWidget *child) {
  GtkWidget *bar = gtk_widget_get_parent(section);
  GtkWidget *popover = gtk_popover_new();

  gtk_popover_set_child(GTK_POPOVER(popover), child);
  gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
  gtk_widget_add_css_class(popover, "tray-popover");
  gtk_widget_set_halign(popover, GTK_ALIGN_END);  // line up right edges with the bar, so it grows left
  gtk_popover_set_offset(GTK_POPOVER(popover), -1, 1);  // px right, px down: just inside the screen edge, just under the bar
  gtk_widget_set_parent(popover, bar);

  // the bar only cleans up its 3 sections, so remove the popover ourselves when the bar goes away (monitor unplugged)
  g_signal_connect_object(section, "destroy", G_CALLBACK(gtk_widget_unparent), popover, G_CONNECT_SWAPPED);

  return popover;
}

static inline void log_msg(const char *fmt, ...) {
  time_t now = time(NULL);
  struct tm tm_info;
  localtime_r(&now, &tm_info);
  char time_str[9];
  strftime(time_str, sizeof(time_str), "%H:%M:%S", &tm_info);

  va_list args;
  va_start(args, fmt);
  printf("[%s] ", time_str);
  vprintf(fmt, args);
  va_end(args);
  fflush(stdout);
}

#endif // APP_H
