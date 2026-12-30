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
      (also lift the `id <= 10` checks in `init_workspaces()`)
- [ ] 2.2 Each bar shows only its own monitor's workspaces
      (`j/workspaces` has a `monitor` field, e.g. "eDP-1" → match `Monitor.connector_name`)
- [x] 2.3 `init_workspaces()` reads JSON via `hypr_get_json()` (2026-12-22): Hyprland 0.57 changed
      the text reply "workspace ID 1" → "workspace 1", so no buttons showed after a bar restart.
- [ ] 2.4 `add_workspace()`: same switch, before re-enabling its button (main.c). Collect used ids
      from `hypr_get_json("j/workspaces")`, pick the lowest free one, then focus it with
      `change_workspace(NULL, GINT_TO_POINTER(id))` instead of its own connect/write/read
      (which never closes the second socket). Do nothing if none is free (today it sends -1).
      - rule: questions → `hypr_get_json("j/...")`; actions (`dispatch`) stay on
        `hypr_send_cmd()`; the event socket is plain `EVENT>>DATA` text, no JSON there.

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

- [x] 6.0 Groundwork (done 2026-10-05, battery first)
      - click routing: the module gesture listens to every button (`gtk_gesture_single_set_button(g, 0)`),
        "released" handler checks `gtk_gesture_single_get_current_button()`: 1 → popover, 3 → app.
      - popover helper: `module_popover_new(box, child)` in app.h — `GtkPopover` parented to the
        module box, no arrow, css class `tray-popover` (shares the `.clock-popover` rules).
        No manual unparent: GtkBox's dispose unparents (and frees) it before "destroy" fires,
        so a "destroy" → `gtk_widget_unparent` handler would be a use-after-free (tested).
        Esc does NOT close it: keyboard mode is NONE since 23de966 (click outside still does).
      - later (once there are more popovers): hang popovers from the bar's bottom edge, not the
        module box — `gtk_popover_set_pointing_to()` with the box rect stretched down to the bar
        bottom (`gtk_widget_compute_point(bar, box, …)`), computed on click. Code is in the
        2026-10-12 chat. Optional CSS: `border-top: none; border-radius: 0 0 8px 8px`.
File pattern for every popover (decided 2026-12-23, sound is the example): `foo.c` keeps the bar part,
`foo_popover.c/.h` has the popover with one public function `foo_popover_new(GtkWidget *parent)`, everything
else `static`. Small ones (clock, 46 lines) stay in one file.

- [ ] 6.1 Battery — charge chart (read-only, easiest: learn popover + cairo here)
      Look:
      ```
      74%  −9%/h · 7h 50m left   [3h|12h|48h]    ← GtkLabels + toggle buttons (plain CSS)
      100 ┤╲__                                   ← GtkDrawingArea ~320×120, cairo
       50 ┤   ╲___   ╱‾‾╲___
        0 ┤       ╲_╱        ╲
           14:00   15:00   16:00   17:00
      ```
      - data: UPower `org.freedesktop.UPower.Device.GetHistory("charge", 172800, 1000)` on
        `/org/freedesktop/UPower/devices/battery_BAT0` → `a(udu)` = (unix time, %, state),
        NEWEST FIRST. 3rd arg = max points; 0 returns nothing. State: 1 charging,
        2 discharging, 4 full, 0 unknown. Every "unknown" entry in the history file is a bogus
        0.000 (5 of ~750, e.g. 2026-10-11 23:29:49) → skip state 0 or the line spikes to 0. Checked 2026-10-12.
        Fetch on popover "show"; always fetch 48 h, the range toggle only redraws.
      - styling: cairo isn't CSS, so pull from the widget: `gtk_widget_get_color()` = CSS `color`,
        everything derived from it by alpha (line 1.0, grid 0.15, charging shade 0.12);
        text via `gtk_widget_create_pango_layout()` gets the CSS font.
        `.battery-chart { color: @accent; font-size: 0.75em; }`
      - steps (each visible on its own):
        - [x] a. fetch + bare line (2026-10-10; history is a static GArray shared by every bar)
        - [x] b. y grid + labels (2026-10-10; step 25)
        - [x] c. x time ticks (2026-10-12; "nice" step list, ≤ 6 ticks, aligned to local time, `%-I:%M`)
        - [x] d. header (2026-10-12; % + rate pill colored by state + time left right-aligned): %/h over the last hour (same state only, ≥ 10 min of data); time left computed
              from that rate (not UPower TimeToEmpty: jumpy, and would disagree with the shown rate)
        - [x] e. range toggle (2026-10-20; 3 GtkToggleButtons grouped, default 3 h). Range is per
              chart (`ChartLayout.range_secs`, read from the chart's "range_secs" object data),
              not a global, so two bars don't share it. Midnight x ticks show the day ("Mon")
              so 48 h doesn't read "12:00 12:00 12:00".
        - [x] f. state-change markers (dots in 2026-12-14, `draw_state_markers()`; label, color by
              new state and hover deferred). Goal changed 2026-10-20: was free hover over every point.
              Mark only the points where the state changes (plugged in / unplugged / full):
              while walking charge_history in draw_chart_line, compare each point's state to the
              previous one → small `cairo_arc` dot there (maybe a short "4:37 · 62%" label, or
              colored by the new state). Optional later: hover snaps only to these markers
              (`GtkEventControllerMotion`, nearest marker within a few px).
        - [ ] g. (parked 2026-12-14, moved on to sound) rate accuracy TODOs (works as-is; rate is a ±1–2 %/h trend, not exact):
              - "to full" uses 100, but the ThinkPad stops at 90 (charge_control_end_threshold,
                start 85 — ~/Notes/battery.md). Read the threshold, show "to 90%".
              - round time left to what the data supports ("~2h", "2h 15m"), not "2h 04m".
              - known limits, leave alone: 1 % UPower steps (±1 %/h over 1 h, ±6 %/h at the
                10 min minimum), 1 h average lags load changes, fuel gauge non-linear near 0.
        - [ ] h. charger info (added 2026-12-22): a line in the popover, only while plugged in, e.g.
              `38 W into battery · charger 20 V × 3.25 A (65 W)`. Read /sys on popover "show".
              - live watts: `/sys/class/power_supply/BAT0/power_now` (µW → / 1e6). This is only what
                goes into the battery, not what the laptop itself uses. On battery it's the drain.
              - charger: `/sys/class/power_supply/ucsi-source-psy-USBC000:00N/` with `online` = 1
                (one dir per USB-C port, so check both 001 and 002): `voltage_now` (µV) and
                `current_now` (µA), both / 1e6. V × A = watts.
              - that's the USB-PD deal (the limit agreed with the charger), not a live measurement;
                there's no live reading of total watts from the wall/charger.
              - don't use BAT0 `voltage_now` for this: that's the battery's own voltage (~11.8 V).
              - `online` = 1 only means something is plugged in, not that it charges. Weak non-PD charger
                (2026-12-22): online 1, 5 V, `current_now` 0, `AC/online` 0, BAT0 still Discharging.
                So `current_now` = 0 → no V × A; show "weak charger, not charging" if Discharging.
              - seen 2026-12-22: 20 V × 3.25 A = 65 W deal, 38 W into the battery at 19 %.
        - [x] i. split into `battery_popover.c/.h` (added 2026-12-23), same pattern as sound. No behavior change.
              - moves: chart, UPower history, header, range toggle. `setup_battery` keeps icon + label.
              - both files need `get_battery_capacity()` / `get_battery_status()`: keep them in battery.c,
                drop `static`, declare them in battery.h.
              - break the popover part of `setup_battery` into builders: `chart_new`, `header_new`,
                `range_toggle_new`.
- [ ] 6.2 Sound — Devices tab (wants written 2026-12-14)
      Left click → popover, right click → pavucontrol (same routing as battery).
      Data: `pactl -f json …` via async `GSubprocess`, parsed with json-glib (new pkg-config
      entry `json-glib-1.0`; already installed, GTK pulls it in). Refresh on popover "show".
      Look:
      ```
      Output
      (•) Ryzen HD Audio Speaker   [🔊] ━━━━━━━●━━━ 65
      ( ) USB Headset              [🔇] ━━━●━━━━━━━ 30
      Input
      (•) Ryzen HD Audio Mic       [🎤] ━━━━━●━━━━━ 50
      ```
      - [x] a. click routing + popover with an "Output" heading (no data yet)
      - [x] b. list outputs: `pactl -f json list sinks` → one label per sink (`description`)
      - [x] c. one-click default: each row a radio (`GtkCheckButton` group), checked = default
            (`pactl get-default-sink`); toggled → `pactl set-default-sink <name>`
      - [x] d. volume slider per row: `GtkScale` 0–100, value from `volume.front-left.value_percent`;
            "value-changed" → `pactl set-sink-volume <name> <n>%`
      - [x] e. mute button per row: `GtkToggleButton` with icon, from `mute`;
            → `pactl set-sink-mute <name> 0|1`
      - [x] f. inputs: same rows from `pactl -f json list sources`, skipping monitors
            (`monitor_of_sink` set / name ends in `.monitor`); `set-default-source`,
            `set-source-volume`, `set-source-mute`. Make the row builder take sink/source.
      - [x] f2. tabs (decided 2026-12-23): Output | Input now, Apps added in 6.3. `GtkStack` +
            `GtkStackSwitcher`, tab names replace the headings. Do before g.
      - [x] g. organize sound code (added 2026-12-23): after f, before 6.3 adds more. No behavior change.
            - split the file: `sound.c` keeps the bar part (label, scroll, wpctl poll, `setup_sound`);
              new `sound_popover.c/.h` gets the popover part, with one public function,
              `GtkWidget *sound_popover_new(GtkWidget *parent)`. Makefile already picks up new .c files.
            - done early, 2026-12-23: `Sink` struct (JSON → Sink → widgets), `run_pactl()` helper,
              one function per widget (`radio_new`, `mute_button_new`, `slider_new`).
            - order each file by call flow, helpers above the functions that use them.
      - [x] h. live updates (done 2026-12-23): `pactl subscribe` runs while the popover is open; a
            sink/source 'change' event refetches that list and updates the row with that `index` in place.
            - `updating` flag: setting widgets ourselves doesn't call pactl. `last_used`: ignore updates
              to a row for 500 ms after the user touches it, so a drag doesn't jump back.
            - not covered while open (reopening picks them up): default device changed elsewhere
              ('change' on server), devices plugged in / removed ('new' / 'remove').
- [ ] 6.3 Sound — Applications tab
      - [x] a. add "Apps" as the third tab next to Output | Input (tabs themselves: 6.2 f2)
      - [x] b. list: `pactl -f json list sink-inputs` → `properties["application.name"]` + slider
            + mute (`set-sink-input-volume <index> <n>%`, `set-sink-input-mute <index> 0|1`).
            Empty state: "Nothing playing".
      - [x] b2. live list (done 2026-12-25): also handle 'new' / 'remove' events, so apps come and go while
            open. Same code covers plugging in / removing a device; 'change' on server → `fetch_default()`.
      - [x] d. styling (done 2026-12-25): "tiles" look: fixed width, one tile per device/app, default device's
            tile is blue (no radio circle), volume number. CSS: `.sound-*` in segmented.css.
      - [ ] c. (parked 2026-12-25) output per app (if simple): `GtkDropDown` of sink descriptions, selected = the
            input's `sink` index → `pactl move-sink-input <index> <sink name>`
      - later: live updates via `pactl subscribe` (sliders follow outside changes, drops the
        250 ms bar poll); bar icon shows muted/low/high.
- [ ] 6.4 Bluetooth — paired devices + connect (steps added 2026-12-25; next up)
      Left click → popover, right click → blueman-manager. Same file split and tile look as sound.
      Data: BlueZ on the system D-Bus (`org.bluez`), through GDBus (part of GIO, no new library).
      - [x] a. click routing + `bluetooth_popover.c/.h` with a "Bluetooth" heading (no data yet)
      - [x] b. list paired devices: `org.freedesktop.DBus.ObjectManager.GetManagedObjects` → objects with
            `org.bluez.Device1`, `Paired = true`: `Alias`, `Connected`. One tile each, connected = blue.
      - [x] c. click a tile: `Device1.Connect()` / `Disconnect()` (async; show "connecting…")
      - [x] d. live updates while open: `PropertiesChanged`, `InterfacesAdded` / `InterfacesRemoved`
      - [ ] e. on/off switch: `Powered` on `org.bluez.Adapter1` (`/org/bluez/hci0`)
      - [ ] f. (can wait, blueman does it) scan + pair: `Adapter1.StartDiscovery()`, new devices arrive via
            `InterfacesAdded`; `StopDiscovery()` when the popover closes. blueman-applet is the pairing
            agent, so `Device1.Pair()` may just work — try it.
      - [ ] g. bar icon: replace the 3 s `bluetoothctl` poll with the signals from d (see 1.4)
- [ ] 6.5 Wi-Fi — networks + scan
      - list: libnm, `nm_device_wifi_get_access_points()` → one row per SSID (strongest AP),
        strength icon, lock if secured, mark the active one; "known" = has a saved connection
        (`nm_client_get_connections()` matched by SSID).
      - click known → `nm_client_activate_connection_async()`;
        click new → `nm_client_add_and_activate_connection_async()` with no connection —
        NetworkManager asks nm-applet for the password (its dialog), so no password UI here.
      - scan button: `nm_device_wifi_request_scan_async()`; list follows
        `access-point-added` / `access-point-removed`.
- [ ] 6.6 Media — now playing + controls (added 2026-12-23)
      Model: GNOME's "Media Controls" (media-controller@naimur,
      https://github.com/naimur900/media-controller-gnome): song in the panel, card on click.
      New module `modules/media/`, in the right section before sound (it can grow left without
      moving the other modules). Hidden when no player is running.
      Bar: left click → card, middle click → play/pause, right click → raise the player's window.
      Look:
      ```
      bar:   ♪ Song title – Artist   ⏮ ⏯ ⏭
      card:  ┌───────┐  Song title
             │  art  │  Artist
             └───────┘  Album
             1:47 ━━━━━●━━━━━━━━━ -2:13
                    ⏮    ⏯    ⏭
      ```
      - data: MPRIS on the SESSION bus, `GDBusProxy` (no new library). Name
        `org.mpris.MediaPlayer2.playerctld`, path `/org/mpris/MediaPlayer2`, interface
        `org.mpris.MediaPlayer2.Player`. playerctld (installed with playerctl, D-Bus starts it)
        forwards to the last active player, so no player tracking of our own at first.
      - event-driven, no timer: "g-properties-changed" → update. `Metadata` (a{sv}): `xesam:title`,
        `xesam:artist` (a list), `xesam:album`, `mpris:artUrl`, `mpris:length` (µs); plus
        `PlaybackStatus`, `CanGoNext`, `CanGoPrevious`, `CanSeek`. Any metadata key can be missing.
      - one proxy for the whole app, every bar's widgets listen to it (section 1 pattern from the start).
      - seen 2026-12-23 (chromium): next/previous/seek supported, art is a local `file://`,
        no `Shuffle` or `LoopStatus` → hide those buttons when the property is missing.
      - steps (each visible on its own):
        - [ ] a. bar label: "title – artist", fixed max width with ellipsis, hidden with no player
        - [ ] b. bar buttons: `Previous` / `PlayPause` / `Next`; play/pause icon from `PlaybackStatus`,
              prev/next greyed out from `CanGo…`; middle click too
        - [ ] c. card: `module_popover_new()` with title, artist, album + big buttons; right click → `Raise`
              (on `org.mpris.MediaPlayer2`, not `.Player`)
        - [ ] d. album art: load `mpris:artUrl` async → `GdkTexture` → `GtkPicture`. Can be `file://`
              or `https://` (Spotify); placeholder icon when missing. Ignore a load that finishes
              after the song has changed.
        - [ ] e. seek bar: `GtkScale` + elapsed / remaining. `Position` sends no change signal and the
              proxy's cached value goes stale → ask with `Properties.Get` once a second, only while the
              card is open and playing. Drag → `SetPosition(mpris:trackid, µs)`; don't update mid-drag.
        - [ ] f. player list: when more than one is running, pick which one to control (`ListNames`,
              names starting `org.mpris.MediaPlayer2.`, minus playerctld itself)
      - later: background colors from the album art, scrolling long titles, shuffle / loop,
        scroll on the module = player volume (browsers need `sink-inputs`, see 6.3).
      - skipped: lyrics, sound output list in the card (the sound popover has it).

## 7. Keyboard / vim keys for the whole bar (long term)
Navigate the bar without the mouse: h/l between modules, Enter/Space = left click (popover),
j/k or Tab inside a popover, Esc/q closes. Needs the layer surface to take keys again — keyboard
mode went ON_DEMAND → NONE in 23de966 (find out why first). Likely: a Hyprland bind focuses the bar
(switch to EXCLUSIVE while navigating, back to NONE on Esc) + one `GtkEventControllerKey` on the
window routing keys to the focused module. After section 6, so the popovers exist to navigate.

## 8. Theming from one palette (long term)
Today: colors hardcoded in themes/segmented.css (`@define-color accent #89b4fa`, Catppuccin-ish).
Also: nwg-look symlinks ~/.config/gtk-4.0/gtk.css → Material-Black-Plum, loaded by EVERY GTK4
app incl. top-bar, at the same USER priority as our style.css (main.c:258) — it styles whatever
we don't override. Idea: move colors into themes/colors.css (`@import` it), generated by
matugen or wallust from the wallpaper, same palette for hypr/ghostty/rofi/mako; later reload
CSS on file change (GFileMonitor) so the bar recolors live.

## 3. Half-width bar on lid close
- [ ] 3.1 Reproduce with a clean log after section 1; find why the bar splits

## Log
- 2026-09-27 — plan written; wifi crash fixed.
- 2026-09-28 — added section 4: OSD module idea (from the hypr osd.sh work).
- 2026-09-28 — added section 5: system tray for the uwsm-autostarted applets.
- 2026-10-04 — restyle: "segmented" theme (style.css → themes/segmented.css, original kept in
  themes/), separators drawn in CSS instead of widgets, 14 px icons, power is a box-module.
  Added section 6: own tray popovers instead of a StatusNotifier tray.
- 2026-10-05 — 6.0 popover groundwork working (battery).
- 2026-10-06 — 6.1 fleshed out: cairo (not gtkchart: extra dep, fixed look), layout + steps.
- 2026-10-10 — 6.1 a+b done (line, y grid). TODOs: 6.1f chart hover, section 7 vim keys.
- 2026-10-12 — 6.1 d done (header + rate pill). Next: f hover, then e range toggle. Added g (rate
  accuracy TODOs), section 8 (theming), popover edge-hang moved to "later". Nothing committed yet.
- 2026-10-20 — 6.1 e done (range toggle, day names on midnight ticks). 6.1 f goal changed:
  highlight state-change points instead of hover over every point.
- 2026-12-14 — 6.1 f dots done (uncommitted). 6.1 g parked; moving on to sound (6.2/6.3).
- 2026-12-22 — added 6.1 h (charger volts/amps/watts in the battery popover), not started.
- 2026-12-22 — workspaces missing after deploy: Hyprland 0.57 reply format. 2.3 done (JSON,
  uncommitted), added 2.4 (`add_workspace()`).
- 2026-12-23 — 6.2 a–d done (d uncommitted). Starting 6.2 e (mute button). Added 6.2 g (organize
  sound code). Functionality first (6.2, 6.3), styling after.
- 2026-12-23 — added 6.6: media controls (MPRIS), modeled on GNOME's media-controller@naimur. Not started.
- 2026-12-25 — 6.3 a, b done. Default device is its own request now (`fetch_default()`), `Device` struct
  renamed to `Row` (output, microphone or app). Next: 6.3 b2.
