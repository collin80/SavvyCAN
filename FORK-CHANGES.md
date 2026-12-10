# Changes in this fork (`fork-ci`)

`fork-ci` follows [collin80/SavvyCAN](https://github.com/collin80/SavvyCAN) `QT6WIP` (synced at `e56f5a3`,
2026-10-29). On 2026-10-28 collin80 merged `fork-ci` itself into `QT6WIP` (`4fb1746`, taking `fork-ci` as of
`6411223`), so upstream now has everything this file lists up to then: the CAN FD series, GitHub repos, log notes,
the OBD-II Poller, FlexRay, the loader and saver fixes and the fork CI workflow. He then removed this file and the
README notice again (`e56f5a3`); they stay on `fork-ci` only.

`fork-ci` only adds what isn't upstream yet:

| Change | Branch | Upstream |
|---|---|---|
| OBD-II Poller after the first car test: polls from its own thread (no more stalls behind a busy GUI); a bitmap answer that comes after discovery's wait is still followed; supported-PID answers in the generated DBC | `obd2-car-fixes` | not offered yet |
| Connections can't be removed while another thread sends on them (lock on the connection list) | `obd2-car-fixes` | not offered yet |
| FlexRay capture, phase 2: the cycle count is a first-class field (Slot and Cycle columns in the frame list) instead of payload byte 0; the stored payload is the true FlexRay payload, while DBC decoding still multiplexes on the cycle | `flexray-phase2-model` | not offered yet |
| Preferences dialog fits small screens: settings in a scroll area, Close button always visible, size capped to the screen | `fix-settings-dialog-size` | not offered yet |
| Every window fits the screen it opens on: size capped and kept on screen each time it is shown (saved sizes from a bigger monitor too); the six windows too tall for a laptop scroll, with their buttons kept visible | `fix-window-sizing` | not offered yet |
| Preferences dialog: F1 help works after the dialog has been closed and reopened, and other key releases are no longer swallowed | `fix-settings-f1-help` | not offered yet |
| qmake build (`SavvyCAN.pro`) links on Linux again: no stray Windows OpenGL library, and the handler factory, crop log and search window sources it was missing | `fix-qmake-link` | not offered yet |
| Signal dashboard, phase 1: RE Tools > Dashboard shows DBC signals as large values on a grid, saved to `.sdash` files | `dashboard-phase1`, merged into `fork-ci` as `14f7548` (#23) | not offered yet |
| Signal dashboard, phase 2: gauges, bars and indicator lamps, colour zones, needles that ease to new values, Duplicate, change a widget's type | `dashboard-phase2-widgets`, merged as `ee40d22` (#25) | not offered yet |
| Signal dashboard, phase 3: live graphs, pages, drag-and-drop layout editing, a Signals panel to drag from, full screen | `dashboard-phase3-layout`, merged as `931cae0` (#26) | not offered yet |
| Signal dashboard, phase 4: its own Dashboard menu, derived signals (formulas), log review at the time cursor, fast updates, statistic and table widgets | `dashboard-phase4`, merged as `a3432ca` (#27) | not offered yet |
| Signal dashboard, phase 5a: a DTC list of the trouble codes in OBD-II (Mode 03/07/0A) and UDS (19 02) replies, with descriptions from a CSV | `dashboard-phase5a-dtc`, merged as `1a2cfa7` (#29) | not offered yet |
| Signal dashboard, phase 5b: triggers (a formula or a DTC appearing) that alert, flash, mark the log, switch page, snapshot or start/stop logging; an event log; Find in Log | `dashboard-phase5b-triggers`, merged as `cf8aff3` (#30) | not offered yet |
| OBD-II Poller reads trouble codes: Mode 03/07/0A (read-only) once or while polling, in a new DTCs tab; still never clears them | `obd2-dtc-polling`, merged as `43c5a5b` (#31) | not offered yet |
| OBD-II Poller reads UDS trouble codes: ReadDTCInformation (19 02) from UDS ECUs the user lists, in the DTCs tab (normal addressing) | `obd2-uds-dtcs`, merged as `85e2b7c` (#32) | not offered yet |
| Signal dashboard, phase 6a: raw message (bit grid with fading changes and the DBC's signals), message rate (with "missing") and bit flags widgets; a "message missing" trigger | `dashboard-phase6a-re`, merged as `3f28a31` (#33) | not offered yet |
| Signal dashboard, phase 6b: cell grid (signals by pattern, min/max/avg/spread), XY plot with a fading trail, state timeline, histogram | `dashboard-phase6b-analysis`, merged as `2e49396` (#34) | not offered yet |
| Signal dashboard, phase 6c: label widget, sparkline under a value, up to three needles on a gauge, compass | `dashboard-phase6c-polish`, merged as `1531618` (#35) | not offered yet |
| Signal dashboard, phase 5e: J1939 DM1/DM2 and KWP2000 (18) trouble codes in the DTC list, with the J1939 transport protocol and a stale DM1 | `dashboard-phase5e-j1939-kwp`, merged as `036f652` (#36) | not offered yet |
| OBD-II Poller clears trouble codes (dashboard phase 5f): Clear Codes in ECU... sends Mode 04 or UDS 14 FF FF FF to one ECU after a confirmation; the dashboard's DTC list opens it for a code's ECU | `obd2-dtc-clear`, merged as `df1d038` (#37) | not offered yet |
| DBC signal encoder (dashboard phase 7a): writes signal values into a payload, the inverse of decoding; Intel float signals now decode right in graphs and gauges; signal attribute values (such as `GenSigStartValue`) load | `dbc-signal-encoder`, merged as `a9d26b1` (#39) | not offered yet |
| DBC editor: deleting a signal or message deletes it (it was released with `free()` although made with `new`) and leaves nothing pointing at it | `dbc-handler-delete-fix`, merged as `105f8fd` (#42) | not offered yet |
| Send Frames: double-click a row's MsgName to set its data by DBC signal value (multiplexed signals included) | `sender-signal-values`, merged as `0c1ba44` (#44) | not offered yet |
| Signal dashboard, phase 7b: buttons and toggles that send a DBC signal's value, behind an Arm Controls switch, with confirmations, rate limits and every frame in the event log | `dashboard-phase7b-controls`, merged as `f263cbf` (#40) | not offered yet |
| Signal dashboard, phase 7c: sliders and number boxes that send a value (once when let go, or while held), and a keep-alive that sends a message every N ms | `dashboard-phase7c-values`, merged as `de68944` (#41) | not offered yet |
| Dashboard keep-alive rolling counter: a signal's value `counter` goes up one step with each frame sent | `keepalive-counter`, merged as `2b3fc1b` (#43) | not offered yet |
| Signal dashboard, phase 8: layouts written by AI: the `.sdash` format written down (spec, JSON Schema, examples), Copy Signal List for AI, and Paste Layout, a forgiving import that repairs and reports before applying | `dashboard-ai-layouts`, merged as `5ef4589` (#45) | not offered yet |
| Dashboard clock steady against bad timestamps: a lone far-off frame (garbled serial data) doesn't move it, sent frames never jump it, and an adapter clock jump during a capture is taken out instead of blanking graphs and firing Message Missing | `dashboard-clock-fix`, merged as `61ca3d0` (#47) | not offered yet |
| GVRET timestamps: the device's 32-bit clock carried on through its 71.6-minute wrap, the time offset in 64 bits (it overflowed when a device had been on for over 36 minutes), garbled timestamps stamped on arrival, and a device clock that jumps or starts again followed within half a second | `gvret-timestamps`, merged as `99e811b` (#50) | not offered yet |
| GVRET time sync guard: only the time sync reply asked for when connecting (within 2 s) is taken; one misread from frame data after a garbled stream is ignored instead of moving the device's time | `gvret-sync-guard`, merged as `864949a` (#57) | not offered yet |
| FlexRay slot×cycle matrix: a grid of FlexRay slots against cycle counts for reverse engineering: a snapshot grid (P1), activity and multiplexing (P2), then live updates, click-to-filter, a graph and CSV export (P3); analysis only, it sends nothing | `claude/flexray-slot-cycle-matrix-7beb43` merged as `c43fa6f` (#17), `claude/flexray-matrix-p2` as `6927953` (#18), `claude/flexray-matrix-p3-8d3d42` as `29184ab` (#52) | not offered yet |
| Signal dashboard, phase 9a: the dashboard follows the OBD-II Poller: DTC lists read the UDS ECUs listed in the poller (on its bus, not saved, shown in DTC Settings) and say when their filter or DTC Settings hides what the poller reads | `dashboard-poller-link` (#46), merged as `e4603ad` (#55) | not offered yet |
| Signal dashboard, phase 9b: Read DTCs from the dashboard: the DTC list's right-click menu and empty-list links have the OBD-II Poller read the codes now or every 5 s (finding the ECUs first); the poller sends | `dashboard-read-dtcs` (#48), merged as `e4603ad` (#55) | not offered yet |
| Signal dashboard, phase 9c: the poll set in the `.sdash` (`obd2` key): offered in a bar when the file opens (Start Polling, Load Only, Add to Current Poll / Replace), an opt-in "always start" kept on this computer only, a polling line with Stop, a poll the dashboard started stops when it closes; Options > OBD-II Polling... | `dashboard-poll-set` (#49), merged as `e4603ad` (#55) | not offered yet |
| Signal dashboard, phase 9d: hints when the dashboard's OBD-II PIDs aren't polled ("not polled" tags, a count with Poll Them), a poll set worked out from the PID signals (offered for files without one, never written unless saved; From Layout in Options > OBD-II Polling...), "nothing is asking for trouble codes" in DTC lists and the Triggers dialog | `dashboard-poll-hints` (#51), merged as `e4603ad` (#55) | not offered yet |
| Signal dashboard, phase 9e: poll sets written by an AI: Copy Signal List for AI tells it how to add `obd2` when an OBD DBC is loaded (an example from that DBC); Paste Layout reads `"pids"` and `"dtcSeconds"` shorthands, drops `onOpen` values other than ask/off, and joins a pasted poll set to the dashboard's on Add | `dashboard-poll-ai` (#53), merged as `e4603ad` (#55) | not offered yet |
| Signal dashboard, phase 9f: Make DBC from the dashboard: when its OBD-II signals name a DBC file that isn't loaded, the bar offers Make DBC..., which has the OBD-II Poller write it for the ECUs the signals name and load it (writes a file, sends nothing) | `dashboard-make-obd-dbc` (#54), merged as `e4603ad` (#55) | not offered yet |
| This file and the README notice | `fork-ci` only | removed upstream (`e56f5a3`) |

**Builds:** every push to `fork-ci` builds a Linux x64 AppImage and a Windows x64 package. Download them from the
*Fork Build (Linux + Windows)* runs under **Actions**.

## How this file is kept

Every fix or new feature that lands on `fork-ci` gets:

- an entry in the [change log](#change-log), newest first, giving the date, the branch, what changed and why;
- an update to the tables below if it changes what's supported or merged;
- its upstream pull request link in the change log once one is opened.

---

## CAN FD support

Everything here is in upstream `QT6WIP`.

| Interface or file | Receive FD | Send FD | FD setup (data rate, on/off) | Branch |
|---|---|---|---|---|
| GVRET (serial, TCP), e.g. ESP32RET on a LilyGO T-2CAN-FD | ✅ | ✅ opcode 20 | ✅ `GET_FD`/`SETUP_FD` from the bus settings panel, firmware permitting | `fix-gvret-qt6`, `fd-send`, `fd-gvret` |
| QtSerialBus (SocketCAN, PEAK, virtualcan, ...) | ✅ FD/BRS/ESI | ✅ | ✅ FD and data rate in the connection dialog | `fd-serialbus` |
| LAWICEL / slcan | ✅ `d/D/b/B` | ✅ | ✅ `Y1/Y2/Y4/Y5` | `fd-lawicel`, `fd-send` |
| MQTT | ✅ FD/BRS/ESI/remote flags | ✅ | n/a | `fd-network` |
| CANlogserver | ✅ `id##<flags><data>` | n/a | n/a | `fd-network` |
| socketcand | ❌ the socketcand protocol has no CAN FD commands | | | |
| CANserver | ❌ fixed 16-byte Panda records, classic only | | | |
| Native CSV | ✅ | ✅ (save) | | `fd-logs` |
| candump | ✅ `##<flags>` | ✅ | | `fd-logs` |
| Vector ASC | ✅ `CANFD` lines, and `d` lines over 8 bytes (CANalyzer 8.x) | ✅ | | `fd-logs` |
| Vector BLF | ✅ objects 100 and 101 | (no BLF saver) | | `fd-logs` |
| PCAN TRC 2.0/2.1 | ✅ `FD/FB/FE/BI` | (no TRC saver) | | `fd-logs` |
| Wireshark SocketCAN pcap | ✅ | (no pcap saver) | | `fd-logs` |
| DBC files | ✅ `VFrameFormat`, `CANFD_BRS`, signals past byte 8 | ✅ saved back | FD and BRS check boxes in the message editor | `fd-dbc` |
| Send Frames window and scripts | n/a | ✅ FD/BRS columns, `can.sendFDFrame()` | DBC CAN FD messages tick FD/BRS | `fd-send`, `fd-dbc` |
| Playback window | n/a | ✅ as loaded, or **Send all frames as CAN FD** (with or without BRS) | n/a | `fd-playback` |

**Frame list:** the frame type column shows `D` for CAN FD frames, with `B` for BRS and `E` for ESI.

**Frame model:** a frame's type and its FD flag always agree (`fd-core`).

## FlexRay support (`flexray-pico`)

| Area | What works |
|---|---|
| pico-flexray connection | "pico-flexray (FlexRay, USB)" in the new-connection dialog. Receive only: FR1 is bus 0, FR2 is bus 1, 10 Mbit/s, listen-only. Lists boards by serial number (`picoflex...`), reconnects when the board is plugged back in. Null frames are kept (type `FN`), payload CRC errors are marked (`F!`, record format 2 only). With record format 2 firmware, frames carry the board's frame-end timestamps. Needs libusb-1.0 at build time and, on Windows, the WinUSB driver (Zadig) |
| Frame representation | `CommFrame::FLEXRAYDataFrame`: ID = 11-bit slot ID, payload = cycle count byte + up to 254 bytes, never CAN FD. The cycle count byte is what pico-flexray's and openpilot cabana's FlexRay DBC files multiplex on |
| Frame list | Type `F` (`FN` null frame, `F!` CRC error); Slot and Cycle columns show the FlexRay slot ID and cycle count (blank for non-FlexRay); DBC interpretation and graphing include FlexRay data frames, overwrite mode also null-only slots |
| Cycle count | A first-class field (`CommFrame::flexRayCycle()`), not stuffed into the payload; the payload is the true FlexRay payload. DBC decoding uses `flexRayDecodePayload()` to rebuild the `[cycle][payload]` layout, so the pico-flexray / cabana DBCs still multiplex on the cycle. Native CSV keeps the on-disk `[cycle][payload]` data bytes, so older logs load unchanged |
| FlexRay header details | Indicators, header CRC, frame CRC, the device's CRC check and whether the time is the device's are kept with each frame (`CommFrame::setFlexRayHeader()` and friends). Not shown or saved yet, apart from null/CRC error |
| DBC decoding | Signals anywhere in a 255-byte message (was 64) |
| Native CSV | `FR` in the flags column; rows up to 255 bytes; old files load unchanged |
| Frame Info, Flow View, signal editor | Frames over 64 bytes no longer overflow their fixed buffers: per-byte statistics cover the first 8 bytes (Frame Info), the first 64 bytes are shown (Flow View, bit grids) |
| Not done | Stock firmware sends no timestamps (frames get the PC's time per USB transfer); saving the header details to logs; other log formats, a DBC `VFrameFormat` for FlexRay (FlexRay messages over 8 bytes load as CAN FD messages, which only matters for Send Frames and saving) |

## Branches

| Branch | Based on | Contents | Upstream PR |
|---|---|---|---|
| `fix-gvret-qt6` | `QT6WIP` | GVRET crash when saving bus settings (collin80/SavvyCAN#910); zero-length and CAN FD frame parsing (collin80/SavvyCAN#1121) | merged in [#1135](https://github.com/collin80/SavvyCAN/pull/1135) |
| `fd-send` | `fix-gvret-qt6` | Sending CAN FD: GVRET opcode 20, LAWICEL DLC and IDs, Send Frames FD/BRS columns, `can.sendFDFrame()` | merged: [#1135](https://github.com/collin80/SavvyCAN/pull/1135) |
| `fd-core` | `QT6WIP` | One CAN FD representation: frame type and FD flag kept in step; `isDataFrame()` | merged: [#1134](https://github.com/collin80/SavvyCAN/pull/1134) |
| `fd-serialbus` | `fd-core` | QtSerialBus CAN FD | merged: [#1136](https://github.com/collin80/SavvyCAN/pull/1136) |
| `fd-lawicel` | `fd-core` | LAWICEL CAN FD receive fixes and data rate | merged: [#1137](https://github.com/collin80/SavvyCAN/pull/1137) |
| `fd-logs` | `fd-core` | CAN FD in log files | merged: [#1138](https://github.com/collin80/SavvyCAN/pull/1138); `ba3d4ee` (ASC `d` lines, CRTD check) merged: [#1150](https://github.com/collin80/SavvyCAN/pull/1150) |
| `fd-network` | `fd-core` | MQTT and CANlogserver CAN FD | merged: [#1139](https://github.com/collin80/SavvyCAN/pull/1139) |
| `fd-gvret` | `fd-send` + `fd-serialbus` | GVRET `GET_FD`/`SETUP_FD` | merged: [#1140](https://github.com/collin80/SavvyCAN/pull/1140) |
| `fd-dbc` | `fd-send` + `fd-core` | DBC CAN FD messages | merged: [#1141](https://github.com/collin80/SavvyCAN/pull/1141) |
| `fd-playback` | `fd-core` | Playback: send all frames as CAN FD; last frames of a burst no longer dropped | merged: [#1149](https://github.com/collin80/SavvyCAN/pull/1149) |
| `github-phase0-refactor` | `fork-ci` | File dialogs split from loading and saving logs and DBC files; Candump save result | in `QT6WIP` via `4fb1746` |
| `github-phase1-load` | `fork-ci` | GitHub repos: loading logs and DBC files, sign-in, download cache | in `QT6WIP` via `4fb1746` |
| `github-shared-repos` | `fork-ci` | One GitHub repo list for logs and DBC files | in `QT6WIP` via `4fb1746` |
| `github-polish` | `fork-ci` | SavvyCAN GitHub App built in, Choose Repos..., EV-CANlogs preloaded | in `QT6WIP` via `4fb1746` |
| `log-notes` | `fork-ci` | Log notes: format, native CSV block, `.notes.md` file | in `QT6WIP` via `4fb1746` |
| `obd2-car-fixes` | `fork-ci` | OBD-II poller in its own thread, targetted frames, connection list lock; bitmap PIDs in the DBC | not offered yet |
| `obd2-phase4-dbc` | `fork-ci` | OBD-II DBC, Graph Polled PIDs, clock warning; graph and DBC fixes; `TestObd2Dbc` | in `QT6WIP` via `4fb1746` |
| `obd2-phase3-window` | `fork-ci` | OBD-II Poller window, help page, `TestObd2Window` | in `QT6WIP` via `4fb1746` |
| `obd2-phase2-poller` | `fork-ci` | OBD-II poll engine `Obd2Poller`, `TestObd2Poller` | in `QT6WIP` via `4fb1746` |
| `obd2-phase1-pids` | `fork-ci` | OBD-II PID table and decoder, `TestObd2Pids` | in `QT6WIP` via `4fb1746` |
| `obd2-phase0-tests` | `fork-ci` | ISO-TP and UDS unit tests ported to `CommFrame`; UDS payload contract; UDS Scanner NRC | in `QT6WIP` via `4fb1746` |
| `github-install-check` | `fork-ci` | The save window checks the SavvyCAN app is installed on the repo | in `QT6WIP` via `4fb1746` |
| `github-help` | `fork-ci` | Help page for the GitHub windows, F1 and Help buttons | in `QT6WIP` via `4fb1746` |
| `github-phase2-save` | `fork-ci` | Saving logs and DBC files to GitHub: conflicts, new branch and pull request, New Repo... | in `QT6WIP` via `4fb1746` |
| `fix-loader-bounds` | `fork-ci` | Microchip and Wireshark loaders limit the byte count to the data given | in `QT6WIP` via `4fb1746` |
| `fix-pcaplite-bounds` | `fork-ci` | pcaplite skips records over 256 bytes and stops at broken block sizes | in `QT6WIP` via `4fb1746` |
| `log-notes-ui` | `fork-ci` | Log notes dialog on save, templates, Log Notes panel, File > Log Notes... | in `QT6WIP` via `4fb1746` |
| `log-notes-capture` | `fork-ci` | Log notes when capture starts, in continuous logs; markers in the panel and graphs | in `QT6WIP` via `4fb1746` |
| `log-notes-github` | `fork-ci` | Log notes with GitHub: `.notes.md` downloaded with a log and committed with GitHub saves | in `QT6WIP` via `4fb1746` |
| `log-notes-presets` | `fork-ci` | Marker presets: prepared marker texts with a key each, Next and Undo keys, panel buttons | in `QT6WIP` via `4fb1746` |
| `flexray-pico` | `fork-ci` | FlexRay frames, the pico-flexray connection, and FlexRay sending via the firmware injector | in `QT6WIP` via `4fb1746` |
| `flexray-phase1-capture` | `flexray-pico` | Device timestamps, null frames, FlexRay header details (roadmap phase 1) | in `QT6WIP` via `4fb1746` |
| `flexray-phase2-model` | `fork-ci` | FlexRay cycle count a first-class field (not payload byte 0), Slot/Cycle columns, DBC decode via `flexRayDecodePayload()` (roadmap phase 2) | not offered yet |
| `fork-ci` | upstream `QT6WIP` | Upstream plus the changes that aren't merged yet, this file and the README notice | - |

## Other pull requests `fork-ci` carried

Until they were merged upstream (all of them are now in `QT6WIP`), `fork-ci` also carried these open pull requests:
collin80/SavvyCAN#1081, collin80/SavvyCAN#1082, collin80/SavvyCAN#1083, collin80/SavvyCAN#1085,
collin80/SavvyCAN#1086, collin80/SavvyCAN#1087, collin80/SavvyCAN#1093, collin80/SavvyCAN#1094,
collin80/SavvyCAN#1095, collin80/SavvyCAN#1099 and collin80/SavvyCAN#1101.

## Known issues

- **OBD-II Poller not yet tried on a car since `obd2-car-fixes`:** the thread change is tested with fake
  connections only; ThreadSanitizer can't judge it (Qt isn't built for it), and its reports were all at Qt's queued
  call hand-offs.

- **DBC files leak when unloaded** (found by `TestObd2Dbc` under LeakSanitizer; upstream too, not fixed yet):
  `DBCFile`'s destructor frees only its nodes, never its message handler, messages or signals, and
  `DBCSignalHandler::removeAllSignals()` calls `free()` on signals made with `new`.
- **GVRET FD layout:** the `GET_FD`/`SETUP_FD` byte layout proposed in
  [#1140](https://github.com/collin80/SavvyCAN/pull/1140) was merged upstream as proposed. Upstream ESP32RET
  implements it since collin80/ESP32RET#59; T-2CAN-FD board support is collin80/ESP32RET#60.
- **socketcand and CANserver:** classic CAN only (see the CAN FD table).
- **Vehicle Spy:** logs load but can't be saved; the saver was never written (see `fix-log-savers`).
- **pcapng timestamp resolution** (found in `fix-pcaplite-bounds`, upstream too, not fixed yet): `pcaplite.cpp`
  keeps the last file's resolution, so a pcapng file without the option loaded after one with it gets the wrong
  timestamps.
- **GitHub sign-in:** the token is stored scrambled, not encrypted. Private repos need the SavvyCAN GitHub App
  installed on them (Choose Repos... in File > GitHub Account...).

## Testing

Automated tests cover every CAN FD change above:

- QtTest suites built from this code: mock GVRET and LAWICEL devices, Qt `virtualcan`, a real MQTT broker, the
  Send Frames window;
- cross-checks of the log and DBC files with python-can and cantools;
- AddressSanitizer and UndefinedBehaviorSanitizer on every run.

They run in Docker from a separate test bench repository (private for now). The GVRET paths were also tested on
LilyGO T-2CAN-FD hardware.

---

## Change log

### 2026-12-08: Trouble codes an ECU broadcasts, in the DTC list (`kvaser-canlib`)

- Some ECUs send their trouble code in a message of their own, with no request: a few bytes are the code, and an
  ECU with several codes sends them in turn. **Options > DTC Settings > Broadcast codes** names those messages
  (`EMS = 0x18AAFAF1 @0; BMS = 0x18AA2701 @0`, with `bytes 0-2` and `none 0` when they differ), saved in the
  `.sdash` file as `dtc.broadcast`.
- The DTC list then keeps every such code, with its ECU's name, how many times the ECU came to it and when it was
  last seen; **Codes from** can show them alone. The event log and DTC triggers see them appear and go.
- A code goes when the ECU says "no code", has been round its other codes twice without it, or has sent one other
  code alone for 5 s.
- A value's sparkline draws no more points than it has pixels for (first, lowest, highest and last of each pixel
  column): with a fast signal, or a log played back with the dashboard open, drawing every point kept the GUI
  thread busy and the program stopped responding.
- Dashboard for a technician: Start Logging / Stop Logging on the toolbar (continuous logging with its file and
  notes dialogs); a connection bar showing the adapters and buses with Connect / Disconnect, using the
  connections saved in the Connection window; and start-up options `--dashboard <file>`, `--technician` (only
  the dashboard, locked; closing it ends the program) and `--fullscreen`.
- Dashboard: Options > Keep Up While Hidden (on by default). The dashboard keeps decoding frames while its window
  is closed or minimised, without drawing, so showing it again no longer rebuilds everything from the whole
  frame list (which froze the window for a long time in a long capture). Off gives the old behaviour.
- A dashboard shown again (or opened) with a long capture catches up quickly: finding each signal's latest value
  no longer decodes every frame back to the first while a signal that never came is still wanted (a bus that
  isn't connected). Frames that can't be for a wanted signal are passed over; the values found are the same.
- DBC files that aren't UTF-8 load with their text right: GBK (files from Chinese tools, where a degrees Celsius
  unit is the bytes A1 E6) and Latin-1 are told apart and decoded; before, such units showed as two "unknown
  character" marks.
- Dashboard graphs draw their lines piece by piece (QCustomPlot's fast polylines): as one wide antialiased polyline
  they took most of the GUI thread's time while a log played back.
- In the list these codes sit in the order of their numbers and stay put while present (an ECU sends them in
  turn, so ordering by last seen would shuffle them every second); a code that goes moves down to the cleared ones.
- The descriptions CSV takes these codes in hex (`C10987`), and a descriptions file named without a folder is
  looked for beside the dashboard file.

### 2026-12-07: GVRET ignores time sync replies it didn't ask for (`gvret-sync-guard`)

The two "clock jumps" on the first Astra car test (+1,754 s and +20.5 s) were most likely not the T-2CAN-FD's clock.
Older ESP32RET firmware drops whatever `Serial.write()` doesn't take when USB is slow, which cuts frames. The GVRET
binary protocol has no length prefix or checksum, so SavvyCAN's parser then resyncs on the next `0xF1` it finds,
which may be inside frame data. `F1 01` there reads as a time sync reply, and its four bytes were taken as the
device's time. Since #50, `GvretClock` follows that within half a second; this stops it happening at all.
- `GvretClock::askForSync()` is called when SavvyCAN sends its one time sync request (on connecting).
  `awaitingSync()` is true for `SyncReplyUs` (2 s) after it, until a reply is taken; `syncReply()` takes the reply
  only then.
- The parser checks `awaitingSync()` on `F1 01`. When no reply is expected, it goes back to looking for the next
  `0xF1` straight away, instead of eating four more bytes as a time.
- The unused `continuousTimeSync` flag is gone.
- **Checked:** `TestGvretClock` (13 tests, 3 new) under AddressSanitizer and UBSan in the `savvycan-test:qt6.10`
  image, all unit tests, and the Release app build. Not yet tried with a device.

### 2026-12-07: Make DBC from the dashboard (`dashboard-make-obd-dbc`, dashboard phase 9f)

- `DashPollSet::missingDbcs()` finds the DBC files a layout's `OBD2_ECU_` signals name that aren't loaded (widgets,
  derived signals' and triggers' inputs), with the ECUs their message names give and the bus a signal names.
- The dashboard's bar says which file is missing, with **Make DBC...** and Not Now. It comes before the "not polled"
  line (nothing decodes until the file is loaded) and shows in log review too. The polling line adds it while a
  poll runs. Make DBC... asks where to save (suggesting the file name the signals give, in the folder the poller's
  Make DBC last used), then `PollerLink::makeDbc` has `Obd2Window::makeDbc(path, bus, ecus)` write and attach it:
  the bus a signal names, else the dashboard's poll set's, else the poller's, else 0. A file saved under another
  name is loaded but the status line says the signals still don't find it. Writes a file; sends nothing.
- `Obd2Window::makeDbc` has an overload for given ECUs and bus; the poller's own Make DBC... uses it too.
- Tests: `TestDashboard` 176 (`testMakeObdDbc`), `TestObd2Window` 36 (`testMakeDbcForEcus`), under ASan/UBSan.
  Docs: `help/dashboard.md`, `help/obd2.md`.

### 2026-12-06: Poll sets written by an AI (`dashboard-poll-ai`, dashboard phase 9e)

- **Copy Signal List for AI**, with an OBD DBC loaded (`OBD2_ECU_*` messages from Make DBC), adds a paragraph after
  the preamble: how to add a top-level `obd2` poll set, with an example from that DBC (its bus, its first ECU and
  PID), that SavvyCAN asks before it polls, and that leaving it out is fine (the dashboard works it out from the
  `PID_xx_` signals).
- **Paste Layout** reads an `obd2` poll set more forgivingly: `"pids": ["0C", 13]` (items from all ECUs, added to
  any `items`), `"dtcSeconds"` (when there's no `dtcIntervalMs`), `onOpen` in any case. An `onOpen` other than ask
  or off is left out and reported as a problem; keys it doesn't use are kept and named.
  `DashLayoutImport::pollSetKeys()` lists the keys, and the schema test checks `$defs/obd2` against it.
- Add as pages joins a pasted poll set to the dashboard's when both are on the same bus and addressing (the
  dashboard's `onOpen` and other keys stay), else keeps the dashboard's; the paste report says which before Apply.
  Replace takes the pasted one. Nothing starts polling.
- Tests: `TestDashboard` 175 (`testAiPollSetSignalList`, `testAiPollSetImport`, `testAiPollSetJoin`, and the
  schema test) under ASan/UBSan. Docs: `docs/sdash-format.md` (Paste, Asking an AI), `docs/sdash.schema.json`,
  `help/dashboard.md`.

### 2026-12-06: The dashboard says when its OBD-II PIDs aren't polled (`dashboard-poll-hints`, dashboard phase 9d)

- A new `dashboard/dashpollset.*` works out which OBD-II PIDs a layout shows from its signals' names (messages
  `OBD2_ECU_7E8` or `OBD2_ECU_18DAF110`, signals `PID_0C_...`, as Make DBC writes them; supported-PID bitmaps
  skipped), over widgets, derived signals' inputs and triggers' inputs, so it works without the DBC loaded. One
  poller polls one bus: PIDs on other buses or addressing are left out and reported. DTC widgets and DTC triggers
  add reading DTCs every 5 s.
- Live, with the poller linked: a widget whose PID isn't polled shows "not polled" (tooltip: which PID, which ECU);
  the bar counts them with **Poll Them** and **Not Now**, and the polling line says how many the running poll misses.
  Poll Them offers the worked-out set, or the file's own with the missing PIDs added. Nothing in log review or while
  the bus can't send.
- A file with PID signals and no `obd2` key is offered the worked-out set on open; it's never written to the file
  and never "always started". Read DTCs Now with the poller stopped loads it too.
- **From Layout** in Options > OBD-II Polling... fills the form from the layout, keeping its UDS ECUs and mask.
- DTC lists and the Triggers dialog say "Nothing is asking for trouble codes" when the poller isn't reading DTCs; a
  missing `OBD2_ECU_` message's tooltip points to Make DBC....
- Tests: `TestDashboard` 172 (`testDashPollSetFromLayout`, `testPollHints`, `testDtcCodesHint`,
  `testPollSetDialogFromLayout`) under ASan/UBSan. Docs: `help/dashboard.md`, `docs/sdash-format.md`.

### 2026-12-06: The dashboard brings its OBD-II polling with it (`dashboard-poll-set`, dashboard phase 9c)

- A dashboard file can hold what the OBD-II Poller should poll for it: a new top-level `obd2` object with the keys
  of a `.obd` poll set (bus, addressing, rate, PIDs and intervals, DTC interval, UDS ECUs, status mask) and
  `"onOpen": "ask"` or `"off"`. **Options > OBD-II Polling...** edits it (From Poller, Import .obd..., Clear, PID
  names from the PID table). Format version stays 1; older builds keep the key.
- Opening such a file shows a bar: **Start Polling**, **Load Only**, **Not Now**, and "Always start this file's
  polling on this computer", kept in QSettings under a hash of the file's path with a hash of its poll set (never in
  the file), so a changed poll set or a moved file asks again. When the poller already runs: nothing to ask if it
  covers the dashboard; **Add to Current Poll** (union, shorter interval wins) or **Replace** on the same bus;
  **Replace** only on another bus or addressing. Start waits with the reason while the bus can't send; the offer
  waits in log review.
- While the poller runs, the bar shows what it polls with **Stop** and **Show Poller**. Closing the dashboard
  (not minimising) stops a poll it started, unless the user changed it in the poller since; another file opened
  keeps it until that file's offer is answered. New and Paste Layout (replace) stop it; pasting a poll set only
  stores it. Read DTCs Now with the poller stopped loads the dashboard's poll set first.
- Poll sets are read forgivingly (hex with or without `0x`, numbers, `ecu` left out meaning all ECUs), in a new
  `bus_protocols/obd2_pollset.*` that the poller window's Save/Load Poll Set now uses too. A poll set can only tick
  PIDs, set DTC reading and list UDS ECUs, so it can't ask for anything outside the poller's read-only requests;
  the dashboard still sends nothing.
- Docs: `docs/sdash-format.md` (OBD-II polling), `docs/sdash.schema.json` (`$defs/obd2`), a new example
  `docs/sdash-examples/obd2-poll.sdash`, `help/dashboard.md`, `help/obd2.md`.
- **Checked:** `TestDashboard` 168, `TestObd2Window` 35 and `TestObd2Poller` 32 tests under AddressSanitizer and
  UBSan in the `savvycan-test:qt6.10` image; the app's changed files (MainWindow included) compile. Not yet tried on
  a car.

### 2026-12-06: Read DTCs from the dashboard (`dashboard-read-dtcs`, dashboard phase 9b)

- Found on the Astra J test: the dashboard's DTC list stayed empty until DTC reading was started by hand in the
  OBD-II Poller. Now the list's right-click menu (on a code or on empty space) has **Read DTCs Now (OBD-II Poller)**
  and **Read DTCs Every 5 s**, and an empty list that nothing has replied to shows both as links.
- The poller does the asking with its usual read-only requests. With no ECU found and no UDS ECU listed it finds
  them first (Mode 01 PID 00). Every 5 s starts the poll if it isn't running, for that dashboard, and opens the
  poller window behind the dashboard; unticking it stops a poll left with no PIDs. The dashboard's status line shows
  what the poller says for 10 seconds. Not offered while reviewing a log. The dashboard still sends nothing.
- **Checked:** `TestDashboard` 163 (with the clock fix merged in), `TestObd2Window` 32 and `TestObd2Poller` 32 tests under AddressSanitizer and
  UBSan in the `savvycan-test:qt6.10` image; the app's changed files (MainWindow included) compile. Not yet tried on
  a car.

### 2026-12-06: The dashboard follows the OBD-II Poller (`dashboard-poller-link`, dashboard phase 9a)

- Found on the Astra J test: a UDS ECU's reply ID had to be typed in the poller's UDS ECUs table and again in the
  dashboard's DTC Settings. Now the dashboard's DTC lists read the UDS ECUs listed in the poller, on the poller's
  bus, while they're listed. They aren't saved with the dashboard, and **Options > DTC Settings** shows them.
- A DTC list says so in a grey line when its **Codes from** leaves out codes the poller reads, or when DTC Settings
  doesn't read the poller's OBD-II replies (0x7E8-0x7EF or 0x18DAF1xx unticked).
- Underneath: the poller window reports its state (`Obd2Window::linkState()`, `linkStateChanged()`, coalesced, not
  sent for every reply) and remembers when a dashboard started the poll (`startPollingFor()`) until the user changes
  it; MainWindow passes the state to `DashboardWindow::pollerChanged()`. The dashboard still sends nothing. The plan
  for the rest (Read DTCs from the dashboard, the poll set in the `.sdash`) is `docs/dashboard-poller-plan.md`.
- **Checked:** `TestDashboard` 162 (after merging the clock fix), `TestObd2Window` 30 and `TestObd2Poller` 32 tests under AddressSanitizer and
  UBSan in the `savvycan-test:qt6.10` image; the app's changed files (MainWindow included) compile. Not yet tried on
  a car.

### 2026-12-06: GVRET timestamps that wrap, jump and get garbled (`gvret-timestamps`)

The dashboard clock fix (#47) made the dashboard put up with bad timestamps. This fixes them where they come from,
in the GVRET driver, so logs and the frame list get them right too. A GVRET device stamps frames with a 32-bit
microsecond counter. SavvyCAN added a time offset, worked out once when it connected, to put them on the clock that
sent frames are stamped by. That went wrong in four ways:
- **The counter wraps every 71.6 minutes.** Received frames then jumped back 4,295 s, while sent frames carried on.
- **The offset was a 32-bit number.** It overflowed when the device had been on for more than about 36 minutes
  before SavvyCAN connected.
- **Garbled timestamps were taken as they came.** The T-2CAN-FD gives frames with random timestamps when its
  serial stream is misread.
- **A jump in the device's clock was never noticed.** On the first Astra car test, the T-2CAN-FD's clock jumped
  1,754 s ahead, then 20.5 s more. From then on, every OBD-II answer was stamped about 30 minutes after its request.

The changes:
- **New `GvretClock` (`connections/gvretclock.h`, header only).** It turns each frame's 32-bit timestamp into host
  time: the time basis plus the time since it, the clock sent frames are stamped by.
  - The counter's turn nearest host time is taken, so the wrap doesn't show.
  - A frame up to 100 ms ahead of host time brings the device's time back to it: a fast device clock never stamps
    frames later than they came in.
  - A frame behind host time keeps the device's time, up to 30 s: frames that waited in a buffer really are older.
    If frames stay more than 1 s behind by the same amount for 5 s, the device's clock fell behind, and is taken
    from host time again.
  - Any other frame is stamped with the time it came in. If frames stay off by the same amount for half a second
    (and at least 3 frames), the device's clock jumped or started again, and its time is taken from host time again.
  - All in 64 bits. The time sync reply sets it when connecting, or the first frame if there's no reply.
- **`connections/gvretserial.*`** uses it in place of `timeBasis`, `rebuildLocalTimeBasis()` and the check on every
  tick. Host time carries on across Reset Timestamps, so a reset needs nothing more. The "use system time" option is
  unchanged.
- **Tests:** `TestGvretClock`, 10 cases:
  - steady, and a device on for an hour before connecting;
  - the counter wrapping;
  - garbled timestamps;
  - a jump ahead, and a device starting again;
  - a backlog read all at once;
  - a clock that falls behind, and a fast clock over an hour;
  - the first frame seeding the clock.
- **Car log:** its received timestamps were replayed as the device's counter, with host time from the
  computer-stamped requests. Frames more than 1 s from host time went from 768,748 to 0, with one correction at
  each of the two jumps, and every garbled frame was stamped with host time.
- **Help:** a paragraph on timestamps in Connecting To GVRET Devices.

### 2026-12-06: A dashboard clock that bad timestamps can't break (`dashboard-clock-fix`)

Found in the first car test of the dashboard (a 2011 Astra J on a LilyGO T-2CAN-FD). About a minute in, three
things went wrong while the gauges stayed right:
- the graphs went blank;
- message rates read 0/s or 55/s instead of 20/s and 80/s;
- Message Missing triggers fired with gaps such as "no frame for 3724547 ms".

There were two causes:
- **Garbled frames with random timestamps.** Bus 0 was on but not wired, and gave 40 garbled frames with
  timestamps up to 6,183 s. Each one pushed the dashboard's clock ahead.
- **The adapter's clock jumped 1,754 s ahead.** The frames SavvyCAN sent kept being stamped by the computer's
  clock, so each OBD-II request (20 a second) looked like a playback starting again, and cleared the graphs.

The changes:
- **New `FrameClock` in `dashboard/signalhub.*`.**
  - A received frame more than 1 s behind the clock, or more than 5 s ahead, moves it only when the next received
    frame agrees: a playback starting again, or a clock jump. On its own it's a stray. It is held until the next
    frame decides, then shown with the clock's time.
  - Sent frames never move the clock that far.
  - A jump ahead larger than the time that really passed is taken out of frame times from then on. `realTimeUs()`
    maps hub times back for log review, the frame list, log notes, Find in Log and snapshot files.
  - Loading, reviewing and replaying a log use the same rules.
- **Checked:**
  - `TestDashboard` gains four tests: the clock itself, stray timestamps, an adapter clock jump with sent frames on
    the old clock, and a real gap in a log kept as a gap. It's 160/160 under AddressSanitizer and UBSan.
  - Two tests where a playback "started again" with a single frame now give it a second.
  - The car log, replayed as it was recorded, no longer blanks the graphs or fires false alerts.

### 2026-12-06: Dashboard layouts written by AI (`dashboard-ai-layouts`, dashboard phase 8)

- **The `.sdash` format is written down** for people and AIs: `docs/sdash-format.md` covers the file, the grid and
  every widget type with its settings, defaults and ranges; `docs/sdash.schema.json` is a JSON Schema (draft
  2020-12); `docs/sdash-examples/` has four complete dashboards that use every widget type between them.
- **Dashboard > Copy Signal List for AI** (also Options in the dashboard window) copies the loaded DBC files'
  signals as compact text, with a paragraph pointing the AI to the format: file and bus, message name, ID, length
  and CAN or CAN FD, then each signal's unit, range, value names and multiplexing.
- **Paste Layout...** (Options, and the Dashboard menu) reads what the AI wrote: a whole file, a page or a list of
  widgets, even inside a Markdown block. It fills in what's missing, matches signal names without regard to case
  (filling in file and message), moves overlapping widgets, puts right values in the wrong form, and reports every
  change, each control and any signal it can't find (with the closest name) before anything is applied. Then it
  adds new pages or replaces the dashboard. Controls arrive disarmed.
- Chosen instead of an MCP server, which works only with clients that speak MCP; it stays a possible later step.
- **Checked:** `TestDashboard` 156 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image;
  the Release app builds. Not yet tried with a real chat's output.

### 2026-12-06: A rolling counter in the dashboard's keep-alive (`keepalive-counter`)

- A keep-alive signal whose value is `counter` goes up by one step (its factor) with each frame sent, from its
  lowest value to its highest (the DBC's range, else what its bits hold), then round again. Each start counts from
  the lowest, and a frame held back or refused sends the same count again.
- Checksums aren't worked out: each ECU has its own algorithm, so they wait for a bench ECU that needs one.
- **Checked:** `TestDashboard` gains a test (counting, wrapping, restarting, Properties).

### 2026-12-06: Dashboard sliders, number boxes and keep-alives (`dashboard-phase7c-values`, dashboard phase 7c)

- **Add > Slider** and **Add > Number Box** send a number for a DBC signal, kept inside a range (the DBC's unless
  set) and on a step (the DBC's factor unless set). They send once when let go, or 1 to 10 times a second while
  held. The number box steps with - and +, or takes a typed number.
- **Add > Keep-Alive** sends a message every 100 ms to 60 s until it's stopped or the controls are disarmed, with
  a value for each signal chosen (blank keeps the last frame seen, or the DBC's start values). It counts the frames
  it sends, and writes starting and stopping to the event log rather than every frame.
- Same rules as the buttons and toggles: nothing sends until Arm Controls, confirmations unless turned off, the rate
  limits, and a frame the connection won't take stops a keep-alive.
- **Checked:** `TestDashboard` 147 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Not yet tried on a bus.

### 2026-12-06: Send Frames rows set by signal value (`sender-signal-values`)

- In **Send Frames**, double-clicking a row's **MsgName** (its ID must be in a loaded DBC) opens **Signal Values**:
  each signal with its value decoded from the row's data. Change any of them and the data is encoded from them
  (multiplexors first, so a multiplexed signal goes in the right place); a value out of range or not a number is
  shown in red and OK waits until it's fixed. Remote frames have no data, so they're refused.
- **Checked:** `TestDbcEncode` gains a test of the dialog (decode, encode, multiplexing, errors) under
  AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.

### 2026-12-06: Dashboard buttons and toggles that send frames (`dashboard-phase7b-controls`, dashboard phase 7b)

- **Add > Button** sends a value of a DBC signal when clicked, or one value while held and another when let go.
  **Add > Toggle** switches a signal between two values. Values are numbers or value-table names.
- Nothing sends until **Arm Controls** in the toolbar; a red bar says which buses frames go out on. Closing the
  window, Edit Layout, Pause, reviewing a log, opening another dashboard, changing a control or a bus that can't
  send any more (disconnected, listen-only) disarm them; a held button lets go first.
- Each frame takes its ID, length and CAN FD from the DBC, and the message's other signals keep the bytes of the
  last frame of that message seen on that bus (else the DBC's start values, or 0).
- Asks before sending unless turned off per control; at most 10 frames a second per control and 50 for the
  dashboard; every frame sent, and arming and disarming, goes into the event log.
- **Checked:** `TestDashboard` 140 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Not yet tried on a bus.

### 2026-12-06: Deleting DBC signals and messages (`dbc-handler-delete-fix`)

- Deleting a signal or a message in the DBC editor released it with `free()` although it was made with `new`, so
  its destructor never ran (AddressSanitizer: alloc-dealloc-mismatch). They're deleted now; a deleted message takes
  its signals with it.
- A deleted signal leaves nothing pointing at it: it leaves its multiplexor's list, the signals it multiplexed
  become plain signals, and the message forgets it as its multiplexor. Decoding and saving check for a missing
  multiplexor instead of following a null pointer.
- **Checked:** `TestDbcEncode` gains a test that fails under AddressSanitizer on the old code. Not fixed here: a
  graph or search window that uses a signal deleted in the editor still holds a pointer to it.

### 2026-12-06: DBC signal encoder, and three decoding fixes (`dbc-signal-encoder`, dashboard phase 7a)

- `dbc/dbc_encode.*` writes a value into a frame's payload for a DBC signal: both byte orders, signed, unsigned
  and float, factor and offset, value names, multiplexors set to select the signal, other bits left alone. Values
  the signal can't hold are refused with a reason. Nothing uses it to send yet: it's the base for the dashboard's
  controls (7b, 7c).
- **Fixed:** float signals in Intel byte order decoded wrongly in graphs, gauges and the dashboard (the frame
  details already showed them right).
- **Fixed:** a negative 64-bit signed signal hit undefined behaviour in the decoder.
- **Fixed:** signal attribute values in a DBC (`BA_ ... SG_ ...`) loaded as 0, and so were saved back as 0.
- **Checked:** `TestDbcEncode` 17 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image,
  including a round trip over every signal of the example DBCs.

### 2026-12-05: OBD-II Poller clears trouble codes, after asking (`obd2-dtc-clear`, dashboard phase 5f)

- **Clear Codes in ECU...** in the OBD-II Poller's DTCs tab: pick an ECU found, all OBD-II ECUs, or a listed UDS ECU;
  the dialog says what clearing does (codes, freeze frames, readiness monitors; can't be undone) and only sends
  Mode 04 or UDS `14 FF FF FF` when you press Clear Codes. Cancel is the default.
- The ECU's answer is shown under the list (cleared, or refused with the reason), and its codes are read again.
- The poller's safety list is unchanged: polling, Read DTCs and one-off requests still refuse Mode 04; only the two
  clear calls the dialog makes can send it.
- The Dashboard's DTC list has **Clear Codes in ...** in a code's right-click menu, which opens the poller's dialog
  for that ECU; the dashboard still never sends.
- **Checked:** `TestObd2Poller` 32, `TestObd2Window` 29 and `TestDashboard` 130 under AddressSanitizer and UBSan, in
  the `savvycan-test:qt6.10` image. Help pages and roadmaps updated (5e marked merged). Not yet tried on a car.

### 2026-12-05: Dashboard reads J1939 and KWP2000 trouble codes (`dashboard-phase5e-j1939-kwp`, dashboard phase 5e)

- **J1939:** the DTC list reads DM1 (active) and DM2 (previously active) broadcasts from any ECU, single frames and
  multi-packet messages (BAM and RTS/CTS), shown as `SPN 110 FMI 0` with the lamps and occurrence count. The ECU is
  its source address. Active codes grey out when that ECU's DM1 stops for 3 s. DTC Settings can turn it off.
- **KWP2000:** replies to ReadDTCsByStatus (`18`) on the usual reply IDs, with the status in words.
- **Codes from** in the list's Properties can pick KWP2000 or J1939; trigger patterns and the descriptions CSV take
  `SPN 110 FMI 0` and `SPN 110`.
- **Checked:** `TestDashboard` 129 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Help page and roadmap updated (6c marked merged). Not yet tried with a live bus.

### 2026-12-05: Dashboard labels, sparklines, needles and compass (`dashboard-phase6c-polish`, dashboard phase 6c)

- **Label:** text with no signal for headings and notes, with size (or fitted), alignment and colour.
- **Sparkline:** a Value can draw a small line of the last N seconds under the number.
- **Several needles:** a gauge shows up to three signals on one dial (actual and target), each needle its own
  colour, with a legend; drop signals on a gauge to add needles.
- **Compass:** a dial that wraps at 360° for a heading or steering angle; the needle takes the short way round.
- **Checked:** `TestDashboard` 125 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Help page and roadmap updated (6b marked merged). Not yet tried with a live bus.

### 2026-12-05: Dashboard analysis widgets (`dashboard-phase6b-analysis`, dashboard phase 6b)

- **Cell Grid:** many alike signals (cell voltages, temperatures) as small bars, added by a pattern such as
  `Cell_V_*` or `BMS_Cells.*` and sorted by the number in their names. A header gives min and max (with their
  cells, outlined blue and red), average and spread; zones colour the bars.
- **XY Plot:** one signal against another as a trail of the last N seconds that fades with age, the newest point
  marked; fitted or fixed X and Y ranges.
- **State Timeline:** value-table signals as coloured, labelled bands over time, a row each; a click reviews that
  moment.
- **Histogram:** how often a signal had each value over its window, with fitted or fixed-width bins and the current
  value marked.
- **Checked:** `TestDashboard` 119 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Help page and roadmap updated. Not yet tried with a live bus.

### 2026-12-05: Dashboard reverse-engineering widgets (`dashboard-phase6a-re`, dashboard phase 6a)

- **Raw Message:** a message's bytes as a bit grid (up to 64 bytes for CAN FD) or hex. Changed bits light up and
  fade, and a loaded DBC's signals are drawn over the bits with their names. Works on IDs no DBC has.
- **Message Rate:** frames per second, period, jitter and longest gap over a window; **MISSING** in red when no
  frame comes for N periods while the bus carries on.
- **Bit Flags:** a signal's bits, or several signals, as labelled lamps (value-table names, or typed).
- A message picker (DBC messages and every ID seen, or a typed ID), Properties rows for each, and a trigger
  condition **a message goes missing** that flashes the widgets showing it. The hub follows raw messages through
  live frames, reloads and log review the same way.
- **Checked:** `TestDashboard` 110 tests under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10` image.
  Help page and roadmap updated. Not yet tried with a live bus.

### 2026-12-05: OBD-II Poller reads UDS trouble codes (`obd2-uds-dtcs`, dashboard phase 5d)

- **UDS ECUs** in the OBD-II Poller's DTCs tab: name, request ID and reply ID (hex, 11 or 29-bit). Their codes
  are read with ReadDTCInformation by status mask (19 02, mask FF by default) along with the OBD-II ECUs', once
  or while polling, and join the same list with their failure type (P0301-1C) and status in words. An ECU
  that refuses is named and not asked again; rows that can't be used are named. Poll sets keep the list.
- The safety rule gains exactly one UDS request, `19 02 <mask>`, sent only to a listed ECU at its own request
  ID. Clearing (Mode 04, UDS 14) and everything else UDS are still refused.
- Normal addressing only: extended addressing (BMW) needs the ISO-TP handler to send the address byte, a
  follow-up.
- **Checked:** `TestObd2Poller` 31 and `TestObd2Window` 28 tests under AddressSanitizer and UBSan, in the
  `savvycan-test:qt6.10` image. Help page and both roadmaps updated. Not yet tried on a car.

### 2026-12-05: OBD-II Poller reads trouble codes (`obd2-dtc-polling`, dashboard phase 5c)

- The poller's read-only list gains **Mode 03, 07 and 0A** (stored, pending and permanent DTCs). Mode 04
  (clear DTCs) and every writing or control service are still refused.
- A **DTCs** tab in Send Frames > OBD-II Poller: **Read DTCs Now**, or **Read DTCs while polling** every N
  seconds (5 by default). Codes are asked of each ECU found, one at a time (replies of several frames work);
  each row shows the ECU, code, kind, whether it's still present, times seen, and first and last seen. A mode
  an ECU refuses is named and not asked again. Clear List empties the list only. Poll sets keep the setting.
- The replies are in the capture, so the dashboard's DTC List and DTC triggers see them too.
- **Checked:** `TestObd2Poller` 29 and `TestObd2Window` 27 tests under AddressSanitizer and UBSan, and every
  unit test program, in the `savvycan-test:qt6.10` image. Help pages and both roadmaps updated. Not yet
  tried on a car.

### 2026-12-04: signal dashboard, phase 5b (`dashboard-phase5b-triggers`)

- **Triggers...** in the dashboard toolbar (and Dashboard > Triggers...): when a formula over DBC signals
  becomes true (`Pack_Temp > 55`), or a DTC appears (`P03*`, optionally only new codes), after an optional hold
  time and with an optional wait before acting again, the dashboard can show an alert banner (info, warning,
  alarm; a sound if wanted; until acknowledged or for N seconds), flash the widgets showing those signals, add
  a log marker, switch to a page, write a CSV snapshot of every signal, and start or stop continuous logging.
  Triggers act only on frames as they arrive, never on loading or reviewing a log.
- **Find in Log** in the Triggers dialog lists every time a trigger would have acted in the loaded frames;
  double-click one to see that moment.
- **Event Log** under Add: triggers acting and DTCs appearing and going, newest first; click one to review it.
- MainWindow can start continuous logging to a given file (never overwriting) and stop it without the notes
  dialog, for triggers; `FrameFileIO::openContinuousNative(path)` opens a log without the file dialog.
- **Checked:** `TestDashboard` now has 98 tests, under AddressSanitizer and UBSan, in the
  `savvycan-test:qt6.10` image. Help page updated. Not yet tried on Windows or with a live bus.

### 2026-12-04: signal dashboard, phase 5a (`dashboard-phase5a-dtc`)

- **DTC List** under Add: the diagnostic trouble codes the ECUs report, read from the replies to requests
  something else sends (the OBD-II Poller, the UDS Scanner, a tester); the dashboard never sends. OBD-II Mode
  03/07/0A replies (`P0301`) and UDS `19 02` replies (`P0301-1C`, with the status in words), including replies
  of several frames. Each row: code, description, ECU, kind or status, times seen, last seen; present codes
  first, new ones marked, cleared ones greyed. Click a row to review the log where the code first appeared.
  Works live, on loaded logs and at the review cursor.
- **Options > DTC Settings**: the reply IDs read (`0x7E8`-`0x7EF` and `0x18DAF1xx` by default, plus more
  IDs or ranges with optional extended addressing) and a CSV of code descriptions, saved in the `.sdash` file.
- `bus_protocols/dtc_decode.*` decodes the codes with no GUI, for the OBD-II Poller to use later.
- **Checked:** `TestDashboard` now has 91 tests, under AddressSanitizer and UBSan, in the
  `savvycan-test:qt6.10` image. Help page updated. Not yet tried with real DTC replies or on Windows.

### 2026-11-29: signal dashboard, phase 4 (`dashboard-phase4`)

- **Dashboard menu** on the main window, in place of RE Tools > Dashboard: Show Dashboard, New Dashboard, Open
  Dashboard..., Derived Signals....
- **Derived signals** (toolbar Derived...): a name, a formula over DBC signals (`Pack_V * Pack_I / 1000`), a unit
  and an optional range. Arithmetic, comparisons, logic, bit operations and common functions; Insert Signal picks
  a signal exactly. They show in the Signals panel and work in every widget, and are saved in the `.sdash` file.
- **Log review**: double-click a frame in the frame list (or click in a graph window) and the dashboard shows every
  signal's value at that moment, with graphs centred on it; click a dashboard graph to move, and the frame list
  follows. New frames or Live go back to the newest values. Options > Follow the Time Cursor.
- **Fast updates** (Options, off by default): values update as frames arrive, about 50 times a second.
- **Statistic** (min, average, max over the last N seconds) and **Table** (many signals as rows) widgets.
- **Checked:** `TestDashboard` now has 84 tests, under AddressSanitizer and UBSan, in the `savvycan-test:qt6.10`
  image. Help page updated. Not yet tried on Windows or with a live bus.

### 2026-11-29: signal dashboard, phase 3 (`dashboard-phase3-layout`)

- **Graph** widget under Add: one or more signals over the last N seconds (30 by default), ending at the newest
  frame, with each signal's current value in the legend and an auto-fitting or fixed vertical axis. Works the same
  live and on a loaded log, whose history is filled in from the frame list.
- **Pages** as tabs: add (+), rename (double-click), reorder (drag), delete (right-click; never the last). All pages
  are saved in the `.sdash` file.
- **Edit Layout** (Ctrl+E): drag widgets to move them and drag their corner grip to resize them, snapping to the
  grid and never overlapping. Outside edit mode nothing moves.
- **Signals panel** (toolbar Signals): the loaded DBCs' signals with search; drag one or more onto the page for
  values, or onto a graph to add lines. Double-click adds a value.
- **Full Screen** (F11; Esc leaves it).
- **Checked:** `TestDashboard` now has 70 tests, under AddressSanitizer and UBSan, including real mouse drags in
  edit mode; the CMake app builds, in the `savvycan-test:qt6.10` image. The unit tests now build QCustomPlot.
  Help page updated.

### 2026-11-29: signal dashboard, phase 2 (`dashboard-phase2-widgets`)

- **New widgets** under the toolbar's Add menu: **Gauge** (dial with ticks, zone bands, needle and the value under
  it; sweep from 90° to 330°), **Bar** (horizontal or vertical; fills from zero when the range spans it) and
  **Indicator** (a lamp, for switches, states and warnings).
- **Colour zones** for every widget type: the value, needle, bar fill or lamp takes the colour of the zone the value
  is in. An indicator without zones lights whenever the value isn't 0.
- **Range** of gauges and bars: set in Properties, or from the DBC; DBCs that leave it at `[0|0]` get the range
  the signal's bits can hold.
- Needles and bars **slide** to new values (can be turned off); the number always shows the value as it is.
- **Properties** shows only the settings for the widget's type and can change the type in place. Right-click >
  **Duplicate** adds a copy in the first free space.
- **Checked:** `TestDashboard` now has 56 tests, under AddressSanitizer and UBSan, and the CMake app builds, in
  the `savvycan-test:qt6.10` image. The help page covers the new widgets and zones.

### 2026-11-29: signal dashboard, phase 1 (`dashboard-phase1`)

A new window, **RE Tools > Dashboard**, for watching DBC signals as large numbers instead of rows in the Signal
Viewer. The plan for all four phases is in `docs/dashboard-roadmap.md`.

- **Values:** Add Value... picks a signal from the loaded DBC files (with a search box) and places it on a
  12-column grid that scales with the window. Value-table signals show the value's name; decimals come from the
  DBC scale unless set. Properties set the title, bus, decimals, unit, stale timeout and place.
- **Stale and missing:** a value turns grey when its signal stops while other traffic carries on, or when a live
  bus goes quiet. A signal not in any loaded DBC shows "not found", and the status line names missing DBC files.
- **Safe with DBC changes:** signals are stored and looked up by name at the start of every batch of frames, never
  kept as pointers, so removing, reloading or editing a DBC while the dashboard is open is safe.
- **Files:** `.sdash` (JSON, format version 1); the last one reopens at start, and quitting with unsaved changes
  asks first. Fields this version doesn't know are written back unchanged.
- **Reads** the frame list (live capture, loaded logs, playback; the filtered list when the preference says so).
  Hidden or paused, it decodes nothing and catches up from the newest frames when shown again.
- **Checked:** `TestDashboard` (37 tests) under AddressSanitizer and UBSan, and the CMake app build, in the
  `savvycan-test:qt6.10` image. Help page `help/dashboard.md` (F1).

### 2026-10-29: every window fits small screens (`fix-window-sizing`)

After the Preferences fix, every window and dialog was opened under `QT_QPA_PLATFORM=offscreen` on 1366x768
(100 % and 125 %), 1920x1080 (100 % and 150 %) and 800x600 screens: 44 in all, counting Log Notes once in each
of its four modes. That covers every `ui/*.ui` window, the code-built ones (OBD-II, log notes, marker presets,
crop, GitHub) and the DBC editors. On 1366x768 at 125 %, 31 of the 44 did not fit:

- **22 started partly off screen:** their default size and position ran past the screen edge (for example
  Connections 960x669 at 100,100). A size saved on a bigger monitor does the same.
- **9 (six windows) could not fit at all,** because their layouts needed more height than the screen has:
  MainWindow (703 px), Frame Info (1014 px, too tall even for 1920x1080), Fuzzing, Search, Log Notes in all four
  modes, and New Graph.

Changes:

- **`windowfit.{h,cpp}` (new):** `SavvyCANApplication::notify` calls `WindowFit::eventDelivered()` for every event.
  Each time a top-level window is shown, the window is capped to the available area of its screen (minus the title
  bar and frame) and moved inside it. This runs after the window's own `showEvent`, where most windows restore their
  saved size and position, and before the window appears. The old check (`Utility::constrainedWindowPos`) only made
  sure the top-left corner was on some screen.
- **Scroll areas:** MainWindow, Frame Info, Fuzzing, Search, Log Notes and New Graph call
  `WindowFit::addScrollArea(this)`. It moves their contents into a scroll area (for MainWindow, its central widget).
  Rows of buttons at the bottom stay below the scroll area, always visible: Search/Prev/Next, Add Graph,
  Start/Stop, and the Log Notes buttons. When it is first shown, each window still opens as big as its contents
  need wherever the screen allows, so nothing changes on a big monitor.
- **Unchanged:** `.ui` files, settings keys, and how the windows look when they fit.
- **Checked:** a harness built from the app's own object files opens every window. All 44 windows now fit at all
  five sizes, and every wrapped window's bottom buttons are inside the window. With every window's saved size set to
  1900x1300 at 400,100 (a 2560x1440 monitor), all 44 still fit; without the cap, 21 to 38 windows don't. The CMake
  build and all 10 unit tests pass (`TestLogNotesUi` now also builds `windowfit.cpp`).

### 2026-10-29: F1 help in the Preferences dialog after reopening (`fix-settings-f1-help`)

- **F1 stopped working:** the dialog is created once and reused, but its F1 key filter was taken off when it closed
  and only put on in the constructor, so F1 opened the help only until the dialog was first closed. The filter now
  goes back on every time the dialog is shown, as in the Connections and Playback windows.
- **Key releases swallowed:** the filter consumed every key release that reached the dialog, not just F1. It now
  consumes only F1 and passes everything else on.
- **Checked** with a small offscreen test. F1 opens `preferences.md` on first show and again after Close, after
  closing the window and after Escape, opening it exactly once each time. A, Escape and Return releases are passed
  on. On `fork-ci` before this fix, the test fails on all the reopen cases and on swallowed keys.

### 2026-10-29: Preferences dialog fits small screens (`fix-settings-dialog-size`)

The Preferences dialog opened at 965x852 whatever the screen, so on a laptop (1366x768, or 1920x1080 at 125–150 %
scaling) its bottom was off screen and the lowest settings could not be reached.

- **Scroll area:** both columns of settings are now in a scroll area. A new Close button and the "some settings need
  a restart" note sit below it, so they are always visible. Close saves the same way closing the window does.
- **Size capped to the screen:** the first time it opens, the dialog sizes itself to show every setting without
  scrolling (965x857 on 1920x1080 at 100 %). It is never bigger than the available area of its screen, minus the
  title bar and frame.
- **Better balance:** the Font and Flowview groups moved from the left column to the right one, so the two columns
  are about the same height.
- **Unchanged:** every setting, widget name and `QSettings` key, and settings are still saved as soon as they change.
- **Checked** with a small harness under `QT_QPA_PLATFORM=offscreen` on 1366x768 (100 % and 125 %), 1920x1080 (100 %
  and 150 %) and 800x600 screens. On each, the dialog and its Close button lie inside the screen's available area,
  all 38 setting widgets can be scrolled fully into view, and Close saves a changed checkbox and an unfinished line
  edit. Builds with qmake and CMake.

### 2026-10-29: qmake build links on Linux again (`fix-qmake-link`)

- **Stray OpenGL link:** `SavvyCAN.pro` had a second `LIBS += libopengl32` outside any `win32` block (from upstream
  `6190e51`), so the Linux link looked for a library that only exists on Windows. It's gone; the `win32-msvc*` and
  `win32-g++` blocks still link OpenGL on Windows.
- **Missing sources:** `bus_protocols/handler_factory`, `croplogdialog` and `re/searchwindow` (with
  `ui/searchwindow.ui`) came in with upstream merges but were only added to `CMakeLists.txt`, so the qmake link
  failed on `HandlerFactory::createUDSHandler()` and the crop log and search windows. They're in `SavvyCAN.pro` now,
  which again builds the same sources as `CMakeLists.txt`.

### 2026-10-29: synced with upstream `QT6WIP` (`e56f5a3`)

- **`fork-ci` merged upstream:** on 2026-10-28 collin80 merged `fork-ci` (as of `6411223`, the FlexRay merge) into
  `QT6WIP` (`4fb1746`): everything in this file up to then is upstream now, so the summary table shrank to the
  car-test fixes below. He then removed this file and the README notice (`e56f5a3`); `fork-ci` keeps both (the
  README notice is now on top of upstream's new README text).
- **New from upstream:**
  - BLF CAN FD regression fixed (collin80/SavvyCAN#1151) on top of the large-file BLF loader (collin80/SavvyCAN#1116)
    and a fix for graph windows showing another window's plot under OpenGL;
  - filtered continuous logging (collin80/SavvyCAN#1146), a Decimal Value column (collin80/SavvyCAN#1147), new IDs
    enabled in the filter by default (collin80/SavvyCAN#1148);
  - the signal being edited shown as a gradient in the DBC signal editor.
- **Conflicts:** only this file (deleted upstream, kept here).
- **Fork only now:** `obd2-car-fixes` (2026-10-28), not offered upstream yet.
- **Flaky test fixed:** `TestObd2Poller::testRunsInItsOwnThread` (from `obd2-car-fixes`) failed about 1 run in 5 in
  Docker, before and after the merge. `QTRY_COMPARE` looks again only every 50 ms, so the test's reply could arrive
  after the poller's 50 ms discovery wait had run out. The test now gives the poller a 500 ms reply wait: 0 failures
  in 100 runs. The poller itself was right.

### 2026-10-28: OBD-II Poller fixes from the first car test (`obd2-car-fixes`)

From a test on an Astra J (2011) with a T-2CAN-FD: every request was answered in about 24 ms, but the poller often
waited 100 ms to 900 ms before the next one, so it managed about 8 requests/s instead of about 18.

- **The poller runs in a thread of its own.** Received frames reach the GUI thread in 20 ms batches and wait there
  while the GUI is busy (about 2,200 frames/s were coming in), and the poller ran there too. Now its answers come
  straight from the connection's thread as targetted frames (the path scripts already use) for a filter on the reply
  IDs, and it sends from its own thread. The window talks to it through queued calls and a copy of its state.
- **Connection list lock:** `CANConManager` now takes a read/write lock around its list of connections: adding,
  removing and replacing take the write lock, sending, the bus count and targetted frame filters the read lock. So
  a connection can't be removed and deleted while another thread is sending on it. `replace` deletes the old
  connection after letting go of the lock.
- **Timers move with their objects:** the poller's and the ISO-TP handler's timers are now their children, so they
  run in the thread the object is moved to.
- **Discovery follows a late bitmap answer:** in the car test the 0x20 bitmap said 0x40 was supported too, but
  discovery had already finished: the answer came on the bus in 23 ms, the poller saw it only after its 50 ms wait
  ran out. Now a bitmap answer from an ECU that took part in discovery is followed whenever it comes (each bitmap
  asked for once), and discovery goes on.
- **Supported-PID answers in the generated DBC:** PIDs 0x00, 0x20 ... 0xE0 get a raw 32-bit signal each
  (`PID_00_SupportedPids` ...). Before, strict tools such as cantools refused to decode a log containing a discovery.
- **Tests:** `TestObd2Poller` runs a discovery with the poller in a worker thread, answers posted to it by name as
  a connection does, and checks the filter hook and the bus of targetted frames, and replays the car's discovery
  answers (also late); `TestObd2Window` polls through a window whose poller is in its own thread; `TestObd2Dbc`
  decodes a bitmap answer. The new DBC decodes all 1,371 answers of the car log in cantools (strict).
### 2026-10-28: FlexRay cycle count first-class, Slot/Cycle columns (`flexray-phase2-model`)

Phase 2 of the [FlexRay reverse-engineering roadmap](docs/flexray-re-roadmap.md). The FlexRay cycle count is no
longer kept as byte 0 of the payload; it is a first-class `CommFrame` field (`setFlexRayCycle()`/`flexRayCycle()`),
and the stored payload is the true FlexRay payload, so the frame list, bit grids and the reverse-engineering tools
no longer count the cycle byte as data. The frame list gains **Slot** and **Cycle** columns (blank for non-FlexRay
frames). DBC decoding is unchanged for existing DBCs: `CommFrame::flexRayDecodePayload()` rebuilds the
`[cycle][payload]` byte layout the pico-flexray and openpilot cabana DBCs multiplex on, feeding the (now
authoritative) cycle field in as byte 0, so both those DBCs and a standard FlexRay DBC keep decoding. The injector
(`piSendFrame`) now takes the cycle from the field. Native CSV still writes the `[cycle][payload]` data bytes, so
older FlexRay logs load unchanged and new ones are byte-for-byte the same on disk. Branched off `fork-ci`; builds
with and without libusb; the `flexray` and `picoflexrayinject` test suites updated for the new model.

### 2026-10-26: marker presets (`log-notes-presets`)

Phase 5 of the [log notes roadmap](docs/log-notes-roadmap.md), asked for so markers go into running logs more
easily.

- **File > Marker Presets...** (or Presets... in the Log Notes panel): marker texts prepared before the test, in
  order, each with a key picked by pressing it. **From Scenario** adds the notes' Scenario steps with Ctrl+1 to
  Ctrl+9. An optional **Next preset** key adds them in order; **Undo Last Marker** (Ctrl+Shift+M, can be changed or
  cleared) removes the marker added last.
- **A preset's key or button** adds its marker at once, with no dialog, at the newest frame (or the clicked one when
  not capturing). The keys work in every SavvyCAN window. **Ctrl+M** stays as it was: it asks for the text.
- **Keys** SavvyCAN, Qt or the desktop already use are refused, with what uses them (Ctrl+M, Ctrl+O, Ctrl+C, Ctrl+W,
  F1, the DBC editor's F3 to F7, undo/redo, typing keys, AltGr's Ctrl+Alt, ...); keys other programs often use
  (Ctrl+S, Ctrl+Q, F11, ...) are allowed after a warning. The list is in the roadmap, section 8.3.
- **Templates** keep their presets and keys.
- **Tests:** `TestLogNotes` (65) checks 32 keys and the presets; `TestLogNotesUi` (16) the presets window, the
  panel's buttons and templates with presets.

### 2026-10-26: log notes with GitHub logs (`log-notes-github`)

Phase 4 of the [log notes roadmap](docs/log-notes-roadmap.md).

- **Opening a log from GitHub** also downloads its `<log>.notes.md`, so the Log Notes panel shows its notes; a notes
  file cached earlier that GitHub no longer has is dropped. Notes inside a GVRET log already came with it.
- **Saving a log to GitHub** asks for its notes when Save is pressed (Cancel goes back to the GitHub window). They go
  inside a GVRET log, or into `<log>.notes.md`, committed right after the log on the same branch (before any pull
  request). A notes file already there is replaced; saving without notes leaves it and says so.
- **The GitHub window** lists a log with a notes file with its own icon and a "With ..." tooltip, and doesn't list
  the notes file on its own.
- **Code:** "companion files" in `GitHubBrowserDialog` (`setCompanionSuffixes`), `GitHubCache::remove`; a save writer
  returning false with no error now cancels quietly.
- **Tests:** `TestGitHub` adds `testCompanionOpen` and `testCompanionSave` (48 tests).

### 2026-10-26: log notes when capture starts, continuous logs, markers (`log-notes-capture`)

Phase 3 of the [log notes roadmap](docs/log-notes-roadmap.md).

- **Capture starts:** when the first bus connects with no frames, or continuous logging starts, SavvyCAN asks for the
  setup and scenario (Keep Notes or Later), so they're written before the test. Preferences: "Ask for notes when
  capture starts".
- **Continuous logging:** when it stops, the notes (with what was seen) go at the end of the log it wrote. Cancelling
  its file dialog no longer leaves it showing "Cease Continuous Logging" with no file.
- **Markers:** Ctrl+M (File > Add Marker...) or the Add Marker buttons mark the newest frame while capturing, or the
  frame clicked when not capturing. They're listed in the Log Notes panel (double-click to go to the frame), drawn as
  dashed lines labelled at the bottom of graphs (View > Show Log Markers), and saved with the notes.
- **Tests:** `TestLogNotesUi` and `TestLogNotes` cover the new dialogs, the markers list and marker order.
- **Tried** by the user on Windows: the capture-start prompt, markers on a loaded log (kept through save and reload),
  and the marker lines in graphs.

### 2026-10-26: OBD-II answers graphed next to other buses (`obd2-phase4-dbc`)

Phase 4 of the [OBD-II poller roadmap](docs/obd2-roadmap.md).

- **Make DBC...** in the OBD-II Poller writes a DBC file for the answers (a message for each ECU found, every Mode 01
  PID as a signal, three-level multiplexing: service, PID, value) and attaches it to the OBD bus, so the frame view,
  the signal viewer and graphs decode them. The file is kept to decode saved logs again.
- **Graph Polled PIDs** opens a graph window with the ticked PIDs; graphs of the other bus go in the same window.
- **Clock warning** while more than one adapter is open without "Use system clock", since the buses' timestamps
  wouldn't line up.
- **Fixed on the way (upstream too):**
  - Graphs of multiplexed signals took a point from every frame with their ID while capturing (only redrawing from
    captured frames checked the multiplexor), so the line mixed values of other multiplexor values.
  - `DBC_SIGNAL::processAsDouble` refused big-endian signals ending in the last bytes of a frame (a 16-bit Motorola
    signal in bytes 6 and 7, for example), as it checked them like little-endian ones. Graphs then fell back to
    their own scaling, losing value tables and floats.
- **Tests:** `TestObd2Dbc` decodes every field of every PID through the generated DBC and compares with the PID
  table, checks the multiplexing, 29-bit IDs, value tables, a save and reload, and the big-endian bounds;
  `TestObd2Window` gains Make DBC, Graph Polled PIDs and the clock warning. The DBC also decodes the same in
  cantools (strict). All clean under AddressSanitizer and UndefinedBehaviorSanitizer, apart from the DBC loader's
  leaks listed under Known issues.

### 2026-10-26: OBD-II Poller window (`obd2-phase3-window`)

Phase 3 of the [OBD-II poller roadmap](docs/obd2-roadmap.md): the poll engine gets its window.

- **Send Frames > OBD-II Poller:** pick the bus and 11-bit or 29-bit addressing, Discover ECUs, tick the PIDs to
  poll (each with an interval) and Start Polling. The table shows each PID's latest value with its unit, and counts
  answers and timeouts; a line below counts requests, answers, timeouts and refusals. Read VIN reads the VIN from
  one ECU. The requests and answers are captured like other traffic, so a saved log holds them.
- **Poll sets:** Save Poll Set... and Load Poll Set... keep the bus, addressing, rate limit and ticked PIDs in an
  `.obd` (JSON) file.
- **Warnings:** when the bus is listen-only (nothing can be sent), or no bus is open. Closing the window stops
  polling.
- **Help:** `help/obd2.md` (F1 or the Help button), linked from the UDS Scanner page.
- **Tests:** `TestObd2Window` (16 tests) drives the window with a fake clock: the table before and after discovery,
  polling, values, timeouts and refusals, VIN, warnings, poll sets (round trip, files, bad files), closing and
  help. With `SAVVYCAN_SCREENSHOTS` set it saves a picture of the window.

### 2026-10-26: log notes asked for when saving, shown when loading (`log-notes-ui`)

Phase 2 of the [log notes roadmap](docs/log-notes-roadmap.md).

- **Saving a log** (Save Log File, Save Filtered Log File) asks for its notes after the file name is picked: title,
  author, tags, system, setup, scenario, observations, and the buses, DBC files and markers SavvyCAN fills in. Save with
  Notes, Save without Notes, or Cancel. Starts from the loaded log's notes or the last ones saved.
- **Templates** in the dialog fill in the typed fields (e.g. one per test bench).
- **Loading a log** with notes opens the **Log Notes** panel. **File > Log Notes...** edits them and saves them back
  into the log (or its `.notes.md` file); **File > Show Log Notes Panel** shows or hides the panel.
- **Preferences:** "Ask for notes (setup, scenario) when saving logs".
- **GitHub:** a log opened from GitHub shows its notes if they're inside it (native CSV); saving to GitHub doesn't
  ask for notes yet (log notes phase 4).
- **Code:** `LogNotesDialog`, `LogNotesPanel`; `FrameFileIO::pickSaveFile`/`saveFrameFileWithProgress`; `TestLogNotesUi`.
- **Tried** by the user on Windows: open a log, edit its notes, save, reopen.

### 2026-10-25: the save window checks the SavvyCAN app is installed (`github-install-check`)

- **Why:** signed in with GitHub, saving only works on repos the SavvyCAN app is installed on; without it, GitHub
  refused the save (an error 400) and New Repo... failed, with nothing saying why. Found when the user first tried
  saving; installing the app on the account fixed it.
- **Now:** picking a repo in the Save to GitHub window shows a warning with a Choose Repos... link when the app isn't
  installed on it, and Save asks first (Choose Repos..., Save Anyway, Cancel). New Repo... asks when the app isn't
  installed on all the owner's repos. Asked afresh before each save, so a new install counts straight away.
- **How:** `GitHubClient::listInstallations` and `listInstallationRepos` (`GET /user/installations`, and the repos of
  one); only with a GitHub App's sign-in. If GitHub doesn't say, saving goes ahead as before.
- **Help:** `help/github.md` describes the warning. `TestGitHub` (46) covers the warning and the questions.

### 2026-10-25: OBD-II poll engine (`obd2-phase2-poller`)

Phase 2 of the [OBD-II poller roadmap](docs/obd2-roadmap.md); the window that uses it is phase 3.

- **Discovery:** asks all ECUs for PID 0x00, then follows each answering ECU's supported-PID bitmaps with requests
  to that ECU alone.
- **Polling:** a list of PIDs, each for one ECU or for all, with an interval; one request outstanding at a time,
  taken in turn, at most 20 requests a second by default. 11-bit and 29-bit addressing.
- **Timing:** a request times out after 50 ms (P2), or 5 s after a "response pending" reply. A PID an ECU refuses
  as unsupported isn't asked for again.
- **Safety:** only Mode 01 and Mode 09 can be sent; clearing DTCs and every other service is refused in the engine.
- **Tests:** `TestObd2Poller` (19 tests) runs the engine against the real ISO-TP handler with a fake clock:
  discovery with one, several or no ECUs, 29-bit IDs, timeouts, response pending, negative replies, the rate limit,
  intervals, a VIN over three frames with flow control, and the safety list; also with AddressSanitizer and
  UndefinedBehaviorSanitizer.

### 2026-10-25: help for the GitHub windows (`github-help`)

- **New help page** `help/github.md` ("Logs and DBC Files on GitHub"): signing in, and installing the SavvyCAN app on
  the repos SavvyCAN may use (saving fails without it; New Repo... works best with All repositories), loading,
  saving (the save window's fields, conflicts, new branch and pull request), creating repos, and what the error
  messages mean.
- **Opened by** F1 and a new Help button in the GitHub load/save window, the GitHub Account window and the New Repo
  window. The DBC File Manager and main screen help pages link to it.

### 2026-10-25: OBD-II PID table and decoder (`obd2-phase1-pids`)

Phase 1 of the [OBD-II poller roadmap](docs/obd2-roadmap.md); nothing uses it yet (the poll engine is phase 2).

- **Table:** `bus_protocols/obd2_pids.{h,cpp}` lists the SAE J1979 Mode 01 PIDs (engine speed, vehicle speed,
  temperatures, fuel trims, oxygen sensors, control module voltage, odometer and more): name, unit, data bytes and
  each value's bits, scale and offset, with names for states such as fuel system status and fuel type.
- **Decoding:** values from a PID's data bytes; supported-PID bitmaps (0x00, 0x20 ... 0xE0); Mode 01 replies,
  including replies to a request for several PIDs; Mode 09 VIN and ECU name text.
- **Tests:** `TestObd2Pids` checks the table (order, field sizes, names unique and usable in a DBC) and decodes
  worked examples for 27 values, also with AddressSanitizer and UndefinedBehaviorSanitizer.

### 2026-10-25: pcap records over 256 bytes skipped (`fix-pcaplite-bounds`)

`pcaplite.cpp` read each pcap and pcapng record into a 256 byte buffer without checking its length, so any file
with a longer record wrote past the buffer (found in `fix-loader-bounds`; upstream too). Any pcap file can reach the
Wireshark loaders, and other traffic in a capture can be longer than a CAN frame.

- **pcap:** a record over 256 bytes is skipped. A record over 256 KB (libpcap's largest) means the file is broken,
  so the load stops there.
- **pcapng:** an enhanced packet block over 256 bytes is skipped. A block size of 0 made the loader read the same
  block forever; a block size under 12 bytes, or one that would seek past what `fseek` can reach, now stops the load.
  Interface options over 256 bytes were already skipped. The timestamp resolution option is read as the one byte it
  is, so base 2 resolutions now work.
- **Tests:** `TestFileDialogSplit` loads pcap and pcapng files with a 300 byte record (and, for pcapng, a 300 byte
  interface option), then with a 4 GB record or a 0 byte block; also with AddressSanitizer and
  UndefinedBehaviorSanitizer (the old code overflows the buffer).

### 2026-10-25: Short frames in Vector, IXXAT, Cabana and PCAN logs (`fix-short-frame-loaders`)

Found by the `fix-log-savers` round trips; upstream has them too.

- **Vector trace:** loading a frame with no data crashed (a list index out of range): once the line is trimmed it
  has no data column. The loader and the format check now take that as no data, and a line with fewer data bytes
  than its length gets the bytes it has.
- **IXXAT MiniLog:** a frame with no data loaded back with one byte (splitting an empty data column gave one empty
  token).
- **Cabana:** the saver padded every frame to 8 bytes with `00`. It now writes the frame's own bytes, as Cabana does;
  the loader already took the length from the data column.
- **PCAN TRC:** lines of 41 characters or fewer were skipped, which dropped frames with no data (1.1, 1.3, 2.0 and
  2.1). Lines are now checked by their token count only, and 1.1 and 1.3 lines with fewer data bytes than their
  length get the bytes they have, as 2.0 and 2.1 already did.
- **Tests:** `TestFileDialogSplit` round-trips frames of 8 down to 0 bytes in every format, and loads lines laid out
  as Vector, IXXAT, Cabana and PCAN (1.1, 1.3, 2.0) write them, with and without data. The new checks fail on the
  old code.

### 2026-10-25: Microchip and Wireshark loaders limit the byte count (`fix-loader-bounds`)

Both loaders called `payload().resize()` to limit a frame's byte count, but `CommFrame::payload()` returns a copy, so
the limits did nothing (found in `obd2-phase0-tests`; upstream too).

- **Microchip:** a line claiming more bytes than it gives read past the end of the line's fields. The count is now
  limited to 8 and to the bytes on the line, and a negative count gives no bytes. The `;` the saver writes after the
  last byte is no longer counted as a byte.
- **Wireshark:** the byte count came from the record without a check, so a record claiming more bytes than it has
  read past the record. The count is now limited to 8 (the format is classic CAN) and to the bytes in the record.
  A record too short for the CAN header is skipped, and the load reports errors.
- **Tests:** `TestFileDialogSplit` loads malformed Microchip and Wireshark files (counts too large, over 8,
  negative, with no bytes, a cut-off record); also with AddressSanitizer and UndefinedBehaviorSanitizer.

### 2026-10-25: save logs and DBC files to GitHub (`github-phase2-save`)

Phase 2 of the [GitHub repos roadmap](docs/github-repos-roadmap.md).

- **Where:** File > Save Log File to GitHub..., and Save to GitHub in the DBC File Manager (for the DBC picked).
- **The dialog:** the GitHub browser in save mode: repo, branch, file type, a folder (click one in the tree) and a
  file name (click a file to replace it), and an optional commit message. The file is written by SavvyCAN's own
  saver, uploaded as one commit, and then kept in the cache like a loaded file.
- **Saving back:** a log or DBC loaded from GitHub suggests its own place. If the file changed on GitHub since, the
  user picks Overwrite, Save Under a New Name, or Cancel. Replacing a different existing file asks first.
- **Pull requests:** "Save to a new branch and open a pull request" makes the branch, saves there, and opens a pull
  request into the branch picked (the branch goes again if the save fails).
- **New Repo...:** creates a repo, private by default, under the account or one of its organisations, with a README
  so it has a branch. Needs Administration: read and write (added to the SavvyCAN app).
- **Sizes:** over 50 MB asks first; over 100 MB is refused, as GitHub would.
- **DBC files:** after saving, a DBC goes by its GitHub copy (and reloads from it at the next start); when nothing's
  saved, it keeps its old name and unsaved-changes flag (`DBCFile::setFullFilename`).
- **Tests:** `TestGitHub` (43) adds a fake GitHub that keeps repos, branches and file versions, and covers saving,
  conflicts, pull requests and creating repos.

### 2026-10-25: ISO-TP and UDS unit tests working again (`obd2-phase0-tests`)

Phase 0 of the [OBD-II poller roadmap](docs/obd2-roadmap.md):

- **Tests:** `TestIsoTpHandler` and `TestUdsHandler` were written before `CommFrame` replaced `CANFrame` and didn't
  compile. Ported; both pass, also with AddressSanitizer and UndefinedBehaviorSanitizer. `TestUdsHandler` gains a
  send test (an OBD-II Mode 01 request and a UDS ReadDataByIdentifier request, padded single frames).
- **UDS payload:** `tryISOtoUDS` tried to remove the service bytes from a received message's payload, but called
  `remove()` on a copy, so nothing was removed. The decoder, the firmware uploader and the script callback all read
  the payload with the service byte first (upstream adjusted the decoder to that in January), so that stays the rule:
  the no-op calls are gone, the rule is written in `uds_handler.h`, and the tests check it.
- **ISO-TP messages:** `ISOTP_MESSAGE` left `reportedLength`, `lastSequence` and `isMultiframe` uninitialised, so
  copying a message read an undefined bool (found by UndefinedBehaviorSanitizer); they now start at 0 and false.
- **UDS Scanner:** a negative reply showed the meaning of 0x7F (the first payload byte) instead of the reply's
  negative response code; it now uses the code.

### 2026-10-25: notes saved with logs, format and files (`log-notes`)

Phase 1 of the [log notes roadmap](docs/log-notes-roadmap.md): notes on a log's setup, scenario and markers are
saved with the log, so the log needs no separate engineering notes. No UI yet; phase 2 adds the dialog and panel.

- **Format:** Markdown with a `key: value` header (`LogNotes`, `lognotes.{h,cpp}`).
- **Native CSV:** the notes go at the end of the log, each line starting with `# `, commas written as `%2C`. The
  native CSV loader skips those lines. Older builds load such a log only after "salvage what could be loaded?"
  (every frame loads right).
- **Other formats:** a `<log file>.notes.md` file next to the log.
- **Code:** `FrameFileIO::saveLogNotes`/`loadLogNotes`; `TestLogNotes`.

### 2026-10-25: GitHub sign-in for everyone (`github-polish`)

- **SavvyCAN GitHub App built in:** "Sign in with GitHub" uses [github.com/apps/savvycan](https://github.com/apps/savvycan),
  so users register nothing and enter no client ID. Clicking it copies the code and opens GitHub's page; the user
  pastes it and approves.
- **Private repos:** Choose Repos... in the GitHub Account dialog installs the app on the user's (or their
  organisations') repos. A repo GitHub won't show gets a hint in the browser: sign in, or install the app on it.
- **Own app:** "Use my own GitHub App or OAuth App" keeps the client ID field for forks and organisations; the
  private-repos choice only shows for OAuth Apps.
- **Starting repo:** new users' repo list starts with the public `Tom-evnut/EV-CANlogs`.
- **Confirmed** by the user on Windows before this change: signing in with the app and loading logs and DBC files
  from `Tom-evnut/EV-CANlogs`.

### 2026-10-25: CAN-DO, Vehicle Spy and Generic CSV savers (`fix-log-savers`)

Three savers found broken by the phase 0 tests (upstream too).

- **CAN-DO:** saving wrote into an empty `QByteArray`, which Qt 6 doesn't allow (an assertion in debug builds,
  undefined behaviour in release builds). Records are now 12 bytes from the start, and an empty log no longer crashes.
  - The milliseconds were written wrong.
  - The loader and the format check now skip the record a CAN-DO file starts with, instead of failing on it.
  - They no longer read past a short last record or misread bytes of 0x80 and above.
  - A frame stamped just after the minute wraps now gets the right time.
- **Vehicle Spy:** saving reported success without writing anything. The layout of a real Vehicle Spy export isn't
  known well enough to write one, so it's no longer offered for saving (save type indexes after CAN-DO move down by
  one); loading is unchanged.
- **Generic ID/Data CSV:** frames shorter than 8 bytes loaded back with an extra zero byte (the loader counted the
  line end as a byte).
- **Tests:** `TestFileDialogSplit` round-trips CAN-DO and frames of 7, 3, 1 and 0 bytes, and checks the CAN-DO
  details. The short frames found the four other formats listed under [Known issues](#known-issues).

### 2026-10-25: one GitHub repo list for logs and DBC files (`github-shared-repos`)

- **Change:** the repos added in the GitHub browser are one list, shown when loading logs and DBC files alike; most
  repos hold both. Before, each repo was listed for logs, DBC files or both.
- **Removing** a repo now asks first, since it leaves both lists. Repos saved before are all in the one list.

### 2026-10-25: load logs and DBC files from GitHub (`github-phase1-load`)

Phase 1 of the [GitHub repos roadmap](docs/github-repos-roadmap.md):
logs and DBC files kept in GitHub repos load straight into SavvyCAN.

- **Where:** File > Load Log File from GitHub..., and Load from GitHub in the DBC File Manager. File > GitHub
  Account... signs in.
- **Sign-in:** either "Sign in with GitHub" (OAuth device flow: SavvyCAN shows a code to enter on github.com; needs an
  OAuth App's client ID, entered in the GitHub Account dialog) or a pasted personal access token. Public repos work
  without signing in.
- **Browsing:** saved repos (one list for logs and DBC files), branches, the file tree filtered by file type and by
  name.
- **How files load:** the file is downloaded into a cache folder, keeping its name, with a `.origin.json` beside it
  recording the repo, branch, path and blob SHA (which saving back will need). The existing loaders then load it, so
  every log format and autodetect work. DBC files loaded from GitHub reload from the cache at the next start.
- **Limits:** files up to 100 MB (GitHub's API); Git LFS files are recognised but not loaded yet.
- **Fixes on the way:** a DBC file that fails to load no longer shows the previously loaded file a second time (or,
  at startup, gives it the failed file's bus and settings).
- **CI:** the Windows package now includes Qt's `tls` plugins and the Linux AppImage the `tls` plugins, without which
  no HTTPS request works.
- **Tests:** `TestGitHub` runs the API client and the device flow against a fake GitHub on a local port (paging,
  errors, rate limit, cancelled sign-ins, a client deleted mid-request), plus the cache, settings, and both dialogs.

### 2026-10-25: log and DBC loading/saving without the file dialogs (`github-phase0-refactor`)

Phase 0 of the GitHub repos roadmap: groundwork, no visible change apart from the Candump fix.

- **Split:** `FrameFileIO::loadFilters()`/`saveFilters()` with `loadFrameFileAs()`/`saveFrameFileAs()`, and
  `DBCHandler::loadFilters()`/`saveFilters()` with `loadFileAs()`/`saveDBCFileAs()`, load or save by file type
  without a file dialog. The dialogs use them; the DBC window's file types keep their translations.
- **Fix:** saving as Candump/Kayak reported failure even when it worked, so the main window kept the old file name.
- **Tests:** `TestFileDialogSplit` saves and reloads each log type and a DBC file. It found the broken CAN-DO and
  Vehicle Spy savers listed under [Known issues](#known-issues).
### 2026-10-15: FlexRay capture, phase 1: device time, null frames, header details (`flexray-phase1-capture`)

Phase 1 of `docs/flexray-re-roadmap.md` (C1, C3 and C4).

- **Firmware ([Tom-evnut/pico-flexray](https://github.com/Tom-evnut/pico-flexray), branch `savvycan-records`):** a new USB record format 2 that a host asks for
  with vendor request `0xa0`. Every USB mount starts in the original format 1, so other tools (Cabana, the Python
  recorder) are unaffected.
  - Format 2 sets bit 15 of the record length (format 1 lengths are at most 263), then adds a version byte, a flags
    byte (header CRC ok, frame CRC ok) and a `u32` microsecond timestamp taken at the start of the frame-end
    interrupt.
  - It also reports frames whose payload CRC failed (header CRC good), flagged. Format 1 still drops them.
  - Null frames were never dropped by the firmware; SavvyCAN dropped them.
- **Parser:** reads both formats in one stream.
  - **Timestamps:** format 2 frames get the device time, unwrapped (the counter wraps every ~71.6 minutes) and
    mapped onto SavvyCAN's clock. The last frame of each USB transfer is anchored just before the transfer arrived,
    the offset follows the lowest latency seen, and the mapping starts again if the clocks drift more than 1 s apart.
    Format 1 frames are host-stamped as before.
  - **Null frames** are kept. They aren't data frames, so DBC interpretation and graphing skip them.
  - **Header details:** indicators, header CRC, frame CRC and the device's CRC result go into a packed 64-bit
    `CommFrame` field with accessors. It's the stopgap the roadmap asks for until phase 2's `CommFrame` FlexRay
    metadata; the payload is unchanged (cycle count byte + data), so `lateral.dbc` and the injection mapping still
    work.
- **Connection:** asks for format 2 on connecting (stock firmware stalls the request and stays on format 1) and puts
  the board back to format 1 on disconnecting. The debug console says which format the firmware sends.
- **Frame list:** type `FN` for null frames and `F!` for CRC errors; overwrite mode keeps slots that only send null
  frames.
- **Native CSV:** FlexRay flags `FR+NULL` and `FR+CRCERR`. The other header details aren't saved yet (phase 2).
- **Tested** (no board):
  - **Test bench harness:** all 13 suites pass under ASan/UBSan with libusb. `flexray` now has 21 checks, adding
    null frames, header details from both formats, device time mapping (transfer latency, the counter wrap,
    re-anchoring, the system-time clock), both formats mixed and split at every byte, and format 2 resync after
    false starts. `picoflexray` and `picoflexrayinject` still pass.
  - **Windows (MinGW, Qt 6.10.3):** builds with libusb and with `-DUSE_LIBUSB=OFF`.
  - **Firmware:** builds for `pico2` with Pico SDK 2.1.1 and Arm GNU Toolchain 14.2, without warnings in its sources.
- **Needs a real board:** that the format switch and the timestamps work on hardware; timestamp precision under bus
  load; that CRC-failed frames show up on a disturbed bus; that Cabana and the Python recorder still work against
  the new firmware (format 1).

### 2026-10-15: FlexRay capture with pico-flexray (`flexray-pico`)

- **New connection:** pico-flexray, a Raspberry Pi Pico FlexRay capture/man-in-the-middle board
  (https://github.com/dynm/pico-flexray). SavvyCAN reads its USB record stream with libusb in the connection's thread;
  the record parser (`connections/picoflexrayparser.*`) has no USB code, so it's tested with simulated streams.
- **FlexRay frames:** `CommFrame` already had a FlexRay type but nothing used it.
  - FlexRay frames are now valid with up to 255 bytes (cycle count + 254) and an 11-bit slot ID.
  - `setPayload()` no longer marks FlexRay (or any non-CAN) frames as CAN FD. On a CAN frame it now sets the type and
    the flag together, as `fd-core` intends; before it set only the flag.
  - `isDataFrame()` includes FlexRay, so the frame list's DBC interpretation, overwrite mode and graphing see them.
- **DBC:** signal extraction stopped at bit 511 (64 bytes); it now covers 256 bytes.
- **Native CSV:** FlexRay rows have `FR` in the flags column after the data, like CAN FD's `FD`.
- **Fixed (already in SavvyCAN, reachable with CAN FD too):**
  - **Frame Info:** wrote past its 8-byte per-byte arrays for any frame over 8 bytes. The per-byte statistics now
    cover the first 8 bytes; the data length range is reported correctly for frames over 8 bytes.
  - **Flow View:** copied frames into 64-byte buffers without a length check. Its trigger check mixed byte and bit
    offsets, so it read past its buffer for frames over 64 bytes and, for CAN FD, ignored triggers after byte 8.
  - **DBC signal editor:** a message or signal past byte 64 wrote past its 64-byte bit grids.
- **Build:** libusb-1.0 is optional (CMake `USE_LIBUSB`, on by default; pkg-config or `LIBUSB_INCLUDE_DIR`/
  `LIBUSB_LIBRARY`; qmake via pkg-config). Without it the connection is greyed out. `fork-build.yml` installs it
  (apt, vcpkg) and the Windows package includes `libusb-1.0.dll`. Upstream's `build.yml` is unchanged and builds
  without pico-flexray support.
- **Docs:** `help/newconnection.md` covers the connection, Zadig/WinUSB on Windows and a udev rule on Linux.
- **Timestamps:** the board sends none, so frames get the time of their USB transfer, on the same clocks as
  QtSerialBus devices without hardware timestamps (the session's elapsed time, or the system time when chosen).
- **Tested** (no pico-flexray hardware yet):
  - **Two new suites** in the test bench harness, under AddressSanitizer and UndefinedBehaviorSanitizer:
    - `flexray` (17 checks): frame rules; the record parser fed pico-flexray's record format split at every byte,
      with junk and null frames; native CSV round trips; pico-flexray's own `dbc/lateral.dbc` decoding parsed frames
      (multiplexed on the cycle count); the frame list's `F` type, interpretation and overwrite mode; Frame Info and
      Flow View with 255-byte frames (this found the Flow View trigger bug).
    - `picoflexray` (3 checks): the connection with libusb and no board attached starts, reports once that no
      board was found, keeps looking, and stops cleanly.
  - **All existing CAN FD suites** still pass on this branch.
  - **Windows:** builds with MinGW 13.1 and Qt 6.10.3, with libusb 1.0.30, without warnings in the changed files.

### 2026-10-15: BLF CAN FD regression upstream (collin80/SavvyCAN#1151)

- **Merged upstream:** collin80/SavvyCAN#1149 and collin80/SavvyCAN#1150, on 2026-10-14.
- **New regression upstream:** `QT6WIP` 1321d96 has a new streaming BLF parser (collin80/SavvyCAN#1116, large-file
  loading) that dropped the CAN FD handling from collin80/SavvyCAN#1138. CAN FD BLF objects (100 and 101) load as
  classic frames, without BRS or ESI, and remote frames lose their DLC.
- **Fix:** collin80/SavvyCAN#1151 (branch `fix-blf-canfd`).
  - It restores CAN FD handling inside the new parser.
  - It makes upstream's BLF test build on Qt 6 again.
  - It adds CAN FD checks to that test.
- **`fork-ci` not affected:** it predates the new parser. It will be synced with `QT6WIP` once collin80/SavvyCAN#1151
  is merged, so the regression doesn't come in.

### 2026-10-14: remaining changes offered upstream

- **Playback:** `fd-playback` (send all frames as CAN FD; the burst fix) is open as collin80/SavvyCAN#1149.
- **ASC and CRTD:** the newer `fd-logs` fix (`ba3d4ee`: ASC `d` lines, CRTD check crash) is open as
  collin80/SavvyCAN#1150.
- **Once both are merged:** `fork-ci` will differ from upstream only by the fork's CI, README notice and this file.

### 2026-10-14: synced with upstream `QT6WIP`

- **Merged upstream:** collin80 merged the CAN FD series (collin80/SavvyCAN#1134 to collin80/SavvyCAN#1141) on
  2026-10-13, along with the other pull requests `fork-ci` carried.
- **New baseline:** `fork-ci` now follows `QT6WIP` (`3288f1f`) and keeps only `fd-playback`, the newer `fd-logs`
  fix and the fork's CI.
- **Checked:** the automated tests pass on upstream `QT6WIP` itself, apart from the two not-yet-merged `fd-logs`
  fixes. None of the merged changes was lost in collin80's merges with `master`.
- **New from upstream:** `fork-ci` picks up collin80's own work, including:
  - a search window and a UDS firmware uploader;
  - translations;
  - PCAN TRC export (collin80/SavvyCAN#1142);
  - graphing fixes (collin80/SavvyCAN#1143);
  - QtSerialBus on macOS (collin80/SavvyCAN#1145).
- **Fork CI:** `fork-build.yml` has upstream's current Linux and Windows jobs.

### 2026-10-14: ASC files from CANalyzer 8.x; crash in the CRTD check (`fd-logs`)

- **ASC from CANalyzer 8.x:** CANalyzer 8.x (and older `log2asc`) write CAN FD frames as ordinary `d` lines with
  their full length (`d 32 ...`). These now load as CAN FD, without BRS, since the line doesn't record it. Any such
  line used to fail the whole file.
- **CRTD crash (already in SavvyCAN):** the CRTD format check read past the end of an empty token on lines such as
  ASC's `0.000 1 c0 Rx ...`. Auto-detection runs that check after a failed ASC load, so opening such a file could
  crash SavvyCAN.
- **How it was found:** loading a VW ID.4 drive unit log in the automated tests. It now loads all 2,166 frames,
  1,951 of them CAN FD.
- **Upstream:** not yet in collin80/SavvyCAN#1138.

### 2026-10-12: Playback can send everything as CAN FD (`fd-playback`)

- **New option:** "Send all frames as CAN FD" in the Playback window, with "with bit rate switch (BRS)" (on by default).
  - **Why:** for logs that don't record which frames were CAN FD. In candump's screen format, for example, CAN FD
    frames of 8 bytes or less load as classic.
  - **What it changes:** every data frame is sent as CAN FD. Remote frames are sent as they are, since CAN FD has
    none, and the loaded frames aren't changed.
  - **Saved:** both settings are remembered.
- **Fixed (already in SavvyCAN):** with a burst setting over 1, playback dropped up to burst - 1 frames at the end of
  every log. The tick that reached the end returned before sending what it had queued.

### 2026-10-11: CAN FD series offered upstream

- **Pull requests:** the eight `fd-*` branches are open against `collin80/SavvyCAN` `QT6WIP` as collin80/SavvyCAN#1134 to collin80/SavvyCAN#1141,
  listed in [Branches](#branches). collin80/SavvyCAN#1135 includes the GVRET fixes from `fix-gvret-qt6`.
- **Draft:** collin80/SavvyCAN#1140 (GVRET `GET_FD`/`SETUP_FD`) is a draft until collin80 agrees the byte layout.
- **Before opening:** each branch was checked to build on its own.

### 2026-10-11: QtSerialBus timestamp code cleaned up (`fd-serialbus`)

- **Dead code removed:** `framesReceived()` built a timestamp with the static `TimeStamp::fromMicroSeconds()`,
  threw it away, and set the frame's timestamp to zero.
- **Timestamps were already right:** the frame's real timestamp is set later in the same loop. The dead code only
  made it look as if every frame had a zero timestamp (it was listed as a known issue here by mistake).
- **New test:** received frames have non-zero timestamps in arrival order.

### 2026-10-11: fixes found by the automated tests

All 11 bugs below were found on the tests' first run.

**`fd-core`: frame model**

- Asking for CAN FD on a remote or error frame no longer sets the FD flag (or BRS/ESI) without the frame type.

**`fd-lawicel`: LAWICEL**

- The CAN FD data rate (`Y<n>`) is sent when CAN FD is on. It depended on uninitialised members, so it was
  usually missing.

**`fd-serialbus`: QtSerialBus**

- Remote frames are sent as remote frames, not as zero-filled data frames.

**`fd-logs`: log files**

- **ASC:** SavvyCAN's own ASC files no longer lose their first frame.
- **ASC:** remote frame lines no longer fail the whole load.
- **ASC:** channels are read as 1-based, matching the saver, so buses no longer come back one higher.
- **ASC:** remote frames are saved without data bytes.
- **candump:** frames longer than 64 bytes (FD) or 8 bytes (classic) are skipped.
- **candump:** a blank line no longer repeats the previous frame.
- **PCAN TRC and BLF:** remote frames keep their DLC as their length.

**`fd-dbc`: DBC**

- ENUM attributes no longer collect the values of earlier ENUM attributes. This was corrupting `CANFD_BRS` on
  save.

### 2026-10-11: DBC CAN FD messages (`fd-dbc`)

- **Load and save:** `VFrameFormat` (StandardCAN_FD/ExtendedCAN_FD) and `CANFD_BRS` are read and written back.
  Messages longer than 8 bytes count as CAN FD.
- **Message editor:** "CAN FD frame" and "Bit rate switch" check boxes.
- **Send Frames:** ticks FD/BRS for CAN FD messages from the DBC file and sizes the payload.

### 2026-10-11: GVRET CAN FD setup (`fd-gvret`)

- **On connect:** SavvyCAN asks the device for its FD settings (`GET_FD`, 22).
- **Bus settings panel:** FD-capable buses get the FD controls, and changes are sent with `SETUP_FD` (21).
- **Older firmware:** devices that don't answer `GET_FD` are never sent `SETUP_FD`.
- **Bug fixed:** the `GET_FD` reply handler never returned to idle.

### 2026-10-11: network interfaces (`fd-network`)

- **MQTT:** receive honours the remote/FD/error flags; BRS (0x10) and ESI (0x20) are added in both directions.
- **CANlogserver:** reads `id##<flags><data>` CAN FD lines.

### 2026-10-11: log files (`fd-logs`)

CAN FD in six formats:

- **Native CSV:** optional flags column; old files load unchanged.
- **candump:** `##<flags>`.
- **Vector ASC:** `CANFD` lines, read and written.
- **Vector BLF:** objects 100 and 101.
- **PCAN TRC 2.x:** `FD/FB/FE/BI` types.
- **Wireshark SocketCAN pcap.**

### 2026-10-11: LAWICEL (`fd-lawicel`)

- `D` frames no longer set BRS.
- Hex DLC in the timestamp pre-parser.
- CAN FD frame type.
- A warning for unsupported data rates.

### 2026-10-11: QtSerialBus (`fd-serialbus`)

- **Receive:** FD/BRS/ESI are copied on receive.
- **Data rate:** `DataBitRateKey` is set from the data rate.
- **FD stays on:** `piStarted()` no longer turns FD off.
- **Dialog:** the connection dialog shows FD and the data rate.

### 2026-10-11: one CAN FD representation (`fd-core`)

- The frame type and the FD flag are kept in step.
- New `isDataFrame()` check.
- The frame list shows BRS and ESI.

### 2026-10-11: upstream pull requests

- Merged the 11 pull requests listed above into `fork-ci`.
- Fork CI: Linux AppImage and Windows package builds.

### 2026-10-10: sending CAN FD (`fd-send`)

- **GVRET:** opcode 20 transmit.
- **LAWICEL:** hex DLC and ID masking.
- **Send Frames:** FD/BRS columns.
- **Scripts:** `can.sendFDFrame()`.

### 2026-10-10: GVRET fixes (`fix-gvret-qt6`)

- **collin80/SavvyCAN#910:** fixed the crash when saving bus settings under Qt 6.
- **collin80/SavvyCAN#1121:** fixed zero-length and CAN FD frame parsing.
