#include "commands/SystemCommands.hpp"
#include "Config.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"
#include "wifi/WifiServer.hpp"
#include "webui/WebUiServer.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <thread>

static std::atomic<bool> gUpdateCheckBusy{false};

static std::string updateStateJson(const std::string& status, const std::string& detail) {
    std::ostringstream ss;
    ss << "{\"type\":\"" << RoverStatus::UPDATE << "\"," 
       << "\"status\":\"" << status << "\"," 
       << "\"detail\":\"" << detail << "\"}";
    return ss.str();
}

// --- Manual update check/apply (non-blocking) ---
bool cmdUpdateCheck(CommandContext& ctx, const std::string& /*json*/) {
    // Local aliases: the lambda below outlives this call and must capture
    // the long-lived server objects themselves, not the context struct.
    WifiServer&  ws    = ctx.ws;
    WebUiServer* webui = ctx.webui;
    if (gUpdateCheckBusy.exchange(true)) {
        broadcastAll(ws, webui, updateStateJson("busy", "Update check already running"));
        return true;
    }
    broadcastAll(ws, webui, updateStateJson("queued", "Starting rover-auto-update.service"));
    std::thread([&ws, webui]() {
        int rc = std::system("systemctl start rover-auto-update.service >/dev/null 2>&1");
        if (rc == 0) {
            broadcastAll(ws, webui, updateStateJson("started", "Update service started"));
        } else {
            broadcastAll(ws, webui, updateStateJson("error", "Failed to start update service"));
        }
        gUpdateCheckBusy = false;
    }).detach();
    return true;
}

// --- Audio ---
bool cmdAudio(CommandContext& ctx, const std::string& json) {
    std::string file = jsonStr(json, "file");
    // Use aplay for WAV or mpg123 for MP3
    std::string cmd = "aplay " + ctx.cfg.audio_dir + "/" + file + " &";
    std::system(cmd.c_str());
    return true;
}

// --- Reboot Pi ---
bool cmdReboot(CommandContext& ctx, const std::string& /*json*/) {
    broadcastAll(ctx.ws, ctx.webui, "{\"type\":\"update\",\"status\":\"rebooting\",\"detail\":\"Pi rebooting now...\"}");
    ctx.teensy.sendStop();
    ctx.teensy.sendRaw("{\"cmd\":\"disarm\"}");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    std::system("sudo reboot");
    return true;
}
