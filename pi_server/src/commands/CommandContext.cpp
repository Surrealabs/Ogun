#include "commands/CommandContext.hpp"
#include "wifi/WifiServer.hpp"
#include "webui/WebUiServer.hpp"

// Broadcast to all active transports (WiFi WS + WebUI WS)
void broadcastAll(WifiServer& ws, WebUiServer* webui, const std::string& json) {
    ws.broadcast(json);
    if (webui) webui->broadcast(json);
}
