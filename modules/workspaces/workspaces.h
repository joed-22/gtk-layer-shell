#ifndef WORKSPACE_H
#define WORKSPACE_H

#include "gtk/gtk.h"
#include <stddef.h>

#define MAX_EVENT_NAME 64
#define MAX_EVENT_DATA 256
#define MAX_EVENT_LINE 1024

extern int active_workspace;

#define EV_WORKSPACE "workspace"
#define EV_ACTIVE_WINDOW "activewindow"
#define EV_FOCUSED "focusedmon"
#define EV_CREATE_WORKSPACE "createworkspace"
#define EV_DESTROY_WORKSPACE "destroyworkspace"
#define EV_MON_REMOVED "monitorremovedv2"
#define EV_MON_ADDED "monitoraddedv2"


typedef struct {
    char event_name[MAX_EVENT_NAME];
    size_t data_count;
    const char *data[MAX_EVENT_DATA];
} Event; //todo make this opaque ptr


GtkWidget *create_workspace_btn(int i);
void init_workspaces();
void change_workspace(GtkButton* self, gpointer user_data);
void add_workspace(GtkButton* self, gpointer user_data);
gpointer hypr_event_listener(gpointer data);

gboolean workspace_scroll(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer data);

void show_workspace_on_all_monitors(int ws_num);
void hide_workspace_on_all_monitors(int ws_num);
void set_active_workspace_on_all_monitors(int ws_num);
void set_inactive_workspace_on_all_monitors(int ws_num);

#endif // WORKSPACE_H
