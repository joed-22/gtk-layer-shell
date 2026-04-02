#include <stdio.h>
#include "gdk/gdk.h"
#include "gio/gio.h"
#include "glib.h"
#include "glibconfig.h"
#include <gtk4-layer-shell.h>
#include <gtk/gtk.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "gtk/gtkshortcut.h"
#include "modules/workspaces/workspaces.h"
#include "modules/clock/clock.h"
#include "modules/battery/battery.h"
#include "modules/sound/sound.h"
#include "modules/power/power.h"

#define MAX_WINDOWS 3

typedef struct {
  char desc[256];
  char connector_name[256];
  GtkWindow *window;
  GtkWidget *workspace_buttons[NUM_WORKSPACES];
} Monitor;

static GtkWidget *create_separator() {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_add_css_class(sep, "bar-separator");
    return sep;
}

static void build_bar(GtkApplication *app, Monitor app_monitor) {
  // --- root horizontal bar box ---
  GtkWidget *bar_root = gtk_center_box_new();
  gtk_window_set_child(GTK_WINDOW(app_monitor.window), bar_root);

  // --- left section ---
  GtkWidget *box_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

  gtk_widget_set_margin_top(box_left, 3);
  gtk_widget_set_margin_bottom(box_left, 3);
  gtk_widget_set_margin_start(box_left, 3);
  gtk_widget_set_hexpand(box_left, FALSE);
  gtk_widget_set_halign(GTK_WIDGET(box_left), GTK_ALIGN_START);

  gtk_widget_add_css_class(box_left, "box-left");

  gtk_center_box_set_start_widget(GTK_CENTER_BOX(bar_root), box_left);

  // --- workspace buttons 1-9 ---
  for (int i = 1; i <= NUM_WORKSPACES; i++) {
    char label[4];
    snprintf(label, sizeof(label), "%d", i);
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_button_set_can_shrink(GTK_BUTTON(btn), TRUE);
    gtk_widget_set_focusable(btn, FALSE);
    gtk_widget_set_visible(btn, FALSE);
    gtk_widget_add_css_class(btn, "workspace-btn");

    g_signal_connect(btn, "clicked", G_CALLBACK(change_workspace), GINT_TO_POINTER(i));

    gtk_box_append(GTK_BOX(box_left), btn);

    workspace_buttons[i] = btn;
  }

  // New workspace button
  GtkWidget *add_btn = gtk_button_new_with_label("󰐕");
  gtk_button_set_can_shrink(GTK_BUTTON(add_btn), TRUE);
  gtk_widget_set_focusable(add_btn, FALSE);
  gtk_widget_set_visible(add_btn, TRUE);
  gtk_widget_set_valign(add_btn, GTK_ALIGN_END);
  gtk_widget_add_css_class(add_btn, "workspace-add-btn");

  g_signal_connect(add_btn, "clicked", G_CALLBACK(add_workspace), NULL);
  gtk_box_append(GTK_BOX(box_left), add_btn);


  // --- middle section ---
  GtkWidget *box_middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_set_margin_top(box_middle, 3);
  gtk_widget_set_margin_bottom(box_middle, 3);
  gtk_widget_set_margin_start(box_middle, 3);
  gtk_widget_set_hexpand(box_middle, TRUE);
  gtk_widget_set_halign(GTK_WIDGET(box_middle), GTK_ALIGN_CENTER);
  gtk_widget_add_css_class(box_middle, "box-middle");

  gtk_center_box_set_center_widget(GTK_CENTER_BOX(bar_root), box_middle);

  // --- Clock ---
  setup_clock(box_middle);
 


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


  // Sound 
  setup_sound(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  // Battery Percentage
  setup_battery(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


  // Power Menu
  setup_power(box_right);


  gtk_box_append(GTK_BOX(box_right), create_separator());


}

static void on_monitors_changed(GMenuModel* self, gint position, gint removed, gint added, gpointer user_data) {
  printf("monitor changed - pos: %d, removed: %d, added: %d\n", position, removed, added);
}

static void setup_windows(GtkApplication* app, GdkDisplay* display, Monitor* app_monitors, int n_monitors) {
  for (int i = 0; i < n_monitors; i++) {
    GdkMonitor *monitor = g_list_model_get_item(gdk_display_get_monitors(display), i);
    const char *mon_desc = gdk_monitor_get_description(monitor);
    const char *con_name = gdk_monitor_get_connector(monitor);
    GtkWindow* gtk_window = GTK_WINDOW(gtk_application_window_new(app));

    printf("Monitor: %s - %s\n\n", mon_desc, con_name);

    printf("check1\n");
    app_monitors[i].window = gtk_window;
    snprintf(app_monitors[i].desc,  sizeof(app_monitors[i].desc), "%s", mon_desc);
    snprintf(app_monitors[i].connector_name,  sizeof(app_monitors[i].connector_name), "%s", con_name);

    printf("check6\n");
    gtk_layer_init_for_window(gtk_window);
    gtk_layer_set_monitor(gtk_window, monitor);
    gtk_layer_set_layer(gtk_window, GTK_LAYER_SHELL_LAYER_TOP);
    gtk_layer_auto_exclusive_zone_enable(gtk_window);

    printf("check5\n");
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_LEFT, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_RIGHT, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_TOP, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_BOTTOM, 0);

    printf("check4\n");
    static const gboolean anchors[] = {TRUE, TRUE, TRUE, FALSE};
    for (int i = 0; i < GTK_LAYER_SHELL_EDGE_ENTRY_NUMBER; i++) {
      gtk_layer_set_anchor(gtk_window, i, anchors[i]);
    }

    printf("check3\n");
    int width = -1;
    int height = 32;
    gtk_window_set_default_size(GTK_WINDOW(gtk_window), width, height);

    printf("check2\n");
    build_bar(app, app_monitors[i]);

    gtk_window_present(gtk_window);
    g_object_unref(monitor);
  }
}

static void activate(GtkApplication* app, void* _data) {
  (void)_data;

  // Use custom css file
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_path(provider, "/home/joed/prj/gtk-lay-shell/style.css");
  gtk_style_context_add_provider_for_display(
    gdk_display_get_default(),
    GTK_STYLE_PROVIDER(provider),
    GTK_STYLE_PROVIDER_PRIORITY_USER);

  GdkDisplay *gdk_display = gdk_display_get_default();
  GListModel *gdk_monitors = gdk_display_get_monitors(gdk_display);
  Monitor app_monitors[MAX_WINDOWS]; 

  int n_monitors = MIN(g_list_model_get_n_items(gdk_monitors), MAX_WINDOWS);

  printf("monitors %d\n", n_monitors);

  setup_windows(app, gdk_display, app_monitors, n_monitors);

  // g_signal_connect(monitors, "items-changed", G_CALLBACK(on_monitors_changed), NULL);  -- Could track monitor changes like this... but hyprland does already and we parse already
  GThread *hypr_event_thread = g_thread_new("hypr-events", hypr_event_listener, NULL);

  init_workspaces();
}

int main(int argc, char **argv) {
  GtkApplication* app = gtk_application_new("com.github.wmww.gtk4-layer-shell.example", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
