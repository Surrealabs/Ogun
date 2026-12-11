#pragma once
// ============================================================
//  CommandContext — everything a core command handler may touch
//
//  dispatchCommand() in main.cpp decides WHICH handler runs and
//  in what order; the handlers under src/commands/ do the work.
//  They receive this struct instead of reaching for globals, so
//  every dependency (and both mutexes) is visible at the call.
//
//  Lock order (unchanged): powerMtx before controlMtx.
// ============================================================
#include <mutex>
#include <string>

struct RoverConfig;
class TeensyBridge;
class GpioController;
class TeensyOta;
class WifiServer;
class WebUiServer;
class CameraStream;

struct PowerState {
    bool camerasOn{true};
    bool sleeping{false};
};

struct ControlState {
    bool started{false};
    bool estopLatched{false};
    bool invertLeftMotor{false};
    bool invertRightMotor{false};
    bool invertTurnMotor{false};
};

struct CommandContext {
    TeensyBridge&      teensy;
    GpioController&    gpio;
    TeensyOta&         ota;
    WifiServer&        ws;
    WebUiServer*       webui;       // optional (may be null)
    const RoverConfig& cfg;
    CameraStream&      cam0;
    CameraStream&      cam1;
    PowerState&        power;
    std::mutex&        powerMtx;
    ControlState&      control;
    std::mutex&        controlMtx;
};

// Broadcast to all active transports (WiFi WS + WebUI WS)
void broadcastAll(WifiServer& ws, WebUiServer* webui, const std::string& json);
