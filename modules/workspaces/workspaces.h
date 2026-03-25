#ifndef WORKSPACE_H
#define WORKSPACE_H

#include "gtk/gtk.h"
#include <stddef.h>

#define MAX_EVENT_NAME 64
#define MAX_EVENT_DATA 256

#define NUM_WORKSPACES 9
extern GtkWidget *workspace_buttons[NUM_WORKSPACES];
extern int active_workspace;

#define EV_WORKSPACE "workspace"
#define EV_ACTIVE_WINDOW "activewindow"
#define EV_FOCUSED "focusedmon"
#define EV_CREATE_WORKSPACE "createworkspace"
#define EV_DESTROY_WORKSPACE "destroyworkspace"







typedef struct {
    char event_name[MAX_EVENT_NAME];
    size_t data_count;
    const char *data[MAX_EVENT_DATA];
} Event; //todo make this opaque ptr

void init_workspaces();
void change_workspace(GtkButton* self, gpointer user_data);
void add_workspace(GtkButton* self, gpointer user_data);
gpointer hypr_event_listener(gpointer data);


#endif // WORKSPACE_H
