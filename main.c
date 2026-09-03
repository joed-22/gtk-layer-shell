#include <stdio.h>
#include "gdk/gdk.h"
#include "gio/gio.h"
#include "glib-object.h"
#include "glib.h"
#include "glibconfig.h"
#include <gtk4-layer-shell.h>
#include <gtk/gtk.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <signal.h>

#include "gtk/gtkshortcut.h"
#include "app.h"
#include "modules/clock/clock.h"
#include "modules/battery/battery.h"
#include "modules/search/search.h"
#include "modules/sound/sound.h"
#include "modules/power/power.h"
#include "modules/bluetooth/bluetooth.h"
#include "modules/wifi/wifi.h"
#include "modules/workspaces/workspaces.h"
#include "modules/launchers/launchers.h"

App app_ctx = {0};
Monitor app_monitors[MAX_WINDOWS] = {0};

static void signal_handler(int sig) {
  log_msg("RECEIVED SIGNAL: %d (%s)\n", sig, strsignal(sig));
  fflush(stdout);
  exit(sig + 128);
}

static GtkWidget *create_separator() {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_add_css_class(sep, "bar-separator");
    return sep;
}

static void build_bar(GtkApplication *app, Monitor *app_monitor) {
  log_msg("building bar...\n");
  // --- root horizontal bar box ---
  GtkWidget *bar_root = gtk_center_box_new();
  gtk_window_set_child(GTK_WINDOW(app_monitor->window), bar_root);
  gtk_widget_add_css_class(bar_root, "bar-root");

  // --- left section ---
  GtkWidget *box_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

  gtk_widget_set_margin_top(box_left, 3);
  gtk_widget_set_margin_bottom(box_left, 3);
  gtk_widget_set_margin_start(box_left, 3);
  gtk_widget_set_hexpand(box_left, FALSE);
  gtk_widget_set_halign(GTK_WIDGET(box_left), GTK_ALIGN_START);

  gtk_widget_add_css_class(box_left, "box-left");

  gtk_center_box_set_start_widget(GTK_CENTER_BOX(bar_root), box_left);

  log_msg("adding search button\n");
  // --- search ---
  GtkWidget *box_search = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class(box_search, "bar-group");
  gtk_widget_add_css_class(box_search, "search-group");
  gtk_box_append(GTK_BOX(box_left), box_search);

  setup_search(box_search);

  gtk_box_append(GTK_BOX(box_left), create_separator());

  log_msg("adding launchers group\n");
  // --- launcher group ---
  GtkWidget *box_launchers = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class(box_launchers, "bar-group");
  gtk_widget_add_css_class(box_launchers, "launcher-group");
  gtk_box_append(GTK_BOX(box_left), box_launchers);

  setup_launchers(box_launchers);

  gtk_box_append(GTK_BOX(box_left), create_separator());

  log_msg("adding workspace buttons\n");
  // --- workspace group ---
  GtkWidget *box_ws = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class(box_ws, "bar-group");
  gtk_widget_add_css_class(box_ws, "workspace-group");
  gtk_box_append(GTK_BOX(box_left), box_ws);

  // --- workspace buttons 1-9 ---
  for (int i = 1; i < NUM_WORKSPACES; i++) {
    GtkWidget *btn = create_workspace_btn(i);
    gtk_box_append(GTK_BOX(box_ws), btn);

    app_monitor->workspace_buttons[i] = btn;
  }

  // Add workspace 0 / 10 in hyprland at the end
  GtkWidget *btn = create_workspace_btn(0);
  gtk_box_append(GTK_BOX(box_ws), btn);
  gtk_widget_add_css_class(btn, "workspace-btn-laptop");
  app_monitor->workspace_buttons[0] = btn;

  // New workspace button 
  // TODO commented out for now
  // GtkWidget *add_btn = gtk_button_new_with_label("󰐕");
  // gtk_button_set_can_shrink(GTK_BUTTON(add_btn), TRUE);
  // gtk_widget_set_focusable(add_btn, FALSE);
  // gtk_widget_set_visible(add_btn, TRUE);
  // gtk_widget_set_valign(add_btn, GTK_ALIGN_END);
  // gtk_widget_add_css_class(add_btn, "workspace-add-btn");
  //
  // g_signal_connect(add_btn, "clicked", G_CALLBACK(add_workspace), NULL);
  // gtk_box_append(GTK_BOX(box_ws), add_btn);

  // Add scroll func to workspaces box
  GtkEventController *ws_scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  g_signal_connect(ws_scroll, "scroll", G_CALLBACK(workspace_scroll), NULL);
  gtk_widget_add_controller(box_ws, ws_scroll);


  gtk_box_append(GTK_BOX(box_left), create_separator());


  // --- middle section ---
  GtkWidget *box_middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_set_margin_top(box_middle, 3);
  gtk_widget_set_margin_bottom(box_middle, 3);
  gtk_widget_set_hexpand(box_middle, TRUE);
  gtk_widget_set_halign(GTK_WIDGET(box_middle), GTK_ALIGN_CENTER);
  gtk_widget_add_css_class(box_middle, "box-middle");

  gtk_center_box_set_center_widget(GTK_CENTER_BOX(bar_root), box_middle);

  log_msg("adding clock\n");
  // --- Clock ---
  app_monitor->clock_timeout_id = setup_clock(box_middle);
 


  // --- right section ---
  GtkWidget *box_right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_set_margin_top(box_right, 3);
  gtk_widget_set_margin_bottom(box_right, 3);
  gtk_widget_set_margin_end(box_right, 3);
  gtk_widget_set_margin_start(box_right, 3);
  gtk_widget_set_hexpand(box_right, FALSE);
  gtk_widget_set_halign(GTK_WIDGET(box_right), GTK_ALIGN_END);
  gtk_widget_add_css_class(box_right, "box-right");

  gtk_center_box_set_end_widget(GTK_CENTER_BOX(bar_root), box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  log_msg("adding sound\n");
  // Sound 
  app_monitor->sound_timeout_id = setup_sound(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  log_msg("adding bt\n");
  // Bluetooth
  app_monitor->bt_timeout_id = setup_bt(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  log_msg("adding wifi\n");
  // Wifi
  setup_wifi(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  log_msg("adding battery\n");
  // Battery Percentage
  app_monitor->battery_timeout_id = setup_battery(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  log_msg("adding power\n");
  // Power Menu
  setup_power(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());
}

static void on_monitors_changed(GMenuModel* self, gint position, gint removed, gint added, gpointer user_data) {
  log_msg("monitor changed - pos: %d, removed: %d, added: %d\n", position, removed, added);
}

// caller must call g_object_unref
GdkMonitor* find_monitor_by_con(const char *connector) {
    GListModel *monitors = gdk_display_get_monitors(app_ctx.gdk_display);
    guint n = g_list_model_get_n_items(monitors);
    log_msg("GDK sees %d monitors\n", n);
    for (guint i = 0; i < n; i++) {
        GdkMonitor *mon = g_list_model_get_item(monitors, i);
        if (strcmp(gdk_monitor_get_connector(mon), connector) == 0) {
            log_msg("Matched %s \n", connector);
            return mon; 
        }
        g_object_unref(mon);
    }
    return NULL;
}

void setup_window(GdkMonitor *monitor) {
  const char *mon_desc = gdk_monitor_get_description(monitor);
  const char *con_name = gdk_monitor_get_connector(monitor);
  GtkWindow* gtk_window = GTK_WINDOW(gtk_application_window_new(app_ctx.gtk_app));

  log_msg("Monitor: %s - %s\n\n", mon_desc, con_name);

  // find un-active free monitor slot in array
  int free_mon_idx = -1;
  for (int i = 0; i < MAX_WINDOWS; i++) {
    if (!app_monitors[i].active) {
      free_mon_idx = i;
      break;
    } 
  }
  if (free_mon_idx < 0) {
    log_msg("No free monitor slot (MAX_WINDOWS=%d), skipping %s\n", MAX_WINDOWS, con_name);
    gtk_window_destroy(gtk_window);
    return;
  }

  app_monitors[free_mon_idx].active = 1;
  app_monitors[free_mon_idx].window = gtk_window;
  snprintf(app_monitors[free_mon_idx].desc,  sizeof(app_monitors[free_mon_idx].desc), "%s", mon_desc);
  snprintf(app_monitors[free_mon_idx].connector_name,  sizeof(app_monitors[free_mon_idx].connector_name), "%s", con_name);

  // per-monitor css styling 
  // creates per mon classes ("mon-edp-1", "mon-dp-1", ...)
  char mon_class[64];
  snprintf(mon_class, sizeof(mon_class), "mon-%s", con_name);
  for (char *p = mon_class; *p; p++) {
    *p = g_ascii_tolower(*p);
  }
  gtk_widget_add_css_class(GTK_WIDGET(gtk_window), mon_class);

  gtk_layer_init_for_window(gtk_window);
  gtk_layer_set_monitor(gtk_window, monitor);
  gtk_layer_set_layer(gtk_window, GTK_LAYER_SHELL_LAYER_TOP);
  // popups (clock calendar) need the surface to be focusable when they open
  gtk_layer_set_keyboard_mode(gtk_window, GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
  gtk_layer_auto_exclusive_zone_enable(gtk_window);

  gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_LEFT, 0);
  gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_RIGHT, 0);
  gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_TOP, 0);
  gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_BOTTOM, 0);

  static const gboolean anchors[] = {TRUE, TRUE, TRUE, FALSE};
  for (int i = 0; i < GTK_LAYER_SHELL_EDGE_ENTRY_NUMBER; i++) {
    gtk_layer_set_anchor(gtk_window, i, anchors[i]);
  }

  int width = -1;
  int height = 32;
  gtk_window_set_default_size(GTK_WINDOW(gtk_window), width, height);

  build_bar(app_ctx.gtk_app, &app_monitors[free_mon_idx]);

  gtk_window_present(gtk_window);
}

static void activate(GtkApplication* app, void* _data) {
  (void)_data;

  app_ctx.gdk_display = gdk_display_get_default();

  // Use custom css file
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_path(provider, "/home/joed/prj/gtk-lay-shell/style.css");
  gtk_style_context_add_provider_for_display(
    app_ctx.gdk_display,
    GTK_STYLE_PROVIDER(provider),
    GTK_STYLE_PROVIDER_PRIORITY_USER);

  GListModel *gdk_monitors = gdk_display_get_monitors(app_ctx.gdk_display);
  int n_monitors = MIN(g_list_model_get_n_items(gdk_monitors), MAX_WINDOWS);

  log_msg("monitors %d\n", n_monitors);

  for (int i = 0; i < n_monitors; i++) {
    GdkMonitor *monitor = g_list_model_get_item(gdk_display_get_monitors(app_ctx.gdk_display), i);
    setup_window(monitor);
    g_object_unref(monitor);
  }

  g_signal_connect(gdk_monitors, "items-changed", G_CALLBACK(on_monitors_changed), NULL);
  GThread *hypr_event_thread = g_thread_new("hypr-events", hypr_event_listener, NULL);

  init_workspaces();
}

int main(int argc, char **argv) {
  signal(SIGTERM, signal_handler);
  signal(SIGHUP, signal_handler);
  signal(SIGINT, signal_handler);
  signal(SIGPWR, signal_handler);
  signal(SIGUSR1, signal_handler);
  signal(SIGUSR2, signal_handler);
  
  GtkApplication* app = gtk_application_new(NULL, G_APPLICATION_DEFAULT_FLAGS);
  app_ctx.gtk_app = app; 

  g_application_hold(G_APPLICATION(app));  

  g_signal_connect(app_ctx.gtk_app, "activate", G_CALLBACK(activate), NULL);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);

  log_msg("Good bye ;) - %d", status);
  return status;
}
