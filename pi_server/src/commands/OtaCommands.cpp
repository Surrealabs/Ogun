#include "commands/OtaCommands.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"
#include "ota/TeensyOta.hpp"
#include "wifi/WifiServer.hpp"
#include "webui/WebUiServer.hpp"

#include <chrono>
#include <sstream>
#include <thread>

// ---- OTA progress JSON -------------------------------------
static std::string otaProgress(int pct, const std::string& msg) {
    std::ostringstream ss;
    ss << "{\"type\":\"ota_prog\",\"pct\":" << pct
       << ",\"msg\":\"" << msg << "\"}";
    return ss.str();
}

// --- OTA begin ---
bool cmdOtaBegin(CommandContext& ctx, const std::string& json) {
    int total = jsonInt(json, "total");
    ctx.ota.begin(total);
    return true;
}

// --- OTA chunk ---
bool cmdOtaChunk(CommandContext& ctx, const std::string& json) {
    // Local aliases: the progress callback captures the server objects
    // themselves (as it did in main.cpp), not the context struct.
    WifiServer&  ws    = ctx.ws;
    WebUiServer* webui = ctx.webui;
    int chunk = jsonInt(json, "chunk");
    std::string data = jsonStr(json, "data");
    if (ctx.ota.addChunk(chunk, data)) {
        // Check if complete
        if (ctx.ota.rxChunks() == ctx.ota.totalChunks()) {
            // Stop Teensy before flashing
            ctx.teensy.sendStop();
            // Ask firmware to reboot into bootloader for self-upgrade.
            ctx.teensy.sendRaw("{\"cmd\":\"bootloader\"}");
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            ctx.ota.flash([&ws, webui](int pct, const std::string& msg) {
                std::string j = otaProgress(pct, msg);
                broadcastAll(ws, webui, j);
            });
        }
    }
    return true;
}
