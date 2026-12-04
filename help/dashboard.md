Dashboard
=========

RE Tools > Dashboard shows the live values of DBC signals as large numbers laid out on a page. Pick the signals
you want to watch, arrange them, and save the layout to a `.sdash` file so the same dashboard opens again next
time.

The dashboard reads the same frames as the main frame list: live capture, a loaded log, and playback all work. When
"Use filtered frames in sub-windows" is on in the preferences, it reads only the frames the filters let through.


Before You Start
================

Load the DBC files the signals are defined in with File > DBC File Manager, and attach each one to the right bus
there. The dashboard only shows signals from loaded DBC files.


Adding Values
=============

1. Click **Add Value...** in the toolbar.
2. Find the signal. The search box matches signal names, message names and comments, so typing part of a name is
   usually enough. Double-click the signal, or select it and click OK.
3. The value goes into the first free space on the page.

Each value shows the signal's name at the top and its value and unit below, as large as the space allows. A signal
with a value table (`VAL_` in the DBC) shows the name of the value, for example `Drive` or `Park`, rather than the
number.

Until the first frame with the signal arrives, the value shows **—**.


Changing a Value
================

Double-click a value, or right-click it and pick **Properties...**:

- **Signal**: click Change... to pick another one.
- **Bus**: "Same as its DBC file" decodes frames from whatever bus the DBC file is attached to in the DBC File
  Manager. Pick one bus to show the signal from that bus only, for example when the same DBC is used for two buses.
- **Title**: shown at the top. Left empty, it's the signal's name.
- **Decimal places**: Auto works them out from the signal's scale and offset in the DBC, so every step of the
  signal shows. Floating point signals get 3.
- **Unit**: untick Show to hide it, or type another unit to show instead of the DBC's.
- **Stale after**: the value turns grey and shows "stale" when no new value has come for this long. Never turns
  this off.
- **Place**: the column, row, width and height on the page's grid, in cells. The page has 12 columns and the cells
  grow and shrink with the window. Two values can't share a cell.

Right-click a value and pick **Delete** to take it off the page.

Hover over a value for the full signal name, its message ID, the time of the last frame it came from and how many
frames it was read from.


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
