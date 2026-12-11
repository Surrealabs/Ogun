#include "commands/DiagCommands.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"

#include <sstream>

// --- Status request ---
bool cmdStatus(CommandContext& ctx, const std::string& /*json*/) {
    ctx.teensy.requestSensors();
    broadcastAll(ctx.ws, ctx.webui, ctx.teensy.linkDiagJson());
    return true;
}

// --- Teensy serial-link diagnostics ---
bool cmdLinkDiag(CommandContext& ctx, const std::string& /*json*/) {
    broadcastAll(ctx.ws, ctx.webui, ctx.teensy.linkDiagJson());
    return true;
}

// --- Pin diagnostics (passthrough to Teensy) ---
bool cmdPinDiag(CommandContext& ctx, const std::string& /*json*/) {
    ctx.teensy.sendRaw("{\"cmd\":\"pin_diag\"}");
    return true;
}

bool cmdPinSet(CommandContext& ctx, const std::string& json) {
    int pin = jsonInt(json, "pin");
    int val = jsonInt(json, "val");
    std::ostringstream ps;
    ps << "{\"cmd\":\"pin_set\",\"pin\":" << pin << ",\"val\":" << val << "}";
    ctx.teensy.sendRaw(ps.str());
    return true;
}
