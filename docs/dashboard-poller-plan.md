# Dashboard phase 9: the dashboard brings its OBD-II polling with it

Scope: link the OBD-II Poller (PID polling and DTC polling) to opening and running a dashboard, so a `.sdash` file
that shows OBD values or trouble codes can bring the polling it needs, and the dashboard follows what the poller is
doing. A plan, not code. Written against `fork-ci` at `5ef4589` (2026-12-06). Each phase below is a small PR from
and into `fork-ci`. Linked from `docs/dashboard-roadmap.md`, phase 9.

---

## 1. Why

On the Astra J test (2011, OBD port on bus 1 at 500 kbit/s, engine ECU 0x7E8, PIDs 05 0C 0F 11 1F), the user had to:

1. open Send Frames > OBD-II Poller, pick the bus, tick the PIDs (or Load Poll Set...), tick "Read DTCs while
   polling" and press Start Polling, every time, before the dashboard showed anything;
2. type each UDS ECU's reply ID twice: once in the poller's UDS ECUs table (so it asks) and once in the dashboard's
   Options > DTC Settings > extra reply IDs (so the DTC list reads the answers).

The dashboard's DTC list stays empty until step 1 is done, and nothing says why beyond the general empty-list text.

## 2. What exists today (what this plan builds on)

| Piece | Where | What it gives |
|---|---|---|
| Poll sets | `Obd2Window::pollSetToJson()` / `pollSetFromJson()` (`re/obd2window.cpp`), saved as `.obd` | Bus, addressing, request rate, ticked PIDs with intervals (`items`), `dtcIntervalMs`, `udsEcus` (name, request, reply), `udsStatusMask`. `pollSetFromJson` requires `"format": "SavvyCAN OBD-II poll set"` and reads the mask with `.mid(2)` (so it needs the `0x`) |
| DTC polling | `Obd2Window::setDtcPolling(on, seconds)`, `readDtcs()`; `Obd2Poller::setDtcInterval()`, `readDtcs()` | `readDtcs()` refuses ("Discover the ECUs first, or list UDS ECUs") when nothing was discovered and no UDS ECU is listed |
| UDS ECUs | `Obd2Window::setUdsEcus()` / `udsEcus()`; the private slot `udsEcusChanged()` pushes them to the poller | There is **no public signal** when they change: `udsEcusChanged` is a private slot, not a signal. Phase 9a adds one |
| What the poller may send | `Obd2Poller::isServiceAllowed()`, `isUdsDtcRequest()` | Mode 01, 03, 07, 09, 0A and UDS `19 02 <mask>` to a listed UDS ECU; anything else refused. Clearing (Mode 04, UDS 14) only through `clearDtcs()` / `clearUdsDtcs()`, called only from the confirmed `Obd2ClearDialog` |
| Window lifetime | `MainWindow::showObd2Window()` | The poller window is made on first use and raised. Its `closeEvent` stops polling. It lives until SavvyCAN exits |
| Dashboard → poller today | `DashboardWindow::setClearCodesCallback()`, wired in `MainWindow::showDashboard()` to `showObd2Window()` + `Obd2Window::askToClear()` | The pattern this plan copies: the dashboard asks through a callback, the poller window does the sending (after its own confirmation) |
| DTC reply IDs | `DtcSettings` (`dashboard/dtctracker.h`): `obd11Bit`, `obd29Bit`, `extraIds`, `extendedAddressing`, `j1939`, `descriptionsFile`; saved as the `.sdash` `dtc` object | Not bus-specific: `isReplyId(id, extendedFrame)` |
| DTC list | `DtcListWidget` (`dashboard/dashdtc.*`): `dtcSource` filter (all/obd/uds/kwp/j1939), `presentOnly`, right-click Clear Codes on a row (nothing on empty space), a painted empty-state text | |
| The OBD DBC | `OBD2::makeDbc()` (`bus_protocols/obd2_dbc.cpp`) | One message per ECU named `OBD2_ECU_7E8` (8 hex digits for 29-bit, `OBD2_ECU_18DAF110`), multiplexed on `PID` (under `Service` = 0x41), signals named `PID_0C_EngineSpeed`; bitmap PIDs are `PID_20_SupportedPids` |
| Dashboard window | One `DashboardWindow`, made on first use. Closing it only hides it (`hideEvent` disarms controls); New and Open replace the layout in the same window | So "the dashboard closes" means a non-spontaneous hide, and "another one opens" means New, Open or Paste Layout (replace) |
| Unknown `.sdash` keys | `DashLayout::extra` | Older SavvyCAN builds keep a new top-level key and write it back, so adding one needs no format version bump |

## 3. Decisions this plan takes (confirmed by the answers in section 10)

- **The dashboard still never sends a frame for polling.** Everything below goes through the OBD-II Poller window and
  its `Obd2Poller`, with the same allowlist. The dashboard only asks, as Clear Codes already does.
- **Starting a poll is sending, and is the user's decision.** Polling puts Mode 01/03/07/0A and UDS 19 02 requests
  on a vehicle's bus. They're read-only, but they add bus load, can wake modules, and change what the log holds. So
  opening a dashboard never starts a poll unless the user clicked to start it, or chose earlier, on this computer, to
  always start this file's poll set. A file can't give itself that permission (section 8).
- **Live data from the poller is not saved.** UDS reply IDs the poller lists are added at run time; the `dtc` object
  in the file is unchanged.
- **One new top-level key, `obd2`**, holding a poll set in the same shape as a `.obd` file, so the poller's own
  `pollSetToJson`/`pollSetFromJson` read and write it.
- **Small PRs in an order that fixes the two complaints first** (9a, 9b), then the stored poll set (9c), hints and
  deriving a poll set from the layout (9d), and the AI path (9e).

## 4. The link between the two windows

`DashboardWindow` knows nothing of `MainWindow` or `re/`; keep it that way.

- **`dashboard/pollerlink.h`** (new, plain structs, no Qt widgets):
  - `PollerStatus`: `bool exists` (the poller window has been made), `bool running`, `int bus`, `bool addressing29`,
    `QList<PollItem>` (ECU reply ID or 0 for all, PID, interval), `int dtcIntervalMs` (0: not reading DTCs while
    polling), `QList<UdsEcuRef>` (name, request ID, reply ID), `quint8 udsStatusMask`, `QString startedBy` (the
    `.sdash` path that started it, or empty: started by the user), `QString problem` (listen-only bus, no connection,
    from the poller's own warning text).
  - `PollerLink`: a set of `std::function`s the dashboard calls, all set by MainWindow:
    `status()`, `loadPollSet(QJsonObject, QString *error)`, `startPolling(QString startedBy)`, `stopPolling()`,
    `readDtcsNow()`, `setDtcPolling(bool on, int seconds)`, `showPoller()`.
  - `DashboardWindow::setPollerLink(PollerLink)` and a slot `DashboardWindow::pollerChanged(const PollerStatus &)`.
- **`Obd2Window`** gets:
  - a public signal `linkStateChanged()` emitted from `startPolling`, `stopPolling`, `stateUpdated` (running flips),
    `udsEcusChanged`, `dtcSettingsChanged`, `busChanged`, `addressingChanged` and `tableChanged` (ticks and
    intervals), coalesced with a zero-length single-shot timer so a Load Poll Set emits once;
  - `linkState()` building the status above from the window's copy of the poller's state (no cross-thread reads);
  - `startedBy` bookkeeping: set by the link's `startPolling(path)`, cleared whenever the user changes ticks,
    intervals, bus, addressing, UDS ECUs or the DTC box in the window, or presses Start Polling there themselves.
- **`MainWindow`**:
  - splits `showObd2Window()` into `obd2WindowCreate()` (make it, wire it, don't raise) and the existing raise;
  - in `showDashboard()`, sets the `PollerLink` (each function creates the poller window if needed) and connects
    `Obd2Window::linkStateChanged` → `dashboardWindow->pollerChanged(obd2Window->linkState())`, also when the poller
    window is made after the dashboard;
  - starting a poll from the dashboard opens the poller window behind the dashboard (shown, not raised), so the user
    can see it and stop it there; the dashboard shows a polling line with Stop (section 6.4).

## 5. The dashboard follows the poller live (phase 9a)

### 5.1 UDS ECU reply IDs added at run time

- `DtcTracker::setLinkedReplyIds(QList<QPair<int, quint32>>)`: (bus, reply ID) pairs, kept apart from
  `DtcSettings`. `feed()` treats a frame as a reply when `config.isReplyId(...)` **or** its (bus, ID) is linked.
  Linked IDs use normal addressing (the poller lists only normal-addressing UDS ECUs).
- `DashboardWindow::pollerChanged()` sets them from the poller's UDS ECUs, on the poller's bus, **while they are
  listed in the poller**, polling or not (a Read DTCs Now, or a tester, may ask them at any time). A change clears
  nothing already in the list; it only changes what's read next.
- Not saved: `DtcSettings::toJson()` and the `dtc` object don't change. `DashboardWindow::currentLayout()` is
  unchanged, so `isDirty()` doesn't flip when the poller changes.
- **DTC Settings dialog**: a read-only line under the extra IDs: "From the OBD-II Poller (bus 1, not saved): BCM
  0x7EA, 0x18DAF158". "None" when the poller lists none; hidden before the poller window exists.
- **DTC list tooltip**: its "Reply IDs:" line adds "from the poller: ...".

### 5.2 Hints when a list filters out what the poller reads

- A DTC list with `dtcSource` "obd" while the poller lists UDS ECUs, or "uds" while it reads OBD-II DTCs (DTC
  polling on, ECUs found), paints a dim last line: "The poller also reads UDS codes from 2 ECUs; this list shows
  OBD-II only (Properties)". Same for "kwp" / "j1939" lists while the poller reads OBD-II or UDS.
- When the poller reads 11-bit OBD-II DTCs but `obd11Bit` is off (or 29-bit and `obd29Bit` off), the DTC list and
  the DTC Settings dialog say so: "The poller asks 0x7DF, but DTC Settings doesn't read 0x7E8-0x7EF." The plan
  doesn't switch it on behind the user's back: they turned it off.

## 6. The poll set in the `.sdash` (phase 9c)

### 6.1 The `obd2` key

```json
"obd2": {
  "bus": 1,
  "addressing": "11-bit",
  "maxRequestRate": 20,
  "items": [{"ecu": "0x7E8", "pid": "0x0C", "intervalMs": 0},
            {"ecu": "0x7E8", "pid": "0x05", "intervalMs": 1000}],
  "dtcIntervalMs": 5000,
  "udsEcus": [{"name": "BCM", "request": "0x7E2", "reply": "0x7EA"}],
  "udsStatusMask": "0xFF",
  "onOpen": "ask"
}
```

- The same keys as a `.obd` file (without `format`/`version`), so `DashLayout::obd2` (a `QJsonObject`, like `dtc`)
  goes to `Obd2Window::pollSetFromJson()` after the link adds the format and version. `onOpen` is the dashboard's
  own: `"ask"` (default) or `"off"` (never offer). There is no value that starts polling without asking (section 8).
- `pollSetFromJson` becomes more forgiving, for files written by hand or by AI: `udsStatusMask` with or without `0x`;
  `pid` and `ecu` as numbers or hex strings with or without `0x`; `ecu` missing means `"all"` (the functional
  request); a PID unknown to the PID table is kept (the poller asks; a refusal marks it unsupported, as today).
- A poll set for a bus that isn't open: loading says so, as `pollSetFromJson` already does ("Bus 3 isn't open;
  using bus 1"), and the offer (6.2) shows it before anything starts.
- `docs/sdash-format.md` gets an "OBD-II polling" section and a top-level row; `docs/sdash.schema.json` a `$defs/obd2`
  with `additionalProperties: true`. Format version stays 1: older builds keep the key and ignore it.

### 6.2 Opening a dashboard with a poll set

On Open (also a file opened from the command line or Recent) with an `obd2` key and `onOpen` not `"off"`, the
dashboard shows a bar like its review and alert banners, not a modal dialog:

> This dashboard polls 5 PIDs from 0x7E8 and reads DTCs every 5 s on bus 1 (OBD-II Poller).
> **[Start Polling]** [Load Only] [Not Now] ☐ Always start this file's polling on this computer

- **Start Polling**: `loadPollSet` then `startPolling(path)`. The poller window opens behind the dashboard.
- **Load Only**: loads the set into the poller without starting, and shows the poller window, for the user to check
  and start there.
- **Not Now**: nothing; the bar goes. Options > OBD-II Polling... (6.5) still has Start.
- **Always...**: remembered in `QSettings` under the file's absolute path with a hash of the `obd2` object
  (`Dashboard/AutoPoll/<path>` = hash). Next time the same file with the same poll set starts polling on open, and
  the bar says "Polling started (this file's choice). [Stop] [Don't start it again]". A changed poll set, or the file
  moved, asks again.
- The bar also carries the poller's problem, if any (listen-only, no connection on that bus), and Start is then
  disabled with the reason, using the poller's own check.
- Not offered in log review or with no connection open at all; it waits until a connection opens (connectionsChanged)
  while the file is still open.

### 6.3 When the poller is already doing something

Compared on bus, addressing, items, DTC interval and UDS ECUs:

| Poller now | What the bar offers |
|---|---|
| Not made yet, or stopped | As 6.2 |
| Running, and its set **covers** the dashboard's (same bus and addressing; every item polled at least as often; DTCs read at least as often; every UDS ECU listed) | Nothing to ask: "Already polling what this dashboard needs." No bar buttons |
| Running, same bus and addressing, doesn't cover it | **[Add to Current Poll]** (default: union of items, the shorter interval wins, the shorter DTC interval, UDS ECUs joined), [Replace], [Not Now] |
| Running on another bus or addressing | [Replace] (stops, loads, starts), [Not Now]. Adding isn't possible: one poller, one bus |

Add and Replace take the poll over: `startedBy` becomes this file. The merge is a pure function
(`Obd2Window::mergePollSets(a, b)` on JSON, and `covers(a, b)`), so it's unit tested without a bus.

### 6.4 While it runs, and when the dashboard closes or another opens

- The dashboard status line shows "Polling: bus 1, 5 PIDs, DTCs every 5 s [Stop] [Show Poller]" whenever the poller
  is running, whoever started it.
- **Closing the dashboard** (a non-spontaneous hide; minimising doesn't count) stops a poll that this dashboard
  started, unless the user has since taken it over in the poller window (`startedBy` cleared, section 4). The poller
  window's status says "Stopped: the dashboard that started it closed." A poll the user started is never stopped by
  the dashboard.
- **New, Open or Paste Layout (replace)**: the old file's poll is treated the same way as closing, but only after the
  new file's offer is answered: if the new file's set is accepted with Replace or Add, polling carries on without a
  gap; if it's declined or the new file has none, the old file's poll stops.
- Quitting SavvyCAN stops polling as now (the poller window's close).

### 6.5 Options > OBD-II Polling...

A dialog in the dashboard to see and edit the stored set without touching the poller:

- the bus, addressing and rate; a table of ECU, PID, PID name (from the PID table), interval; DTCs every N s (or
  off); the UDS ECUs and mask; the on-open choice ("Ask", "Off"), and "Forget 'always start'" when it's remembered;
- **From Poller** (copies the poller's current set: `pollSetToJson`), **From Layout** (6.6 / 9d), **Import .obd...**,
  **Clear** (removes the key);
- **Start Polling** / **Load into Poller** as the bar's buttons.

OK marks the dashboard changed; Save writes the key.

## 7. Read DTCs from the dashboard (phase 9b)

- **DTC list right-click**, also on empty space (today `addMenuActions` returns when not on a row):
  - "Read DTCs Now (OBD-II Poller)" → `PollerLink::readDtcsNow()`;
  - "Read DTCs Every 5 s" (checkable; reflects `dtcIntervalMs`) → `setDtcPolling(on, 5)`, and starts the poller if it
    isn't running (with the dashboard as `startedBy` when it was stopped);
  - Clear Codes on a row stays as it is.
- **Empty state**: the painted text gets two click areas, "Read DTCs now" and "every 5 s", when nothing has replied
  yet (`replyCount() == 0`) and the dashboard is live.
- **`Obd2Window::readDtcsFromDashboard()`**: when ECUs have been found or UDS ECUs listed, `readDtcs()` as the button
  does. When neither, it discovers first (Mode 01 PID 00, read-only), then reads once on `discoveryFinished` if an
  ECU answered; otherwise the DTC status says "No ECU answered on bus 1". If the poller is stopped and the open
  dashboard has an `obd2` set the poller hasn't loaded, it loads that set first (without starting PID polling), so
  the bus and UDS ECUs are the dashboard's.
- The answer comes back through the poller's DTC status; the dashboard shows the same line in its status bar for a
  few seconds ("Reading DTCs from 0x7E8...", "No ECU answered on bus 1").
- Disabled in log review: a past moment is on screen. Allowed while paused or in edit mode.
- Like Clear Codes, the dashboard sends nothing here; the poller's allowlist decides what goes out. No Arm needed:
  Arm Controls is for frames the dashboard sends itself.

## 8. Safety

| Rule | How it holds |
|---|---|
| The dashboard never sends frames for polling or DTCs | Every path goes through `PollerLink` → `Obd2Window` → `Obd2Poller`. The dashboard's `DashSender` isn't used. A TestDashboard test runs every new action with a send callback that fails the test if called |
| Polling stays read-only | No change to `Obd2Poller::isServiceAllowed()` or `isUdsDtcRequest()`: Mode 01/03/07/09/0A and UDS 19 02 only. A poll set from a file can only tick PIDs (Mode 01), set the DTC interval and list UDS ECUs (19 02 to their request IDs). It can't name a service. A TestObd2Poller test keeps the allowlist pinned |
| Clearing stays a confirmed action in the poller | Nothing in phase 9 calls `clearDtcs()` / `clearUdsDtcs()`. A file can't ask for a clear. Clear Codes from the dashboard still opens `Obd2ClearDialog` with Cancel as default |
| Triggers never send | Unchanged: no trigger action starts polling, reads DTCs or clears. (A "start polling" trigger action is left out on purpose) |
| Controls stay behind Arm Controls | Unchanged; the poll is not a control, and starting it doesn't arm anything. Pasting and opening still disarm |
| **Is starting a poll on open "sending"?** | **Yes.** The poller sends; the dashboard doesn't. So it's never automatic by default: the user clicks Start Polling in the bar, or ticks "Always start this file's polling on this computer" once. That choice lives in the user's `QSettings`, keyed by the file's path and a hash of its poll set, so a downloaded or AI-written file can't start polling by itself, and an edited poll set asks again |
| The user stays in control | The poller window opens whenever the dashboard starts it; the dashboard's status line shows polling with Stop; closing the dashboard stops what it started; the poller's own Stop and close still stop everything. Listen-only and missing connections are refused as the poller refuses them today |
| Paste Layout never starts anything | It reports the `obd2` set ("Polls 5 PIDs on bus 1, DTCs every 5 s; you'll be asked before it starts") and stores it. The offer bar appears only on Open (or from Options > OBD-II Polling...) |

## 9. Hints and deriving the poll set from the layout (phases 9d and 9e)

### 9.1 Which PIDs a layout needs

`DashPollSet::fromLayout(const DashLayout &, DBCHandler *)` (new, `dashboard/dashpollset.*`):

- takes every signal reference: widgets (`DashLayout::allSignals()`), derived signals' inputs and trigger inputs;
- a reference is an OBD PID when its message name matches `OBD2_ECU_([0-9A-F]{3}|[0-9A-F]{8})` and its signal name
  `PID_([0-9A-F]{2})_...`. The ECU reply ID comes from the message name (works even when the DBC isn't loaded); the
  bus is the reference's bus. `PID_xx_SupportedPids` signals are skipped (discovery asks those);
- gives one item per (bus, ECU, PID), interval 0 (polled in turn with the rest; the rate limit spreads them). A
  layout with PIDs on more than one bus keeps the bus with the most and reports the others ("PIDs on bus 2 left
  out: one poller, one bus");
- adds DTC polling (5 s) when the layout has a DTC list, an event log with DTC events, or a DTC trigger. UDS ECUs
  can't be read from signals, so From Layout keeps whatever UDS ECUs the stored set already has (From Poller fills
  them in).

Used by Options > OBD-II Polling... > From Layout, by the offer when a file has PID signals but no `obd2` key (9.2),
and by the hints.

### 9.2 Hints

Only while live (not in log review, not with a loaded log and no connection):

- **A value bound to an OBD PID that isn't polled**: the widget's title tag shows "not polled" instead of "stale",
  with a tooltip "PID 0C from 0x7E8 isn't in the OBD-II Poller's poll". The status line counts them: "3 values need
  OBD-II polling [Poll Them]". Poll Them works out the set (9.1) and offers it as in 6.2/6.3 (Add to Current Poll
  when the poller runs on that bus).
- **A file with PID signals and no `obd2` key**: on Open, the same bar as 6.2 with the derived set: "This dashboard
  shows 5 OBD-II PIDs that nothing is polling. [Poll Them] [Not Now]". Nothing is written to the file unless the user
  saves it from Options > OBD-II Polling....
- **A DTC list, DTC event log or DTC trigger, and nothing asking for codes** (the poller isn't reading DTCs, and no
  DTC reply has been seen for a minute): the empty state says "Nothing is asking for trouble codes: the OBD-II
  Poller isn't reading DTCs" with the 9b links; the Triggers dialog shows the same line next to a DTC trigger.
- **The OBD DBC isn't loaded** but the layout uses `OBD2_ECU_*` messages: "not found" today; the tooltip adds "Make
  DBC... in the OBD-II Poller writes it" (a button to do it from the dashboard is question 9).

### 9.3 AI (phase 9e)

- **Copy Signal List for AI**: a short paragraph after the preamble when an OBD DBC (`OBD2_ECU_*` messages) is loaded:
  "To have SavvyCAN offer to poll these PIDs when the dashboard opens, add `"obd2": {"bus": N, "items": [{"ecu":
  "0x7E8", "pid": "0x0C"}], "dtcIntervalMs": 5000}`; SavvyCAN asks the user before it polls. Leave it out and SavvyCAN
  works it out from the PID_xx_ signals." The spec's address already points to the full section.
- **Paste Layout**: `DashLayoutImport` reads `obd2` forgivingly (as 6.1, plus `"pids": ["0C", "0D"]` as a shorthand
  for items from all ECUs, and `"dtcSeconds"` for `dtcIntervalMs`), drops `onOpen` values other than `"ask"`/`"off"`
  (reported), and reports what it found. Add as pages: the sets are merged (`mergePollSets`) when they share a bus,
  else the dashboard's is kept and the pasted one reported. Replace: the pasted set replaces it. Never starts polling.
- Schema test: `$defs/obd2` keys equal what `DashLayoutImport` accepts; the spec has the section.

## 10. Questions for the user (answered 2026-12-06)

All twelve were answered on 2026-12-06, each with the recommended answer below; the phases are built to them.

1. **On opening a dashboard with a poll set: ask, always start, or a per-file setting?**
   Answered: **ask, with a bar (not a modal dialog), and an "Always start this file's polling on this computer"
   box** remembered locally, keyed by path and poll-set hash. Never a setting inside the file.
2. **When the dashboard starts polling, should the poller window open?**
   Answered: **yes, behind the dashboard (not raised)**, plus a polling line with Stop in the dashboard's status
   bar. Alternative: keep it hidden until Show Poller.
3. **The poller is already running a different set: what's the default?**
   Answered: **Add to Current Poll** when the bus and addressing match (union, shorter intervals); Replace or Not
   Now otherwise; say nothing when the running set already covers the dashboard's.
4. **When the dashboard closes or another file opens, stop the poll it started?**
   Answered: **yes, unless the user changed or restarted it in the poller window since**; never stop a poll the
   user started themselves. Minimising doesn't count as closing.
5. **Which UDS reply IDs from the poller does the dashboard read, and when?**
   Answered: **every UDS ECU listed in the poller, on the poller's bus only, while listed** (polling or not), not
   saved, shown in DTC Settings.
6. **Read DTCs Now from the dashboard with nothing discovered: discover first?**
   Answered: **yes**, discovery is Mode 01 PID 00 (read-only), then one read.
7. **Read DTCs Now with the poller stopped and the dashboard holding its own poll set: load the dashboard's set
   first?** Answered: **yes** (bus and UDS ECUs from the dashboard), without starting PID polling.
8. **Offer to poll when a file has PID signals but no `obd2` key, and with what interval?**
   Answered: **yes, offer the derived set in the same bar; interval 0** (in turn, spread by the rate limit: on the
   Astra's 5 PIDs at 20 requests a second that's about 4 updates a second each). Nothing written until saved.
9. **A button in the dashboard to Make DBC when the layout's OBD DBC is missing?** It writes and loads a file, and
   sends nothing. Answered: **yes, as optional phase 9f**; until then the tooltip points to Make DBC....
10. **Can a file say `"onOpen": "off"`?** Answered: **yes**, "ask" and "off" only. No value starts polling.
11. **Polling and Read DTCs from the dashboard in log review?** Answered: **disabled in log review** (the screen
    shows the past), allowed while paused and in edit mode.
12. **A trigger action "start polling" or "read DTCs"?** Answered: **no.** Triggers stay free of anything that
    sends, directly or through the poller.

## 11. Phases

All from and into `fork-ci`, one PR each, in this order. Tests run in the `savvycan-test:qt6.10` Docker image with
ASan/UBSan, as the earlier phases; Fork Build CI (Linux, Windows, unit tests) before merging. Files in the worktree
are CRLF, the repo stores LF. Nothing under `test/obd2-data` is touched (private car logs).

### 9a: the link, and the dashboard follows the poller (`dashboard-poller-link`, built 2026-12-06)

As built: `PollerStatus` in `dashboard/pollerlink.h`; `Obd2Window::linkState()`, `linkStateChanged()` (coalesced;
the poller's state only counts when running or the ECUs found change, not for stats), `startPollingFor()` and
`startedBy()`; `MainWindow::obd2LinkChanged()`; `DashboardWindow::pollerChanged()` / `pollerStatus()`;
`DtcTracker::setPoller()` / `isLinkedReplyId()`; `DtcListWidget::pollerHints()`; the DTC Settings line
(`DtcSettingsDialog::pollerIdsText()`). The `PollerLink` set of functions (section 4) waits for 9b, its first user. Tests: `TestObd2Window::testLinkState`,
`TestDashboard::testDtcPollerLink` and `testDtcPollerHints` (`TestDashboard` 162 with the clock fix merged in,
`TestObd2Window` 30, `TestObd2Poller` 32, under ASan/UBSan).

- `dashboard/pollerlink.h`; `Obd2Window::linkStateChanged`, `linkState()`, `startedBy`; `MainWindow::obd2WindowCreate()`
  and the wiring in `showDashboard()`; `DashboardWindow::setPollerLink()` / `pollerChanged()`.
- `DtcTracker::setLinkedReplyIds()`; the DTC Settings line; the DTC list tooltip; the filter and 11/29-bit hints (5.2).
- Tests: **TestObd2Window**: `linkStateChanged` once per Load Poll Set, on start, stop, UDS ECU edits, DTC box and
  bus changes; `linkState()` contents; `startedBy` cleared by each user edit and by the window's Start. **TestDashboard**:
  linked IDs read on their bus and not on another; not in `toJson()`, `isDirty()` unchanged; the DTC Settings line;
  the filter hint text for each `dtcSource`; 11-bit-off hint.
- Docs: `help/dashboard.md` (DTC Settings: IDs from the poller), `help/obd2.md` (the dashboard reads the UDS ECUs
  listed here), `FORK-CHANGES.md`, roadmap status row.

### 9b: Read DTCs from the dashboard (`dashboard-read-dtcs`, built 2026-12-06)

As built (stacked on 9a): `PollerLink` (`readDtcsNow`, `setDtcPolling`) in `dashboard/pollerlink.h` and
`PollerStatus::dtcStatus`; `Obd2Window::readDtcsForDashboard()` and `setDtcPollingForDashboard()` (discovering
first when nothing was found and no UDS ECU is listed; turning DTC polling off stops a poll with no PIDs ticked);
`MainWindow::obd2WindowCreate()` (makes the poller window without raising it; a poll started from the dashboard
shows it behind the dashboard); `DashboardWindow::setPollerLink()`, `readDtcsNow()`, `setDtcPolling()` and a status
note for `PollerNoteMs` (10 s) that follows the poller's DTC status; `DtcListWidget` menu items (rows and empty
space) and empty-state links, refused in log review. Loading the dashboard's own poll set first (question 7) waits
for 9c. The allowlist was already pinned by `TestObd2Poller::testOnlyReadOnlyServices`, so no poller test was added.
Tests: `TestObd2Window::testReadDtcsForDashboard`, `testDtcPollingForDashboard`, `TestDashboard::testDtcReadFromDashboard`
(`TestDashboard` 163 with the clock fix merged in, `TestObd2Window` 32, `TestObd2Poller` 32, under ASan/UBSan).

- The DTC list's menu on rows and empty space; empty-state links; `Obd2Window::readDtcsFromDashboard()` (discover,
  then read; load the dashboard's set when stopped, once 9c exists — until then the poller's current set); the status
  line coming back.
- Tests: **TestObd2Window**: with nothing found, it discovers and reads once after `discoveryFinished` (fake ISO-TP
  and clock as the existing tests); with UDS ECUs only, it reads at once; refused on a listen-only bus with the reason.
  **TestDashboard**: the menu actions exist on empty space, call the link, are disabled in log review; the send
  callback is never called. **TestObd2Poller**: allowlist pinned (01/03/07/09/0A, 19 02 to a listed ECU; 04 and 14
  refused by `request()`).
- Docs: `help/dashboard.md` (Trouble Codes), `help/obd2.md`, `FORK-CHANGES.md`.

### 9c: the poll set in the file, the offer on open (`dashboard-poll-set`, built 2026-12-06)

As built (stacked on 9b): the poll set as plain data in `bus_protocols/obd2_pollset.{h,cpp}` (`OBD2PollSet::PollSet`
with `toJson`, forgiving `fromJson`, `describe`; `covers`, `merged`, `sameBus`) instead of functions on
`Obd2Window`, so the dashboard compares without `re/`; `Obd2Window::pollSetToJson`/`pollSetFromJson` use it (the
`.obd` loader still needs `format`), plus `currentPollSet()`, `applyPollSet()`, `usePollSetForDashboard()` (Load,
Start, Add, Replace; DTCs alone discover first), `stopPollingForDashboard()` and `renamePollOwner()` (Save As keeps
the poll the dashboard's). `PollerLink` gained `usePollSet`, `stopPolling`, `showPoller`, `currentPollSet` and
`renameOwner`; `PollerStatus::pollSet()`. `DashLayout::obd2` (also kept by Paste Layout, which reports it and lets a
paste with only a poll set through). In `DashboardWindow`: one bar for the offer and the polling line;
`answerPollOffer()`, `offerPollSet()`, `stopPolling()`; the "always" choice in `Dashboard/AutoPoll/<sha1 of the
absolute path>` = sha1 of the compact `obd2` JSON without `onOpen` (the path is hashed because QSettings keys can't
hold every path); the offer waits for the link, for Live, and (for "always") for the window to show; closing
offers it again when the window shows. Whether the poll set's bus can send uses the dashboard's existing bus check
(`DashSender::busProblem`), so it works before the poller window exists. Start Polling and Load into Poller in the
Options dialog go through the bar when the poller runs. Question 7 (Read DTCs loads the dashboard's set when the
poller is stopped) is in. Tests: `TestObd2Window::testPollSetForgiving`, `testPollSetCoversAndMerge`,
`testPollSetForDashboard`; `TestDashboard::testPollSetInFile`, `testPollOffer`, `testPollAlwaysStart`,
`testPollStopsWithDashboard`, `testPollSetDialog`, and the example and schema tests cover `obd2`
(`TestDashboard` 168, `TestObd2Window` 35, `TestObd2Poller` 32, under ASan/UBSan).


- `DashLayout::obd2`; forgiving `pollSetFromJson` (format optional through a flag, mask with or without `0x`, numbers
  or hex); `Obd2Window::mergePollSets()` / `covers()`; the offer bar (6.2, 6.3); the remembered "always" choice; the
  polling line with Stop; stop on close / on replacing the file (6.4); Options > OBD-II Polling... (6.5).
- Tests: **TestObd2Window**: `pollSetFromJson` without format, mask forms, number PIDs, `ecu` missing; `mergePollSets`
  (union, shorter intervals, UDS join, different bus refused) and `covers` truth table; `startedBy` set by the link.
  **TestDashboard** (with a fake `PollerLink` that records calls): round trip of `obd2` through save and open; the bar
  for each row of 6.3; Start/Load/Not Now; "always" stored by path and hash, a changed set asks again, a moved file
  asks again; nothing started in log review or with no connection; close stops only a poll it started and not one the
  user took over; minimise doesn't stop; New/Open with Replace carries on, decline stops; the send callback never
  called.
- Docs: `docs/sdash-format.md` (section and top-level row), `docs/sdash.schema.json` (`$defs/obd2`), an example in
  `docs/sdash-examples/` (an OBD page: the Astra's five PIDs with a DTC list), `help/dashboard.md` (OBD-II Polling),
  `help/obd2.md` (polling started by a dashboard; who stops it), `FORK-CHANGES.md`.

### 9d: hints, and the poll set from the layout (`dashboard-poll-hints`, built 2026-12-06)

As built (stacked on 9c): `DashPollSet` in `dashboard/dashpollset.{h,cpp}` (`pidOf`, `fromLayout`, `showsDtcs`,
`isPolled`, `pidText`); the bus is the reference's, else the bus its DBC file is attached to, else 0. The hint count
lives in the poll bar (no separate status line): "N OBD-II PIDs on this dashboard aren't polled..." with Poll Them
and Not Now, or appended to the polling line while a poll runs. A value counts when its PID isn't polled, its bus can
send, and it is missing or stale. `DashboardWindow::pollThemSet()` is the derived set, or the file's set merged with
the derived PIDs when they're on its bus and not covered (unknown keys kept). An offer that isn't the file's own set
never auto-starts and never offers "always". `SignalHub::setNotPolled()` carries the tooltip reasons;
`DtcListWidget::emptyText()`, `DashTriggerDialog::setDtcNote()`, `PollSetDialog::setFromLayout()`/`useLayout()`.
`TestDashboard` 172 under ASan/UBSan.


- `DashPollSet::fromLayout()`; "not polled" tags; the status count with Poll Them; the bar for files with PID signals
  and no `obd2` key; the "nothing is asking for codes" lines in the DTC list and Triggers dialog; the missing-DBC
  tooltip.
- Tests: **TestDashboard**: mapping from 11-bit and 29-bit message names, bitmap signals skipped, derived and trigger
  inputs counted, several buses reported, DTC widgets add DTC polling; tags and status text against a fake
  `PollerStatus`; no hints in log review; the derived offer never writes the file.
- Docs: `help/dashboard.md`, `docs/sdash-format.md` (what Open does with PID signals), `FORK-CHANGES.md`.

### 9e: AI-written poll sets (`dashboard-poll-ai`, built 2026-12-06)

As built (stacked on 9d): the signal list's OBD paragraph fills its example from the loaded OBD DBC (that file's
bus, its first ECU and PID, the bitmap skipped). `DashLayoutImport::readPollSet` rewrites the shorthands into the
stored keys (`pids` joins any `items`; `dtcSeconds` only when `dtcIntervalMs` is absent), lower-cases `onOpen`,
and names keys outside `pollSetKeys()`. Joining is `DashPollSet::joined()` (merge on the same bus keeping the
dashboard's keys, else the dashboard's kept; a dashboard set with nothing to poll takes the pasted one), used by
`addImportedLayout` and, for the report, by `PasteLayoutDialog::setCurrentPollSet()`. `pollThemSet()` now uses the
shared `DashPollSet::mergedInto()`. `TestDashboard` 175 under ASan/UBSan.


- The Copy Signal List paragraph; `DashLayoutImport` for `obd2` (forgiving forms, shorthand, report, merge on Add,
  replace on Replace, never starts).
- Tests: **TestDashboard**: the paragraph appears only with an OBD DBC loaded; each forgiving form; `onOpen` values
  other than ask/off dropped and reported; merge and replace; schema keys equal the import's; spec section present;
  the examples still import with nothing to repair.
- Docs: `docs/sdash-format.md` (Asking an AI), `docs/sdash.schema.json`, `FORK-CHANGES.md`.

### 9f (optional, question 9): Make DBC from the dashboard (`dashboard-make-obd-dbc`, built 2026-12-07)

As built (stacked on 9e): the action is a **Make DBC...** button in the poll bar rather than in a tooltip (tooltips
can't be clicked); the tooltip points to it. `DashPollSet::missingDbcs()` (file names given by `OBD2_ECU_` signals
that `getFileByName` doesn't find, case ignored), `PollerLink::makeDbc(path, bus, ecus)`,
`Obd2Window::makeDbc(path, bus, ecus, error)`, `DashboardWindow::makeObdDbc()` (save dialog, suggesting the
signals' file name in `OBD2/LastDbcFolder`) and `makeObdDbcAt(path)`. Offered in log review too, since it sends
nothing. `TestDashboard` 176, `TestObd2Window` 36 under ASan/UBSan.


- A "Make OBD DBC" action in the missing-DBC hint, calling the poller's `makeDbc()` through the link with the ECUs
  the layout names. Writes and loads a file; sends nothing.
- Tests: **TestObd2Window** (`makeDbc` with given ECUs), **TestDashboard** (the hint and the call).

## 12. Testing on hardware

On the Astra J (bus 1, 500 kbit/s, 0x7E8):

1. Save a dashboard with the five PIDs and a DTC list, with `obd2` from the poller (From Poller). Close SavvyCAN,
   open it, open the file: the bar appears; Start Polling; values move within a second; the poller window is behind.
2. Close the dashboard: polling stops. Reopen with "Always" ticked: it starts by itself and says so.
3. Start a different poll by hand in the poller first, then open the file: Add to Current Poll; check the union.
4. Read DTCs Now from an empty DTC list with the poller never opened: discovery, then the codes (or "none").
5. List a UDS ECU in the poller only: its codes appear in the dashboard's list without touching DTC Settings.
6. A layout pasted from an AI with PID signals and no `obd2`: the derived offer, then polling.
7. With the bus set to listen-only: Start is disabled with the reason; nothing goes out (check the frame list).
