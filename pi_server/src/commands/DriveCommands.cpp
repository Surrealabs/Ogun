#include "commands/DriveCommands.hpp"
#include "Config.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

// --- Ignition start (explicit arm; default is disarmed) ---
bool cmdIgnitionStart(CommandContext& ctx, const std::string& /*json*/) {
    const bool precheckOk = ctx.teensy.isOpen();
    if (!precheckOk) {
        broadcastAll(ctx.ws, ctx.webui, "{\"type\":\"error\",\"msg\":\"Pre-ignition check failed: Teensy offline\"}");
        return true;
    }
    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        if (ctx.control.estopLatched) {
            broadcastAll(ctx.ws, ctx.webui, "{\"type\":\"error\",\"msg\":\"Clear E-Stop before starting\"}");
            return true;
        }
        ctx.control.started = true;
    }
    ctx.teensy.sendRaw("{\"cmd\":\"arm\"}");
    ctx.teensy.sendStop();
    return true;
}

// --- Clear E-STOP latch (stays disarmed until ignition_start) ---
bool cmdEstopClear(CommandContext& ctx, const std::string& /*json*/) {
    if (ctx.teensy.isOpen()) {
        ctx.teensy.sendRaw("{\"cmd\":\"estop_clear\"}");
        ctx.teensy.sendStop();
    }
    // Clear local state regardless — Teensy will get the command
    // on reconnect via the fw_config push.
    std::lock_guard<std::mutex> ck(ctx.controlMtx);
    ctx.control.estopLatched = false;
    ctx.control.started = false;
    return true;
}

// --- ESTOP (highest priority) ---
bool cmdEstop(CommandContext& ctx, const std::string& /*json*/) {
    ctx.teensy.sendRaw("{\"cmd\":\"estop\"}");
    ctx.teensy.sendStop();
    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        ctx.control.estopLatched = true;
        ctx.control.started = false;
    }
    return true;
}

// --- Drive (car-style: both motors get same throttle, turn motor steers) ---
bool cmdDrive(CommandContext& ctx, const std::string& json) {
    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        if (!ctx.control.started || ctx.control.estopLatched) {
            ctx.teensy.sendStop();
            return true;
        }
    }
    float y = jsonFloat(json, "y");   // forward/backward throttle
    float rot = jsonFloat(json, "rot"); // turning motor input

    // Apply deadband
    if (std::abs(y) < ctx.cfg.deadband) y = 0.f;
    if (std::abs(rot) < ctx.cfg.deadband) rot = 0.f;

    // Cap to max speed
    y = std::max(-ctx.cfg.max_motor_speed, std::min(ctx.cfg.max_motor_speed, y));
    rot = std::max(-1.0f, std::min(1.0f, rot));

    // Car chassis: both motors get identical throttle.
    // Turn motor gets rot independently.
    // Motor inversion handled by Teensy firmware.
    ctx.teensy.sendDrive(y, y, rot);
    return true;
}
