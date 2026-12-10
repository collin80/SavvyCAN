Dashboard
=========

The **Dashboard** menu in the main window opens a window that shows DBC signals as numbers, gauges, bars, indicator
lamps, graphs, statistics and tables laid out on pages. Pick the signals you want to watch, arrange them, and save
the layout to a `.sdash` file so the same dashboard opens again next time.

The Dashboard menu has:

- **Show Dashboard**: opens the window, or brings it to the front.
- **New Dashboard** and **Open Dashboard...**: the same as New and Open in the window's toolbar.
- **Derived Signals...**: the formulas described under Derived Signals below.
- **Triggers...**: what the dashboard does when something happens, described under Triggers and Alerts below.
- **Copy Signal List for AI** and **Paste Layout...**: have an AI chat write a dashboard, described under Layouts
  Written by AI below.

The dashboard reads the same frames as the main frame list: live capture, a loaded log, and playback all work. When
"Use filtered frames in sub-windows" is on in the preferences, it reads only the frames the filters let through.

Its clock follows the frames' timestamps, and it stays steady when some of them are wrong:
- **A single frame far off in time is ignored for timing.** This covers a frame more than a second behind the
  others or more than 5 seconds ahead, such as the garbled frames an adapter's serial stream can give. Its values
  still show.
- **A far-off frame counts only when the next one agrees.** That's a playback starting again (the graphs start
  again with it) or the adapter's clock jumping ahead.
- **A clock jump during a capture is taken out.** If the adapter's clock jumps further than the time that really
  passed, graphs, rates and Message Missing carry on as if it hadn't happened.
- **Frames SavvyCAN sends never move the clock that far.** They're stamped by this computer, and their timestamps
  stop matching the adapter's once its clock jumps.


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
   - **Statistic**: one signal's value, with its lowest, average and highest over the last 60 seconds (or however
     long you set).
   - **Table**: many signals as rows of name and value, for a compact overview.
   - **DTC List**: the diagnostic trouble codes the ECUs report (see Trouble Codes below). It needs no signal.
   - **Event Log**: triggers acting, and DTCs appearing and going (see Triggers and Alerts below). It needs no signal.
   - **Raw Message**: a message's bytes as a grid of bits or as hex, with changed bits lighting up (see
     Reverse-Engineering Widgets below). It needs a message, not a signal.
   - **Message Rate**: how often a message comes, and whether it has gone missing. It needs a message.
   - **Bit Flags**: one signal's bits, or several signals, as a row of small lamps with labels.
   - **Cell Grid**: many alike signals (a battery's cell voltages or temperatures) as a grid of small bars, with the
     lowest, highest, average and spread (see Analysis Widgets below). Pick any one of the cells; the others with
     the same name and another number come too.
   - **XY Plot**: one signal against another, as a trail that fades with age. It asks for the X signal, then the Y.
   - **State Timeline**: signals with states (gear, contactor, BMS state) as coloured bands over time.
   - **Histogram**: how often a signal had each value over the last 60 seconds.
   - **Label**: text with no signal, for a heading or a note on the page. Properties opens so you can write it.
   - **Compass**: a dial that goes all the way round, for a heading or a steering angle.
2. Find the signal (for a Raw Message or Message Rate, the message: see below). The search box matches signal names, message names and comments, so typing part of a name is
   usually enough. Double-click the signal, or select it and click OK.
3. The widget goes into the first free space on the page.

Or drag signals straight onto the page from the **Signals** panel (the Signals button in the toolbar shows and
hides it). Select several with Ctrl or Shift to drag them together:

- dropped on an empty part of the page, each becomes a value there, side by side;
- dropped on a graph or a table, they're added to it as more lines or rows;
- dropped on a gauge, they become its second and third needles (any more go into free space);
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
- **Signals** (graph, table): Add... and Remove the lines on the graph, or the rows in the table.
- **Time shown** (graph, statistic): how many seconds the graph spans, ending at the newest frame, or the statistic
  covers.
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
- **Compass**: zones are bands on the ring, in degrees clockwise from the top (350 to 370 crosses 0), and the needle
  takes the colour of the zone the value is in.
- **Indicator**: without zones, the lamp lights in its lit colour whenever the value isn't 0. With zones, it lights
  in the colour of the zone the value is in, and stays dark outside every zone. For one value of a value table,
  make From and To the same: for example 3 to 3 in green for `Drive`, and 1 to 1 in amber for `Reverse`.

Where zones overlap, the one lower in the list wins.


Stale and Missing Values
========================

- **stale** (grey): the signal hasn't changed for longer than its Stale after time while other frames kept coming,
  or nothing at all has come in for that long during a live capture. A loaded log doesn't go stale just because
  time passes; only signals that stopped before the end of the log do.
- **error** (a derived signal): the formula has a mistake, or one of its signals isn't in the loaded DBC files. The
  line below the page says which.
- **not found**: the signal isn't in any loaded DBC file. The line below the page says which DBC files the
  dashboard needs but aren't loaded, and which signals are missing from the ones that are. Load the DBC file, or
  pick the signal again if it was renamed. The dashboard picks it up within half a second.


Pause
=====

**Pause** freezes the values while capture carries on. Unpause, and the dashboard catches up with the newest
values from the frame list.


OBD-II Polling
==============

A car's OBD-II port only answers when asked, so a dashboard of OBD-II PIDs needs the OBD-II Poller running. A
dashboard can bring what to poll with it: **Options > OBD-II Polling...** keeps a poll set in the dashboard file
(the bus, 11-bit or 29-bit addressing, the PIDs and how often, reading DTCs, UDS ECUs). **From Poller** copies what
the poller is set to now, **Import .obd...** reads a poll set saved from the poller, and **Clear** takes it out. The
PID names come from the poller's PID table. Make the dashboard's signals with the poller's **Make DBC**.

When a file with a poll set opens, a bar offers it; nothing is sent until you click:

- **Start Polling** loads it into the poller and starts it. The poller window opens behind the dashboard.
- **Load Only** loads it without starting, for you to check and start in the poller window.
- **Not Now** leaves the poller alone; Options > OBD-II Polling... can offer it again.
- **Always start this file's polling on this computer**: tick it before Start Polling and the poll starts by itself
  the next time this file opens. It's remembered on this computer, not in the file, with the file's place and its
  poll set, so a file you're given can't start polling by itself, and a changed poll set or a moved file asks again.
  **Don't Start It Again** in the bar, or **Forget "Always Start"** in Options > OBD-II Polling..., undoes it.

When the poller is already polling, the bar says so if that covers what the dashboard needs. Otherwise it offers
**Add to Current Poll** (the poll gets the dashboard's PIDs too; where both ask for one, the shorter interval wins)
and **Replace**, or only **Replace** when the poller runs on another bus or addressing (one poller, one bus).
Start Polling is greyed out, with the reason, while the poll set's bus can't send (not connected, listen-only). The
offer waits while you review a log.

While the poller runs, the bar shows what it polls, with **Stop** and **Show Poller**. Closing the dashboard window
stops a poll it started (not one you started in the poller, and not one you've changed there since); minimising
doesn't. Opening another file keeps the poll running until you answer that file's offer: Add or Replace carries on
without a gap; Not Now, or a file without a poll set, stops it. New and pasting a layout in place of the dashboard
stop it too. Pasting a layout with a poll set only stores it.

A dashboard without a poll set can still have OBD-II PIDs on it: signals from a DBC made by the poller's Make DBC
(messages `OBD2_ECU_7E8`, signals `PID_0C_EngineSpeed`). The dashboard works out from those names which PIDs it shows,
so it helps when they aren't being polled (live only, not while reviewing a log or while the bus can't send):

- A value whose PID isn't in the poller's poll shows **not polled** in its title instead of "stale", and its tooltip
  says which PID from which ECU is missing. The bar counts them: "2 OBD-II PIDs on this dashboard aren't polled, so
  their values won't come" with **Poll Them** and **Not Now**. While the poller runs without some of them, the
  polling line says how many are missing, with Poll Them.
- **Poll Them** offers a poll set worked out from the dashboard: every PID its widgets, derived signals and triggers
  use (one item per ECU and PID, as often as the rate allows), and reading DTCs every 5 s when it has a DTC list, an
  event log of DTC events or a DTC trigger. The poller polls one bus, so PIDs on another bus or addressing are left
  out, and the bar says so. When the file has a poll set, Poll Them offers it with the missing PIDs added.
- Opening a file that has PID signals but no poll set offers the worked-out one the same way. Nothing is written to
  the file: to keep it, save it from Options > OBD-II Polling..., where **From Layout** fills the form with it (keeping
  the UDS ECUs and status mask already there).
- A DTC list with nothing to show says "Nothing is asking for trouble codes: the OBD-II Poller isn't reading DTCs"
  when the poller isn't reading them, and the Triggers dialog says the same under a DTC trigger.
- A signal whose `OBD2_ECU_` message is in a DBC file that isn't loaded shows "not found", and the bar says which file
  is missing, with **Make DBC...** (this one is offered while reviewing a log too). Make DBC... asks where to save
  it (named as the signals name it, so keep that name), writes it with the OBD-II Poller's Make DBC for the ECUs the
  signals name, and loads it on the bus a signal names, else the poll set's bus, else the poller's. It writes a file
  and sends nothing. Saved under another name, the signals stay "not found", and the status line says so.

In the file it's the `obd2` object (see the layout format, `docs/sdash-format.md`); `"onOpen": "off"` stops the bar
being offered. A poll set can only name PIDs, DTC reading and UDS ECUs: it can't clear codes or send anything else,
and the poller does all the sending.

Trouble Codes (DTCs)
====================

**Add > DTC List** adds a list of the diagnostic trouble codes (DTCs) the ECUs report. The dashboard only listens:
it reads the replies to requests that something else sends, such as the OBD-II Poller, the UDS Scanner or a
workshop tester on the bus. It never asks the ECUs itself, and it never clears codes: **Clear Codes in ...** in a
code's right-click menu (OBD-II and UDS codes) opens the OBD-II Poller with that ECU chosen in its clear dialog,
where you confirm.

To have the codes asked for without setting up the poller first, right-click the list (on a code or on empty
space):

- **Read DTCs Now (OBD-II Poller)** has the poller ask every ECU once. When it hasn't found any ECU yet and lists no
  UDS ECU, it finds them first (Mode 01 PID 00), then asks.
- **Read DTCs Every 5 s** turns on the poller's "Read DTCs while polling" and starts polling if it isn't running
  (finding the ECUs first if needed). The poller window opens behind the dashboard so you can see the poll and stop
  it there. Untick it to stop reading codes; a poll left with no PIDs to ask stops.

With the poller stopped, Read DTCs Now first loads the dashboard's own poll set (see OBD-II Polling), if it has
one, so the poller asks on the right bus. An empty list that nothing has replied to yet has the same two as links
under its text. The status line shows
what the poller says for a few seconds (for example "No ECU answered on bus 1"). The poller does the asking, with
the same read-only requests as always; the dashboard sends nothing. Neither is offered while reviewing a log.

It reads:

- **OBD-II** replies to Mode 03 (stored codes), Mode 07 (pending) and Mode 0A (permanent), shown as `P0301`,
  `C0035`, `B1234` or `U0100`.
- **UDS** replies to ReadDTCInformation by status mask (`19 02`), shown as `P0301-1C` (the code and its failure
  type) with the status in words: failing now, pending, confirmed, warning lamp.
- **KWP2000** replies to ReadDTCsByStatus (`18`), shown as `P0301` with the status in words: present now,
  intermittent, stored, warning lamp.
- **J1939** DM1 (active codes) and DM2 (previously active codes), which ECUs on a truck or machine bus broadcast
  without being asked, shown as `SPN 110 FMI 0` with the lamps (MIL, red stop, amber warning, protect) and how many
  times it happened. Messages of more than one frame are put together, broadcast (BAM) or sent to one address.

Replies of more than one frame are put together, as long as the tester sends the flow control frames, which it
always does.

Each row is one code from one ECU: the code, its description, the ECU (the ID it replied on, or `SA 0x00` for a
J1939 source address), its kind or status, how many replies it was in, and when it was last seen. Codes still present come first, most recently seen first. A
code is present while it's in the latest reply of its kind from that ECU; a UDS code also has to be failing,
pending or confirmed, and a KWP2000 code stored, intermittent or present now. A reply with no codes clears that
ECU's codes of that kind, and cleared codes stay in the list, greyed. Codes first seen in the last 5 seconds have a
mark beside them; a code asking for the warning lamp (or, for J1939, the MIL or red stop lamp) is red. An ECU sends
DM1 about once a second; when its DM1 stops for 3 seconds of log time its active codes are greyed with "no DM1 for
3 s", until it comes back.

**Click a row** to show the log at the moment the code was first seen (see Reviewing a Log); the frame list selects
the reply there. While reviewing, the list shows the codes as they stood at that moment.

In **Properties**, **Show** can hide codes that are no longer present, and **Codes from** can show only OBD-II,
UDS, KWP2000 or J1939 codes. When the OBD-II Poller reads codes that the list's **Codes from** leaves out (for
example it reads UDS ECUs and the list shows OBD-II only), or reads OBD-II codes on reply IDs that DTC Settings
doesn't read, a grey line under the list says so.

The list works on a loaded log too: open a log of a diagnostic session and every code reported in it is listed.

DTC Settings
------------

**Options > DTC Settings...** sets where the dashboard looks for replies. The settings are saved in the dashboard
file.

- **Reply IDs**: OBD-II and UDS replies on `0x7E8` to `0x7EF` (11-bit) and `0x18DAF1xx` (29-bit) are read unless
  you untick them. **More reply IDs** adds other ECUs' reply IDs in hex, as single IDs or ranges, for example
  `0x7A8-0x7AF, 0x6F1`. Tick **Extended addressing** when those ECUs put an address byte first. KWP2000 replies
  are read on the same IDs.
- **From the OBD-II Poller**: the UDS ECUs listed in the poller's DTCs tab are read too, on the poller's bus, for
  as long as they're listed there, so their reply IDs don't have to be typed twice. They aren't saved with the
  dashboard; the line shows which are read now. Codes already in the list stay when the poller's list changes.
- **J1939**: DM1 and DM2 from any ECU on a 29-bit bus are read unless you untick it.
- **Descriptions**: a CSV file of code descriptions. SavvyCAN doesn't come with any, so use one from your
  manufacturer or make your own. Each line is `code,description`, or `code,description,ECU` for text that only
  applies to one ECU (the ECU as its reply ID, such as `0x7E8`). Codes are written like `P0301`, or `P0301-1C` for
  one UDS failure type, or `SPN 110 FMI 0` for J1939 (or `SPN 110` for any FMI; the ECU as its source address,
  such as `0x00`); a code without its own line uses its code's line. A header line, blank lines and lines
  starting with `#` are skipped, and a description with a comma goes in double quotes:

      code,description,ecu
      P0301,Cylinder 1 misfire
      P0420,"Catalyst efficiency below threshold, bank 1"
      P0301,Misfire in cylinder 1 (engine ECU),0x7E8


Triggers and Alerts
===================

A trigger watches for something and acts when it happens. Click **Triggers...** in the toolbar (or Dashboard >
Triggers... in the main window), then **New**.

**When** it acts:

- **A formula is true**: written like a derived signal's, and true whenever it isn't 0, for example
  `Pack_Temp > 55`, or `Contactor == 1 && abs(Pack_I) > 5`. Insert Signal writes a signal in for you, and the line
  under the formula says which signal each name stands for.
- **A message goes missing**: no frame of a message for a number of its periods while other frames keep coming,
  for example a dead ECU. Type its ID in hex or click **Choose...**, pick the bus (or any bus), and set how many
  periods: the period is the average the message came at, or one you type. It acts once each time the message stops,
  and again only after it has come back.
- **A DTC appears**: a code turning up in the replies the DTC list reads (see Trouble Codes). **Codes** narrows it
  down, for example `P03*, U0100, SPN 110` (`*` and `?` are wildcards; empty means any code). **Only codes not seen before**
  leaves out codes coming back after being cleared.
- **Act**: **once, as it becomes true** (the default), or **again and again while true**, at most once a second.
- **True for**: the condition has to stay true this long first, so a single odd value doesn't set it off.
- **Then wait**: after acting, not again for this long.

**Then** what it does, as many of these as you like:

- **Alert**: a banner across the top of the dashboard with the text (the trigger's name if you leave it empty), the
  time and what set it off. Info is blue, warning amber, alarm red; with several alerts the banner takes the most
  serious one's colour and says how many more there are. Tick **with a sound** for a beep. **Show it** sets how long
  the alert stays; by default it stays until you click **Acknowledge**.
- **Flash**: the widgets showing the formula's signals (for a DTC trigger, the DTC lists and event logs; for a
  missing message, the raw message and message rate widgets showing it) blink a coloured border for a few seconds.
- **Marker**: a marker in the log notes at that moment (see the Log Notes help).
- **Show page**: switch to a page, for example a Faults page.
- **Snapshot to**: add every signal on the dashboard, with its value and the time, to a CSV file: one line per
  signal (`time_s,trigger,signal,value,text,unit`). The file grows with each snapshot.
- **Continuous log**: start continuous logging to a file you choose here, or stop it, for example to record only
  while a fault is present. If the file exists, a number is added to the new one's name, so nothing is written over.
  Stopping it this way doesn't ask for log notes.

Untick **On** to keep a trigger without it doing anything.

Triggers only act on frames as they arrive: live capture, playback, and fast updates. Loading or reloading a log,
or reviewing a moment in it, never sets them off. To see where a trigger would have acted in a loaded log, use
**Find in Log** in the Triggers dialog: it lists every time, and double-clicking one shows the dashboard at that
moment.

Event Log
---------

**Add > Event Log** lists what happened, newest first: triggers acting (with the alert's colour), DTCs appearing
and going, and the frames the controls send (with arming and disarming). Click an entry to show the log at that
moment. In Properties you can choose which of these it lists.


Reverse-Engineering Widgets
===========================

These look at messages rather than DBC signals, so they work on a bus no DBC describes yet. Adding a **Raw
Message** or **Message Rate** opens a message list: the loaded DBC files' messages and every ID in the frame list,
with the buses each was seen on. Pick one, or type the ID in hex (such as `1A0` or `18FEF100`), and choose a bus or
**Any bus**. Properties changes the message later.

Raw Message
-----------

Shows a message's latest bytes:

- **Bits** (the default): a row per byte, eight bits across, the byte number on the left and its hex value on the
  right. A set bit is a filled square. Up to 64 bytes, for CAN FD.
- **Hex bytes**: the bytes as large hex numbers, eight or sixteen to a row.

Every bit that changes lights up amber and fades over **Changes fade over** (1.5 seconds unless you change it), so
pressing a button in the car and watching which bits light up finds the bits it sets. When a loaded DBC file has
the message, its signals are drawn over the bits as coloured outlines with their names; multiplexed signals are
drawn when the latest frame carries them. **Bit order** puts bit 7 (the default) or bit 0 on the left. Point at a
bit for its number, its value, when it last changed and the signal it belongs to.

When reviewing a log, bits light up by how long before the moment reviewed they changed.

Message Rate
------------

Frames per second, the average **period**, **jitter** (how much the period varies) and the **longest gap**, over
the last 10 seconds (or however long you set). It turns **MISSING** in red when no frame has come for **Missing
after** periods (3 unless you change it) while other frames keep coming. The period it goes by is the average seen,
or one you type in **Period**. When nothing at all comes in, it greys out instead, like any stale widget. A trigger
can do the same check and act on it: see Triggers and Alerts.

Bit Flags
---------

For status and fault words that pack many flags into one signal. Give it one signal of more than one bit and each
bit gets a lamp, bit 0 first; give it several signals and each gets a lamp that lights when its value isn't 0.

Labels come from the DBC (the value table's name for that bit's value, such as `4 "Door open"`, or the signal's
name), or type your own in Properties, one per line, bit 0 first; an empty line keeps the DBC's. **Active** lights
the lamps when the bit is 0 instead, **Lamps per row** fixes the layout (Auto fits it to the widget) and **Lit
colour** sets the colour.


Analysis Widgets
================

Cell Grid
---------

For a battery's 96 cell voltages or 24 temperatures, where a table of rows doesn't work. Each signal is a small
cell with its number and a bar. The header gives the **Min** and **Max** with the cell they're in, the **Avg** and
the spread (**Δ**, highest minus lowest); the lowest cell is outlined in blue and the highest in red. Zones colour
the bars, for example red above 4.15 V.

The cells come from a **pattern**: `Cell_V_*` takes every signal whose name starts `Cell_V_`, in every loaded DBC
file, and `?` stands for one character. `BMS_Cells.*` takes every signal of the message `BMS_Cells`, and
`BMS_Cell?.Temp*` limits a pattern to some messages. Case doesn't matter. Cells are sorted by the number in their
names, so `Cell_V_10` comes after `Cell_V_9`. Adding a Cell Grid from the Add menu asks for one of the cells and
makes the pattern from it (its last number becomes `*`; a signal with no number takes its whole message). In
Properties, change the **Pattern** and click **Find** to fill the signal list again; the list can also be edited by
hand, and signals dropped on the grid are added to it.

The bars span the values seen, so small differences between cells show; set a **Range** (for example 2.8 to
4.2 V) to see how full each cell is instead. **Cells per row** fixes the layout; Auto fits it to the widget.

XY Plot
-------

One signal against the other: torque against RPM, current against voltage. Each time either changes, a point is
drawn at both signals' latest values, and the points join into a trail of the last 10 seconds (**Trail**) that
fades with age. The newest point is the red dot, and its values are written at the top. The axes fit the trail, or
set them: **X range** for the first signal and **Y range** for the second. In Properties the first signal in the
list is X and the second is Y; an XY plot takes exactly two.

State Timeline
--------------

Each signal is a row of coloured bands over the last 30 seconds, a band for each time it held one value, labelled
with the DBC's value table name (`Drive`, `Charging`) or the number. Each value has its own colour unless a zone
gives it one. The axis counts seconds back from now. Click a band to review that moment, the same as clicking a
graph. Drop more signals on it to add rows.

Histogram
---------

How often a signal had each value over the last 60 seconds: bars of how many values fell in each bin, with the
current value as a red line. Bins are fitted to the values, never finer than one step of the signal (so a gear
gets one bar per gear), or set **Bin width**. Zones colour the bars.

When reviewing a log, the XY plot shows the trail up to the moment reviewed, and the timeline and histogram show
the time around it.


Labels, Sparklines, Needles and Compass
=======================================

Label
-----

Text on the page with no signal behind it: a heading over a group of widgets, or a note such as "Keep speed under
120 km/h". In Properties write the **Text** (several lines if you like), and pick the **Text size** (Fit the widget
makes it as large as fits), **Alignment** and **Text colour** (Theme's follows the light or dark theme). A label has
no frame, so it reads as part of the page; Edit Layout outlines it like any other widget.

Sparkline
---------

Tick **Sparkline** in a Value's Properties for a small line of the last 30 seconds (**Sparkline over**) under the
number, to see at a glance whether it's rising, falling or steady. The line spans the lowest to the highest value
in that time. When reviewing a log, it shows the time around the moment reviewed.

Several Needles on a Gauge
--------------------------

A gauge can show up to three signals on one dial, such as speed and target speed, or two temperatures. In
Properties, **More needles** has a Choose... button for the second (orange) and third (blue) needle, or drop
signals from the Signals panel onto the gauge. The first signal's needle takes its zone colour and its value is the
number under the dial; a legend under it names every needle with its value. All the needles share the dial's
range, which comes from the first signal (or the Range you set).

Compass
-------

A dial that goes all the way round: 0 at the top, clockwise, wrapping at 360. For a heading, a wind direction or a
steering angle: a steering angle of 450° points the same way as 90°, while the number underneath shows 450. With
Motion on, the needle takes the short way round, so going from 350 to 10 turns 20° through the top rather than
340° back. **Scale** shows N, E, S and W round the ring, or the degrees every 30.


Controls: Buttons, Toggles, Sliders, Number Boxes and Keep-Alives
=================================================================

These are the only widgets that **send frames**. Each one writes a value into a DBC signal and sends that signal's
message on a bus, so use them on a bench, not on a vehicle someone is driving.

**Add > Button**, **Toggle**, **Slider**, **Number Box** or **Keep-Alive**, pick the signal, and Properties opens:

- **Sends on bus**: the bus the frame goes out on. It starts as the bus the DBC file is attached to; a control
  needs a bus of its own (not "Same as its DBC file").
- **Button: Sends** is the value a click sends. With a value in **When let go**, the button is held instead: it sends
  its value when pressed and the other one when let go.
- **Toggle: On value** and **Off value**: each click sends the other one. A signal with a value table starts with
  its names for 0 and 1.
- Values are numbers in the signal's unit (`12.5`) or names from its value table (`On`, `Auto`). Properties
  refuses a value the signal can't hold, such as 300 in an 8-bit signal.
- **Slider** and **Number Box** send a number. The **Range** is the DBC's unless you set one, and values snap to a
  **Step** from the bottom of the range (the DBC's factor unless you set one). Drag the slider; press **-** or **+**
  on the number box to step it, or click the number to type one (kept inside the range). The value on the bus shows
  underneath, and the control follows it until you change the value.
- **Sends: Once, when let go** sends one frame when you let go of the slider or the - / + button, or after typing a
  number. **Again and again while held** sends the value **While held** times a second (1 to 10) for as long as you
  hold the slider or the button, stepping the number box each time, and the last value once more when let go if it
  hadn't gone out yet.
- **Keep-Alive** sends a message every **Every** milliseconds (100 at the least) until you stop it: for an ECU that
  needs a wake-up or network message on the bench. Add the message's signals under **Signals** and give each a
  value under **Values**; a blank value leaves that signal as the base has it (see "What's in the frame" below), so
  one signal with a blank value sends the message as it is. Write `counter` as a signal's value for a rolling
  counter: it goes up by one step (the signal's factor) with each frame sent, from the signal's lowest value to its
  highest (the DBC's range, else everything its bits hold), then round again; each start counts from the lowest.
  A frame held back or refused sends the same count again. Checksums aren't worked out: an ECU that checks one
  won't accept the frames yet. All the signals have to be in one message. Click it to
  start and again to stop; it shows how many frames it has sent. Disarming stops it, and so does a frame the
  connection won't take.
- **Ask before sending** (on unless you turn it off) asks before each frame. A held button, or a slider or number
  box sending while held, asks once each time the controls are armed: the press that asks doesn't send, the next
  one does. A keep-alive asks each time it starts.

**Arm Controls** in the toolbar lets them send. Until then they show why they won't ("Not armed"). While armed a
red bar across the window says which buses frames go out on, with a **Disarm** button. Arming is off every time
the window opens, and these disarm the controls:

- closing the window, opening or starting another dashboard, Edit Layout, Pause, reviewing a log (including
  double-clicking the frame list), changing or deleting a control
- a control's bus that can no longer send: its connection gone or disconnected, the bus turned off or listen-only

A held button sends its "let go" value before the controls disarm. A control can't arm, or says why it can't send,
when its bus has no connection, is listen-only or turned off, or when its signal isn't in the loaded DBC files.

**What's in the frame:**

- The ID, standard or extended, the length and CAN FD (with bit rate switching) come from the DBC. A CAN FD
  frame is padded with zeros to a length CAN FD has (12, 16, 20, 24, 32, 48 or 64 bytes).
- The control's signal holds the value. A multiplexed signal also sets its multiplexor to the value that selects it.
- **The message's other signals** keep their bytes from the last frame of that message seen on that bus, so a
  toggle changes one signal and leaves the rest as the ECU last sent them. Before that message has been seen they
  take the DBC's start values (`GenSigStartValue`), or 0. Properties and the control's tooltip say which. Without
  Fast Updates the dashboard catches up with the bus 4 times a second, so the frame seen can be up to a quarter of
  a second old.

**Limits:** one control sends at most 10 frames a second, and the whole dashboard 50. A held button's "let go"
value, and a held slider's or number box's last value, always go out. A keep-alive's frame held back by the
dashboard's limit is skipped and counted, and it carries on.

Every frame sent goes into the event log: the control, the signal and value, the ID and the bus. A keep-alive
writes when it starts (with its values) and when it stops (with how many frames it sent and why), not each frame,
so it doesn't push everything else out of the log. Each control also shows what it last sent and when, or the
reason it didn't. Triggers never send frames.


Derived Signals
===============

A derived signal is worked out from other signals with a formula, for example battery power from pack voltage and
current. Click **Derived...** in the toolbar (or Dashboard > Derived Signals... in the main window) to make one:

1. Click **New** and give it a name, for example `Power`.
2. Write the formula, for example `Pack_V * Pack_I / 1000`. Write signals by name. When more than one message has a
   signal by that name, write the message too: `BMS.Pack_V`. A name with spaces or other symbols goes in brackets:
   `[Pack V]`. **Insert Signal...** picks a signal from the list and writes it in for you.
3. Give it a unit, and a range if gauges and bars should use one.

The line under the formula says which signal each name stands for, or what's wrong with the formula. Each name is
tied to its signal when you write it, so the formula keeps meaning the same signal.

Formulas can use:

- `+ - * / %` and `^` for powers;
- comparisons `< <= > >= == !=` and logic `&& || !`, which give 1 or 0, and `a ? b : c`;
- `& | << >>` on whole numbers, for bits packed into a signal;
- `abs min max sqrt pow round floor ceil clamp log log10 exp sin cos tan atan2 sign if`, and `pi` and `e`.

Derived signals show in the Signals panel under **Derived signals** and in the signal lists, and work in every kind
of widget. The value is worked out each time one of its signals changes, once all of them have had a value; a
division by 0 keeps the last value. Derived signals are saved in the `.sdash` file. Renaming one in the dialog
renames it in the widgets too.


Reviewing a Log
===============

The dashboard can show the values at any moment of a loaded log:

- **Double-click a frame** in the main frame list, or click in a graph window: the dashboard shows each signal's
  value at that frame. This follows **Options > Follow the Time Cursor**, which is on unless you turn it off.
- **Click on a dashboard graph**: the dashboard shows that moment, and the main frame list selects the frame there.

A bar across the top says which moment is on show. Graphs show their time centred on it with a dashed line at it,
and statistics cover their time around it. Click another point on a graph to move. New frames, Pause and unpause,
or the **Live** button go back to the newest values.


Fast Updates
============

The dashboard normally updates 4 times a second, with the main frame list. **Options > Fast Updates** makes it
update as frames arrive from the connections or playback, about 50 times a second, for a smoother view. Graphs
still redraw at most 10 times a second. Fast updates read every frame, including ones hidden by the main window's
filters. A loaded log works the same either way.


Logging and Connections on the Dashboard
========================================

**Start Logging** on the toolbar starts continuous logging, as File > Start Continuous Logging does: it asks for
the file, and for the notes of the capture when that is turned on. The button then reads **Stop Logging**; stopping
asks for the notes that go into the log. The bar under the toolbar always says how logging stands: **Not logging**,
or in red the file being written.

That bar also shows the connections: each adapter, whether it is connected, and its buses with their bit rates.
**Disconnect** stops and releases them all; **Connect** makes the saved ones again. The adapter, its buses and bit
rates are set up once in the Connection window (**Connections...**) and saved; the dashboard only uses them.


Starting Straight into a Dashboard
==================================

SavvyCAN can be started with options, for a shortcut a technician uses:

- `--dashboard <file.sdash>` opens that dashboard.
- `--technician` (with `--dashboard`) shows only the dashboard, locked: New, Open, Save, Add, Edit Layout, Signals,
  Derived, Triggers and Paste Layout are hidden, and closing the dashboard ends SavvyCAN.
- `--fullscreen` (with `--dashboard`) shows it full screen.

For example: `SavvyCAN.exe --dashboard "C:\Dashboards\charger.sdash" --technician`. The connections and the DBC
files are the saved ones, so set them up once. With `--technician` the saved connections are made at the start and
saved again on exit, whatever Settings > Save/Restore CAN bus connections says; when none is saved yet, the bar's
**Connections...** button opens the Connection window to add one.


Keep Up While Hidden
====================

**Options > Keep Up While Hidden** (on by default) keeps the dashboard reading frames while its window is closed or
minimised. Nothing is drawn meanwhile, and the window shows at once when it comes back. With it off, the dashboard
does no work while hidden and reads the whole capture again when it shows, which can take a while in a long
capture.


Saving and Opening
==================

**Save** and **Save As...** write the layout to a `.sdash` file, and **Open...** reads one back. The dashboard you
saved or opened last opens again the next time you start SavvyCAN.

The file holds the signal, message and DBC file names, not the DBC files themselves. Load the same DBC files (with
the same file names) to use a dashboard on another computer.

Closing the Dashboard window only hides it; nothing is lost. When SavvyCAN quits with unsaved changes to the
dashboard, it asks first.


Layouts Written by AI
=====================

An AI chat (Claude, ChatGPT, a local model) can write a dashboard for you from your DBC files' signals:

1. Load the DBC files, then pick **Copy Signal List for AI** (in the Dashboard menu, or under **Options** in the
   dashboard window). The clipboard now holds every loaded signal (file and bus, message name, ID, length and CAN
   or CAN FD, then each signal's unit, range, value names and multiplexing), the dashboard's derived signals, and
   a paragraph that tells the AI how a dashboard file is written and where the full description is.
2. Paste it into the chat and say what you want, for example: "Write a SavvyCAN dashboard with a page for the
   battery: pack voltage and current as gauges, state of charge as a bar and the cell voltages as a cell grid.
   Reply with the JSON only."
3. Copy the AI's answer and pick **Paste Layout...** (Options in the dashboard window, or the Dashboard menu). It
   starts with what's on the clipboard; you can also paste or type into it.

Paste Layout reads a whole dashboard file, a single page or a list of widgets, even with the chat's text and a
code block around it, and checks it as you type. **What will happen** lists everything before anything changes:

- what it read (pages, widgets, derived signals, triggers);
- what it put right: missing sizes and places filled in, signal names written in another case, a signal's file and
  message filled in from its name, overlapping widgets or ones off the page moved to free cells, values in the
  wrong form (a number written as text, "Vertical" for vertical);
- what it couldn't use: a type it doesn't know (shown as a value instead), a signal that isn't in the loaded DBC
  files (with the closest name, such as "Pack_Volts: no such signal; closest: Pack_V"), a setting the widget type
  doesn't have;
- every control (button, toggle, slider, number box, keep-alive): the signal it sends and the bus. Controls are
  never armed by pasting; pasting disarms them if they were armed;
- an OBD-II poll set (`obd2`), and what it polls. Pasting never starts polling: the poll set is offered when the
  saved file opens, or from Options > OBD-II Polling....

Then choose **Add as new pages** (the dashboard's own pages, derived signals and triggers stay; a pasted derived
signal with a name already taken is left out) or **Replace the whole dashboard** (it asks to save changes first),
and click **Apply**. Adding pages with a poll set joins it to the dashboard's when both poll the same bus and
addressing; otherwise the dashboard's stays and the report says the pasted one is left out. Replace takes the
pasted one.

With an OBD DBC loaded (from the OBD-II Poller's Make DBC), the signal list also tells the AI how to add a poll set
for the PIDs it puts on the dashboard, with an example from that DBC. It may leave it out: the dashboard then works
the poll set out from the PID signals when it opens (see OBD-II Polling). Fix anything left over in each widget's Properties, and save.

The file format, with every widget type and its settings, is described in `docs/sdash-format.md` in the SavvyCAN
source, with a JSON Schema (`docs/sdash.schema.json`) and example dashboards (`docs/sdash-examples/`). An AI that
can read web pages can be given its address; the signal list already includes it.
