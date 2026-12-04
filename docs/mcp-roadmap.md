# SavvyCAN MCP server: letting AI agents see and drive SavvyCAN

Scope: a Model Context Protocol (MCP) server inside SavvyCAN, so AI agents such as Claude Code can see what the
running SavvyCAN is doing (connections, traffic, decoded signals, the loaded log) and, when the user allows it,
control it. Written against `QT6WIP` (2026-12-03).

---

## 1. Where it stands (2026-12-03)

| Phase | State |
|---|---|
| 1: skeleton and observing | Done (`a8ca747`): server, dispatcher, Preferences group, `get_status`, `get_id_summary`, `get_frames`; `SavvyCAN_mcp_tests` |
| 2: decoding and control | Done, not committed yet: DBC tools, `wait_for_frame`, control tools, agent file folder, "allow control" setting, activity window; 29 unit tests, checked end to end with curl against live `can0` traffic |
| 3: transmit | Not started |
| 4: later | Not started |

---

## 2. Decisions

| Question | Decision |
|---|---|
| Where the server runs | Inside the SavvyCAN process, so agents see the window the user has open: its connections, capture, DBC files and filters |
| Transport | MCP "Streamable HTTP" on `127.0.0.1` and `::1` only. No stdio bridge: a separate process would need its own channel into the app anyway |
| Dependencies | None new. `QTcpServer` from `Qt6::Network` (already linked), a small HTTP/1.1 parser, `QJsonDocument` for JSON-RPC. `QHttpServer` was skipped: an extra module for one endpoint |
| Threading | Everything on the GUI thread. The frame model, connection manager and DBC handler live there, so tools call them directly without locks |
| Default port | 8765 (Preferences) |
| Access levels | Off by default. When on: read-only. Changing SavvyCAN needs a second switch ("Also let agents change SavvyCAN"). Transmit (phase 3) gets a third, separate switch |
| Files | Agents may only load from and save to one folder (default `Documents/SavvyCAN`), set in Preferences |
| Dialogs | No tool may open a dialog that waits for a click: an agent is waiting, not a person |

---

## 3. Design

### 3.1 Classes (`mcp/`)

| Class / file | Job |
|---|---|
| `McpServer` | `QTcpServer` on localhost. Handles `POST /mcp` and `DELETE` (end session). Checks the bearer token and the `Origin` header (blocks DNS-rebinding from web pages). Holds a request open while a tool waits, answers pipelined requests in order, and does not start a request while another tool runs (some, like loading a log, run the event loop) |
| `McpHttp` | Just enough HTTP/1.1: Content-Length bodies, keep-alive, size limits. QtCore only |
| `McpDispatcher` | JSON-RPC 2.0: `initialize`, `ping`, `tools/list`, `tools/call`, protocol version negotiation, argument checks against each tool's JSON Schema. Tools can answer later (`asyncHandler`) and be cancelled (`notifications/cancelled` or the client disconnecting); pending calls are keyed by session and request id. Refuses tools that are not read-only unless control is allowed. QtCore only |
| `McpFrameTap` | Its own ring buffer (100,000 frames) of live traffic with a sequence number per frame, and per-ID statistics, independent of the main window's filters, sorting and trimming. Records even while the server is off. Emits `framesAdded` for waiting tools |
| `McpFrameMatch` | What `wait_for_frame` waits for: bus, IDs with mask, data pattern with nibble wildcards, "changed". QtCore only |
| `McpFileSandbox` | Resolves agent paths inside the agent file folder; refuses `..`, absolute paths outside it, and links that lead out. QtCore only |
| `McpHost` | Interface the control tools use; `MainWindow` implements it, so tools don't reach into its private members |
| `McpActivityWindow` | One row per tool call (time, tool, arguments, result, ms), details of the selected call, and a button that turns agent access off |
| `mcptools*.cpp` | The tools, one file per group: observe, DBC, wait, control |

### 3.2 Settings (Preferences > AI Agent Access)

| Key | Meaning |
|---|---|
| `Mcp/Enabled` | Server on (default off) |
| `Mcp/Port` | Port (default 8765) |
| `Mcp/Token` | Bearer token, generated on first use; "New" makes another |
| `Mcp/AllowControl` | Agents may change SavvyCAN (default off) |
| `Mcp/FileFolder` | Folder for agent file access (default `Documents/SavvyCAN`, created when needed) |

A button copies the Claude Code setup command:

```
claude mcp add --transport http savvycan http://127.0.0.1:8765/mcp --header "Authorization: Bearer <token>"
```

The status bar shows "AI access on" (green) or "AI control on" (amber); clicking it opens the activity window, which is
also in the File menu as "AI Agent Activity...".

---

## 4. Tools

### 4.1 Observe (phase 1, read-only)
- `get_status`: connections and bus settings, main window state (frames, filters, interpret and overwrite modes,
  capture on or suspended, log file, unsaved frames, markers), live frame rate, DBC files, `agent_access`.
- `get_id_summary`: one line per ID with count, period, which bytes change, last data and DBC name; live or capture;
  `reset` to see only what changes from now on.
- `get_frames`: raw frames by bus and ID; live with gap-free `since_seq` cursors, or capture by index.

### 4.2 Decode and wait (phase 2, read-only)
- `list_dbc_messages`, `list_dbc_signals`: what the loaded DBC files define.
- `decode_frame`: decode any ID and data with the DBC files, to check a guess.
- `get_signal_values`: decoded values of the newest frame of each known ID, live or capture.
- `wait_for_frame`: held open until matching frames arrive or the timeout (default 10 s, at most 120 s); IDs, mask,
  bus, data pattern (`"?? 41 0C"`), `changed`, `count`, `since_seq`.
- `get_log_notes`: notes and markers of the log in the main window.
- `list_files`: files in the agent file folder.

### 4.3 Control (phase 2, needs "allow control")
- `set_filters`: show all, show only, show, hide; IDs and buses.
- `clear_frames`, `set_interpret`, `set_capture` (suspend or resume).
- `add_marker`: at a frame time or the newest frame; saved with the log notes.
- `load_log` (any format SavvyCAN reads, or autodetect), `save_log` (any format it writes; refuses to overwrite
  unless asked), `load_dbc`.

### 4.4 Transmit (phase 3, needs "allow transmit")
- `send_frame(bus, id, data, extended?, fd?)` via `CANConManager::sendFrame`.
- `start_periodic` / `stop_periodic` via `FrameSenderObject`.
- `uds_request(bus, tx_id, rx_id, service, data, timeout)` on the existing `ISOTP_HANDLER` / `UDS_HANDLER`,
  returning the decoded response, so an agent can run diagnostic sessions.

---

## 5. Safety

Sending onto a real vehicle bus is the main risk, so it gets the most layers:

| Layer | State |
|---|---|
| Server off by default; localhost only; token required; foreign `Origin` refused | Done (phase 1) |
| Tools that change SavvyCAN refused unless allowed, separately from read access | Done (phase 2) |
| Each tool marked read-only or destructive in its MCP annotations, so clients ask the user before destructive calls | Done |
| File access limited to one folder; no overwriting unless asked | Done (phase 2) |
| Status bar indicator; activity window with every call; one-click "turn off" | Done (phase 2) |
| Transmit off by default and enabled separately from control | Phase 3 |
| Allow-list of buses agents may send on | Phase 3 |
| Rate limit on transmit | Phase 3 |
| Optional "confirm in SavvyCAN" pop-up for each transmit | Phase 3 |

---

## 6. Phases

| Phase | Contents |
|---|---|
| 1 | Server, dispatcher, settings, `get_status`, `get_id_summary`, `get_frames`; unit tests for the dispatcher, HTTP parser and frame tap |
| 2 | DBC tools, `wait_for_frame`, control tools (filters, clear, interpret, capture, markers, log and DBC files), agent file folder, activity window |
| 3 | Transmit tools and the transmit safety controls in section 5 |
| 4 | Server-push updates (subscriptions over a server-sent event stream); exposing open windows such as graphs and the sniffer; a `--headless --mcp` mode for bench rigs and CI |

Not done from the phase 2 plan: writing every agent call into the log notes (markers are written; the full call log
stays in the activity window), and an overwrite-mode tool (the GUI asks for confirmation before it deletes frames).

---

## 7. Testing

- **Unit tests:** `SavvyCAN_mcp_tests` (build with `-DBUILD_TESTS=ON`): JSON-RPC handling, argument checks, async
  tools and cancelling, the control gate, HTTP parsing, `Origin` checks, the frame tap, the frame matcher and the
  file folder rules (including links that lead out).
- **End to end:** run SavvyCAN offscreen with a throwaway settings folder (`XDG_CONFIG_HOME`,
  `QT_QPA_PLATFORM=offscreen`) and an `[Mcp]` section, then drive `/mcp` with curl: initialize, `tools/list`, each
  tool, refusals in read-only mode, paths outside the folder, waits that match, time out, and are cancelled.
- **With an agent:** connect Claude Code with the copied setup command and use `/mcp` to see the tools.

---

## 8. Risks

| Risk | Handling |
|---|---|
| A tool runs the event loop (loading a log) and another request arrives | The server starts no request while a tool runs; queued ones run afterwards |
| A loader opens a message box and the agent's call hangs | `FrameFileIO::setQuiet()` during agent loads; the MCP load path asks nothing |
| A wrong file format crashes a loader | Found and fixed one (`loadNativeCSVFile` read past a short header); other loaders may have similar bugs |
| Clients cache the tool list | `listChanged` is false; reconnect (`/mcp` in Claude Code) after upgrading SavvyCAN |
| A DBC loaded by an agent is not remembered after a restart | Same as the OBD-II window's DBC attach; the user can save it in the DBC File Manager |

---

## 9. Needed from the user

- **Transmit:** go ahead with phase 3, or keep releases at observe and control?
- **Headless mode:** wanted for phase 4, or is attaching to the open window enough?
