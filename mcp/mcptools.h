#ifndef MCPTOOLS_H
#define MCPTOOLS_H

#include <QString>

class McpDispatcher;
class McpFrameTap;
class McpFileSandbox;
class McpHost;
class CommFrameModel;
class McpTransmitter;

//Read-only observation tools: get_status, get_id_summary, get_frames.
//host may be null (then get_status leaves out what only the main window knows).
//tx, if given, adds what agents may send and the running periodic sends to get_status.
void registerMcpObserveTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model, McpHost *host,
                             McpTransmitter *tx = nullptr);

//Read-only DBC tools: list_dbc_messages, list_dbc_signals, decode_frame, get_signal_values.
void registerMcpDbcTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model);

//wait_for_frame (read-only; answers when a frame matches or the time is up).
void registerMcpWaitTools(McpDispatcher &dispatcher, McpFrameTap *tap);

//get_log_notes and list_files (read-only), and the tools that change SavvyCAN: set_filters,
//clear_frames, set_interpret, set_capture, add_marker, load_log, save_log, load_dbc.
void registerMcpControlTools(McpDispatcher &dispatcher, McpHost *host, CommFrameModel *model, McpFileSandbox *files);

//send_frame, start_periodic, stop_periodic, uds_request: refused unless the user allowed transmit.
//Every frame goes through tx, which holds the user's limits and runs the periodic sends.
void registerMcpTransmitTools(McpDispatcher &dispatcher, McpHost *host, McpTransmitter *tx, McpFrameTap *tap,
                              CommFrameModel *model);

//What the server tells agents when they connect.
QString mcpServerInstructions();

#endif // MCPTOOLS_H
