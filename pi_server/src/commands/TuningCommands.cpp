#include "commands/TuningCommands.hpp"
#include "Config.hpp"
#include "Protocol.hpp"
#include "util/JsonLite.hpp"
#include "serial/TeensyBridge.hpp"
#include "webui/WebUiServer.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

static bool saveDriveTuneConfigFile(const std::string& path,
                                    int maxPwm,
                                    int minPwm,
                                    float rampSec,
                                    bool invertLeft,
                                    bool invertRight,
                                    int turnMaxPwm,
                                    bool invertTurn,
                                    float turnSlowdown,
                                    float turnRampSec,
                                    std::string* err)
{
    auto trim = [](std::string s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        size_t b = s.find_last_not_of(" \t\r\n");
        if (a == std::string::npos) return std::string();
        return s.substr(a, b - a + 1);
    };
    auto keyIntLine = [&](const std::string& key, int value) {
        return key + " = " + std::to_string(value);
    };
    auto keyFloatLine = [&](const std::string& key, float value) {
        std::ostringstream ss;
        ss.setf(std::ios::fixed);
        ss.precision(2);
        ss << value;
        return key + " = " + ss.str();
    };
    auto keyBoolLine = [&](const std::string& key, bool value) {
        return key + " = " + (value ? "true" : "false");
    };

    std::vector<std::pair<std::string, std::string>> entries = {
        {"teensy_max_pwm", keyIntLine("teensy_max_pwm", maxPwm)},
        {"teensy_min_pwm", keyIntLine("teensy_min_pwm", minPwm)},
        {"teensy_ramp_sec", keyFloatLine("teensy_ramp_sec", rampSec)},
        {"invert_left_motor", keyBoolLine("invert_left_motor", invertLeft)},
        {"invert_right_motor", keyBoolLine("invert_right_motor", invertRight)},
        {"teensy_turn_max_pwm", keyIntLine("teensy_turn_max_pwm", turnMaxPwm)},
        {"invert_turn_motor", keyBoolLine("invert_turn_motor", invertTurn)},
        {"teensy_turn_slowdown", keyFloatLine("teensy_turn_slowdown", turnSlowdown)},
        {"teensy_turn_ramp_sec", keyFloatLine("teensy_turn_ramp_sec", turnRampSec)}
    };
    // Remove legacy keys
    std::vector<std::string> legacyKeys = {
        "teensy_drive_max_fwd", "teensy_drive_max_rev", "teensy_turn_max",
        "teensy_throttle_expo", "teensy_turn_expo",
        "teensy_accel_up_per_s", "teensy_accel_down_per_s"
    };

    std::vector<std::string> lines;
    {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }

    auto isKeyLine = [&](const std::string& line, const std::string& key) {
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') return false;
        if (t.rfind(key, 0) != 0) return false;
        if (t.size() == key.size()) return true;
        char next = t[key.size()];
        return std::isspace(static_cast<unsigned char>(next)) || next == '=';
    };

    for (const auto& kv : entries) {
        bool replaced = false;
        for (auto& line : lines) {
            if (isKeyLine(line, kv.first)) {
                line = kv.second;
                replaced = true;
                break;
            }
        }
        if (!replaced) lines.push_back(kv.second);
    }

    // Strip legacy tuning keys
    lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const std::string& line) {
        for (const auto& lk : legacyKeys) {
            if (isKeyLine(line, lk)) return true;
        }
        return false;
    }), lines.end());

    const std::string tmpPath = path + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::trunc);
        if (!out.is_open()) {
            if (err) *err = "cannot write temp config";
            return false;
        }
        for (const auto& line : lines) out << line << "\n";
    }
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
        if (err) *err = "cannot replace config file";
        std::remove(tmpPath.c_str());
        return false;
    }
    return true;
}

// --- Runtime drive tuning (optional persist to rover.conf) ---
bool cmdDriveTune(CommandContext& ctx, const std::string& type, const std::string& json) {
    const bool persist = (type == RoverCmd::DRIVE_TUNE_SAVE);
    const int maxPwm = std::max(0, std::min(255, jsonInt(json, "max_pwm")));
    const int minPwm = std::max(0, std::min(255, jsonInt(json, "min_pwm")));
    const float rampSec = std::max(0.05f, std::min(30.0f, jsonFloat(json, "ramp_sec")));
    const int turnMaxPwm = std::max(0, std::min(255, jsonInt(json, "turn_max_pwm")));
    const float turnSlowdown = std::max(0.0f, std::min(1.0f, jsonFloat(json, "turn_slowdown")));
    const float turnRampSec = std::max(0.01f, std::min(10.0f, jsonFloat(json, "turn_ramp_sec")));
    bool currentInvertLeft = ctx.cfg.invert_left_motor;
    bool currentInvertRight = ctx.cfg.invert_right_motor;
    bool currentInvertTurn = ctx.cfg.invert_turn_motor;
    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        currentInvertLeft = ctx.control.invertLeftMotor;
        currentInvertRight = ctx.control.invertRightMotor;
        currentInvertTurn = ctx.control.invertTurnMotor;
    }
    const bool invertLeft = (json.find("\"invert_left\"") != std::string::npos)
        ? jsonBool(json, "invert_left")
        : currentInvertLeft;
    const bool invertRight = (json.find("\"invert_right\"") != std::string::npos)
        ? jsonBool(json, "invert_right")
        : currentInvertRight;
    const bool invertTurn = (json.find("\"invert_turn\"") != std::string::npos)
        ? jsonBool(json, "invert_turn")
        : currentInvertTurn;

    {
        std::lock_guard<std::mutex> ck(ctx.controlMtx);
        ctx.control.invertLeftMotor = invertLeft;
        ctx.control.invertRightMotor = invertRight;
        ctx.control.invertTurnMotor = invertTurn;
    }

    std::ostringstream fw;
    fw << "{"
       << "\"cmd\":\"fw_cfg\"," 
       << "\"max_pwm\":" << maxPwm << ","
       << "\"min_pwm\":" << minPwm << ","
       << "\"ramp_sec\":" << rampSec << ","
       << "\"invert_left\":" << (invertLeft ? 1 : 0) << ","
       << "\"invert_right\":" << (invertRight ? 1 : 0) << ","
       << "\"turn_max_pwm\":" << turnMaxPwm << ","
       << "\"invert_turn\":" << (invertTurn ? 1 : 0) << ","
       << "\"turn_slowdown\":" << turnSlowdown << ","
       << "\"turn_ramp_sec\":" << turnRampSec
       << "}";
    ctx.teensy.sendRaw(fw.str());

    bool saved = false;
    std::string saveErr;
    if (persist) {
        saved = saveDriveTuneConfigFile(
            "/etc/rover/rover.conf",
            maxPwm, minPwm, rampSec,
            invertLeft, invertRight,
            turnMaxPwm, invertTurn,
            turnSlowdown, turnRampSec,
            &saveErr);
    }

    std::ostringstream ack;
    ack << "{\"type\":\"" << RoverStatus::DRIVE_TUNE << "\"," 
        << "\"ok\":true,"
        << "\"saved\":" << ((persist && saved) ? "true" : "false") << ","
        << "\"persist\":" << (persist ? "true" : "false") << ","
        << "\"detail\":\"";
    if (persist) {
        ack << (saved ? "Saved to /etc/rover/rover.conf" : "Save failed: " + saveErr);
    } else {
        ack << "Applied runtime tuning";
    }
    ack << "\"," 
        << "\"max_pwm\":" << maxPwm << ","
        << "\"min_pwm\":" << minPwm << ","
        << "\"ramp_sec\":" << rampSec << ","
        << "\"invert_left\":" << (invertLeft ? "true" : "false") << ","
        << "\"invert_right\":" << (invertRight ? "true" : "false") << ","
        << "\"turn_max_pwm\":" << turnMaxPwm << ","
        << "\"invert_turn\":" << (invertTurn ? "true" : "false") << ","
        << "\"turn_slowdown\":" << turnSlowdown << ","
        << "\"turn_ramp_sec\":" << turnRampSec
        << "}";
    broadcastAll(ctx.ws, ctx.webui, ack.str());
    if (ctx.webui) ctx.webui->setLatestTune(ack.str());
    return true;
}
