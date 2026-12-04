#ifndef MCPTOOLS_H
#define MCPTOOLS_H

class McpDispatcher;
class McpFrameTap;
class CommFrameModel;

//Registers the read-only observation tools: get_status, get_id_summary, get_frames.
void registerMcpObserveTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model);

#endif // MCPTOOLS_H
