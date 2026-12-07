OBD-II Poller
=============

![OBD-II Poller](./images/OBD2Poller.png)

Send Frames > OBD-II Poller asks a vehicle's ECUs for OBD-II values (engine speed, vehicle speed, temperatures,
battery voltage and so on) over and over, and shows the answers. The requests and the answers go into the capture
like any other traffic, so a log saved while polling holds them next to whatever else was captured, for example
another bus you're logging at the same time.

The poller reads. It sends nothing but Mode 01 (current data), Mode 09 (vehicle information), trouble code
(Mode 03, 07 and 0A) requests, and UDS ReadDTCInformation (19 02) to the UDS ECUs you list. The one exception is
**Clear Codes in ECU...** in the DTCs tab, which erases an ECU's trouble codes only after you pick the ECU and
confirm (see Clearing Trouble Codes). Nothing else it does changes the vehicle.


Before You Start
================

- **Connect to the OBD port's CAN bus** (pins 6 and 14), usually at 500 kbit/s, and open the connection in
  SavvyCAN.
- **Listen-only must be off** for that bus, or no request can be sent. The window warns when it's on.
- **Two adapters?** If the OBD bus and the other bus you're logging are on different adapters, each adapter stamps
  its own frames. Pick "Use system clock" in the preferences so both buses share one time base and their frames line
  up in the log. The window warns while more than one adapter is open without it.


Using the Window
================

1. **Bus and addressing.** Pick the bus the OBD port is on. Most vehicles use **11-bit** addressing (requests to
   0x7DF, answers from 0x7E8 to 0x7EF); some newer ones and many trucks use **29-bit** (0x18DB33F1 and 0x18DAF1xx).
2. **Discover ECUs.** SavvyCAN asks every ECU which PIDs it supports. The table then lists, for each ECU that
   answered, the PIDs it supports. "Show unsupported PIDs" lists the rest too. Before discovery (or if nothing
   answers) the table lists every PID, sent to all ECUs at once.
3. **Tick the PIDs to poll** in the Poll column. "Interval (ms)" is the time between two requests for that PID; 0
   asks for it as often as the other ticked PIDs and the rate limit allow. A slow-changing value such as the
   coolant temperature can have 1000 ms or more, so the fast ones get more of the bus.
4. **Start Polling.** The Value column shows each PID's latest value; Answers and Timeouts count the replies and the
   requests that got none. Stop ends polling, and so does closing the window.
5. **Read VIN** asks the ECU picked next to it for the vehicle identification number.

The line below the table counts requests, answers, timeouts and refusals (negative replies), and how many answers
came in during the last second.

**Rate limit:** the poller sends one request at a time, and the next only after the answer or a 50 ms wait. The rate
limit (20 requests a second by default) caps how often that happens. Many vehicles answer through a gateway that only
manages 10 to 30 answers a second in all, so asking for more PIDs makes each one slower rather than adding load.

**Refused PIDs:** when an ECU answers that it doesn't support a PID, the Value column says so and that PID isn't
asked for again from that ECU.


Trouble Codes (DTCs)
====================

The **DTCs** tab reads the diagnostic trouble codes each ECU has: **stored** codes (Mode 03), **pending** codes that
haven't set the warning lamp yet (Mode 07), and **permanent** codes that only the ECU itself can clear (Mode 0A).

1. Discover the ECUs first: the codes are asked of each ECU found, one at a time, since a reply with many codes takes
   several frames.
2. Click **Read DTCs Now** to read them once, or tick **Read DTCs while polling** to read them again every few seconds
   (5 by default) while Start Polling runs, ahead of the PIDs. With it ticked, polling can run with no PIDs ticked.

Each row is one code from one ECU: its code (P0301, U0100...), kind, whether it's still present, how many reads it
was in, and when it was first and last seen. A code that's gone from the ECU's latest reply of its kind shows as
**cleared**. An ECU that doesn't support one of the three modes (older ones often lack Mode 0A) is said so under the
list, and isn't asked for that mode again. **Clear List** empties the list only: nothing is sent, and the codes stay
in the ECUs.

The replies are in the capture like everything else, so the Dashboard's DTC List (see the Dashboard help) shows
the same codes, and its triggers can act when one appears.

**UDS ECUs:** ECUs that don't answer OBD-II requests, or have more codes than OBD-II shows, can be read with UDS.
Click **Add UDS ECU** and give its name, request ID and reply ID in hex (for example 7A0 and 7A8; 29-bit IDs work
too). Their codes are read with ReadDTCInformation by status mask (19 02) at the same times as the OBD-II ECUs', and
show in the same list with their failure type (P0301-1C) and status in words (failing now, pending, confirmed,
warning lamp). A UDS code counts as present while it's failing, pending or confirmed. **Status mask** is sent with
the request: FF (the default) reports every code the ECU has stored, 09 only those failing now or confirmed. An ECU
that refuses 19 02 is named under the list and not asked again. Only normal addressing works for now: ECUs that put
an address byte before the data (extended addressing, as BMW uses) can't be read yet.

The Dashboard's DTC List reads the UDS ECUs listed here too, on the poller's bus, without them being added to its
DTC Settings. It only listens: the requests still come from this window. Its right-click menu can ask this window to
read the codes now, or while polling (finding the ECUs first when none have been found); this window does the
sending, and opens behind the dashboard when a poll starts.

A dashboard can keep a poll set in its file and offer it when it opens (see OBD-II Polling in the Dashboard help).
Its **Start Polling**, **Add to Current Poll** and **Replace** load it here and start it for that dashboard; the
status line says so. Such a poll stops when the dashboard window closes, or when another file is opened there and
its offer is declined, but only while it's still the dashboard's: change the PIDs, the bus or the DTC settings here,
or press Start yourself, and it's yours, and the dashboard leaves it running. A poll you started here is never
stopped by a dashboard (except with its own Stop button).

Clearing Trouble Codes
----------------------

**Clear Codes in ECU...** erases the trouble codes in an ECU. It changes what the ECU holds and can't be undone, so
it's never automatic: nothing else in SavvyCAN sends it, not polling, not Read DTCs, not the dashboard's triggers.

1. Click **Clear Codes in ECU...**. Pick the ECU: one found by discovery, **All OBD-II ECUs** (one request to the
   functional address, 0x7DF or 0x18DB33F1, which every OBD-II ECU acts on), or a UDS ECU you listed.
2. The dialog says what will happen to that ECU. Press **Clear Codes** to send it; **Cancel** (the default, so Enter
   does nothing) sends nothing.

- An OBD-II ECU gets Mode 04. It deletes its stored and pending codes, their freeze frames and test results, and
  resets its readiness monitors, so the car may fail an emissions or roadworthiness check until it has been driven
  enough to complete them again. Permanent codes (Mode 0A) stay until the ECU sees the fault gone.
- A UDS ECU gets ClearDiagnosticInformation for every code (14 FF FF FF).
- Do it with the ignition on and the engine off. ECUs refuse otherwise, and the answer is shown under the list, for
  example "0x7E8 refused: conditions not correct (is the engine running?)". After an ECU clears its codes they're
  read again, so the list shows what's left.
- On a listen-only bus nothing can be sent, and the dialog's request is refused.

The Dashboard's DTC List has **Clear Codes in ...** in a code's right-click menu. It opens this window with that ECU
chosen in the dialog: the dashboard itself never sends anything.

Save Poll Set... keeps whether DTCs are read while polling, how often, the UDS ECUs and the status mask.

Poll Sets
=========

Save Poll Set... writes the bus, addressing, rate limit and the ticked PIDs (with their intervals) to an `.obd` file;
Load Poll Set... ticks them again. A poll set made for one vehicle works on another as long as its ECUs use the same
addresses; PIDs a vehicle doesn't support are refused and then skipped.


Graphing the Values
===================

The answers are ordinary CAN frames in the capture (0x7E8 and so on), so anything that decodes with a DBC file can
show them once a DBC file describes them:

1. **Make DBC...** writes a DBC file for the OBD-II answers and attaches it to the OBD bus. It has a message for
   each ECU found by Discover ECUs (or, before discovery, for the usual addresses 0x7E8 to 0x7EF), with every
   Mode 01 PID SavvyCAN knows as a signal: PID_0C_EngineSpeed, PID_0D_VehicleSpeed and so on. The frame view, the
   signal viewer and the graph window then decode the answers.
2. **Graph Polled PIDs** opens a graph window with a graph for each ticked PID (one per ECU that has answered, for a
   PID asked of all ECUs). Graphs of the other bus can be added to the same window with its usual New Graph
   button, so both are on one time line.

The DBC file is a normal file: keep it, load it in the DBC File Manager later to decode a saved log again, or share
it. It stays attached for this session; to have it loaded every time, add it in the DBC File Manager.

A dashboard whose OBD-II signals name a DBC file that isn't loaded offers **Make DBC...** in its bar: the same DBC,
for the ECUs its signals name, under the file name they give.

If a DBC file of the same name is already loaded and has every ECU, Make DBC... just attaches it to the bus again.
If it lacks one of the ECUs now found, remove it in the DBC File Manager first (closing graphs that use it), or save
the new DBC under another name.

Answers that span several frames (the VIN, for example) can't be described by a DBC file; they show in the poller
window only.


Things to Know
==============

- **Gateways:** some vehicles only answer OBD-II requests with the ignition on, and some (many EVs) answer only a
  few Mode 01 PIDs; their other values need manufacturer-specific requests, which the poller doesn't send yet.
- **Answers to all ECUs:** a PID ticked in an "All" row is sent to every ECU, and the poller waits the full 50 ms for
  all of them to answer. The Value column then shows which ECU answered last.
- **Timing:** an answer arrives a few milliseconds after the ECU measured the value. Next to the time between two
  requests for the same PID that's usually small.
