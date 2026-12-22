#include "battery.h"
#include "glib.h"
#include "gtk/gtk.h"
#include "../../app.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>

#define BATTERY_CAPACITY_PATH "/sys/class/power_supply/BAT0/capacity"
#define BATTERY_STATUS_PATH "/sys/class/power_supply/BAT0/status"

#define CHARGING "Charging"

// charge point for our chart
// type matches GetHistory ret type
typedef struct { 
  guint32 time;
  double pct; 
  guint32 state; 
} ChargePoint;

// chart geometry
typedef struct {
  int w;               // full popover width
  int label_height;    // height of one axis label
  double label_gap;    // space between a label and the plot
  double plot_left;    // x coord where the plot starts
  double plot_top;     // y coord where the plot starts
  double plot_width;
  double plot_height;
  int range_secs;      // seconds of history across the x axis (range toggle)
} ChartLayout;

// UPower charge history, oldest first
static GArray *charge_history;

#define ICON_MAP_MAX 11
const char* icon_map_charging[] = {
  "battery-level-100-charged-symbolic", 
  "battery-level-90-charging-symbolic", 
  "battery-level-80-charging-symbolic",
  "battery-level-70-charging-symbolic", 
  "battery-level-60-charging-symbolic", 
  "battery-level-50-charging-symbolic", 
  "battery-level-40-charging-symbolic", 
  "battery-level-30-charging-symbolic", 
  "battery-level-20-charging-symbolic", 
  "battery-level-10-charging-symbolic", 
  "battery-level-0-charging-symbolic", 
};
const char* icon_map_battery[] = {
  "battery-level-100-plugged-in-symbolic", 
  "battery-level-90-symbolic", 
  "battery-level-80-symbolic",
  "battery-level-70-symbolic", 
  "battery-level-60-symbolic", 
  "battery-level-50-symbolic", 
  "battery-level-40-symbolic", 
  "battery-level-30-symbolic", 
  "battery-level-20-symbolic", 
  "battery-level-10-symbolic", 
  "battery-level-0-symbolic", 
};

//TODO can def do this cleaner with some %
static int get_icon_map_idx(int capacity) {
  if (capacity >= 100) {
    return 0;
  } else if (capacity >= 90) {
    return 1;
  }else if (capacity >= 80) {
    return 2;
  }else if (capacity >= 70) {
    return 3;
  }else if (capacity >= 60) {
    return 4;
  }else if (capacity >= 50) {
    return 5;
  }else if (capacity >= 40) {
    return 6;
  }else if (capacity >= 30) {
    return 7;
  }else if (capacity >= 20) {
    return 8;
  }else if (capacity >= 10) {
    return 9;
  }else if (capacity >= 0) {
    return 10;
  }

  return 0;
}

static int get_battery_capacity() {
  FILE *f;
  int capacity = -1;

  f = fopen(BATTERY_CAPACITY_PATH, "r");
  if (f == NULL) {
    fprintf(stderr, "Error opening battery capacity file: %s\n", strerror(errno));
    return -1;
  }

  if (fscanf(f, "%d", &capacity) != 1) {
    fprintf(stderr, "Error reading capacity value from file.\n");
    fclose(f);
    return -1;
  }
  fclose(f);

  return capacity;
}

// Returns 1 if charging and 0 if not 
static int get_battery_status() {
  FILE *f;
  int capacity = -1;

  f = fopen(BATTERY_STATUS_PATH, "r");
  if (f == NULL) {
    fprintf(stderr, "Error opening battery status file: %s\n", strerror(errno));
    return -1;
  }
  char buffer[64];
  fgets(buffer, sizeof(buffer), f);
  fclose(f);

  if (strstr(buffer, CHARGING)) {
    return 1;
  }
  return 0;
}

static void on_battery_released(GtkGestureClick *g, int n, double x, double y, gpointer popover) {
  (void)n; (void)x; (void)y;
  switch (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g))) {
    case GDK_BUTTON_PRIMARY:
      gtk_popover_popup(GTK_POPOVER(popover));
      break;
    case GDK_BUTTON_SECONDARY:
      g_spawn_command_line_async("gnome-power-statistics", NULL);
      break;
  }
}


// Charge %/h over the last hour - newest point vs the oldest point within an hour of it
// Only looks back while the state (charging/discharging) stays the same.
// Returns FALSE when there's not enough data for a rate.
static gboolean charge_rate(double *rate) {
  if (charge_history->len < 2) {
    return FALSE;
  }

  // Find the oldest charge point thats in same state as current/newest
  ChargePoint *newest = &g_array_index(charge_history, ChargePoint, charge_history->len - 1);
  ChargePoint *oldest = newest;
  for (guint i = charge_history->len - 1; i-- > 0;) {  // walk back from the 2nd newest
    ChargePoint *p = &g_array_index(charge_history, ChargePoint, i);
    // stop once diff state or greater than 1 hour
    if (p->state != newest->state || newest->time - p->time > 3600) {
      break;
    }
    oldest = p;
  }

  // Ignore under 10 min of data
  if (newest->time - oldest->time < 600) {
    return FALSE;
  }

  double hours = (newest->time - oldest->time) / 3600.0;
  *rate = (newest->pct - oldest->pct) / hours;
  return TRUE;
}


// header above the chart: "36%", "↓ 17%/h" pill, "2h 09m left"
static void update_header(GtkWidget *pct_label, GtkWidget *rate_label, GtkWidget *time_label) {
  int capacity = get_battery_capacity();
  int is_charging = get_battery_status();

  char pct_text[16];
  snprintf(pct_text, sizeof(pct_text), "%d%%", capacity);
  gtk_label_set_text(GTK_LABEL(pct_label), pct_text);

  // pill color comes from css (.charging / .discharging / .low), so reset it first
  gtk_widget_remove_css_class(rate_label, "charging");
  gtk_widget_remove_css_class(rate_label, "discharging");
  gtk_widget_remove_css_class(rate_label, "low");

  double rate;
  if (!charge_rate(&rate)) {
    gtk_widget_set_visible(rate_label, FALSE);  // no empty pill
    gtk_label_set_text(GTK_LABEL(time_label), "");
    return;
  }

  // rate pill: arrow instead of +/- sign
  char rate_text[32];
  snprintf(rate_text, sizeof(rate_text), "%s %.0f%%/h", rate >= 0 ? "↑" : "↓", rate >= 0 ? rate : -rate);
  gtk_label_set_text(GTK_LABEL(rate_label), rate_text);
  gtk_widget_add_css_class(rate_label, is_charging ? "charging" : capacity < 20 ? "low" : "discharging");
  gtk_widget_set_visible(rate_label, TRUE);

  // hours until full (charging) or empty (discharging) at the current rate
  double hours_left = is_charging ? (100 - capacity) / rate : capacity / -rate;

  char time_text[32] = "";  // stays empty if the rate doesn't match the state, or ~0
  if (hours_left > 0 && hours_left < 48) {
    int h = (int)hours_left;
    int m = (int)((hours_left - h) * 60);
    snprintf(time_text, sizeof(time_text), "%dh %02dm %s", h, m, is_charging ? "to full" : "left");
  }
  gtk_label_set_text(GTK_LABEL(time_label), time_text);
}

// callback from UPower dbus history fetch
static void on_history(GObject *src, GAsyncResult *res, gpointer user_data) {
  GtkWidget *area = user_data;
  GError *err = NULL;

  // return from our GetHistory call
  GVariant *ret = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &err);
  if (ret) {
    // reset history
    g_array_set_size(charge_history, 0);

    // loop through GetHistory return array of points
    GVariantIter *iter;
    ChargePoint p;
    g_variant_get(ret, "(a(udu))", &iter);

    while (g_variant_iter_next(iter, "(udu)", &p.time, &p.pct, &p.state)) {
      if (p.state == 0) { //Skip unknown state
        continue;
      }
      g_array_prepend_val(charge_history, p);  // prepend - UPower sends newest first
    }

    g_variant_iter_free(iter);
    g_variant_unref(ret);

    gtk_widget_queue_draw(area);

    // update headers -- make sure parent widget sill exists
    if (gtk_widget_get_parent(area)) {
      update_header(g_object_get_data(G_OBJECT(area), "header_pct"),
                    g_object_get_data(G_OBJECT(area), "header_rate"),
                    g_object_get_data(G_OBJECT(area), "header_time"));
    }

  } else {
    log_msg("battery history: %s\n", err->message);
    g_error_free(err);
  }

  g_object_unref(area);
}

// fetch recent charge history from UPower dbus
// area is drawing area chart
static void fetch_history(GtkWidget *popover, gpointer area) {
  GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);

  // manual cli dbus call:
  // gdbus call --system --dest org.freedesktop.UPower --object-path /org/freedesktop/UPower/devices/battery_BAT0 --method org.freedesktop.UPower.Device.GetHistory charge 172800 1000

  g_dbus_connection_call(bus,                           // bus
      "org.freedesktop.UPower",                           // service
      "/org/freedesktop/UPower/devices/battery_BAT0",     // object
      "org.freedesktop.UPower.Device",                    // interface
      "GetHistory",                                       // method
      g_variant_new("(suu)", "charge", 48 * 3600, 1000),  // args in => last 48 h, at most 1000 points (str, unsigned, unsigned)
      G_VARIANT_TYPE("(a(udu))"),                         // expected reply type => (array(unsigned, double, unsigned))
      G_DBUS_CALL_FLAGS_NONE, -1, NULL,                   // flags
      on_history, g_object_ref(area));                    // callack + args -- use g_object_ref to keep area alive -- must unref in cb

  g_object_unref(bus);
}

// draw_y_grid calcs y axis pct labels and chart lines
static void draw_y_grid(cairo_t *cr, GdkRGBA *fg, PangoLayout *label, int chart_y_step, ChartLayout *layout) {
  cairo_set_line_width(cr, 1);
  for (int pct = 0; pct <= 100; pct += chart_y_step) {
    double grid_y = layout->plot_top + layout->plot_height * (1.0 - pct / 100.0);
    double grid_line_y = (int)grid_y + 0.5;  // 1px lines on a pixel center stay sharp

    cairo_set_source_rgba(cr, fg->red, fg->green, fg->blue, fg->alpha * 0.15);
    cairo_move_to(cr, layout->plot_left, grid_line_y);
    cairo_line_to(cr, layout->w, grid_line_y);
    cairo_stroke(cr);

    char label_text[4];
    snprintf(label_text, sizeof(label_text), "%d", pct);
    pango_layout_set_text(label, label_text, -1);
    int label_text_width;
    pango_layout_get_pixel_size(label, &label_text_width, NULL);

    // right-align against the plot, vertically centered on the line
    cairo_set_source_rgba(cr, fg->red, fg->green, fg->blue, fg->alpha * 0.6);
    cairo_move_to(cr, layout->plot_left - layout->label_gap - label_text_width, grid_y - layout->label_height / 2.0);

    pango_cairo_show_layout(cr, label);
  }

  return;
}

// draw_x_grid setups x axis time labels and chart lines
static void draw_x_grid(cairo_t *cr, GdkRGBA *fg, PangoLayout *label, double current_time, ChartLayout *layout) {

  // Find the smallest x interval that fits the chart's range
  static const int tick_steps[] = { 15 * 60, 30 * 60, 3600, 2 * 3600, 3 * 3600, 6 * 3600, 12 * 3600 };
  int tick_step = tick_steps[G_N_ELEMENTS(tick_steps) - 1];
  for (guint i = 0; i < G_N_ELEMENTS(tick_steps); i++) {
    if (layout->range_secs / tick_steps[i] <= 6) {
      tick_step = tick_steps[i];
      break;
    }
  }

  // first tick: round the chart's start time up to a whole step in *local* time
  GDateTime *current_time_local = g_date_time_new_now_local();
  gint64 utc_offset = g_date_time_get_utc_offset(current_time_local) / G_USEC_PER_SEC;
  g_date_time_unref(current_time_local);
  gint64 range_start = (gint64)current_time - layout->range_secs;
  // rounds x up to the next multiple of step
  gint64 first_tick = ((range_start + utc_offset) / tick_step + 1) * tick_step - utc_offset;

  for (gint64 tick = first_tick; tick <= (gint64)current_time; tick += tick_step) {
    double tick_x = layout->plot_left + layout->plot_width * (1.0 - (current_time - tick) / layout->range_secs);
    double tick_line_x = (int)tick_x + 0.5;  // same sharp-line trick as the y grid

    cairo_set_source_rgba(cr, fg->red, fg->green, fg->blue, fg->alpha * 0.15);
    cairo_move_to(cr, tick_line_x, layout->plot_top);
    cairo_line_to(cr, tick_line_x, layout->plot_top + layout->plot_height);
    cairo_stroke(cr);

    GDateTime *tick_time = g_date_time_new_from_unix_local(tick);
    // midnight ticks show the day instead, so long ranges read "Mon  12:00  Tue"
    gboolean is_midnight = g_date_time_get_hour(tick_time) == 0 && g_date_time_get_minute(tick_time) == 0;
    gchar *time_text = g_date_time_format(tick_time, is_midnight ? "%a" : "%-I:%M");  // same style as the bar clock
    g_date_time_unref(tick_time);
    pango_layout_set_text(label, time_text, -1);
    g_free(time_text);
    int time_text_width;
    pango_layout_get_pixel_size(label, &time_text_width, NULL);

    // centered under the tick; skip labels that would stick out past the plot
    double time_text_x = tick_x - time_text_width / 2.0;
    if (time_text_x < layout->plot_left || time_text_x + time_text_width > layout->w) {
      continue;
    }
    cairo_set_source_rgba(cr, fg->red, fg->green, fg->blue, fg->alpha * 0.6);
    cairo_move_to(cr, time_text_x, layout->plot_top + layout->plot_height + layout->label_gap);
    pango_cairo_show_layout(cr, label);
  }
}

// draw_state_markers puts a dot wherever the charge state changes (plugged in, unplugged, full)
static void draw_state_markers(cairo_t *cr, GdkRGBA *fg, double current_time, ChartLayout *layout) {
  for (guint i = 1; i < charge_history->len; i++) {
    ChargePoint *prev = &g_array_index(charge_history, ChargePoint, i - 1);
    ChargePoint *p = &g_array_index(charge_history, ChargePoint, i);
    if (p->state == prev->state) {
      continue;
    }

    // same x/y calc as draw_chart_line
    double x = layout->plot_left + layout->plot_width * (1.0 - (current_time - p->time) / layout->range_secs);
    double y = layout->plot_top + layout->plot_height * (1.0 - p->pct / 100.0);

    cairo_new_sub_path(cr);                 // new path to not connect this dot to prev one
    cairo_arc(cr, x, y, 3.0, 0, 2 * G_PI);  // full circle radius 3 px
  }
  gdk_cairo_set_source_rgba(cr, fg);
  cairo_fill(cr);
}

// draw_chart_line calcs (x,y) for each charge point and draws the cairo line chart 
static void draw_chart_line(cairo_t *cr, double current_time, ChartLayout *layout) {
  // draw cairo lines between each charge history point
  for (guint i = 0; i < charge_history->len; i++) {
    ChargePoint *p = &g_array_index(charge_history, ChargePoint, i);

    // x calc:
    // - how long ago data point is => (now - p->time)
    // - where it fits in our charts x-axis => <> / range_secs
    // - flip so age 0 (now) lands on the right edge, older points to the left
    double x = layout->plot_left + layout->plot_width * (1.0 - (current_time - p->time) / layout->range_secs);  // right edge = now
                                                                
    // y calc:
    // - similar to above x example
    double y = layout->plot_top + layout->plot_height * (1.0 - p->pct / 100.0);                // top = 100 %
 
    //create the line
    cairo_line_to(cr, x, y);  // first line_to on an empty path acts as move_to
  }

  // UPower only logs changes so it may not have a recent charge point,
  // draw the last value out to "now"/end of chart
  double last_x, last_y;
  cairo_get_current_point(cr, &last_x, &last_y);
  cairo_line_to(cr, layout->w, last_y);
}

// draws all the points from charge_history
static void draw_chart(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data) {
  if (charge_history->len < 2) {
    return;
  }

  double current_time = g_get_real_time() / (double)G_USEC_PER_SEC;

  // Grab the chart fg color from the .battery-chart css 
  // to use for cairo's line colors
  GdkRGBA fg;
  gtk_widget_get_color(GTK_WIDGET(area), &fg);

  // create the label text object as "100" (widest label) so we can
  // measure the widest y label to size the left label column
  PangoLayout *label = gtk_widget_create_pango_layout(GTK_WIDGET(area), "100");
  int max_label_width, label_height;
  pango_layout_get_pixel_size(label, &max_label_width, &label_height);

  // plot area: labels on the left, half a label of room top and bottom
  ChartLayout layout;
  layout.w            = w;
  layout.label_height = label_height;
  layout.label_gap    = 6;                                   // space between a label's right edge and the plot
  layout.plot_left    = max_label_width + layout.label_gap;  // x where the plot starts (gridlines + charge line)
  layout.plot_top     = label_height / 2.0;                  // y where the plot starts: room for the top half of the "100" label
  layout.plot_width   = w - layout.plot_left;                // width of plot itself - from plot_left to right edge of widget
  layout.plot_height  = h - layout.plot_top - layout.label_gap - label_height; // height of plot itself
  layout.range_secs   = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(area), "range_secs"));  // set by the range toggle
  int chart_y_step = 20;                                     // y axis interval

  // y grid + labels at each chart_y_step - 0 / 20 / ... / 100 %
  draw_y_grid(cr, &fg, label, chart_y_step, &layout);

  // x grid + time labels
  draw_x_grid(cr, &fg, label, current_time, &layout);

  g_object_unref(label);

  // keep the line out of the label column (old points have x < plot_left)
  // tell cairo only draw what we calculated for the plots start and end
  cairo_rectangle(cr, layout.plot_left, 0, layout.plot_width, h);
  cairo_clip(cr);

  // draw the lines
  draw_chart_line(cr, current_time, &layout);

  // set color and line width
  gdk_cairo_set_source_rgba(cr, &fg);
  cairo_set_line_width(cr, 1.5);

  // tell cairo to actually draw chart
  cairo_stroke(cr);

  // draw state change markers
  draw_state_markers(cr, &fg, current_time, &layout);
}

//query and update battery labels
gboolean update_battery(gpointer user_data) {
  BatteryWidget *w = user_data;
  GtkWidget *label = w->label;
  GtkWidget *icon = w->icon;

  int is_charging = get_battery_status();
  int capacity = get_battery_capacity();

  gchar capacity_str[32];
  snprintf(capacity_str, sizeof(capacity_str), "%d", capacity);

  if (is_charging) {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), icon_map_charging[get_icon_map_idx(capacity)]);
  } else {
    gtk_image_set_from_icon_name(GTK_IMAGE(icon), icon_map_battery[get_icon_map_idx(capacity)]);
  }

  gtk_label_set_text(GTK_LABEL(label), capacity_str);

  return G_SOURCE_CONTINUE;
}

// on range button toggle - switch this chart's x axis time range and redraw
static void on_range_toggled(GtkToggleButton *button, gpointer chart) {
  if (!gtk_toggle_button_get_active(button)) {
    return;
  }
  int range_secs = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "range_secs"));
  g_object_set_data(G_OBJECT(chart), "range_secs", GINT_TO_POINTER(range_secs));
  gtk_widget_queue_draw(chart);
}

int setup_battery(GtkWidget *root_box) {
  // box
  int spacing_bb = 2; // Spacing between children
  GtkWidget *box_battery = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing_bb);
  gtk_box_append(GTK_BOX(root_box), box_battery);
  gtk_widget_add_css_class(box_battery, "box-module");

  //icon
  GtkWidget *battery_icon = gtk_image_new_from_icon_name("battery-level-100-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(battery_icon), 14);
  gtk_widget_add_css_class(battery_icon, "battery-icon");
  gtk_box_append(GTK_BOX(box_battery), battery_icon);

  //pct label
  GtkWidget *battery_label = gtk_label_new("0");
  gtk_widget_add_css_class(battery_label, "battery-label");
  gtk_box_append(GTK_BOX(box_battery), battery_label);

  // pct history graph
  GtkWidget *chart = gtk_drawing_area_new();
  gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(chart), 400);
  gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(chart), 160);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(chart), draw_chart, NULL, NULL);
  gtk_widget_add_css_class(chart, "battery-chart");
  if (!charge_history) {
    charge_history = g_array_new(FALSE, FALSE, sizeof(ChargePoint));
  }

  // header row: "36%" + "↓ 17%/h" pill + "2h 09m left" pushed right
  GtkWidget *header_pct = gtk_label_new("");
  gtk_widget_add_css_class(header_pct, "battery-header-pct");
  GtkWidget *header_rate = gtk_label_new("");
  gtk_widget_add_css_class(header_rate, "battery-header-rate");
  gtk_widget_set_valign(header_rate, GTK_ALIGN_CENTER);  // pill hugs its text, not the row height
  GtkWidget *header_time = gtk_label_new("");
  gtk_widget_add_css_class(header_time, "battery-header-time");
  gtk_widget_set_hexpand(header_time, TRUE);             // take the rest of the row...
  gtk_label_set_xalign(GTK_LABEL(header_time), 1.0);     // ...and sit at its right end

  GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_add_css_class(header, "battery-header");
  gtk_box_append(GTK_BOX(header), header_pct);
  gtk_box_append(GTK_BOX(header), header_rate);
  gtk_box_append(GTK_BOX(header), header_time);

  // range toggle [3h|12h|48h] - grouped toggle buttons, only one active at a time
  GtkWidget *range_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class(range_box, "battery-range");
  gtk_widget_set_valign(range_box, GTK_ALIGN_CENTER);
  static const int range_hours[] = { 3, 12, 48 };
  GtkWidget *first_button = NULL;
  for (guint i = 0; i < G_N_ELEMENTS(range_hours); i++) {
    char range_text[8];
    snprintf(range_text, sizeof(range_text), "%dh", range_hours[i]);
    GtkWidget *button = gtk_toggle_button_new_with_label(range_text);
    gtk_widget_set_focusable(button, FALSE);
    // save range in seconds to button g object
    g_object_set_data(G_OBJECT(button), "range_secs", GINT_TO_POINTER(range_hours[i] * 3600));

    // save ptr to first button ... add remaining btns to group
    if (i == 0) {
      first_button = button;
    } else {
      gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(button), GTK_TOGGLE_BUTTON(first_button));
    }
    g_signal_connect(button, "toggled", G_CALLBACK(on_range_toggled), chart);
    gtk_box_append(GTK_BOX(range_box), button);
  }
  gtk_box_append(GTK_BOX(header), range_box);

  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(first_button), TRUE);

  g_object_set_data(G_OBJECT(chart), "header_pct", header_pct);
  g_object_set_data(G_OBJECT(chart), "header_rate", header_rate);
  g_object_set_data(G_OBJECT(chart), "header_time", header_time);

  // popover content: header on top, chart below
  GtkWidget *popover_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_append(GTK_BOX(popover_content), header);
  gtk_box_append(GTK_BOX(popover_content), chart);

  GtkWidget *popover = module_popover_new(box_battery, popover_content);
  g_signal_connect(popover, "show", G_CALLBACK(fetch_history), chart);

  GtkGesture *click_gest = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gest), 0);  // 0 = any button
  g_signal_connect(click_gest, "pressed",  G_CALLBACK(on_module_pressed),  box_battery);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_module_released), box_battery);
  g_signal_connect(click_gest, "released", G_CALLBACK(on_battery_released), popover);
  gtk_widget_add_controller(box_battery, GTK_EVENT_CONTROLLER(click_gest));

  BatteryWidget *bw = g_new(BatteryWidget, 1);
  bw->label = battery_label;
  bw->icon  = battery_icon;

  int timeout_id = g_timeout_add_seconds(1, update_battery, bw);
  update_battery(bw);

  return timeout_id;
}
