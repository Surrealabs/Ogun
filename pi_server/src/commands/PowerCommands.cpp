#include "commands/PowerCommands.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"
#include "camera/CameraStream.hpp"

#include <sstream>

static std::string powerStateJson(const PowerState& p) {
    std::ostringstream ss;
    ss << "{\"type\":\"" << RoverStatus::POWER << "\"," 
       << "\"sleeping\":" << (p.sleeping ? "true" : "false") << ","
       << "\"cameras_on\":" << (p.camerasOn ? "true" : "false")
       << "}";
    return ss.str();
}

// --- Camera power ---
bool cmdCameras(CommandContext& ctx, const std::string& json) {
    bool enabled = jsonBool(json, "enabled");
    std::lock_guard<std::mutex> lk(ctx.powerMtx);
    if (enabled && !ctx.power.camerasOn) {
        ctx.cam0.start();
        ctx.cam1.start();
        ctx.power.camerasOn = true;
    } else if (!enabled && ctx.power.camerasOn) {
        ctx.cam0.stop();
        ctx.cam1.stop();
        ctx.power.camerasOn = false;
    }
    broadcastAll(ctx.ws, ctx.webui, powerStateJson(ctx.power));
    return true;
}

// --- Sleep / wake ---
bool cmdSleep(CommandContext& ctx, const std::string& /*json*/) {
    std::lock_guard<std::mutex> lk(ctx.powerMtx);
    ctx.power.sleeping = true;
    if (ctx.power.camerasOn) {
        ctx.cam0.stop();
        ctx.cam1.stop();
        ctx.power.camerasOn = false;
    }
    ctx.teensy.sendStop();
    ctx.teensy.sendRaw("{\"cmd\":\"disarm\"}");
    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        ctx.control.started = false;
    }
    broadcastAll(ctx.ws, ctx.webui, powerStateJson(ctx.power));
    return true;
}

bool cmdWake(CommandContext& ctx, const std::string& /*json*/) {
    std::lock_guard<std::mutex> lk(ctx.powerMtx);
    ctx.power.sleeping = false;
    if (!ctx.power.camerasOn) {
        ctx.cam0.start();
        ctx.cam1.start();
        ctx.power.camerasOn = true;
    }
    broadcastAll(ctx.ws, ctx.webui, powerStateJson(ctx.power));
    return true;
}
