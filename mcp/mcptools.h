#ifndef MCPTOOLS_H
#define MCPTOOLS_H

#include <QString>

class McpDispatcher;
class McpFrameTap;
class McpFileSandbox;
class McpHost;
class CommFrameModel;

//Read-only observation tools: get_status, get_id_summary, get_frames.
//host may be null (then get_status leaves out what only the main window knows).
void registerMcpObserveTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model, McpHost *host);

//Read-only DBC tools: list_dbc_messages, list_dbc_signals, decode_frame, get_signal_values.
void registerMcpDbcTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model);

//wait_for_frame (read-only; answers when a frame matches or the time is up).
void registerMcpWaitTools(McpDispatcher &dispatcher, McpFrameTap *tap);

//get_log_notes and list_files (read-only), and the tools that change SavvyCAN: set_filters,
//clear_frames, set_interpret, set_capture, add_marker, load_log, save_log, load_dbc.
void registerMcpControlTools(McpDispatcher &dispatcher, McpHost *host, CommFrameModel *model, McpFileSandbox *files);

//What the server tells agents when they connect.
QString mcpServerInstructions();

#endif // MCPTOOLS_H
