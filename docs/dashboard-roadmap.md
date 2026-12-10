# SavvyCAN signal dashboard: gauges, values and graphs in a window of their own

Scope: a new window where the user lays out widgets (numeric values, gauges, bars, indicators and live graphs),
each showing one or more DBC signals, and saves the layout to a file so it can be opened again with the same DBCs
(Tom-evnut fork). Written against `fork-ci` (2026-11-29). Each phase branched from and merged into `fork-ci`;
phases 1 to 6 are merged (2026-12-05), and phase 7 was decided on 2026-12-06. What's left is in section 9.

---

## 1. Where it stands (2026-12-06)

Phases 1 to 6 are built and squash-merged into `fork-ci`, in order. Fork Build CI (Linux and Windows) passed
on the phase 1, 3 and 4 branches before merging; the user tried the phase 3 build on Windows and confirmed the
playback graph fix.

| Phase | State |
|---|---|
| 1: window, signal hub, value widget, save and load | Merged: #23 → `14f7548` (2026-12-04). `TestDashboard` 37/37 at the time |
| 2: gauge, bar and indicator widgets, properties dialog, colour zones | Merged: #25 → `ee40d22` (2026-12-04). 56/56 |
| 3: live graph widget, drag and resize edit mode, pages | Merged: #26 → `931cae0` (2026-12-04). 73/73, with the fix for graphs during playback that restarts (tried on Windows by the user) |
| 4: Dashboard menu, log review, derived signals, faster updates, statistic and table widgets | Merged: #27 → `a3432ca` (2026-12-04). 84/84 under ASan/UBSan. Built with defaults for the section 8 questions, which hadn't been answered |
| Hardware and Windows checks | Not done: no phase has been tried with a live bus, and phases 1, 2 and 4 haven't been tried on Windows by hand (section 7) |
| 5a: DTC decoding, tracker and DTC list (OBD-II and UDS) | Merged: #29 → `1a2cfa7` (2026-12-04). 91/91; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with real DTC replies |
| 5b: triggers, alerts and the event log | Merged: #30 → `cf8aff3` (2026-12-04). 98/98; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a live bus |
| 5c: DTC polling in the OBD-II Poller | Merged: #31 → `43c5a5b` (2026-12-05). Fork Build CI passed (Linux, Windows, unit tests). Not yet tried on a car |
| 5d: UDS DTC polling (in the OBD-II Poller, normal addressing) | Merged: #32 → `85e2b7c` (2026-12-05). Fork Build CI passed (Linux, Windows, unit tests). Not yet tried on a car |
| 5e: J1939 DM1/DM2 and KWP2000 DTCs | Merged: #36 → `036f652` (2026-12-05). 129/129 under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a live bus |
| 5f: clearing DTCs (OBD-II Poller, confirmed) | Merged: #37 → `df1d038` (2026-12-05). `TestObd2Poller` 32, `TestObd2Window` 29, `TestDashboard` 130, under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried on a car |
| 6a: raw message, message rate and bit flags widgets; "message missing" trigger | Merged: #33 → `3f28a31` (2026-12-05). 110/110 under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a live bus |
| 6b: cell grid, XY plot, state timeline, histogram | Merged: #34 → `2e49396` (2026-12-05). 119/119 under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a live bus |
| 6c: label, sparkline, several needles, compass | Merged: #35 → `1531618` (2026-12-05). 125/125 under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a live bus |
| 7: controls that send frames | Decided 2026-12-06 (question 10): build it as 7a (DBC signal encoder), 7b (arming, sender, buttons and toggles) and 7c (sliders, number boxes, keep-alive), CAN and CAN FD. 7a merged: #39 → `a9d26b1` (2026-12-06), `TestDbcEncode` 17, with two decoder fixes and a loader fix; Fork Build CI passed. 7b merged: #40 → `f263cbf` (2026-12-06), `TestDashboard` 140; Fork Build CI passed. 7c merged: #41 → `de68944` (2026-12-06), `TestDashboard` 147; Fork Build CI passed. Keep-alive rolling counter on `keepalive-counter`. Not yet tried on a bus |
| 8: layouts written by AI (format spec and schema, Copy Signal List for AI, Paste Layout) | Merged: #45 → `5ef4589` (2026-12-06). Built on `dashboard-ai-layouts` (from `0c1ba44`): `TestDashboard` 156 under ASan/UBSan; Fork Build CI passed (Linux, Windows, unit tests). Not yet tried with a real chat's output |
| 9: the dashboard brings its OBD-II polling with it (poll set in the `.sdash`, live UDS reply IDs, Read DTCs from the DTC list, hints) | Merged: #55 → `e4603ad` (2026-12-07), 9a to 9f folded into one PR (#46, #48, #49, #51, #53, #54 closed in its favour); Fork Build CI passed (Linux, Windows, unit tests). Not yet tried on a car. Planned 2026-12-06 in `docs/dashboard-poller-plan.md`, after the Astra J test; its twelve questions answered the same day, all as recommended. 9a (the link, live UDS reply IDs, hints) built on `dashboard-poller-link` (2026-12-06, from `5ef4589`): `TestDashboard` 162 (with the clock fix merged in), `TestObd2Window` 30, `TestObd2Poller` 32 under ASan/UBSan (PR #46). 9b (Read DTCs from the DTC list) built on `dashboard-read-dtcs`, stacked on 9a (PR #48): `TestDashboard` 163, `TestObd2Window` 32. 9c (the poll set in the `.sdash`, offered on open) built on `dashboard-poll-set`, stacked on 9b: `TestDashboard` 168, `TestObd2Window` 35. 9d (hints, the poll set worked out from the layout) built on `dashboard-poll-hints`, stacked on 9c: `TestDashboard` 172. 9e (poll sets written by an AI) built on `dashboard-poll-ai`, stacked on 9d: `TestDashboard` 175. 9f (Make DBC from the dashboard) built on `dashboard-make-obd-dbc`, stacked on 9e: `TestDashboard` 176, `TestObd2Window` 36; phase 9 complete apart from hardware testing |

---

## 2. Decisions

| Question | Proposal |
|---|---|
| Where values come from | DBC signals only, decoded by the existing `DBC_SIGNAL::processAsDouble()` / `processAsText()`. No new decoding code. Anything a DBC can describe (CAN, CAN FD, the generated OBD-II DBC, FlexRay via `CommFrame`) works |
| How a widget remembers its signal | By name: DBC file name, message name, signal name, bus. Never by `DBC_SIGNAL *`, because those pointers die when a DBC is removed or reloaded (the Signal Viewer has this problem today). Names are looked up again at the start of every batch of frames and every half second (section 4.2) |
| Frame source | `MainWindow::framesUpdated(int)` in phase 1, the same path the Signal Viewer and graph window use, so live capture, loaded logs and playback all work. Filtered or unfiltered list follows the existing `useFiltered` setting |
| How often widgets redraw | Data arrives every 250 ms (the main GUI tick). Widgets repaint on their own timer (about 30 Hz) and gauge needles ease towards the new value, so they don't jump 4 times a second. Options > Fast Updates (phase 4, off by default) decodes frames as they arrive instead |
| Layout | A snap grid. Each widget has a cell position and size in cells. Phase 1 places widgets with a dialog; phase 3 adds drag to move and drag to resize in an edit mode. The grid scales with the window, so a layout works on a laptop and a big monitor |
| Drawing | Custom `QPainter` widgets for value, gauge, bar and indicator; `QCustomPlot` (already in the tree) for graphs. No Qt Charts or QML dependency |
| File format | JSON, extension `.sdash`, with a version number. The last opened dashboard reopens from `QSettings` |
| One window or several | One Dashboard window with pages (tabs) in phase 3. Several windows can come later if wanted |
| Menu | Its own **Dashboard** menu on the main window (phase 4; it started under RE Tools) |
| Sending frames from the dashboard | Not in this plan. Widgets only display. A button that sends a frame is an outward action and would need its own design |

---

## 3. What SavvyCAN already has

| Need | What exists | Where |
|---|---|---|
| Decode a signal from a frame | `processAsDouble`, `processAsText` (uses value tables), `isSignalInMessage` for multiplexed signals | `dbc/dbc_classes.h` |
| Find the message for a frame on the right bus | `DBCHandler::findMessage(const CommFrame &)` honours each DBC file's associated bus | `dbc/dbchandler.h` |
| Signal range and unit for gauge defaults | `DBC_SIGNAL::min`, `max`, `unitName`, `valList` | `dbc/dbc_classes.h` |
| New frames notification | `framesUpdated(int)`: count of new frames, `-1` cleared, `-2` all frames replaced | `mainwindow.cpp` `tickGUIUpdate()` |
| Every received batch, unthrottled | `CANConManager::framesReceived` (live capture, and playback with no connection open; not loaded logs) | `connections/canconmanager.h` |
| A list of live signal values | Signal Viewer: node, message, signal pickers; table updated from `framesUpdated` | `signalviewerwindow.cpp` |
| Time graphs | Graphing window with `QCustomPlot`, markers, time sync with Flow View | `re/graphingwindow.cpp` |
| Open or raise a single window | `MainWindow::raiseChildWindow()`, `killWindow()` | `mainwindow.cpp` |
| Windows that fit small screens | `WindowFit::fitToScreen()` | `windowfit.cpp` |
| Help pages with F1 | `help/*.md` and `HelpWindow` | `help/`, `helpwindow.cpp` |

**Missing:** a window and layout engine, a per-window signal hub that decodes only what the widgets need, the
widgets themselves, a signal picker that searches all loaded DBCs, and the `.sdash` file.

---

## 4. Design

### 4.1 Files (`dashboard/`)

| File | What it holds |
|---|---|
| `dashboardwindow.{h,cpp}` | The window: toolbar (New, Open, Save, Add, Edit Layout, Signals, Derived, Pause, Options), the page tabs, the review banner, status line for missing signals |
| `dashboardcanvas.{h,cpp}` | One page: the snap grid, widget placement, edit mode (phase 3), signal drops |
| `signalref.{h,cpp}` | `SignalRef` {file, message, signal, bus}, or a derived signal by name, and its lookup against `DBCHandler` |
| `signalhub.{h,cpp}` | Decodes frames for the subscribed signals and keeps the latest value and history per signal; works out derived signals; reviews a moment in the list |
| `dashwidget.{h,cpp}` | `DashWidget` base class (signals and history in the hub, title, stale tag, tooltip, context menu), `ValueWidget`, `DashFormat` helpers (number text, zones, range, ticks), `AnimatedValue` |
| `dashgauges.{h,cpp}` | `GaugeWidget`, `BarWidget`, `IndicatorWidget` (phase 2) |
| `dashgraph.{h,cpp}` | `GraphWidget` (phase 3; review cursor and click in phase 4) |
| `dashpanels.{h,cpp}` | `StatsWidget`, `TableWidget` (phase 4) |
| `dashexpr.{h,cpp}` | `DashExpression`, the formula parser for derived signals (phase 4) |
| `deriveddialog.{h,cpp}` | The Derived Signals dialog (phase 4) |
| `signalpickerdialog.{h,cpp}` | `SignalTree` (DBC files, messages, signals, derived signals, with a search box), used by the picker dialog and the Signals panel |
| `dashwidgetdialog.{h,cpp}` | Properties: type, signals, bus, title, range, decimals, unit override, colour zones, time shown, stale timeout, place |
| `help/dashboard.md` | Help page |

Both `CMakeLists.txt` and `SavvyCAN.pro` get the new files.

### 4.2 Signal hub

- One hub per Dashboard window. Widgets subscribe with a `SignalRef`; the hub keeps a map of frame ID to the
  resolved signals, so each incoming frame costs one hash lookup, not a walk over every widget.
- For each frame: `findMessage(frame)` (bus-aware), then for each subscribed signal of that message
  `isSignalInMessage` then `processAsDouble` (and `processAsText` when the widget shows value-table text).
- Per signal it stores the latest value, its frame timestamp, the receive count, and min/max seen. Graph widgets
  ask for a ring buffer of the last N seconds (set per graph, default 30 s).
- `framesUpdated(-2)` (a log loaded or the list rebuilt): rather than decoding the whole log, walk backwards from
  the end until every subscribed signal has a value, and only as far back as the longest graph window. Big logs
  stay fast.
- `framesUpdated(-1)` (cleared): all values go back to "no data".
- DBC changes: `DBCHandler` has no change signal, and the DBC editors change messages and signals without going
  through it, so a change signal would miss edits. Instead the hub looks every `SignalRef` up again by name at the
  start of each batch of frames, and the window does it every 500 ms. The `DBC_SIGNAL *` it finds is used only
  within that one call, so a DBC removed, reloaded or edited in between can't leave a stale pointer. Looking up a
  few dozen names is cheap next to decoding a batch. A signal that no longer exists shows "—" and is listed in
  the status line. (Planned as a `DBCHandler::filesChanged()` signal; changed while building phase 1.)
- Each frame costs one hash lookup by ID for files with exact ID matching; files using J1939 or GMLAN matching
  go through the file's own `findMsgByID`, so their matching rules still apply.
- Stale: a value is stale when its frame is older than the newest frame seen by more than the timeout (the
  signal stopped while the bus carried on), or, only while frames are arriving live, when nothing new has been
  decoded for that long by the wall clock. A loaded log therefore doesn't go grey a moment after loading.
- While the window is hidden or paused it decodes nothing; when shown or unpaused it catches up with the same
  backwards walk.

### 4.3 Widgets

| Widget | Shows | Settings |
|---|---|---|
| Value | Number and unit, or value-table text (for example `Gear: D`) | Decimals, unit, colour zones (the text is as large as the widget allows) |
| Gauge | Round dial with needle, ticks and the number underneath | Min, max (defaults from the DBC), sweep angle, zones (green, amber, red), needle easing |
| Bar | Horizontal or vertical bar with the number | Min, max, orientation, zones |
| Indicator | A lamp: on/off, or one colour per value-table entry | Threshold or value-to-colour map, label |
| Graph | Live strip chart of one or more signals, legend with current values (one Y axis) | Time window, Y range auto or fixed; line colours from a fixed palette |
| Statistic | One signal's value, with min, average and max over its time (phase 4) | Time window (60 s default), decimals, unit, zones |
| Table | Many signals as rows of name and value (phase 4) | Signals, decimals, unit, zones |

Every widget:

- Greys out and shows "stale" when its signal hasn't changed for longer than its timeout (default 2 s, or off).
- Shows "—" before the first value and when the signal can't be found.
- Tooltip with the full signal name, message, bus, last update time and receive count.
- Right-click menu: Properties, Duplicate, Delete. (Reset min/max is left for when min/max markers are added.)

### 4.4 Layout and editing

- The page is a grid (default 12 columns, row height follows column width). Widgets have `x, y, w, h` in cells.
- Phase 1: Add Value... opens the signal picker, and the value goes into the first free space (3 x 2 cells).
  Double-click or right-click > Properties... to change it; position and size are typed there, and a place that
  overlaps another widget is refused.
- Phase 3: an Edit layout toggle shows the grid; widgets can be dragged to move, dragged by a corner to resize,
  and snap to cells. Out of edit mode the layout is locked, so clicks don't move things by accident.
- Signals can be dragged from the Signals panel straight onto the page, in or out of edit mode (phase 3).
- Pages are tabs; each page has its own grid. Full-screen view (F11) for a display on a bench or in a car.

### 4.5 The `.sdash` file

```json
{
  "format": "savvycan-dashboard",
  "version": 1,
  "dbcFiles": ["E90_HVAC.dbc"],
  "pages": [
    {
      "name": "HVAC",
      "columns": 12,
      "widgets": [
        {
          "type": "gauge",
          "x": 0, "y": 0, "w": 3, "h": 3,
          "title": "Blower",
          "signals": [{"file": "E90_HVAC.dbc", "message": "HVAC_STATUS", "signal": "BlowerSpeed", "bus": 0}],
          "min": 0, "max": 100,
          "zones": [{"from": 80, "to": 100, "colour": "#d04040"}],
          "staleMs": 2000
        }
      ]
    }
  ]
}
```

`dbcFiles` lists the DBCs the dashboard was built with; when it opens and a listed DBC isn't loaded, the window
says which, and offers to open the DBC Manager. It does not load DBCs by itself.

### 4.6 Main window

- The **Dashboard** menu (phase 4; RE Tools > Dashboard before that): Show Dashboard opens or raises the window
  (`raiseChildWindow`), and `killWindow` on close, as the Signal Viewer does; New Dashboard, Open Dashboard... and
  Derived Signals... open the window and do the same as its toolbar.
- The frame list's double-click (`sendCenterTimeID`) and graph windows' cursors reach the dashboard for log review,
  and a click on a dashboard graph selects the frame in the list (phase 4).
- Pause button stops updates without stopping capture (values freeze, the graph stops scrolling).

---

## 5. Phases

### Phase 1: window, signal hub, value widget, save and load (`dashboard-phase1`)

- `DashboardWindow`, a single page with the snap grid, placement through the properties dialog.
- `SignalRef`, `SignalHub` with the backwards walk on `-2`, names looked up again every batch.
- Signal picker with search.
- Value widget, stale state, "—" for missing signals.
- `.sdash` save and open, last file reopened; MainWindow asks on exit when the dashboard has unsaved changes.
- Menu entry (RE Tools > Dashboard), help page `help/dashboard.md`, F1.
- Tests: one suite, `TestDashboard` (37): file round trip, unknown fields kept, bad and newer files, grid
  placement, number formatting, hub decoding (value tables, multiplexed signals, bus choice, `-1`/`-2`, a DBC
  removed and reloaded, a message renamed, stale rules, short frames), the value widget, picker search, the
  properties dialog, and the window (placement, save and reopen, other pages kept, hidden and paused catch-up,
  status line, delete from the context menu, F1). It also saves a screenshot when `SAVVYCAN_SCREENSHOTS` is set.
- Done: everything listed. Not yet: a try on Windows with a live bus.

### Phase 2: gauge, bar, indicator, properties (`dashboard-phase2-widgets`)

- Gauge, bar and indicator widgets; colour zones; needle easing on the 30 Hz repaint timer.
- Full properties dialog per widget type; Duplicate and Delete.
- Tests: value to angle and bar length (clamping below min and above max, min equal to max), value-table colour
  lookup, zone choice at the boundaries. Offscreen render smoke test of each widget.
- Built as planned, with these choices:
  - **Zones** are `{from, to, colour}`, both ends included; where zones overlap the later one wins. They colour the
    value text, the gauge band and needle, the bar fill, and the indicator lamp.
  - **Range** for gauges and bars: the widget's own, else the DBC's min/max, else (DBC `[0|0]`, common) what the
    signal's bits hold scaled by factor and offset (`SignalInfo::bitsMin/bitsMax`), else 0 to 100.
  - **Indicator** without zones lights in its lit colour when the value isn't 0; with zones, in the matching zone's
    colour, and dark outside them (one zone per value-table entry, From = To).
  - **Easing**: `AnimatedValue`, exponential with a 90 ms time constant, driven by a 33 ms window timer that only
    repaints widgets still moving. The first value, and every value with Motion off, is shown at once. Bars over a
    range that spans zero fill from zero.
  - **Properties** has a Type selector: changing it replaces the widget in the same place, keeping signal, zones and
    place (`DashboardWindow::applyConfig`). The Add button is a menu of the four types, each with its default
    size (value 3x2, gauge 3x3, bar 4x2, indicator 2x2).
- Tests: 19 more in `TestDashboard` (56 in all): zone choice and overlaps, zone and setting round trip, range
  fallbacks (including a signed 16-bit `[0|0]` signal), fraction and needle angle, nice ticks and labels, easing,
  gauge easing and Motion off, bar fill from zero and clamping, indicator with and without zones, every widget
  type painted at several sizes with values, stale and missing, dialog rows per type, gauge settings and type
  change through the dialog, zone editor defaults, add/duplicate/change type in the window, the window's
  animation timer. A second screenshot, `dashboard-widgets.png`.

### Phase 3: graph widget, edit mode, pages (`dashboard-phase3-layout`)

- Graph widget on the hub's ring buffer, several signals, legend, second Y axis.
- Edit mode: drag to move, corner drag to resize, snapping, no overlaps; drag a signal from the picker.
- Page tabs (add, rename, delete, reorder); full screen.
- Tests: grid placement and collision rules, ring buffer trimming, layout of several pages round trip.
- Built with these choices:
  - **History** lives in the hub: graphs ask for N ms of a signal (`requestHistory`, counted; the longest wins) and
    get `(frame time, value)` points within N ms of the newest frame of any signal. A loaded log's history comes
    from the same backwards walk, which now goes on until every graph's window is covered.
  - **Graph** (`dashboard/dashgraph.*`): QCustomPlot with mouse input switched off, so the widget's menu,
    double-click and edit mode work on it. X is seconds before the newest frame (−N to 0), so live capture and a
    loaded log look the same. Legend shows each line's current value; a stale line is faded; one Y axis (a second
    one was left out: different units on one axis are better as two graphs). Line colours from a fixed palette.
  - **Edit mode** (toolbar Edit Layout, Ctrl+E): the canvas filters the widgets' mouse events, moves or resizes in
    whole cells as the mouse goes, and keeps the last free place; an overlay draws the outline and grip over any
    widget, the graph's plot included.
  - **Signals panel** instead of dragging from the picker dialog: the picker's tree became `SignalTree`, used by
    both. Drop on empty space = values side by side; on a graph = more lines; on another widget = free space.
    It repopulates when the loaded DBCs' files, messages or signals change.
  - **Pages** are tabs (each a scroll area with its own canvas). Widgets on hidden pages keep their signals but
    aren't repainted. Page names with `&` are shown literally.
  - **Full screen**: F11 or the toolbar; Esc leaves full screen instead of closing the window.
- Tests: 14 more in `TestDashboard` (70 in all): history window, longest request, release, reload backfill,
  trimming at 1 kHz; graph lines, legend, auto and fixed Y range, history released on delete and detach; pages
  (add, rename, move, delete, never the last, save and reopen, widgets on hidden pages); edit mode with real mouse
  events (move, corner resize, refusing overlaps, nothing outside edit mode); drag maths; drops (values, lines on a
  graph, free space, wrong data); the Signals panel (drag data, new DBC, double-click); graph Properties; a live
  graph and a type change and back; full screen and Esc. A third screenshot, `dashboard-pages.png`.

### Phase 4: log review, derived signals, faster updates (`dashboard-phase4`)

Planned as optional items depending on section 8; all were built.

- **Log review:** follow the graph window's time cursor (`sendCenterTimeID`) and playback position, so the
  dashboard shows each signal's value at that moment in a loaded log.
- **Derived signals:** a widget value from an expression over other signals (`Pack_V * Pack_I / 1000`), using
  `QJSEngine` (the Qml module is already linked). Evaluated in the hub when any input changes.
- **Faster updates:** an optional "low latency" source on `CANConManager::framesReceived` for live capture,
  so values update with every batch instead of every 250 ms. Loaded logs and playback keep using `framesUpdated`.
- Min/max/average statistic widget, and a table widget of many signals.
- Built with these choices:
  - **Menu:** the window moved from RE Tools to its own **Dashboard** menu on the main window (Show Dashboard, New
    Dashboard, Open Dashboard..., Derived Signals...), as the user asked.
  - **Derived signals** use a small formula parser of our own (`dashboard/dashexpr.*`) instead of `QJSEngine`: it
    is parsed once and evaluated as a tree of numbers, so it is fast enough to run on every input frame and can't
    loop or hang the GUI. Each name in a formula is tied to a DBC signal when it's written (`DerivedInput`), so the
    formula keeps its meaning when files change. Formulas live in the `.sdash` file (`derived`), widgets refer to
    them by name (`{"derived": "Power"}`), and the hub decodes their inputs itself. Two inputs in one frame give one
    new value; a result that isn't a number (division by 0) keeps the last value. A formula can't use another
    derived signal.
  - **Log review** follows `sendCenterTimeID` from the frame list (double-click) and graph or flow windows (through
    `MainWindow::gotCenterTimeID`), and a click on a dashboard graph sends one back so the frame list selects that
    frame. The hub shows each signal's last value at or before the moment, and history centred on it; graphs draw
    a line at it. New frames, unpausing or Live end it. Options > Follow the Time Cursor turns following off (on by
    default). Playback already drove the dashboard live, so it needed nothing more.
  - **Fast updates** (Options, off by default): frames from `CANConManager::framesReceived`, with the frame list's
    time offset taken off, decoded as they arrive; the frame list's own updates then only handle clears and
    reloads. Repaints follow the 33 ms animation step, and graphs replot at most 10 times a second in either mode.
    Playback with no connection also comes through `framesReceived`, so it is fast too.
  - **Statistic** (min, average, max over its time; 60 s by default) and **Table** (rows of name and value; drop
    signals on it to add rows) widgets.
- Tests: 11 more in `TestDashboard` (84 in all): the formula parser (precedence, functions, errors, deep nesting,
  quoting); derived signals in the hub (inputs counted apart from widgets, one value per frame, problems, division
  by 0, history live and after a reload); review in the hub and the window (frame list cursor, a real click on a
  graph, Live, pause, new frames, following off); fast updates (offset, no double decoding, pause, clear);
  statistic and table widgets; the derived signals dialog (tying names, ambiguous names across files, Insert
  Signal, errors, renames); derived signals saved, reopened, renamed and deleted in the window. A fourth
  screenshot, `dashboard-phase4.png`.

### Phase 5: DTCs and triggers (merged)

Two features that feed each other: the dashboard lists the diagnostic trouble codes (DTCs) it sees, and triggers
react when a condition becomes true, "a new DTC" being one condition. Each part is its own branch and PR into
`fork-ci`. The user's answers (section 8, 2026-12-04): **OBD-II and UDS first** (J1939 and KWP2000 later, 5e),
**clearing DTCs later** (5f), **banner and flash with an option for sound**, **a CSV of descriptions**.

**Principle: the dashboard only listens.** It never sends a frame. DTCs reach it as replies to requests someone
else sends (the OBD-II Poller, the UDS Scanner, a workshop tester on the bus), and later (5e) as codes that are
broadcast anyway (J1939 DM1). Asking ECUs for their codes is the OBD-II Poller's job (part 5c), which already has
a read-only safety rule, a rate limit and ISO-TP. The poller's replies land in the frame list like any frames, so
the dashboard picks them up with no link between the two.

#### 5a: DTC decoding, tracker and DTC list widget (`dashboard-phase5a-dtc`, merged 2026-12-04 as #29)

- **Decoding** (`bus_protocols/dtc_decode.{h,cpp}`, no GUI, so the OBD-II Poller can use it too):

  | Source | Reply | Records | Shown as |
  |---|---|---|---|
  | OBD-II stored, pending, permanent | `43`, `47`, `4A`, with or without a count | 2 bytes each (`0000` padding skipped) | `P0301`, `C0035`, `B1234`, `U0100` |
  | UDS ReadDTCInformation, by status mask | `59 02` + availability mask | 3-byte DTC + status byte | `P0301-1C` (the code and its failure type byte); status bits as words: failing now, pending, confirmed, warning lamp |

- **Where replies come from:** ISO-TP from a set of reply IDs: `0x7E8`-`0x7EF` and `0x18DAF1xx` by default, plus
  extra IDs or ranges, with or without extended addressing, in **Options > DTC Settings** (saved in the `.sdash`
  file as `dtc`), for manufacturer UDS ECUs.
- **ISO-TP reassembly** (`IsoTpListener`, in `dtc_decode`): passive, never sends flow control (the tester that asked
  does). Single, first and consecutive frames, CAN FD lengths, per bus and ID; a missed frame drops the message.
  Chosen over `ISOTP_HANDLER`, which is built for a live stream with flow control, because the tracker also scans a
  loaded list in one pass.
- **Tracker** (`dashboard/dtctracker.{h,cpp}`), owned by the `SignalHub` so it follows every frame path the values
  do: live batches, fast updates, `-1`/`-2`, and log review (the codes as they stood at the cursor). On a reload it
  reads the list forwards from the last time the clock jumped back, looking only at frames from reply IDs. It does
  nothing while no DTC list uses it. One entry per code per ECU per kind: first seen, last seen, times seen, latest
  status, present. Present means in the latest reply of its kind from that ECU, and for UDS also failing, pending
  or confirmed. A reply with no codes clears that ECU's codes of that kind.
- **DTC list widget** (`dtclist`, Add > DTC List; no signal): code, description, ECU, kind or status, times, last
  seen, with columns dropped as it narrows. Present codes come first, most recently seen first. Codes first seen in
  the last 5 s are marked, a UDS code asking for the warning lamp is red, and cleared ones are greyed. Properties:
  present only, and OBD-II, UDS or both. Clicking a row reviews the log at the moment the code was first seen and
  sends the time to the frame list.
- **Descriptions:** none built in (the generic code texts' reuse terms are unclear). A CSV the user loads
  (`code,description[,ecu]`, quotes, header and `#` comments allowed). `P0301-1C` falls back to `P0301`, and an
  ECU's own line wins over a general one. A file that can't be read is named in the status line.
- Tests: 7 more in `TestDashboard` (91 in all): decoding (count and no count, padding, every letter, UDS records and
  status words, cut-short and non-DTC replies); the ISO-TP listener (single, multi-frame, flow control skipped,
  missed frames, two ECUs and two buses at once, CAN FD, extended addressing); settings (reply IDs, ranges, round
  trip); descriptions (quotes, ECU-specific lines, fallback, bad lines, files); the tracker (a session with a
  two-frame UDS reply: present and cleared, counts, a reload giving the same list as live, review at a moment,
  extra IDs with extended addressing, 29-bit, nothing while unused); the widget (order, filters, Properties rows,
  descriptions, a real click reviewing the right moment, save and reopen, a bad file, the settings dialog). A
  screenshot, `dashboard-dtc.png`.

#### 5b: triggers, alerts and the event log (`dashboard-phase5b-triggers`, merged 2026-12-04)

- **A trigger** has a name, a condition and one or more actions, saved in the `.sdash` file (`triggers`).
  - Condition: a formula, as for derived signals (`Pack_Temp > 55 && Contactor == 1`), using the same parser
    and signal binding; or **DTC seen** (any, or matching a code pattern such as `P03*`, optionally only new
    ones).
  - When: **on becoming true** (default) or **every time it's checked while true**; **hold** (true for at least
    N ms before it fires, against glitches); **cooldown** (not again for N s).
  - Worked out in the hub with derived signals, on every frame whose signals it uses, so with or without fast
    updates it sees every value, not only the 4-a-second updates.
- **Actions:**
  - **Alert**: a banner in the dashboard (info, warning or alarm colour), a flash of a chosen widget, and an
    entry in the event log; a sound is an option per trigger, off by default (the user's answer). Alerts stay
    until acknowledged, or go after N s.
  - **Log marker**: `MainWindow::addMarkerAt()` (log notes), through a callback the window is given, as help
    is, so the window still knows nothing about MainWindow.
  - **Show page**: switch to a named page, such as a Faults page.
  - **Snapshot**: write every signal on the dashboard, with the time, to a CSV row.
  - **Start or stop logging**: turn the main window's continuous log on or off (File > Save Continuous Logfile),
    for example to record only while a fault is present. It goes through a callback like the log marker. Starting
    asks for a file once, when the trigger is set up, never in the middle of a capture.
- **Event log widget** (`eventlog`): a scrolling list of trigger hits, alerts and DTC appear/clear events with
  times. Click an entry to review the log at that moment.
- **Find in log**: in the trigger dialog, run the condition over the loaded log and list every time it fired,
  each a link to review that moment. Good for "when did the contactor open with current flowing?".
- Conditions added later by other phases: **message missing** (6a, built).
- Triggers only fire on frames as they arrive, never on a reload or review, so loading a log doesn't set off a
  burst of alerts. Find in log is the way to apply them to a log.
- Tests: edges, hold and cooldown with a test clock; DTC conditions and patterns; each action (marker callback,
  page switch, snapshot file); nothing fires on reload or review; find in log; the event log; `.sdash` round trip.
- **Built 2026-12-04**, with these choices:
  - The hub works triggers out (`SignalHub::setTriggers`), next to derived signals: a formula trigger's inputs are
    decoded like a derived signal's, and it is checked once per frame that carries one of them. A DTC trigger
    checks the codes the tracker reports as appearing in each reply (`DtcTracker::appeared()`). Any DTC trigger keeps
    the tracker working, with or without a DTC widget. Hits (`TriggerHit`, the last 1000) go to the window
    through `triggerFired()`. They are cleared with the frame list (`-1`), not by reloads.
  - Hold and wait run on frame time, so playback at any speed and Find in Log behave the same. A playback starting
    again resets them. "While true" acts at most once a second.
  - **Flash** has no chosen widget (widgets have no names to choose by): it flashes every widget showing one of the
    formula's signals, or the DTC lists and event logs for a DTC trigger.
  - **Sound** is `QApplication::beep()`, so no multimedia module is needed.
  - **Snapshot** writes one CSV line per signal (`time_s,trigger,signal,value,text,unit`), so files stay readable
    as the dashboard changes.
  - **Start or stop logging** goes through `MainWindow::startContinuousLogging(path)` and `stopContinuousLogging()`,
    new for this. Starting never overwrites (`_2`, `_3`... are added), and stopping doesn't ask for log notes in the
    middle of a capture. `FrameFileIO::openContinuousNative(path)` opens a log without the file dialog.
  - **Find in Log** feeds the loaded frames to a hub of its own, so a trigger behaves there exactly as it would live,
    without acting.
  - The dialog is `DashTriggerDialog` (`dashboard/dashtriggerdialog.*`), since SavvyCAN already has a
    `TriggerDialog` for frame-sending triggers. It is also under Dashboard > Triggers... in the main window.
  - The DTC tracker now keeps events (codes appearing, with "new" for a first sighting, and going; the last 2000),
    rebuilt on reload and review like the list.
- Tests: 7 more in `TestDashboard` (98 in all): trigger round trip and defaults; formula triggers in the hub
  (becoming true, staying true, reload and review not acting, hold, while true, wait, playback starting again,
  problems, DTC patterns); DTC events and DTC triggers (new only, a reload not acting, the tracker resting); every
  action in the window (alert text and banner, flash, marker, page, snapshot file, logging start and stop, an alert
  going by itself, a broken trigger in the status line, save and reopen); Find in Log and the dialog (results, review,
  every error); the event log (items, filters, Properties, a real click). A screenshot, `dashboard-triggers.png`.

#### 5c: DTC polling in the OBD-II Poller (`obd2-dtc-polling`, merged 2026-12-05)

- `Obd2Poller::isServiceAllowed` adds **Mode 03, 07 and 0A**, which are read-only. Mode 04 (clear) stays
  refused, with its test kept. This changes a decision in `docs/obd2-roadmap.md` ("Mode 01 and 09 only"), which
  gets updated in the same PR.
- A **DTC** group in the poll list asks each discovered ECU for stored, pending and permanent codes every N
  seconds (5 s by default, slow next to the PIDs). A **DTCs** tab in the poller window lists them using
  `dtc_decode`.
- The obd2 roadmap's phase 5 is on hold until the car is tested again. This part doesn't depend on that, but the
  same car test would check it.
- Tests: the allowlist (03/07/0A allowed, 04 still refused); DTC items scheduled at their interval among PID polls;
  replies decoded into the tab; a multi-frame Mode 03 reply.
- **Built 2026-12-05**, with these choices:
  - The DTC requests aren't items in the poll list. `Obd2Poller::setDtcInterval(ms)` queues Mode 03, 07 and 0A for
    each ECU found, every `ms` while polling (at once when polling starts), ahead of the PIDs like discovery and
    one-off requests. `readDtcs()` does the same once, without polling. Requests go to each ECU on its own, never
    to all, because a reply with many codes spans several frames and flow control goes to one ECU.
  - A mode an ECU refuses (service or sub-function not supported, request out of range) goes into the ECU's
    `unsupportedServices` and isn't asked of it again until the next discovery. The tab names it, so a missing kind
    isn't read as "no codes".
  - The poller hands whole positive replies out through `dtcsRead(ecu, payload)`; the window decodes them with
    `dtc_decode`, so the poller itself stays free of DTC formats.
  - The DTCs tab (ECU, code, kind, present, times, first and last seen by the clock) sits next to a PIDs tab. Its
    controls: Read DTCs while polling every N s (off by default), Read DTCs Now, and Clear List, which empties the
    list only. Poll sets save the setting (`dtcIntervalMs`); older ones load with it off. With it ticked, polling
    can start with no PIDs ticked.
- Tests: `TestObd2Poller` 29 (2 more): the allowlist; a polling round to two ECUs in order, with a four-code reply
  in two frames and its flow control; a refused mode left out of the next round; rounds stopping when turned off;
  reading once without polling, and Mode 04 still refused. `TestObd2Window` 27 (1 more): the tab before and after
  discovery, codes present and cleared, a refused mode named, polling with only DTCs, poll sets old and new, the
  list emptied by Clear List and by another bus.

#### 5d: UDS DTC polling (`obd2-uds-dtcs`, merged as `85e2b7c`, #32)

- ReadDTCInformation `19 02 <mask>` to a list of ECUs the user enters (request and reply IDs, addressing). This is
  read-only, but it is UDS and goes to manufacturer ECUs, so it is a separate, explicit opt-in. Where it lives (the
  OBD-II Poller, or a small DTC poller of its own) is decided after 5a to 5c. With UDS a focus, it's worth doing
  soon after 5c.
- **Decided 2026-12-05** (the user): in the **OBD-II Poller**, and **normal addressing only** for now.
- Built with these choices:
  - A **UDS ECUs** list in the DTCs tab (name, request ID, reply ID, in hex; 11 or 29-bit) and a **status mask**
    (FF by default, so every stored code is reported). `Obd2Poller::setUdsEcus()` and `setUdsStatusMask()`. Rows that
    can't be used (bad hex, the same request and reply ID, a reply ID listed twice) are named under the list and left
    out. Poll sets keep the list and the mask (`udsEcus`, `udsStatusMask`).
  - The safety rule gains exactly one UDS request: `isUdsDtcRequest()` allows `19 02 <mask>` and nothing else (not
    `19 0A`, not `14` clear), sent only to a listed UDS ECU at its own request ID. `request()` (one-off requests)
    stays OBD-II only.
  - UDS ECUs are asked with the OBD-II ECUs, after them, once (Read DTCs Now) or every round while polling. Each
    goes to one ECU, so flow control works: the ISO-TP handler sends it to the last ID it sent from. A refusal
    (service or sub-function not supported, out of range, or not in this session) puts the ECU's reply ID in
    `udsRefused`, which the tab names, and it isn't asked again until the list changes.
  - UDS replies never make an ECU into an OBD-II ECU (no PIDs or OBD modes are sent to it). Each UDS reply ID gets an
    ISO-TP filter and, in threaded mode, a frame filter of its own after the OBD-II one.
  - Codes join the same list as P0301-1C with their status in words. They count as present while failing, pending
    or confirmed, as in the dashboard's DTC list.
  - **Extended addressing is not supported:** `ISOTP_HANDLER` never writes the address byte when it sends a request
    or flow control. Adding it changes code the UDS Scanner and scripting share, so it's a follow-up of its own
    (section 9).
- Tests: `TestObd2Poller` 31 (2 more): the one UDS request allowed; bad list entries dropped; a two-frame 19 02
  reply with flow control to the UDS ECU; another mask; a refusal; UDS after OBD-II in a polling round; frame filters
  per UDS ECU. `TestObd2Window` 28 (1 more): the list read, named rows, status words, present and cleared, a refusal
  named, bad rows named, poll sets old and new.

#### 5e: J1939 and KWP2000 DTCs (`dashboard-phase5e-j1939-kwp`, merged 2026-12-05 as #36)

- J1939 DM1 (active) and DM2 (previously active), PGN 65226/65227: broadcast, so no requests are needed. Lamp
  status, then 4-byte SPN/FMI/occurrence records, shown as `SPN 110 FMI 0`. Single frames and the multi-packet
  transport (TP.BAM `0xECFF`/`0xEBFF`). A DM1 that stops for 3 s goes stale.
- KWP2000 read DTCs by status (`18` → `58`): a count, then 2-byte codes with a status byte.
- Both slot into `dtc_decode` and the tracker as new kinds; the list's "Codes from" gets them as choices.

**As built (2026-12-05):**

- `DtcDecode` kinds `Kwp`, `J1939Active` (DM1) and `J1939Previous` (DM2). A J1939 code is held as `SPN << 5 | FMI`;
  `status` holds the occurrence count and `lamps` the message's lamp byte. Records of all zeros (an ECU with
  nothing to report) and SPN `0x7FFFF` (padding) are skipped. New helpers shared by the list, the event log and
  the OBD-II Poller: `sourceOf` (for "Codes from"), `isActive`, `warningLamp` (UDS/KWP2000 bit 7; J1939 MIL or red
  stop lamp), `statusText`.
- KWP2000 present = stored, intermittent or present now (status bits 6-5 not 00). It is read on the same reply IDs
  as OBD-II and UDS, through the same ISO-TP listener.
- `J1939TransportListener` puts TP.BAM and RTS/CTS messages together by (bus, source, destination); it only
  listens. A missed packet or an abort drops the message; an announcement whose size doesn't fit its packet count
  is ignored. Any PGN is put together; the tracker only keeps DM1 and DM2.
- The tracker reads J1939 from any 29-bit frame (setting `"j1939"`, on by default, saved only when off). The ECU is
  the source address, shown as `SA 0x00`. Stale: a present DM1 code whose ECU sent no DM1 for 3 s of log time (the
  newest frame's time, so it works on loaded logs and in review), worked out when the list asks rather than as an
  event; it greys the row with "no DM1 for 3 s". A click on a J1939 row selects the frame that completed it.
- Trigger patterns keep `SPN 110 FMI 3` (or `SPN 110`, any FMI) as one pattern, spaces and all. The descriptions
  CSV takes `SPN 110 FMI 0` and `SPN 110`, with a source address as the ECU.
- Tests: `TestDashboard` 129 (4 more): J1939 and KWP2000 decoding, lamps and status words; the transport (BAM,
  RTS/CTS, missed packet, abort, kept apart by sender and bus, bad sizes); the tracker with two J1939 ECUs and a
  KWP2000 reply (stale, review, reload, the setting off, CSV descriptions); the list filtered by source, a click,
  trigger patterns and a screenshot.

#### 5f: clearing DTCs (`obd2-dtc-clear`, merged 2026-12-05 as #37)

- The user wants clearing, later. It changes what the ECU has stored, so it's a deliberate, separate action, never
  automatic and never from a trigger: OBD-II Mode 04 and UDS ClearDiagnosticInformation (`14 FF FF FF`, or one
  group).
- In the OBD-II Poller (which sends; the dashboard still only listens), behind a confirmation that names the ECU
  and says the codes and freeze frames will be gone. The poller's allowlist keeps refusing Mode 04 for everything
  else, so only this one path can send it.
- A "Clear..." in the DTC list's right-click menu could open the poller's clear dialog for that ECU, without
  sending anything itself.

**As built (2026-12-05):**

- `Obd2Poller::clearDtcs(replyId)` (Mode 04 to one ECU, or 0 for the functional address) and
  `clearUdsDtcs(replyId, group = FFFFFF)` (`14` and a 3-byte group, to a listed UDS ECU at its own request ID) are
  the only way either request is made. They queue a request of its own kind (`Clear`, `UdsClear`) at the front;
  `sendRequest` checks the kind and the exact payload again. `isServiceAllowed` and `request()` still refuse Mode 04.
  `dtcsCleared(ecu, cleared, code)` reports 44/54 or the negative response code, only for the poller's own request
  (another tester's clear isn't reported); "response pending" waits as for any request; no answer is the usual
  `requestTimedOut`.
- The window: **Clear Codes in ECU...** in the DTCs tab opens `Obd2ClearDialog` (an ECU box: those found, all OBD-II
  ECUs, the UDS ECUs listed; the warning for the one chosen; Cancel is the default button). Clear Codes sends it;
  the answers ("0x7E8 cleared its codes", "refused: conditions not correct (is the engine running?)", "no ECU
  answered") stay after the DTC status line, and a cleared ECU's codes are read again. Refused on a listen-only bus.
- The dashboard: the DTC list's right-click menu has "Clear Codes in 0x7E8..." for OBD-II and UDS codes (disabled
  for KWP2000 and J1939, which the poller doesn't clear). It emits `clearRequested`; `DashboardWindow`'s clear codes
  callback (MainWindow: show the poller, `askToClear(bus, ecu, uds)`) opens the dialog with that ECU chosen, or says
  in the DTCs tab why it can't be (another bus, a UDS ECU not listed, not an OBD-II reply ID). An OBD-II ECU not
  found by discovery can still be chosen. `DashWidget::addMenuActions` is the new hook for a widget's own menu items.
- Not done: clearing J1939 (DM3/DM11) and KWP2000 codes; one UDS group from the dialog (the poller takes a group,
  the dialog always sends FFFFFF).
- Tests: `TestObd2Poller` 32 (1 more): only the two calls send a clear, one ECU and functional, pending then refused,
  a timeout, another tester's 44 ignored, UDS with every code and one group, polling and reads never clearing.
  `TestObd2Window` 29 (1 more): targets and their names and warnings, the dialog sending nothing until confirmed,
  the answers shown, the re-read, askToClear's refusals and choices, listen-only. `TestDashboard` 130 (1 more): which
  rows can be cleared and what the list passes on.

### Phase 6: widget pack (merged)

The widgets suggested alongside phase 5, in three parts by how much new plumbing they need. Each widget is one
Add menu entry, a type in the properties dialog, a `.sdash` type name, help text and tests. Question 5 can add to
or trim this list.

#### 6a: reverse-engineering widgets (`dashboard-phase6a-re`, merged 2026-12-05 as #33)

These look at messages rather than DBC signals, so the hub gets **raw message subscriptions**: a message (ID and
bus) instead of a `SignalRef`. For each, the hub keeps the latest payload, the one before it, when each bit last
changed, and the recent frame times. They follow live frames, reloads and log review like signals do. A message
works whether or not any DBC describes it, which matters most on an unknown bus.

- **Raw message** (`rawmessage`): the payload as hex bytes, or as a grid of bits for up to 64 bytes (CAN FD).
  Changed bits light up and fade over a second or two, so you can watch which bits move when you press a button.
  When a loaded DBC has the message, its signals are drawn as coloured bit ranges with their names. Settings: hex
  or bits, how long the fade lasts, byte order of the bit grid.
- **Message rate** (`msgrate`): frames per second, the average period, jitter (spread of the period) and the
  longest gap, over its time window. It turns **missing** (red) when no frame has come for N periods, which catches
  a dead ECU. Phase 5's triggers get a matching condition: "message missing".
- **Bit flags** (`flags`): one signal's bits, or several one-bit signals, as a grid of small lamps with labels.
  Labels come from the DBC (one-bit signal names, or value-table entries), or are typed per bit. Settings: lit
  colour, whether a bit is active when 1 or when 0, columns. For fault and status words without 16 indicators.
- Tests: raw subscriptions (latest bytes, change times, rate figures, a reload giving the same figures as live
  frames, review at the cursor), each widget painted, settings round trip.

**As built (2026-12-05):**

- The hub keeps a `MessageRef` (ID, and a bus or any bus) per raw subscription, counted like signals: the latest
  payload and the one before, per bit the frame time and hub-clock time it last changed, and frame times over the
  longest window asked for. Live frames, reloads and log review all go through the same code: a reload or review
  replays the list's frames for those IDs in order (clock jumps included), so it gives exactly what live frames
  would have. Change times go by the hub clock for live frames and by frame time otherwise.
- **Message rate:** frames per second (gaps since the first frame until the window is full), average period,
  jitter (standard deviation of the gaps), longest gap including the time since the last frame. **Missing** is
  judged in frame time (no frame for N periods while other frames come); a bus that goes quiet altogether greys
  the widget as stale instead. The period is the average seen, or one the user types.
- **Raw message:** bits (default) or hex; the DBC overlay uses the first loaded file on the message's bus, with
  Motorola bits walked the way `Utility::processIntegerSignal` does, multiplexed signals when the latest frame
  carries them, and FlexRay DBCs shifted past their cycle byte.
- **Bit flags:** one signal of several bits (a lamp per bit; labels from the value table's entry for that bit's
  value), or several signals (a lamp each, lit when not 0); typed labels, active low, lamps per row, lit colour.
- **Message picker:** DBC messages plus every ID in the frame list with the buses it was seen on, or a typed ID.
- **Trigger "message missing"** (`"condition": "missing"`): ID, bus, periods, expected period. It flashes the raw
  message and message rate widgets showing the message. Find in Log works on it.
- Tests: `TestDashboard` 110 (12 more): `MessageRef` and settings round trips; raw messages (bytes, buses, change
  times live and from a log); rate figures and jitter; reload equal to live, review at the cursor, a clock jump;
  DBC bit layout (Intel, Motorola, multiplexed, the file's bus); the missing trigger; each widget's figures and
  painting at several sizes (64-byte CAN FD too); the picker, Properties rows and the trigger dialog; the window
  (add, flash, save and reopen, removal). A screenshot, `dashboard-re.png`.

#### 6b: analysis widgets (`dashboard-phase6b-analysis`, merged 2026-12-05 as #34)

These need nothing new in the hub beyond the history it keeps already.

- **Cell grid** (`cells`): many similar signals, such as 96 cell voltages or 24 temperatures, as rows of small
  bars. A header shows min, max, average and spread, the lowest and highest cells are highlighted, and zones colour
  the bars. Signals are added by **pattern** (`Cell_V_*`, or every signal of a message and its multiplexed
  values) instead of one at a time, and sorted by the number in their names. For battery packs, where a table of 96
  rows doesn't work.
- **XY plot** (`xy`): one signal against another (torque against RPM, current against voltage), with each point
  paired the way derived signals pair inputs (each new value with the other's latest). A trail of the last N
  seconds fades out, the newest point is marked, and the axes are fixed or fitted. Drawn with QCustomPlot
  (`QCPCurve`). For operating points and efficiency maps.
- **State timeline** (`timeline`): value-table signals (gear, contactor state, BMS state) as coloured bands over the
  last N seconds, one row per signal, each band labelled with its value-table name. Colours come from the zones, or
  else a fixed palette per value. Clicking a band reviews that moment. States read better this way than on a line
  graph.
- **Histogram** (`histogram`): how often a signal had each value over its time: bins fitted to the data or a fixed
  width, with the current value marked. For temperature, speed or current distributions.
- Tests: pattern matching and sorting, cell statistics, XY pairing and trail trimming, timeline bands from history,
  histogram bins, each widget painted, settings round trip.

**As built (2026-12-05):**

- All four are drawn with QPainter in `dashboard/dashanalysis.*`, not QCustomPlot: a trail whose segments fade
  one by one, and bands with labels inside, are simpler to draw directly, and nothing needs QCustomPlot's zoom.
- **Patterns** (`matchSignals` in `signalref.*`): `Signal`, or `Message.Signal` split at the last dot, with `*` and
  `?`, case ignored, over every loaded file and message; sorted naturally by signal name (then message). A pattern
  from one signal (`patternFor`) turns its last number into `*`, or is `Message.*` when it has none. The grid keeps
  the pattern (`"pattern"`) and the explicit list it gave, so a reopened file shows the same cells even if a DBC
  changes; Find in Properties expands it again. Multiplexed values aren't expanded separately: each multiplexed
  signal in the DBC is one cell.
- **Cell grid:** min (blue outline), max (red), average and spread; bars fitted to the values seen (min − ½ spread to
  max + ¼ spread) unless a range is set; cells per row fitted (cells a little taller than wide) or set
  (`"columns"`). Its title is the pattern and the cell count. It keeps no history.
- **XY plot:** the two histories merged by frame time, a frame changing both giving one point; trail of
  `"seconds"` (10 by default), older segments fainter; newest point red with its values; fixed X (`"xMin"`,
  `"xMax"`) and Y (`"min"`, `"max"`) ranges or fitted. Reviewing shows the trail up to the moment.
- **State timeline:** equal consecutive values merge into a band; labels from the value table (raw value worked
  back through factor and offset) or the number; zone colours or a 10-colour palette by value; the axis in seconds
  from now; a click reviews that moment (not in edit mode).
- **Histogram:** bins fitted (√n bins, 5 to 40, a 1/2/5 width, no finer than the signal's step and a whole number of
  steps, centred on values when one step wide) or a set width (`"binWidth"`), at most 200 bins.
- Tests: `TestDashboard` 119 (9 more): pattern matching, natural sort and patterns from a signal; cell statistics,
  bar range and columns; XY pairing, trail trimming, ranges and review; timeline bands, labels, colours, clipping,
  review and a click; histogram bin widths and bins; the Properties rows and settings round trip; the window (add,
  drop, save and reopen). A screenshot, `dashboard-analysis.png`.

#### 6c: smaller additions (`dashboard-phase6c-polish`, merged 2026-12-05 as #35)

- **Label** (`label`): text with no signal, for headings and notes on a page (size, alignment, colour). The first
  widget without a signal, so the properties dialog stops requiring one for this type.
- **Sparkline** in the value widget: an optional small line of the last N seconds under the number.
- **Several needles** on a gauge: two or three signals on one dial (actual and target, for example), each needle
  its own colour, with a legend.
- **Compass** (`compass`): a dial that wraps at 360°, for heading or steering angle.
- Tests: each painted at several sizes; the label with no signal saved and reopened; several needles easing.

**As built (2026-12-05):**

- **Label** (`label`, in `dashboard/dashextras.*`): `"text"`, `"textSize"` (0 or absent: the largest size at which
  the wrapped text fits, up to 200 px), `"align"` (`left`, `right`, else centred), `"textColour"` (absent: the
  theme's). No frame and no background, so it sits on the page. The DTC list and event log were already without a
  signal; Properties now hides the signal, bus, title, number and zone rows for a label too. Adding one opens
  Properties straight away.
- **Sparkline** (`"sparkline": true` on a value): the value widget holds hub history for `"seconds"` (30 by
  default) only while it's on; drawn as steps (each value holds until the next, the last until now) under the
  number, spanning the lowest to highest value seen, centred on the moment when reviewing.
  `DashWidget::keepsHistory(config)` covers it, so Properties reloads history when it's turned on.
- **Several needles:** a gauge's `signalRefs` hold up to three signals (more are kept but not drawn). Needles two and
  three are orange and blue, slimmer, under the first; each eases on its own. A legend under the dial gives each
  name and value, on one line or a line each. Properties has a "More needles" row with Choose/Clear for two;
  dropping signals on a gauge adds needles up to three. Colours are fixed rather than set per needle.
- **Compass** (`compass`, `dashextras.*`): 0 at the top, clockwise; the value wrapped into 0-360 for the needle,
  shown as it is in the number. Easing takes the short way round (the target moved by whole turns to within 180°
  of the needle). Zones are drawn in degrees clockwise from their From. `"compassPoints"` (default true) labels
  N/E/S/W, else degrees every 30.
- Tests: `TestDashboard` 125 (6 more): the label's text fitting, alignment, save and reopen, Properties rows and a
  value turned into a label; compass wrapping, point names, the short way across north, a steering angle past a
  turn; three needles easing apart, colours, the fourth ignored, Properties and dropping signals; sparkline span,
  points, review and the hub releasing history; settings round trips. A screenshot, `dashboard-polish.png`.

### Phase 7: controls that send frames (decided 2026-12-06: build it, encoder first)

Buttons, toggles, sliders and number boxes on the dashboard that write values into a DBC message and send it, for
bench work. **These send frames to a real bus**, which nothing else on the dashboard does, so the parts land one at
a time, each its own branch and PR into `fork-ci`.

The user's answers (question 10, 2026-12-06):

- **Build it, encoder first.** The DBC signal encoder is a PR of its own (7a); the controls come after it.
- **First jobs: all four.** Switch things on and off; set a target value; keep an ECU awake with a periodic message;
  momentary commands (a value while pressed, another on release).
- **Safety as planned.** An Arm switch that is off every time the window opens, a coloured bar while armed, a
  confirmation per control (on by default, can be turned off per control), rate limits, and every frame sent in the
  event log.
- **Buses: CAN and CAN FD.** A message the DBC marks as CAN FD goes out as an FD frame (with bit rate switching
  when the DBC says so). LIN and FlexRay aren't part of phase 7.

Rules for all of phase 7:

- Sends go through `CANConManager::sendFrame` on the bus the control names. No hidden defaults: a control without
  a bus, message and signal can't be armed.
- Nothing sends while disarmed. Disarming, closing the window, loading another `.sdash` file, entering edit mode
  and losing the connection all disarm and stop periodic sending. The armed state is never saved.
- A bus that is listen-only, or not open, refuses to send, and the control says why.
- Triggers still can't send frames. "When X, send Y" would be a later, separately designed step, if ever.

#### 7a: DBC signal encoder (`dbc-signal-encoder`, merged 2026-12-06 as #39)

SavvyCAN decodes signals but can't write them into a payload. The encoder is the exact inverse of
`DBC_SIGNAL::processAsDouble` and `Utility::processIntegerSignal`, so a value encoded then decoded comes back the
same (to the signal's resolution).

- `dbc/dbc_encode.h/.cpp`: encode a physical value into a payload for one signal, leaving every other bit as it
  was. Intel and Motorola byte order, with the same start-bit numbering the decoder uses; signed (two's complement)
  and unsigned; 1 to 64 bits; single and double floats.
- `raw = round((value - offset) / factor)`. A value outside what the bits can hold is refused with a reason
  ("300 is over the 255 that 8 bits hold at factor 1"), never wrapped. A value outside the DBC's min/max is
  allowed but reported, since many DBCs have min/max wrong or 0/0.
- Value names: a name from the signal's value table ("On", "Auto") encodes as its raw value.
- Multiplexed signals: encoding one also sets its multiplexor (and, with extended multiplexing, each multiplexor up
  the chain) to a value that selects it. A signal no multiplexor value can select is refused.
- The payload is grown to the message's DBC length (up to 64 bytes for CAN FD) with zeros, never shrunk.
- String signals aren't encoded (the decoder doesn't decode them either).
- Floats: the decoder reads float signals as Motorola whatever the DBC says. 7a checks this against a log with a
  float signal; if the decoder is wrong it's fixed in the same PR (a decoding change, called out in the PR), and
  the encoder matches the fixed decoder.
- Start values: the message's other signals can be filled from the DBC's `GenSigStartValue` attributes (raw values)
  or 0, for 7b.
- Tests (a new `TestDbcEncode`): every byte order, sign and size at its limits, start bits that cross bytes and the
  64-byte end of an FD frame, factors and offsets that need rounding, refusals, multiplexors, and a round trip over
  frames from the test logs: decode every signal, encode the values into a zeroed payload, and the covered bits
  match the original frame.

**As built (2026-12-06):**

- `dbc/dbc_encode.h/.cpp` (namespace `DbcEncode`): `writeBits` (the decoder's walk, writing; refuses a bit past
  the end and leaves the payload alone), `lastByte`, `bitsUsed`, `rawForValue` (round, refuse with a reason such as
  "300 is outside what Fan can hold in 8 bits (0 to 255)", warn outside the DBC's min/max unless that is 0/0),
  `rawForName` (value table, case ignored), `encodeRaw`, `encode`, `encodeName` and `startPayload`. Nothing in it
  sends. `DBC_SIGNAL::multiplexRanges()` is new, for the multiplexor values.
- Multiplexors take the lowest value that selects the signal, up the chain for extended multiplexing; a loop in
  the DBC (more than 16 levels) and a value the multiplexor can't hold are refused.
- The payload grows to the message's DBC length and to the signal's last byte (up to 256 bytes), never shrinks.
- Raw integers over 2^53 can't pass through a double exactly: `encodeRaw` takes the raw bits for those (the Leaf
  DBC's 64-bit security IDs).
- **Decoder fixed:** `processAsDouble` (graphs, gauges, the dashboard) read every float signal as Motorola;
  `processAsText` already used the signal's byte order. Both now agree, so Intel floats show the right value
  everywhere. Motorola floats decode as before. The float length checks now use the signal's last byte.
- **Decoder fixed:** `Utility::processIntegerSignal` shifted by 64 for a negative 64-bit signed value (undefined
  behaviour, caught by UBSan in the new tests).
- **Loader fixed:** a signal attribute (`BA_ "GenSigStartValue" SG_ 512 Speed 1234;`) was stored as the signal's
  name read as a value, so numbers loaded as 0 and were saved back as 0. It now takes the value, which may be
  negative or have decimals.
- Not done here: `startPayload` takes the file's attribute default as an argument; 7b looks it up in the
  `DBCFile`.
- Tests: `TestDbcEncode` 17: layouts worked out by hand; every start bit and size (1 to 64) in both byte orders in
  8 and 64-byte payloads against the decoder, with no other bit changed; refusals; rounding with factors and
  offsets (also negative); integer, signed and 64-bit ranges; the min/max warning; floats in both byte orders
  against the IEEE 754 bytes (and `processAsText`); value names; simple and extended multiplexing; payload length;
  signal attributes loading; start values; and a round trip over every signal of the three example DBCs
  (`examples/`) with pseudo-random payloads, since the test logs aren't checked in.

#### 7b: arming, the sender, buttons and toggles (`dashboard-phase7b-controls`, merged 2026-12-06 as #40)

- `dashboard/dashsender.*`: the one place the dashboard sends from. It holds the armed state, applies the rate
  limits (per control, default 10 frames a second; for the dashboard, 50), builds each frame, sends it, and writes
  a line to the event log ("sent 0x3B4 FanRequest = On on bus 0").
- **What gets sent:** the message's ID, ID type, length and FD/BRS from the DBC; the control's signal set by the
  encoder; the message's other signals keep the bytes of the last frame of that message seen on that bus. If none
  has been seen, they use the DBC's start values or 0, and the properties dialog says which ("no frame of this
  message seen yet: other signals will be 0").
- **Arm switch:** in the dashboard toolbar, off on every open. While armed, a coloured bar across the window says
  "Controls armed: frames will be sent on bus 0" (every bus a control uses).
- **Button** (`button`): sends a value on click; with a release value set, it sends the press value while pressed
  and the release value on release (momentary commands).
- **Toggle** (`toggle`): two values (off and on, from the value table when there is one), sends on each change.
- Each control shows the value it last sent and when, and a confirmation ("Send FanRequest = On to 0x3B4 on bus
  0?") unless turned off for that control.
- Disabled while disarmed or in edit mode. In log review and playback (no live connection) they can't be armed.
- `.sdash`: the controls' settings are saved; the armed state isn't.
- Tests: frames built from the last seen frame and from start values, the rate limits, arming and every way of
  disarming, refusal on a listen-only bus and with no connection, confirmations, the event log lines, FD frames,
  save and reload; a fake connection collects what's sent, so nothing reaches a bus.

**As built (2026-12-06):**

- `dashboard/dashsender.*` (`DashSender`, one per window): `build()` (a frame, without sending), `send()` (armed,
  `problem()`, rate limits, build, the window's send function, an event), `problem()` (no bus, a derived or text
  signal, not in the DBC, no send function, the bus check), `busProblem()`, `messageFor()` (the message whose last
  frame the other signals come from), `baseText()`, `confirm()` with "asked since armed" for held buttons. Values
  are a value-table name (case ignored) or a number (C locale, then the system's). The frame: ID, extended, bus,
  CAN FD when the DBC says so or the payload is over 8 bytes (padded to 12, 16, 20, 24, 32, 48 or 64), BRS from the
  DBC. Start values use the file's `GenSigStartValue` default when a signal has none of its own.
- Rate limits over the last second: 10 per control, 50 for the dashboard. A held button's release passes both.
- `SignalHub::addControlEvent` / `controlEvents()` (the last 1000, at the newest frame's time): "Controls armed",
  "Gear button: sent Gear = Reverse in 0x100 on bus 0", "Controls disarmed: edit mode". The event log lists them
  (purple for "sent"), on by default, with a "Frames the controls send, and arming" box in Properties.
- `dashboard/dashcontrols.*`: `ControlWidget` (the sender, watching the message through the hub's raw message
  subscriptions so the last frame is known, `blockedText()`, `statusText()`, `sendValue()`, the confirmation text
  with the frame's ID and where the other signals come from), `ButtonWidget` (`button`: `click()` once, or `press()`
  / `release()` when it has a release value; let go outside the widget still sends the release) and
  `ToggleWidget` (`toggle`: the value it last sent and the value on the bus). A double-click outside edit mode
  doesn't open Properties.
- Confirmations: on by default; a click or toggle asks every time, a held button once per arming (the press that
  asks doesn't send). Refused: nothing sent, the toggle stays as it was.
- The window: **Arm Controls** in the toolbar (enabled with a control on any page), a red bar with the buses and a
  **Disarm** button. `setControlsArmed()` refuses in edit mode, log review, paused, with no controls or no send
  function, and says why in the status line. Disarmed by: edit mode, hiding the window, `setDashLayout` (New, Open),
  pause, log review (including the frame list's double-click), changing a control, deleting the last control,
  `connectionsChanged()` when a control's bus can't send. Held buttons send their release first.
- Adding a button or toggle: the bus starts as the DBC file's (a control needs a bus of its own; Properties refuses
  "Same as its DBC file"), not stale-tagged, a toggle takes the value table's names for 0 and 1, and Properties
  opens. Properties checks each value with the encoder ("300 is outside what Gear can hold in 8 bits (0 to 255)").
- MainWindow: the send function is `CANConManager::sendFrame`; the bus check says "No connection has bus 2", "The
  connection for bus 1 isn't connected", "Bus 1 is turned off in the connection settings" or "Bus 1 is
  listen-only"; `connectionStatusUpdated` calls `connectionsChanged()`.
- Tests: `TestDashboard` 140 (10 more): settings and the file, frames from zeros, the last frame seen and start
  values, multiplexed, CAN FD and extended IDs, refusals, rate limits, the event log, the button (click, confirm,
  held, let go outside, disarm while held, asked again after re-arming), the toggle, arming and every way of
  disarming, the properties dialog, and a screenshot (`dashboard-controls.png`).

#### 7c: sliders, number boxes and keep-alive (`dashboard-phase7c-values`, merged 2026-12-06 as #41)

- **Slider** (`slider`) and **number box** (`numberbox`): range from the signal's min/max (or set by hand), a step,
  and either send on release or send at a set rate while held.
- **Keep-alive** (`periodic`): sends a message every N ms while armed (an ECU wake-up or network message on the
  bench), with its signals set from the properties dialog. Shows a running count. Stops on disarm, closing the
  window, edit mode and losing the connection; counts against the dashboard rate limit.
- Open question for 7c: an ECU that checks a rolling counter or checksum in the message it needs to stay awake.
  Not handled unless a bench job needs it; a "counter" signal that goes up by one on each send would be the first
  step.
- Tests: values clamped to the range and step, send on release and while held at the right rate, periodic timing
  and every way it stops, save and reload.

As built (2026-12-06, from `f263cbf`):

- `DashSender`: a request can set more signals of the same message in one frame (`ControlSend::more`), a blank
  value can keep the base's (`blankKeepsBase`), and a caller can log for itself (`logEach`). `ControlFrame` gained
  `assignments` ("Gear = Drive, RPM = 1000 rpm", now what the event log shows) and `heldBack` (refused by a rate
  limit). A frame that sets nothing is logged as "sent 0x100 (the last frame seen) on bus 0".
- `dashboard/dashcontrols.*`: `ValueControlWidget` (range from the widget or the DBC, step from the widget or the
  DBC's factor, snapping from the bottom of the range, follows the bus value until set; `beginHold` / `holdTick` /
  `endHold` / `sendNow`), `SliderWidget` (`slider`) and `NumberBoxWidget` (`numberbox`: - and + step it, a click on
  the number types one). Sending while held: the hold rate (1 to 10 a second; 10 is a control's limit), asked once
  per arming like a held button, and the last value sent once more when let go (as a release, so no rate limit
  holds it back) if the last tick didn't send it. Once when let go: asks every time; refused, it goes back to the
  value it last sent.
- `KeepAliveWidget` (`periodic`): its signals are a list (`takesSignalList`), all in one message, with a value
  each (`"values"`; blank keeps the base's). A click starts it (asking first if set) and stops it. It stops on
  disarm, a change to its settings, removal, and a frame the connection won't take; a frame held back by a rate
  limit is counted and skipped. Interval 100 ms to 60 s (100 ms: a control's 10 a second).
- **Deliberate change from "every frame sent in the event log":** a keep-alive logs starting (with its values) and
  stopping (frames sent, held back, and why) instead of each frame. At 2 to 10 frames a second each line would push
  the triggers and DTCs out of the log (it keeps the newest `MaxHits` lines). Sliders and number boxes log every
  frame, held or not.
- Settings: `step`, `sendWhileHeld`, `holdRate`, `intervalMs`, `values`; `isControl()` covers the new types.
  Properties: Step, Sends, While held, Every, a Values table, Range for sliders and number boxes, and checks that
  both ends of the range, and every keep-alive value, are values the signal can hold.
- Rolling counter added afterwards (`keepalive-counter`): a keep-alive value of `counter` goes up one step (the
  factor) per frame sent, over the DBC's range or else the signal's bits, wrapping; reset on each start; a frame
  held back or refused doesn't advance it. Checksums are still not done: they're each ECU's own algorithm (XOR,
  sum, CRC8 variants, VW-style CRCs with a per-message byte), so they wait for a bench ECU that needs one.
- Tests: `TestDashboard` 147 (7 more): settings and the file, several signals in one frame, the slider (range,
  step, follows the bus, drag and let go, refused, held with the timer, disarm), the number box (steps, typing,
  clamping, held), the keep-alive (asks, starts, counts, timer, edit mode stops it, rate limit, connection refusing
  a frame), the properties dialog, and a screenshot (`dashboard-value-controls.png`).

Testing on hardware (section 7): the T2-CANFD bench with a second adapter listening (`tools/canfd_bench.py`) for
classic and FD frames and the rate limits, then the HVAC bench's CAN side.

Not planned: signal values in the Send Frames window (it could use 7a's encoder later, as its own PR).

### Phase 8: layouts written by AI (`dashboard-ai-layouts`)

Asked for on 2026-12-06: a way for any AI (Claude, ChatGPT, a local model) to write dashboards. Chosen over an MCP
server: a written format, the signals as text to paste into a chat, and a forgiving import for what comes back. It
works with any chat and needs nothing running beside SavvyCAN.

As built (2026-12-06, from `de68944`, rebased onto `0c1ba44`):

- **The format, written down:** `docs/sdash-format.md` (top level, pages and grid, signal and message references,
  colours and zones, every widget type with its settings, defaults and ranges, derived signals, triggers, DTC
  settings, what Open and Paste Layout do) and `docs/sdash.schema.json` (JSON Schema draft 2020-12, a settings block
  per type). Four examples in `docs/sdash-examples/` use all 23 widget types between them.
- **Copy Signal List for AI** (Dashboard menu, and Options in the dashboard window): a one-paragraph preamble (the
  spec's address, the file skeleton, the widget types, the grid rule, "controls only when asked"), then each DBC
  file with its bus, each message (name, ID, std/ext, length, CAN or CAN FD) and each signal (unit, DBC range, value
  names, multiplexor or `mux=N of Mux`, comment). The window adds its derived signals. `DashAi::signalListText` in
  `dashboard/dashimport.*`.
- **Paste Layout...** (Options, and the Dashboard menu): `PasteLayoutDialog` (`dashboard/pastelayoutdialog.*`) takes
  the clipboard or typed JSON and shows `DashLayoutImport`'s report before anything changes; Apply adds the result
  as new pages (names kept apart, derived signals and triggers joined, the dashboard's kept on a name clash) or
  replaces the dashboard (asking to save first). Controls are listed and arrive disarmed; pasting disarms.
- `DashLayoutImport` (`dashboard/dashimport.*`): accepts a whole file, a page, a list of pages, a list of widgets or
  one widget, inside a Markdown fence or with prose around it, and with trailing commas. It fills in format,
  version, sizes and places; matches types (`"Bit Flags"`, `"keep-alive"`) and signal names without regard to case,
  fills in file and message for a unique name or `Message.Signal`, finds a signal under the right message when the
  given one is wrong, and names the closest signal when there is none; moves overlapping or off-grid widgets with
  `DashGrid::findFreeSpot` (widgets with a valid place keep it, in order); puts right values in the wrong form,
  merges a nested `"extra"`, takes `color` and `"range": [a, b]`; keeps unknown keys and names them; ties derived
  and trigger formulas with `DerivedSignalsDialog::bindInputs`; gives a control without a bus its DBC file's bus.
  The settings table per type (`DashAi::settingKeys`) follows what the Properties dialog shows for each type.
- Tests: `TestDashboard` 156 (8 more): the examples load with `DashLayout::fromJson` and import with nothing to
  repair; the schema's types equal `DashWidget::types()` and each type's settings equal `DashAi::settingKeys`; the
  spec has a section for every type; the signal list (multiplexing, CAN FD, 29-bit, value names, derived) and Copy
  Signal List; each input shape and error; signal matching; every repair; controls, buses and formulas; adding and
  replacing in the window, the dialog, and Paste Layout... end to end.

Possible later step: an MCP server, so an AI client could read the signal list and write layouts straight into a
running SavvyCAN without copy and paste. Not built: it needs a server running beside SavvyCAN and only helps clients
that speak MCP; the spec, schema and import above are what it would use.

### Phase 9: the dashboard brings its OBD-II polling with it (merged)

Asked for on 2026-12-06 after the Astra J test: the dashboard's DTC list stayed empty until DTC reading was started by
hand in the OBD-II Poller, and UDS reply IDs had to be typed in the poller and again in DTC Settings. The full plan
is in [`docs/dashboard-poller-plan.md`](dashboard-poller-plan.md). In short:

- **9a, the link** (`dashboard-poller-link`): `Obd2Window` reports its state to the dashboard through MainWindow; the
  poller's UDS ECU reply IDs are read by the DTC list at run time, on the poller's bus, not saved, and shown in DTC
  Settings; hints when a DTC list's source filter hides what the poller reads.
- **9b, Read DTCs from the dashboard** (`dashboard-read-dtcs`): in the DTC list's right-click menu (also on empty
  space) and its empty state; the poller sends, discovering first if it has to, as Clear Codes already works.
- **9c, the poll set in the file** (`dashboard-poll-set`): a new top-level `obd2` key in the `.obd` shape; on Open a
  bar offers Start Polling, Load Only or Not Now, with "always start this file's polling on this computer" kept in
  the user's settings (never in the file); Add to Current Poll or Replace when the poller already runs; closing the
  dashboard stops a poll it started; Options > OBD-II Polling....
- **9d, hints and the poll set from the layout** (`dashboard-poll-hints`): `PID_xx_` signals of the poller's OBD DBC
  map back to (bus, ECU, PID); "not polled" tags and Poll Them; "nothing is asking for codes".
- **9e, AI** (`dashboard-poll-ai`): Copy Signal List for AI mentions `obd2`; Paste Layout reads it forgivingly and
  never starts polling. **9f** (optional): Make OBD DBC from the dashboard.

Safety: the dashboard still sends nothing; the poller's allowlist (Mode 01/03/07/09/0A, UDS 19 02) is unchanged;
clearing stays a confirmed action in the poller; triggers never start polling. Starting a poll counts as sending, so
it needs a click or the user's own remembered choice for that file and poll set.


---

## 6. Risks

| Risk | How it's handled |
|---|---|
| Stale `DBC_SIGNAL *` after a DBC is removed or edited | Signals are stored by name and looked up again at the start of every batch; the hub uses a pointer only within the call that found it |
| A big log loaded with `-2` freezes the GUI | Backwards walk that stops once every signal has a value and the longest graph window is covered |
| Many widgets slow repaint | Repaint only widgets whose value changed or that are animating; graphs replot at most 10 times a second |
| 4 Hz looks choppy | Needle easing in phase 2; Options > Fast Updates in phase 4 |
| A bad derived-signal formula hangs or crashes the GUI | Our own parser instead of a script engine: no loops or calls, nesting limited to 200 levels, results that aren't numbers ignored |
| Fast updates use more CPU on a busy bus | Off by default; repaints follow the 33 ms animation step and graphs replot at most 10 times a second either way. Not yet measured on a real bus |
| Same message name in two DBCs, or the same DBC on two buses | `SignalRef` includes the file and bus, and lookup uses the bus-aware `findMessage` |
| Small screens | The grid scales with the window; `WindowFit::fitToScreen()` on first open |
| Light and dark themes | Colours come from the palette; zone colours are the only fixed ones |

---

## 7. Testing on hardware

None of this has been done yet. A Windows build from `fork-ci` is enough for all of it.

- Bench: the E90 HVAC LIN/CAN setup with its DBC; gauges for blower and flap positions, indicators for AC state.
  Then the same with Options > Fast Updates on: smoother, and is the CPU use acceptable?
- Loaded log: an OBD-II log with the generated OBD DBC (speed, RPM, coolant) to check `-2` loading and graphs.
  Then log review: double-click frames in the frame list and click the dashboard's graphs; the values and the
  selected frame should agree.
- Playback: play the same log with and without a connection open; graphs should restart with the playback.
- CAN FD: a signal past byte 8 on the T2-CANFD bench (`tools/canfd_bench.py`) to check FD frames decode.
- Derived signals: a formula over two signals of one message (one value per frame), and one over two messages.
- An old dashboard: a `.sdash` file saved by phase 1 to 3 opens unchanged.

---

## 8. Open questions for the user

Questions 1 to 4 were never answered; phase 4 settled them with defaults, which the user can still change.

1. ~~Is 4 updates a second enough?~~ Settled: Options > Fast Updates, off by default.
2. ~~Is log review wanted?~~ Settled: built, following the time cursor (on by default).
3. ~~Derived signals?~~ Settled: built in phase 4.
4. ~~One window with pages, or several?~~ Settled for now: one window with pages.
5. **Still open:** any widget types missing? Phase 5 adds the DTC list and event log, and phase 6 has twelve more
   (section 5). Anything else named here joins phase 6; anything in phase 6 you don't need can be dropped.

For phase 5 (answered 2026-12-04):

6. ~~Which diagnostics?~~ **OBD-II and UDS first**; J1939 and KWP2000 later (5e).
7. ~~Clearing DTCs?~~ **Later**, as a separate, confirmed action (5f).
8. ~~Alert sound?~~ **Banner and flash, with an option for sound** (5b).
9. ~~Descriptions?~~ **A CSV** (built in 5a).

For phases 6 and 7:

10. ~~Controls that send frames (phase 7)?~~ **Yes, encoder first** (answered 2026-12-06): all four bench jobs
    (on/off, target values, keep-alive, momentary), safety as planned, CAN and CAN FD. See phase 7 in section 5.
11. ~~Order within phase 6?~~ Settled: 6a, 6b, then 6c, all merged.

For phase 9 (answered 2026-12-06): twelve questions in `docs/dashboard-poller-plan.md` section 10, all answered as recommended.

---

## 9. Next steps

In order:

1. **Try it on hardware and on Windows** (section 7). This is the one thing standing between "built and tested
   in Docker" and done. Anything found becomes a fix PR into `fork-ci`.
2. **Phase 5 (merged):** try it on a car: the OBD-II Poller reading codes, with the dashboard's DTC list and a
   DTC trigger watching; then clearing a code set on purpose (a sensor unplugged). J1939 needs a truck, a J1939
   log or a test log made on the CAN bench.
3. **Phase 6 (merged):** try the widgets on a live bus (press buttons with a Raw Message open, pull an ECU's fuse
   with a Message Rate open, watch a pack's cells on a Cell Grid).
4. **Phase 7 (decided):** 7a, 7b and 7c merged: phase 7 is done. Then try them on the CAN FD bench (section 7).
5. **Phase 8 (merged):** ask an AI or two for layouts from a real DBC's signal list and paste them; anything the
   import should forgive and doesn't becomes a fix. An MCP server stays a possible later step (phase 8).
6. **Phase 9 (merged):** try it on a car: open a `.sdash` with an `obd2` poll set and start polling from the
   bar, Read DTCs from the DTC list, and Make DBC... for a dashboard whose OBD DBC isn't loaded.
7. **Tidy up:** delete the merged branches of phases 1 to 6 (`dashboard-phase1` to `dashboard-phase6c-polish`,
   `obd2-dtc-polling`, `obd2-uds-dtcs`, `obd2-dtc-clear`; GitHub and local) and their worktrees.

Follow-ups left out on purpose, each small enough for its own PR if wanted:

- **A time scrubber** (asked for 2026-12-06): a slider or expandable strip along the bottom of the dashboard for
  dragging through the log by time, with a **Live** lock that follows the newest frame.
  - It builds on log review (phase 4).
  - Capture and continuous logging aren't affected: scrubbing only reads the frame list.
  - What has to change: today new frames end a review at once (`DashboardWindow::updatedFrames`). Scrubbing while
    a capture runs needs review to hold until Live is pressed again.
  - Each step rescans the frame list (`reviewFrames`), which is slow on a list of millions of frames, so it needs
    a time index.
  - It can only reach back as far as the frame list holds (Main/MaximumFrames, after which old frames roll off).
  - It should use the steady clock of `dashboard-clock-fix`, so stray timestamps and clock jumps don't stretch
    the slider.

- A derived signal that uses another derived signal (needs an evaluation order and a loop check).
- Clearing J1939 (DM3/DM11) and KWP2000 codes; choosing one UDS group in the clear dialog (5f).
- A click on a dashboard graph moves the main frame list, but not graph or flow windows. Forwarding it would
  mean MainWindow passing its own `sendCenterTimeID` on, which changes how those windows sync with each other.
  Built in `dashboard-click-forward` with a signal of its own instead (`MainWindow::dashboardCenterTimeID`).
- Several Dashboard windows at once (question 4), if one window with pages turns out not to be enough.
- UDS ECUs with extended addressing (an address byte before the ISO-TP data, as BMW uses) in the OBD-II Poller.
  `ISOTP_HANDLER` would have to write the address byte on requests and flow control. The UDS Scanner and scripting
  share that code, so it needs tests of its own.
- Controls that send frames: written up as phase 7, waiting on a decision (question 10). Triggers in phase 5
  deliberately have no "send a frame" action.
- Upstream: none of this has been offered to collin80/SavvyCAN yet (FORK-CHANGES.md).

Found in passing, not part of the dashboard: `DBCSignalHandler::removeSignal` and `DBCMessageHandler::removeMessage`
called `free()` on objects made with `new` (`dbc/dbchandler.cpp`). Fixed in `dbc-handler-delete-fix` (#42).

Found in the first car test (2026-12-06), outside SavvyCAN's dashboard:
- **The GVRET driver** put received frames on the computer's clock with a time basis set once on connecting, so
  after the adapter's time jumped, sent and received frames were minutes apart. Fixed in `gvret-timestamps` (#50):
  `GvretClock` handles the 32-bit wrap, garbled timestamps and jumps. `gvret-sync-guard` (#57) then ignores time
  sync replies SavvyCAN didn't ask for, the likely cause of the jumps.
- **The T-2CAN-FD firmware** (ESP32RET `t2canfd-board`) gave garbled frames with random IDs and timestamps on an
  unwired bus. Most likely the board ran firmware from before ESP32RET `ce040c2`, which dropped USB output that
  `Serial.write()` didn't take and cut frames. To check on the next car test, after reflashing.
