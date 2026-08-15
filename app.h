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
  guint wifi_timeout_id;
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
