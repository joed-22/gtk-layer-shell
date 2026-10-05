# top-bar — plan

Started 2026-09-27. Same rules as ~/.config/hypr/PLAN.md: one step per sitting, own commit each.
Build/install: `make && sudo cp top-bar /usr/local/bin/ && systemctl --user restart top-bar`
Crash check: `coredumpctl list top-bar --since -15min`

## Done
- [x] wifi use-after-free (SIGSEGV in on_ap_strength_changed after lid close/open):
      handlers now `g_signal_connect_object` (auto-disconnect on icon destroy),
      watched AP stored per icon instead of `static`.

## 1. One source, many views
Today `build_bar()` runs per monitor and every `setup_*()` starts its own timer/connection.
With 2 bars:

| Module    | Per bar                          | With 2 bars                         |
|-----------|----------------------------------|-------------------------------------|
| sound     | 250 ms timer spawning `wpctl`    | 8 wpctl/s — heaviest                |
| bluetooth | 3 s timer spawning `bluetoothctl`| 2 per 3 s                           |
| battery   | 1 s timer reading /sys           | cheap                               |
| clock     | 1 s timer                        | cheap                               |
| wifi      | own NMClient + handlers          | 2 clients; old ones leak on replug  |
| workspaces| one shared event thread          | already right                       |

Pattern per module: one app-wide source + `GPtrArray` of its widgets (one per bar);
`g_object_weak_ref(widget, forget, …)` drops a widget when its bar is destroyed;
first `setup_*()` starts the timer; update reads once, paints all widgets.
See the sketch in the 2026-09-27 chat, or: static `labels` array, `update()` loops it.

- [ ] 1.1 clock (simplest — learn the pattern here)
- [ ] 1.2 battery
- [ ] 1.3 sound (later: event-driven via `pactl subscribe` instead of 250 ms polling)
- [ ] 1.4 bluetooth
- [ ] 1.5 wifi — one NMClient; removes `static wifi_dev` and the per-bar client leak
- [ ] 1.6 drop per-monitor `*_timeout_id` from `Monitor` (app.h) and the
      `g_source_remove` calls in `ui_destroy_monitor` (workspaces.c)

## 2. Workspaces per monitor
Hyprland layout (see ~/.config/hypr/hyprland/monitors.lua): 1–9 on the external,
10–15 on the laptop; laptop-only → everything on the laptop.
- [ ] 2.1 "Too big!" — `NUM_WORKSPACES` is 10, so workspaces 10–15 overflow the button array
- [ ] 2.2 Each bar shows only its own monitor's workspaces

## 4. OSD module (future) — replaces mako's OSD bar
Wanted look: `<symbol> [thin bar]`, symbol OUTSIDE the bar, under the top-bar, animated fill
(CSS transition on width), maybe more animated popups later. mako can't do this (its fill covers
the whole box). Today: ~/.config/hypr/scripts/osd.sh → notify-send → mako [category=osd];
osd.sh already sends Nerd Font symbols as the summary. Needs its own layer surface; if it should
show while locked, a Hyprland layer rule `above_lock` for its namespace (then hypr's lock.sh +
mako [mode=locked] can go). Build after section 1 (one-source-many-views).

## 5. System tray (future)
Since the switch to uwsm (2026-09-28), XDG autostart runs the tray applets from /etc/xdg/autostart:
blueman-applet, nm-applet, print-applet (running) and pasystray (fails). top-bar has no tray, so
they run invisibly. Wanted: show them in top-bar. Means implementing a StatusNotifierItem host
(org.kde.StatusNotifierWatcher over D-Bus; menus via com.canonical.dbusmenu). Until then they're
kept running on purpose (`systemctl --user list-units 'app-*@autostart*'`); to silence one:
`systemctl --user mask app-<name>@autostart.service`.
Decided 2026-10-04: own popovers instead (section 6), no tray. Keep the applets running anyway:
nm-applet is NetworkManager's password agent (6.5 relies on it), blueman-applet the pairing agent.

## 6. Tray popovers
Left click a module → small popover under it; right click → today's app (pavucontrol,
blueman-manager, wifitui, gnome-power-statistics). Look: same as the clock popover (dark, thin
accent border). Closes on click outside / Esc; opening one closes the other (GtkPopover autohide).
No new libraries: pactl (JSON), D-Bus via GDBus (BlueZ, UPower), libnm, cairo (comes with GTK4).
Start each popover as "refresh when opened"; live updates later (fits with section 1).

- [ ] 6.0 Groundwork
      - click routing: the module gesture listens to every button (`gtk_gesture_single_set_button(g, 0)`),
        handler checks `gtk_gesture_single_get_current_button()`: 1 → popover, 3 → app.
        Shared helper in app.h next to `on_module_pressed`.
      - popover helper: `GtkPopover` parented to the module box (`gtk_widget_set_parent`), no arrow,
        css class `tray-popover` (reuse the `.clock-popover` rules). Unparent it when the box is
        destroyed or GTK warns. Layer keyboard mode is already ON_DEMAND, so Esc works.
- [ ] 6.1 Battery — charge chart, last 48 h (read-only, easiest: learn popover + drawing here)
      - data: UPower `org.freedesktop.UPower.Device.GetHistory("charge", 172800, 0)` on
        `/org/freedesktop/UPower/devices/battery_BAT0` → `a(udu)` = (unix time, %, state);
        state 1 = charging, 2 = discharging. Tested 2026-10-04: returns data.
      - draw: `GtkDrawingArea` + cairo, ~320×120. Line of %, x = time, y = 0–100,
        shade charging stretches in accent. Maybe a 24 h / 48 h toggle.
- [ ] 6.2 Sound — popover with two tabs (`GtkStack` + `GtkStackSwitcher`); Devices tab first
      - list: `pactl -f json list sinks` (async `GSubprocess`, like bluetooth's `bluetoothctl`)
        → per output: radio for default + `description` + `GtkScale` for volume.
      - set: `pactl set-sink-volume <name> <n>%`, `pactl set-default-sink <name>`;
        current default from `pactl get-default-sink`.
- [ ] 6.3 Sound — Applications tab
      - list: `pactl -f json list sink-inputs` → `properties["application.name"]` + volume slider.
      - set: `pactl set-sink-input-volume <index> <n>%`. Empty state: "Nothing playing".
- [ ] 6.4 Bluetooth — paired devices + connect, "add" = scan
      - list: BlueZ on the system bus, `org.freedesktop.DBus.ObjectManager.GetManagedObjects`
        on `org.bluez` → objects with `org.bluez.Device1`, `Paired = true`: `Alias`, `Connected`.
      - row button: `Device1.Connect()` / `Disconnect()` (async; show "connecting…").
      - add button: `org.bluez.Adapter1.StartDiscovery()` on `/org/bluez/hci0`; new devices
        arrive via `InterfacesAdded`. `StopDiscovery()` when the popover closes.
      - pairing a new device: blueman-applet is the agent, so `Device1.Pair()` may just work — try it.
      - later: replace the 3 s `bluetoothctl` poll with `PropertiesChanged` signals.
- [ ] 6.5 Wi-Fi — networks + scan
      - list: libnm, `nm_device_wifi_get_access_points()` → one row per SSID (strongest AP),
        strength icon, lock if secured, mark the active one; "known" = has a saved connection
        (`nm_client_get_connections()` matched by SSID).
      - click known → `nm_client_activate_connection_async()`;
        click new → `nm_client_add_and_activate_connection_async()` with no connection —
        NetworkManager asks nm-applet for the password (its dialog), so no password UI here.
      - scan button: `nm_device_wifi_request_scan_async()`; list follows
        `access-point-added` / `access-point-removed`.

## 3. Half-width bar on lid close
- [ ] 3.1 Reproduce with a clean log after section 1; find why the bar splits

## Log
- 2026-09-27 — plan written; wifi crash fixed.
- 2026-09-28 — added section 4: OSD module idea (from the hypr osd.sh work).
- 2026-09-28 — added section 5: system tray for the uwsm-autostarted applets.
- 2026-10-04 — restyle: "segmented" theme (style.css → themes/segmented.css, original kept in
  themes/), separators drawn in CSS instead of widgets, 14 px icons, power is a box-module.
  Added section 6: own tray popovers instead of a StatusNotifier tray.
