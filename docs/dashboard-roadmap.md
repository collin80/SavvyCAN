# SavvyCAN signal dashboard: gauges, values and graphs in a window of their own

Scope: a new window where the user lays out widgets (numeric values, gauges, bars, indicators and live graphs),
each showing one or more DBC signals, and saves the layout to a file so it can be opened again with the same DBCs
(Tom-evnut fork). Written against `fork-ci` (2026-11-29). Each phase branches from and merges into `fork-ci`.

---

## 1. Where it stands (2026-11-29)

| Phase | State |
|---|---|
| 1: window, signal hub, value widget, save and load | Built on `dashboard-phase1` (2026-11-29): `TestDashboard` 37/37 under ASan/UBSan in the `savvycan-test:qt6.10` image; not yet tried on Windows or with a live bus |
| 2: gauge, bar and indicator widgets, properties dialog, colour zones | Built on `dashboard-phase2-widgets` (2026-11-29, stacked on phase 1): `TestDashboard` 56/56 under ASan/UBSan; not yet tried on Windows or with a live bus |
| 3: live graph widget, drag and resize edit mode, pages | Built on `dashboard-phase3-layout` (2026-11-29, stacked on phase 2): `TestDashboard` 70/70 under ASan/UBSan; not yet tried on Windows or with a live bus |
| 4: log review (values at the graph cursor), derived signals, faster updates | Built on `dashboard-phase4` (2026-11-29, stacked on phase 3): `TestDashboard` 84/84 under ASan/UBSan; the user said "Start Phase 4" without answering section 8, so it was built with the defaults below. Not yet tried on Windows or with a live bus |

---

## 2. Decisions (proposed)

| Question | Proposal |
|---|---|
| Where values come from | DBC signals only, decoded by the existing `DBC_SIGNAL::processAsDouble()` / `processAsText()`. No new decoding code. Anything a DBC can describe (CAN, CAN FD, the generated OBD-II DBC, FlexRay via `CommFrame`) works |
| How a widget remembers its signal | By name: DBC file name, message name, signal name, bus. Never by `DBC_SIGNAL *`, because those pointers die when a DBC is removed or reloaded (the Signal Viewer has this problem today). Names are looked up again at the start of every batch of frames and every half second (section 4.2) |
| Frame source | `MainWindow::framesUpdated(int)` in phase 1, the same path the Signal Viewer and graph window use, so live capture, loaded logs and playback all work. Filtered or unfiltered list follows the existing `useFiltered` setting |
| How often widgets redraw | Data arrives every 250 ms (the main GUI tick). Widgets repaint on their own timer (about 30 Hz) and gauge needles ease towards the new value, so they don't jump 4 times a second. A faster data path is phase 4 if 4 Hz isn't enough (section 8) |
| Layout | A snap grid. Each widget has a cell position and size in cells. Phase 1 places widgets with a dialog; phase 3 adds drag to move and drag to resize in an edit mode. The grid scales with the window, so a layout works on a laptop and a big monitor |
| Drawing | Custom `QPainter` widgets for value, gauge, bar and indicator; `QCustomPlot` (already in the tree) for graphs. No Qt Charts or QML dependency |
| File format | JSON, extension `.sdash`, with a version number. The last opened dashboard reopens from `QSettings` |
| One window or several | One Dashboard window with pages (tabs) in phase 3. Several windows can come later if wanted |
| Sending frames from the dashboard | Not in this plan. Widgets only display. A button that sends a frame is an outward action and would need its own design |

---

## 3. What SavvyCAN already has

| Need | What exists | Where |
|---|---|---|
| Decode a signal from a frame | `processAsDouble`, `processAsText` (uses value tables), `isSignalInMessage` for multiplexed signals | `dbc/dbc_classes.h` |
| Find the message for a frame on the right bus | `DBCHandler::findMessage(const CommFrame &)` honours each DBC file's associated bus | `dbc/dbchandler.h` |
| Signal range and unit for gauge defaults | `DBC_SIGNAL::min`, `max`, `unitName`, `valList` | `dbc/dbc_classes.h` |
| New frames notification | `framesUpdated(int)`: count of new frames, `-1` cleared, `-2` all frames replaced | `mainwindow.cpp` `tickGUIUpdate()` |
| Every received batch, unthrottled | `CANConManager::framesReceived` (live capture only, not loaded logs) | `connections/canconmanager.h` |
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
| `dashboardwindow.{h,cpp}` | The window: toolbar (New, Open, Save, Add widget, Edit layout, Pause), the page tabs, status line for missing signals |
| `dashboardcanvas.{h,cpp}` | One page: the snap grid, widget placement, edit mode (phase 3) |
| `signalref.{h,cpp}` | `SignalRef` {file, message, signal, bus} and its lookup against `DBCHandler` |
| `signalhub.{h,cpp}` | Decodes frames for the subscribed signals and keeps the latest value and a short history per signal |
| `dashwidget.{h,cpp}` | `DashWidget` base class (signals in the hub, title, stale tag, tooltip, context menu), `ValueWidget`, `DashFormat` helpers (number text, zones, range, ticks), `AnimatedValue` |
| `dashgauges.{h,cpp}` | `GaugeWidget`, `BarWidget`, `IndicatorWidget` (phase 2); the graph widget comes in phase 3 |
| `signalpickerdialog.{h,cpp}` | Tree of DBC files, nodes, messages, signals with a search box; multi-select for graphs |
| `dashwidgetdialog.{h,cpp}` | Properties: signals, title, range, decimals, unit override, colour zones, stale timeout |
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
- A signal can be dragged from the picker straight onto the page in edit mode (phase 3).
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

- **RE Tools > Dashboard** opens or raises the window (`raiseChildWindow`), and `killWindow` on close, as the
  Signal Viewer does.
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

Each item is optional and depends on section 8.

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

---

## 6. Risks

| Risk | How it's handled |
|---|---|
| Stale `DBC_SIGNAL *` after a DBC is removed or edited | Signals are stored by name and looked up again at the start of every batch; the hub uses a pointer only within the call that found it |
| A big log loaded with `-2` freezes the GUI | Backwards walk that stops once every signal has a value and the longest graph window is covered |
| Many widgets slow repaint | Repaint only widgets whose value changed or that are animating; graphs replot at most 10 times a second |
| 4 Hz looks choppy | Needle easing in phase 2; the faster source in phase 4 |
| Same message name in two DBCs, or the same DBC on two buses | `SignalRef` includes the file and bus, and lookup uses the bus-aware `findMessage` |
| Small screens | The grid scales with the window; `WindowFit::fitToScreen()` on first open |
| Light and dark themes | Colours come from the palette; zone colours are the only fixed ones |

---

## 7. Testing on hardware

- Bench: the E90 HVAC LIN/CAN setup with its DBC; gauges for blower and flap positions, indicators for AC state.
- Loaded log: an OBD-II log with the generated OBD DBC (speed, RPM, coolant) to check `-2` loading and graphs.
- CAN FD: a signal past byte 8 on the T2-CANFD bench (`tools/canfd_bench.py`) to check FD frames decode.

---

## 8. Open questions for the user

Phase 4 was built without answers: fast updates are an option (off by default), log review and derived signals are
in, and it stays one window with pages. Question 5 is still open.

1. Is a value update 4 times a second (the main GUI tick) good enough for live use, or is the phase 4 faster
   source needed early (for example for a dashboard in a moving car)?
2. Is log review (values at the graph cursor or playback position) wanted, or is the dashboard only for live
   capture?
3. Derived signals (expressions over other signals): needed, and in which phase?
4. One Dashboard window with pages, or several independent Dashboard windows like the graph window?
5. Any widget types missing from section 4.3 (for example an XY plot, a compass or a text log of value changes)?
