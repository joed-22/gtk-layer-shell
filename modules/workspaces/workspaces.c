#include "workspaces.h"
#include "../../app.h"
#include "gdk/gdk.h"
#include "glib-object.h"
#include "glib.h"
#include <json-glib/json-glib.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <stdio.h>

#define XDG_RUNTIME_DIR_ENV "XDG_RUNTIME_DIR"
#define HYPRLAND_INSTANCE_SIGNATURE_ENV "HYPRLAND_INSTANCE_SIGNATURE"
#define HYPR_REQ_SOCKET_NAME ".socket.sock"
#define HYPR_EV_SOCKET_NAME ".socket2.sock"

int active_workspace = 1; //Can probably init safer than assuming 1...

static int hypr_connect(char* socket_name) {
  int hypr_sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (hypr_sock < 0) {
    perror("socket error");
    return -1;
  }

  char* xdg = getenv(XDG_RUNTIME_DIR_ENV);
  char* his = getenv(HYPRLAND_INSTANCE_SIGNATURE_ENV);
  if (!xdg || !his) {
    fprintf(stderr, "Missing required environment variables\n");
    close(hypr_sock);
    return -1;
  }

  char hypr_socket_path[256]; 
  snprintf(hypr_socket_path, sizeof(hypr_socket_path), "%s/hypr/%s/%s", xdg, his, socket_name);

  log_msg("Connecting to %s\n", hypr_socket_path);

  struct sockaddr_un server_addr;
  memset(&server_addr, 0, sizeof(struct sockaddr_un));
  server_addr.sun_family = AF_UNIX;
  strncpy(server_addr.sun_path, hypr_socket_path, sizeof(server_addr.sun_path) - 1);

  if (connect(hypr_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
    perror("connect");
    close(hypr_sock);
    return -1;
  }

  return hypr_sock;
}

static int hypr_send_cmd(char* cmd, char* resp_buf, int resp_length) {
  int hypr_sock = hypr_connect(HYPR_REQ_SOCKET_NAME);
  if (hypr_sock == -1) {
    return -1;
  }

  log_msg("sending to hypr: %s\n", cmd);
  write(hypr_sock, cmd, strlen(cmd));

  int n = read(hypr_sock, resp_buf, resp_length - 1);
  if (n > 0) {
    resp_buf[n] = '\0';
    log_msg("resp_buff: %s\n", resp_buf);
  }

  close(hypr_sock);

  return 0;
} 

// sends a "j/..." cmd and returns the parsed reply (NULL on failure)
// caller must json_node_unref
static JsonNode *hypr_get_json(char *cmd) {
  int hypr_sock = hypr_connect(HYPR_REQ_SOCKET_NAME);
  if (hypr_sock == -1) {
    return NULL;
  }
  write(hypr_sock, cmd, strlen(cmd));

  // read until hyprland closes the socket
  GString *resp = g_string_new(NULL);
  char buf[4096];
  int n;
  while ((n = read(hypr_sock, buf, sizeof(buf))) > 0) {
    g_string_append_len(resp, buf, n);
  }
  close(hypr_sock);

  JsonNode *root = json_from_string(resp->str, NULL);
  if (!root) {
    log_msg("Bad JSON from hypr for %s: %s\n", cmd, resp->str);
  }
  g_string_free(resp, TRUE);
  return root;
}

void change_workspace(GtkButton* self, gpointer user_data) {
  int ws_num = GPOINTER_TO_INT(user_data);
  log_msg("Workspace %d clicked\n", ws_num);

  if (ws_num == 0) {
    ws_num = 10;
  }

  char cmd[256];
  snprintf(cmd, sizeof(cmd), "dispatch hl.dsp.focus({ workspace = %d })", ws_num);
  char response[4096];
  int ret  = hypr_send_cmd(cmd, response, sizeof(response));
}

void add_workspace(GtkButton* self, gpointer user_data) {
  int hypr_sock = hypr_connect(HYPR_REQ_SOCKET_NAME);
  if (hypr_sock == -1) {
    return;
  }

  char cmd[256];
  snprintf(cmd, sizeof(cmd), "workspaces");
  write(hypr_sock, cmd, strlen(cmd));

  char response[4096];
  int n = read(hypr_sock, response, sizeof(response) - 1);
  if (n > 0) {
    response[n] = '\0';
    log_msg("Response: %s\n", response);
  }

  close(hypr_sock); 

  int new_ws = -1;
  // Loop through workspace nums, find lowest number that does not already exists
  for (int i = 1; i < NUM_WORKSPACES; i++) {
    char search[16];
    snprintf(search, sizeof(search), "workspace ID %d", i); // This may work weird with workpace ID 1 and workspace ID 10... but 1 should always exists anyway...
    if (!strstr(response, search)) {
      log_msg("found empty workspace: %d", i);
      new_ws = i;
      break;
    }
  }

  hypr_sock = hypr_connect(HYPR_REQ_SOCKET_NAME);
  if (hypr_sock == -1) {
    return;
  }

  //Once we find workspace, switch to it
  snprintf(cmd, sizeof(cmd), "dispatch hl.dsp.focus({ workspace = %d })", new_ws);
  log_msg("sending cmd %s", cmd);
  write(hypr_sock, cmd, strlen(cmd));

  log_msg("waiting on resp cmd %s", cmd);
  n = read(hypr_sock, response, sizeof(response) - 1);
  if (n > 0) {
    response[n] = '\0';
    log_msg("Response: %s\n", response);
  } else {
    log_msg("empty");
  }

}

static gboolean ui_destroy_monitor(gpointer data) {
  Monitor *mon = (Monitor *)data;
  g_source_remove(mon->battery_timeout_id);
  g_source_remove(mon->clock_timeout_id);
  g_source_remove(mon->sound_timeout_id);
  g_source_remove(mon->bt_timeout_id);
  gtk_window_destroy(GTK_WINDOW(mon->window));
  memset(mon, 0, sizeof(Monitor));
  return G_SOURCE_REMOVE;
}

static gboolean ui_add_monitor(gpointer data) {
  GdkMonitor *mon = (GdkMonitor *)data;

  setup_window(mon);
  init_workspaces();   //TODO this should probably go in setup_window
  
  g_object_unref(mon);

  return G_SOURCE_REMOVE;
}

static gboolean ui_hide_workspace(gpointer user_data) {
  int ws_num = GPOINTER_TO_INT(user_data);

  hide_workspace_on_all_monitors(ws_num);

  return G_SOURCE_REMOVE;
}

static gboolean ui_show_workspace(gpointer user_data) {
  int ws_num = GPOINTER_TO_INT(user_data);

  show_workspace_on_all_monitors(ws_num);

  return G_SOURCE_REMOVE;
}

static gboolean ui_update_active_workspace(gpointer user_data) {
  int ws_num = GPOINTER_TO_INT(user_data);

  if (ws_num == active_workspace){
    return G_SOURCE_REMOVE;
  }

  log_msg("Updating workspace as inactive --- --- %d\n", active_workspace);
  set_inactive_workspace_on_all_monitors(active_workspace);

  active_workspace = ws_num;

  log_msg("Updating workspace as active --- --- %d\n", ws_num);
  set_active_workspace_on_all_monitors(active_workspace);

  return G_SOURCE_REMOVE;
}

// workspacev WORKSPACENAME
static int handle_workspace_change(Event ev) {
  if (ev.data_count < 1) {
    return -1;
  }
  int ws_num = atoi(ev.data[0]);
  g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_update_active_workspace, GINT_TO_POINTER(ws_num), NULL);
  
  return 0;
}

// focusedmon MONNAME,WORKSPACENAME
static int handle_focus_change(Event ev) {
  if (ev.data_count < 2) {
    return -1;
  }
  int ws_num = atoi(ev.data[1]);
  g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_update_active_workspace, GINT_TO_POINTER(ws_num), NULL);
  
  return 0;
}

// createworkspace WORKSPACENAME
static int handle_create_ws(Event ev) {
  if (ev.data_count < 1) {
    return -1;
  }
  int ws_num = atoi(ev.data[0]);
  g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_show_workspace, GINT_TO_POINTER(ws_num), NULL);

  return 0;
}


// destroyworkspace WORKSPACENAME
static int handle_destroy_ws(Event ev) {
  if (ev.data_count < 1) {
    return -1;
  }
  int ws_num = atoi(ev.data[0]);
  g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_hide_workspace, GINT_TO_POINTER(ws_num), NULL);

  return 0;
}

// monitoraddedv2 MONITORID,MONITORNAME,MONITORDESCRIPTIO
static int handle_add_mon(Event ev) {
  if (ev.data_count < 2) {
    return -1;
  }


  // TODO JUST HANDLE THIS FOMR ACTUAL GDK MSG
  g_usleep(500000); // 500ms

  const char* mon_name = ev.data[1];

  if (strcmp(mon_name, "FALLBACK") == 0) { 
    log_msg("FALLBACK detected ... skipping!");
    return -1;
  }

  log_msg("Adding monitor: %s\n", mon_name);
  GdkMonitor* mon = find_monitor_by_con(mon_name);
  if (mon == NULL) {
    log_msg("Unable to find mon %s", mon_name);
    return -1;
  }

  g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_add_monitor, mon, NULL);

  return 0;
}

// monitorremovedv2 MONITORID,MONITORNAME,MONITORDESCRIPTION
static int handle_destroy_mon(Event ev) {
  if (ev.data_count < 3) {
    return -1;
  }
  const char* mon_name = ev.data[1];

  // Find the monitor in my app_monitors array
  for (int i = 0; i < MAX_WINDOWS; i++) {
    log_msg("Checking mon %s with %s\n", mon_name, app_monitors[i].connector_name);
    if (app_monitors[i].active && strcmp(mon_name, app_monitors[i].connector_name) == 0) {
      log_msg("Destroying window for monitor %s!\n", mon_name);
      g_idle_add_full(G_PRIORITY_HIGH_IDLE, ui_destroy_monitor, &app_monitors[i], NULL);
      break;
    }
  }

  log_msg("done\n");

  return 0;
}

static Event event_msg_parse(char* event_msg) {
  int data_count = 0;
  char* event_name;
  Event event = {0};

  /* hyprland event msgs look like:
     EVENT>>DATA\n 
     data is a comma separated list
  */
  char *sep = strstr(event_msg, ">>");
  if (sep == NULL) return event;

  //seems super hacky ??
  size_t name_len = sep - event_msg;
  snprintf(event.event_name, MAX_EVENT_NAME, "%.*s", (int)name_len, event_msg);

  char *data = sep + 2; // skip ">>"

  char *token = strtok(data, ",");

  while (token != NULL && data_count < MAX_EVENT_DATA) {
    event.data[data_count++] = token;
    token = strtok(NULL, ",");
  }

  event.data_count = data_count;

  return event;
} 

static int handle_event(Event ev) {
  log_msg("------------------------o\n");
  log_msg("--- Event Name:  %s\n", ev.event_name);
  log_msg("--- Data:\n");
  for (int i =0; i < ev.data_count; i++) {
    log_msg("%s\n", ev.data[i]);
  }
  log_msg("----------------------------------------------------------\n");

  if (strcmp(ev.event_name, EV_WORKSPACE) == 0) {
    handle_workspace_change(ev);
  } else if (strcmp(ev.event_name, EV_FOCUSED) == 0) {
    handle_focus_change(ev);
  } else if (strcmp(ev.event_name, EV_CREATE_WORKSPACE) == 0) {
    handle_create_ws(ev);
  } else if (strcmp(ev.event_name, EV_DESTROY_WORKSPACE) == 0) {
    handle_destroy_ws(ev);
  } else if (strcmp(ev.event_name, EV_MON_ADDED) == 0) {
    handle_add_mon(ev);
  } else if (strcmp(ev.event_name, EV_MON_REMOVED) == 0) {
    handle_destroy_mon(ev);
  }

  return -1;
}

gpointer hypr_event_listener(gpointer data) {
  int hypr_sock = hypr_connect(HYPR_EV_SOCKET_NAME);
  if (hypr_sock == -1) {
    log_msg("Failed to connect to hyprland event socket\n");
    return NULL;
  }

  bool listen = true;

  char event_msg_full[MAX_EVENT_LINE];
  size_t ev_msg_idx = 0;

  while (listen) {
    char msg[4096];
    int n = read(hypr_sock, msg, sizeof(msg) - 1);
    if (n > 0) {
      msg[n] = '\0';
      log_msg("----------------------------------------------------------\n");
      log_msg("--\nMessage from hypr:\n%s\n--\n", msg);

      //String copy line by line to get each event message then parse into Event type
      for(int i = 0; i < n; i++) {
        if (msg[i] == '\n') { //End of ev - parse then handle
          event_msg_full[ev_msg_idx] = '\0';
          Event ev = event_msg_parse(event_msg_full);
          int ret = handle_event(ev);

          ev_msg_idx = 0;
          continue;
        }

        // Populate event_msg_full from msg
        if (ev_msg_idx < sizeof(event_msg_full) - 1) {
          event_msg_full[ev_msg_idx++] = msg[i];
        }
      }
    } else {
      ev_msg_idx = 0; // stream restarts, drop whatever was half-read
      log_msg("Socket connection closed or error (returned: %d). Attempting to reconnect ...\n", n);
      close(hypr_sock);
      g_usleep(1000000); // 1 sec
      hypr_sock = hypr_connect(HYPR_EV_SOCKET_NAME);
      if (hypr_sock == -1) {
        log_msg("Failed to reconnect to hyprland event socket\n");
        listen = false;
      }
    }
  }
  return NULL;
}

void init_workspaces() {
  // show a button for each workspace that already exists
  JsonNode *root = hypr_get_json("j/workspaces");
  if (root && JSON_NODE_HOLDS_ARRAY(root)) {
    JsonArray *list = json_node_get_array(root);
    for (guint i = 0; i < json_array_get_length(list); i++) {
      JsonObject *ws = json_array_get_object_element(list, i);
      int id = json_object_get_int_member_with_default(ws, "id", -1);
      // special/named workspaces have negative ids
      if (id >= 1 && id <= 10) {
        show_workspace_on_all_monitors(id);
      }
    }
  }
  g_clear_pointer(&root, json_node_unref);

  // highlight the active one
  root = hypr_get_json("j/activeworkspace");
  if (root && JSON_NODE_HOLDS_OBJECT(root)) {
    int id = json_object_get_int_member_with_default(json_node_get_object(root), "id", -1);
    if (id >= 1 && id <= 10) {
      active_workspace = id;
      set_active_workspace_on_all_monitors(id);
    }
  }
  g_clear_pointer(&root, json_node_unref);
}

void show_workspace_on_all_monitors(int ws_num) {
  if (ws_num == 10) {
    ws_num = 0;
  } 

  if (ws_num >= NUM_WORKSPACES) {
    log_msg("Too big!\n");
    return;
  }
  for (int m = 0; m < MAX_WINDOWS; m++) {
    if (app_monitors[m].active) {
      gtk_widget_set_visible(app_monitors[m].workspace_buttons[ws_num], TRUE);
    }
  }
}

void hide_workspace_on_all_monitors(int ws_num) {
  if (ws_num == 10) {
    ws_num = 0;
  }
  if (ws_num >= NUM_WORKSPACES) {
    log_msg("Too big!\n");
    return;
  }
  for (int m = 0; m < MAX_WINDOWS; m++) {
    if (app_monitors[m].active) {
      log_msg("App monitor %s\n", app_monitors[m].desc);
      gtk_widget_set_visible(app_monitors[m].workspace_buttons[ws_num], FALSE);
    }
  }
}

void set_active_workspace_on_all_monitors(int ws_num) {
  if (ws_num == 10) {
    ws_num = 0;
  }
  if (ws_num >= NUM_WORKSPACES) {
    log_msg("Too big!\n");
    return;
  }
  for (int m = 0; m < MAX_WINDOWS; m++) {
    if (app_monitors[m].active) {
      gtk_widget_add_css_class(app_monitors[m].workspace_buttons[ws_num], "text-button");
      gtk_widget_add_css_class(app_monitors[m].workspace_buttons[ws_num], "workspace-active");
      gtk_widget_add_css_class(app_monitors[m].workspace_buttons[ws_num], "keyboard-activating");
    }
  }
}

void set_inactive_workspace_on_all_monitors(int ws_num) {
  if (ws_num == 10) {
    ws_num = 0;
  }
  if (ws_num >= NUM_WORKSPACES) {
    log_msg("Too big!\n");
    return;
  }
  for (int m = 0; m < MAX_WINDOWS; m++) {
    if (app_monitors[m].active) {
      gtk_widget_remove_css_class(app_monitors[m].workspace_buttons[ws_num], "text-button");
      gtk_widget_remove_css_class(app_monitors[m].workspace_buttons[ws_num], "workspace-active");
      gtk_widget_remove_css_class(app_monitors[m].workspace_buttons[ws_num], "keyboard-activating");
    }
  }
}

GtkWidget *create_workspace_btn(int workspace_num) {
    char label[4];
    snprintf(label, sizeof(label), "%d", workspace_num);
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_button_set_can_shrink(GTK_BUTTON(btn), TRUE);
    gtk_widget_set_focusable(btn, FALSE);
    gtk_widget_set_visible(btn, FALSE);
    gtk_widget_add_css_class(btn, "workspace-btn");
    g_signal_connect(btn, "clicked", G_CALLBACK(change_workspace), GINT_TO_POINTER(workspace_num));
    return btn;
}

gboolean workspace_scroll(GtkEventControllerScroll *controller, gdouble dx, gdouble dy, gpointer data) {
  if (dy > 0) {
    change_workspace(NULL, GINT_TO_POINTER(active_workspace + 1));
  } else if (dy < 0) {
    change_workspace(NULL, GINT_TO_POINTER(active_workspace - 1));
  }
  return GDK_EVENT_PROPAGATE;
}
