Dashboard
=========

RE Tools > Dashboard shows the live values of DBC signals as numbers, gauges, bars, indicator lamps and graphs laid
out on pages. Pick the signals you want to watch, arrange them, and save the layout to a `.sdash` file so the same
dashboard opens again next time.

The dashboard reads the same frames as the main frame list: live capture, a loaded log, and playback all work. When
"Use filtered frames in sub-windows" is on in the preferences, it reads only the frames the filters let through.


Before You Start
================

Load the DBC files the signals are defined in with File > DBC File Manager, and attach each one to the right bus
there. The dashboard only shows signals from loaded DBC files.


Adding Widgets
==============

1. Click **Add** in the toolbar and pick what to add:
   - **Value**: the number and unit, as large as the space allows.
   - **Gauge**: a round dial with a needle, ticks and the number underneath.
   - **Bar**: a bar filled up to the value, horizontal or vertical, with the number beside it.
   - **Indicator**: a lamp that lights up, for switches, states and warnings.
   - **Graph**: one or more signals over the last 30 seconds (or however long you set), with each signal's current
     value in the legend.
2. Find the signal. The search box matches signal names, message names and comments, so typing part of a name is
   usually enough. Double-click the signal, or select it and click OK.
3. The widget goes into the first free space on the page.

Or drag signals straight onto the page from the **Signals** panel (the Signals button in the toolbar shows and
hides it). Select several with Ctrl or Shift to drag them together:

- dropped on an empty part of the page, each becomes a value there, side by side;
- dropped on a graph, they're added to it as more lines;
- dropped on any other widget, they go into the first free space.

Double-clicking a signal in the panel adds it as a value. The panel keeps up when DBC files are loaded or removed.

A signal with a value table (`VAL_` in the DBC) shows the name of the value, for example `Drive` or `Park`, rather
than the number. Until the first frame with the signal arrives, the widget shows **—**.

Gauge needles and bars slide to each new value instead of jumping. The number always shows the value as it is.


Changing a Widget
=================

Double-click a widget, or right-click it and pick **Properties...**. Only the settings for its type are shown:

- **Type**: turn a value into a gauge, bar, indicator or graph, or back. Its signal, zones and place are kept;
  a graph turned into anything else keeps its first signal.
- **Signal**: click Change... to pick another one.
- **Signals** (graph): Add... and Remove the lines on the graph.
- **Time shown** (graph): how many seconds the graph spans, ending at the newest frame.
- **Bus**: "Same as its DBC file" decodes frames from whatever bus the DBC file is attached to in the DBC File
  Manager. Pick one bus to show the signal from that bus only, for example when the same DBC is used for two buses.
- **Title**: shown at the top. Left empty, it's the signal's name.
- **Decimal places**: Auto works them out from the signal's scale and offset in the DBC, so every step of the
  signal shows. Floating point signals get 3.
- **Unit**: untick Show to hide it, or type another unit to show instead of the DBC's.
- **Range** (gauge, bar): the ends of the dial or bar. "From the DBC" uses the signal's minimum and maximum from the
  DBC; when the DBC leaves both at 0, it uses everything the signal's bits can hold. Untick it to set your own,
  for example 0 to 8000 for engine speed. For a graph, "Auto" fits the vertical axis to the lines on show.
- **Dial sweep** (gauge): how far round the dial goes, from 90° to 330°. 240° is a typical gauge; 180° is a half
  circle.
- **Orientation** (bar): horizontal or vertical. A bar whose range runs from below zero to above it fills from zero.
- **Motion** (gauge, bar): untick to have the needle or bar jump straight to each value.
- **Lit colour** (indicator): the lamp's colour when it has no zones.
- **Value** (indicator): untick to show only the lamp.
- **Colour zones**: ranges of the value with a colour each. See below.
- **Stale after**: the widget turns grey and shows "stale" when no new value has come for this long. Never turns
  this off.
- **Place**: the column, row, width and height on the page's grid, in cells. The page has 12 columns and the cells
  grow and shrink with the window. Two widgets can't share a cell.

Right-click a widget and pick **Duplicate** to add a copy in the first free space, for example to show the same
kind of gauge for another signal, or **Delete** to take it off the page.


Arranging Widgets
=================

Click **Edit Layout** (Ctrl+E) to arrange the page with the mouse. The grid shows, and every widget gets a dashed
outline and a grip in its bottom right corner:

- drag a widget to move it;
- drag its corner grip to make it bigger or smaller.

Widgets snap to the grid and can't be moved onto each other: a widget stays where it last fitted. Two more empty
rows show at the bottom so you can drag widgets further down. Click Edit Layout again when you're done; outside
edit mode, clicks and drags never move anything.


Pages
=====

A dashboard can have several pages, shown as tabs, for example one for the engine and one for the battery.

- Click **+** next to the tabs, or pick Add > Page, to add one.
- Double-click a tab, or right-click it and pick Rename..., to rename it.
- Drag tabs to put the pages in another order.
- Right-click a tab and pick Delete Page to delete it and its widgets. The last page can't be deleted.

New widgets go onto the page on show.


Full Screen
===========

**Full Screen** (F11) fills the screen with the dashboard, for a display on a bench or in a car. Press F11 or Esc
to leave it.

Hover over a widget for the full signal name, its message ID, the time of the last frame it came from and how many
frames it was read from.


Colour Zones
============

A zone is a range of the value (From and To, both included) and a colour. **Add Zone** adds red at the top of the
range first, then amber below it, then green below that; change the numbers and click a colour to pick another.

- **Value**: the number takes the colour of the zone it's in.
- **Gauge**: zones are coloured bands on the dial, and the needle and number take the colour of the zone the value
  is in.
- **Bar**: zones are shown faintly along the bar, and the bar fills in the colour of the zone the value is in.
- **Indicator**: without zones, the lamp lights in its lit colour whenever the value isn't 0. With zones, it lights
  in the colour of the zone the value is in, and stays dark outside every zone. For one value of a value table,
  make From and To the same: for example 3 to 3 in green for `Drive`, and 1 to 1 in amber for `Reverse`.

Where zones overlap, the one lower in the list wins.


Stale and Missing Values
========================

- **stale** (grey): the signal hasn't changed for longer than its Stale after time while other frames kept coming,
  or nothing at all has come in for that long during a live capture. A loaded log doesn't go stale just because
  time passes; only signals that stopped before the end of the log do.
- **not found**: the signal isn't in any loaded DBC file. The line below the page says which DBC files the
  dashboard needs but aren't loaded, and which signals are missing from the ones that are. Load the DBC file, or
  pick the signal again if it was renamed. The dashboard picks it up within half a second.


Pause
=====

**Pause** freezes the values while capture carries on. Unpause, and the dashboard catches up with the newest
values from the frame list.


Saving and Opening
==================

**Save** and **Save As...** write the layout to a `.sdash` file, and **Open...** reads one back. The dashboard you
saved or opened last opens again the next time you start SavvyCAN.

The file holds the signal, message and DBC file names, not the DBC files themselves. Load the same DBC files (with
the same file names) to use a dashboard on another computer.

Closing the Dashboard window only hides it; nothing is lost. When SavvyCAN quits with unsaved changes to the
dashboard, it asks first.
