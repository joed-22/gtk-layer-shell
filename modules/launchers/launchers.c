#include "launchers.h"
#include "../../app.h"
#include "glib-object.h"
#include "glib.h"
#include <gio/gdesktopappinfo.h>

typedef struct {
  const char *desktop_id; //For grabbing icon via gio desktop app info
  const char *fallback_cmd; 
  const char *fallback_icon;
  const char *tooltip;
} Launcher;

// List of launchers i want, can edit where it gets icon from
static const Launcher launchers[] = {
  {"com.mitchellh.ghostty.desktop", "ghostty", "utilities-terminal",  "Terminal"},
  {"firefox.desktop",               "firefox", "web-browser",         "Firefox"},
  {"thunar.desktop",                "thunar",  "system-file-manager", "Files"},
  {"discord.desktop",               "discord", "discord",             "Discord"},
};

static void launch_app(GtkButton *btn, gpointer user_data) {
  (void)user_data;
  GAppInfo *info = G_APP_INFO(g_object_get_data(G_OBJECT(btn), "app-info"));
  if (!info) {
    return;
  }

  // gives the launched app a wayland activation token so focus lands on it
  GdkAppLaunchContext *ctx = gdk_display_get_app_launch_context(app_ctx.gdk_display);

  GError *err = NULL;
  if (!g_app_info_launch(info, NULL, G_APP_LAUNCH_CONTEXT(ctx), &err)) {
    log_msg("Failed to launch %s: %s\n", g_app_info_get_name(info), err->message);
    g_error_free(err);
  } else {
    log_msg("Launched %s\n", g_app_info_get_name(info));
  }

  g_object_unref(ctx);
}

static GAppInfo *lookup_app(const Launcher *l) {
  GDesktopAppInfo *desktop = g_desktop_app_info_new(l->desktop_id);
  if (desktop) {
    return G_APP_INFO(desktop);
  }

  log_msg("No desktop file for %s, falling back to '%s'\n", l->desktop_id, l->fallback_cmd);
  return g_app_info_create_from_commandline(l->fallback_cmd, l->tooltip,
                                            G_APP_INFO_CREATE_NONE, NULL);
}

static GtkWidget *create_launcher_btn(const Launcher *l) {
  GAppInfo *info = lookup_app(l);
  if (!info) {
    return NULL;
  }

  GIcon *icon = g_app_info_get_icon(info);
  GtkWidget *img = icon ? gtk_image_new_from_gicon(icon) : gtk_image_new_from_icon_name(l->fallback_icon);
  gtk_widget_add_css_class(img, "launcher-icon");

  GtkWidget *btn = gtk_button_new();
  gtk_button_set_child(GTK_BUTTON(btn), img);
  gtk_button_set_can_shrink(GTK_BUTTON(btn), TRUE);
  gtk_widget_set_focusable(btn, FALSE);
  gtk_widget_set_tooltip_text(btn, l->tooltip);
  gtk_widget_add_css_class(btn, "launcher-btn");

  g_object_set_data_full(G_OBJECT(btn), "app-info", info, g_object_unref);
  g_signal_connect(btn, "clicked", G_CALLBACK(launch_app), NULL);

  return btn;
}

void setup_launchers(GtkWidget *box) {
  for (size_t i = 0; i < G_N_ELEMENTS(launchers); i++) {
    GtkWidget *btn = create_launcher_btn(&launchers[i]);
    if (btn) {
      gtk_box_append(GTK_BOX(box), btn);
    }
  }
}
