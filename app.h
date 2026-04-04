#ifndef APP_H
#define APP_H

#include "gdk/gdk.h"
#include "glib.h"
#include "gtk/gtk.h"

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
} Monitor;

extern Monitor app_monitors[MAX_WINDOWS];

extern GdkMonitor* find_monitor_by_con(const char *connector);

extern void setup_window(GdkMonitor *monitor);

#endif // APP_H
