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

## 3. Half-width bar on lid close
- [ ] 3.1 Reproduce with a clean log after section 1; find why the bar splits

## Log
- 2026-09-27 — plan written; wifi crash fixed.
- 2026-09-28 — added section 4: OSD module idea (from the hypr osd.sh work).
- 2026-09-28 — added section 5: system tray for the uwsm-autostarted applets.
