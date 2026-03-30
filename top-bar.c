#include <stdio.h>
#include "glib.h"
#include "glibconfig.h"
#include <gtk4-layer-shell.h>
#include <gtk/gtk.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "modules/workspaces/workspaces.h"
#include "modules/clock/clock.h"
#include "modules/battery/battery.h"
#include "modules/sound/sound.h"
#include "modules/power/power.h"

typedef struct {
  char name[256];
  GtkWidget *workspace_buttons[NUM_WORKSPACES];
} Monitor;

static GtkWidget *create_separator() {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_add_css_class(sep, "bar-separator");
    return sep;
}

static void build_bar(GtkApplication *app, GtkWindow *gtk_window) {
  // --- root horizontal bar box ---
  GtkWidget *bar_root = gtk_center_box_new();
  gtk_window_set_child(GTK_WINDOW(gtk_window), bar_root);


  // --- left section ---
  int spacing_bl = 4; // Spacing between children
  GtkWidget *box_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_bl);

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
  int spacing_bm = 4; // Spacing between children
  GtkWidget *box_middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_bm);


  gtk_widget_set_margin_top(box_middle, 3);
  gtk_widget_set_margin_bottom(box_middle, 3);
  gtk_widget_set_margin_start(box_middle, 3);
  gtk_widget_set_hexpand(box_middle, TRUE);
  gtk_widget_set_halign(GTK_WIDGET(box_middle), GTK_ALIGN_CENTER);

  gtk_widget_add_css_class(box_middle, "box-middle");

  gtk_center_box_set_center_widget(GTK_CENTER_BOX(bar_root), box_middle);


  // --- Clock ---
  GtkWidget *clock_label = gtk_label_new("00:00");
  gtk_widget_add_css_class(clock_label, "clock-label");

  gtk_box_append(GTK_BOX(box_middle), clock_label);
  g_timeout_add_seconds(1, update_clock, clock_label);
  update_clock(clock_label);



  // --- right section ---
  int spacing_br = 4; // Spacing between children
  GtkWidget *box_right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_br);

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
  int spacing_sb = 2; // Spacing between children
  GtkWidget *box_sound = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_sb);
  gtk_box_append(GTK_BOX(box_right), box_sound);
  gtk_widget_add_css_class(box_sound, "box-module");

  GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  g_signal_connect(scroll, "scroll", G_CALLBACK(sound_scroll), NULL);
  gtk_widget_add_controller(box_sound, scroll);

  GtkWidget *sound_icon = gtk_image_new_from_icon_name("audio-volume-high-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(sound_icon), 16);
  gtk_widget_add_css_class(sound_icon, "sound-icon");
  gtk_box_append(GTK_BOX(box_sound), sound_icon);

  GtkWidget *sound_label = gtk_label_new("0");
  gtk_widget_add_css_class(sound_label, "sound-label");
  gtk_box_append(GTK_BOX(box_sound), sound_label);

  g_timeout_add(100, update_sound, sound_label);
  update_sound(sound_label);

  gtk_box_append(GTK_BOX(box_right), create_separator());

  // Battery Percentage
  int spacing_bb = 2; // Spacing between children
  GtkWidget *box_battery = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_sb);
  gtk_box_append(GTK_BOX(box_right), box_battery);
  gtk_widget_add_css_class(box_battery, "box-module");

  GtkWidget *battery_label = gtk_label_new("0");
  gtk_widget_add_css_class(battery_label, "battery-label");

  gtk_box_append(GTK_BOX(box_battery), battery_label);
  g_timeout_add_seconds(1, update_battery, battery_label);
  update_battery(battery_label);

  gtk_box_append(GTK_BOX(box_right), create_separator());

  // Power Menu
  GtkWidget *power_btn = gtk_button_new_with_label("󰐥");
  gtk_button_set_can_shrink(GTK_BUTTON(power_btn), TRUE);
  gtk_widget_set_focusable(power_btn, FALSE);
  gtk_widget_add_css_class(power_btn, "power-btn");

  g_signal_connect(power_btn, "clicked", G_CALLBACK(power_menu), NULL);

  gtk_box_append(GTK_BOX(box_right), power_btn);

  gtk_box_append(GTK_BOX(box_right), create_separator());

}

static void activate(GtkApplication* app, void* _data) {
  (void)_data;

  GdkDisplay *display = gdk_display_get_default();
  int n_monitors = g_list_model_get_n_items(gdk_display_get_monitors(display));

  /***** Window Setup *****/
  /*     for each mon     */
  for (int i = 0; i < n_monitors; i++) {
    GdkMonitor *monitor = g_list_model_get_item(gdk_display_get_monitors(display), i);
    GtkWindow* gtk_window = GTK_WINDOW(gtk_application_window_new(app));
    gtk_layer_init_for_window(gtk_window);
    gtk_layer_set_monitor(gtk_window, monitor);
    gtk_layer_set_layer(gtk_window, GTK_LAYER_SHELL_LAYER_TOP);
    gtk_layer_auto_exclusive_zone_enable(gtk_window);

    // don't need to get keyboard input
    // gtk_layer_set_keyboard_mode(gtk_window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE); // NONE is default

    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_LEFT, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_RIGHT, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_TOP, 0);
    gtk_layer_set_margin(gtk_window, GTK_LAYER_SHELL_EDGE_BOTTOM, 0); // 0 is default

    static const gboolean anchors[] = {TRUE, TRUE, TRUE, FALSE};  // Left, Right, Top, Bottom 
    for (int i = 0; i < GTK_LAYER_SHELL_EDGE_ENTRY_NUMBER; i++) {
      gtk_layer_set_anchor(gtk_window, i, anchors[i]);
    }

    //Can set the size manually, but can also just let gtk set and change wigdet size
    int width = -1;
    int height = 32;
    // gtk_window_set_default_size(gtk_window, width, height);
    gtk_window_set_default_size(GTK_WINDOW(gtk_window), width, height);

    /***** Box Setup *****/
    /*                   */
    build_bar(app, gtk_window);

    gtk_window_present(gtk_window);
    g_object_unref(monitor);
  }

  // Use custom css file
  GtkCssProvider *provider = gtk_css_provider_new();
  gtk_css_provider_load_from_path(provider, "/home/joed/prj/gtk-lay-shell/style.css");
  gtk_style_context_add_provider_for_display(
    gdk_display_get_default(),
    GTK_STYLE_PROVIDER(provider),
    GTK_STYLE_PROVIDER_PRIORITY_USER);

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
