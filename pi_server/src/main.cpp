#include "Config.hpp"
#include "Protocol.hpp"
#include "serial/TeensyBridge.hpp"
#include "wifi/WifiServer.hpp"
#include "webui/WebUiServer.hpp"
#include "camera/Camera.hpp"
#include "gpio/GpioController.hpp"
#include "ota/TeensyOta.hpp"
#include "module/ModuleRegistry.hpp"
#include "module/ModuleConf.hpp"
#include "util/JsonLite.hpp"
#include "commands/CommandContext.hpp"
#include "commands/PowerCommands.hpp"
#include "commands/SystemCommands.hpp"
#include "commands/TuningCommands.hpp"
#include "commands/DriveCommands.hpp"
#include "commands/OtaCommands.hpp"
#include "commands/DiagCommands.hpp"

#include <iostream>
#include <sstream>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <regex>
#include <mutex>
#include <fstream>
#include <vector>
#include <cctype>
#include <cstdio>
#include <algorithm>
#include <systemd/sd-daemon.h>
// Simple JSON helpers (no dependency)
#include <map>

static std::atomic<bool> gRunning{true};

void sigHandler(int) { gRunning = false; }

// ---- Build a telemetry JSON from sensors + gpio state ------
static std::string buildTelemetry(const TeensySensors& s,
                                             GpioController& gpio,
                                             bool started,
                                             bool estopLatched,
                                             bool precheckOk,
                                             bool teensyConnected) {
    std::ostringstream ss;
    ss << "{\"type\":\"telemetry\","
       << "\"enc_l\":"   << s.enc_l   << ","
       << "\"enc_r\":"   << s.enc_r   << ","
       << "\"volt\":"    << s.voltage << ","
       << "\"curr_l\":"  << s.current_l << ","
       << "\"curr_r\":"  << s.current_r << ","
       << "\"curr_t\":"  << s.current_t << ","
       << "\"temp\":"    << s.temp    << ","
         << "\"started\":" << (started ? "true" : "false") << ","
         << "\"estop\":" << (estopLatched ? "true" : "false") << ","
         << "\"precheck_ok\":" << (precheckOk ? "true" : "false") << ","
         << "\"teensy_connected\":" << (teensyConnected ? "true" : "false")
       << "}";
    return ss.str();
}

// ---- Teensy firmware runtime-config command ----------------
static std::string teensyFwConfigCommand(const RoverConfig& cfg) {
    std::ostringstream ss;
    ss << "{"
       << "\"cmd\":\"fw_cfg\"," 
       << "\"l_rpwm\":" << cfg.teensy_l_rpwm_pin << ","
       << "\"l_lpwm\":" << cfg.teensy_l_lpwm_pin << ","
       << "\"l_en\":"   << cfg.teensy_l_en_pin << ","
       << "\"r_rpwm\":" << cfg.teensy_r_rpwm_pin << ","
       << "\"r_lpwm\":" << cfg.teensy_r_lpwm_pin << ","
       << "\"r_en\":"   << cfg.teensy_r_en_pin << ","
       << "\"t_rpwm\":" << cfg.teensy_t_rpwm_pin << ","
       << "\"t_lpwm\":" << cfg.teensy_t_lpwm_pin << ","
       << "\"t_en\":"   << cfg.teensy_t_en_pin << ","
       << "\"enc_la\":" << cfg.teensy_enc_la_pin << ","
       << "\"enc_lb\":" << cfg.teensy_enc_lb_pin << ","
       << "\"enc_ra\":" << cfg.teensy_enc_ra_pin << ","
       << "\"enc_rb\":" << cfg.teensy_enc_rb_pin << ","
       << "\"vbat_adc\":" << cfg.teensy_vbat_adc_pin << ","
       << "\"curr_l_adc\":" << cfg.teensy_curr_l_adc_pin << ","
       << "\"curr_r_adc\":" << cfg.teensy_curr_r_adc_pin << ","
       << "\"curr_t_adc\":" << cfg.teensy_curr_t_adc_pin << ","
       << "\"temp_adc\":" << cfg.teensy_temp_adc_pin << ","
       << "\"vbat_div\":" << cfg.teensy_vbat_div_ratio << ","
       << "\"curr_zero_mv\":" << cfg.teensy_curr_zero_mv << ","
       << "\"curr_sens_mv_per_a\":" << cfg.teensy_curr_sens_mv_per_a << ","
       << "\"max_pwm\":" << cfg.teensy_max_pwm << ","
       << "\"min_pwm\":" << cfg.teensy_min_pwm << ","
       << "\"ramp_sec\":" << cfg.teensy_ramp_sec << ","
       << "\"invert_left\":" << (cfg.invert_left_motor ? 1 : 0) << ","
       << "\"invert_right\":" << (cfg.invert_right_motor ? 1 : 0) << ","
       << "\"turn_max_pwm\":" << cfg.teensy_turn_max_pwm << ","
       << "\"invert_turn\":" << (cfg.invert_turn_motor ? 1 : 0) << ","
       << "\"turn_slowdown\":" << cfg.teensy_turn_slowdown << ","
       << "\"turn_ramp_sec\":" << cfg.teensy_turn_ramp_sec << ","
       << "\"watchdog_ms\":" << cfg.teensy_watchdog_ms << ","
       << "\"telem_ms\":" << cfg.teensy_telem_interval_ms << ","
       << "\"input_deadband\":" << cfg.deadband << ","
       << "\"require_arm\":1"
       << "}";
    return ss.str();
}

// ---- Main command dispatcher (called from WiFi and WebUI) ----
// Routing only: the ORDER of the checks below is behavior (which
// commands bypass the sleep gate, E-STOP always reaching the Teensy)
// and must not change. The handlers live in src/commands/.
static bool dispatchCommand(const std::string& json, CommandContext& ctx)
{
    std::string type = jsonStr(json, "type");

    // --- Camera power ---
    if (type == RoverCmd::CAMERAS) return cmdCameras(ctx, json);

    // --- Sleep / wake ---
    if (type == RoverCmd::SLEEP) return cmdSleep(ctx, json);
    if (type == RoverCmd::WAKE) return cmdWake(ctx, json);

    // --- Manual update check/apply (non-blocking) ---
    if (type == RoverCmd::UPDATE_CHECK) return cmdUpdateCheck(ctx, json);

    // --- Runtime drive tuning (optional persist to rover.conf) ---
    if (type == RoverCmd::DRIVE_TUNE || type == RoverCmd::DRIVE_TUNE_SAVE) return cmdDriveTune(ctx, type, json);

    {
        std::lock_guard<std::mutex> lk(ctx.powerMtx);
        if (ctx.power.sleeping && type != RoverCmd::STATUS && type != RoverCmd::ESTOP && type != RoverCmd::DRIVE_TUNE && type != RoverCmd::DRIVE_TUNE_SAVE) {
            // Ignore normal action commands while sleeping.
            return true;
        }
    }

    // --- Ignition start (explicit arm; default is disarmed) ---
    if (type == RoverCmd::IGNITION_START) return cmdIgnitionStart(ctx, json);

    // --- Clear E-STOP latch (stays disarmed until ignition_start) ---
    if (type == RoverCmd::ESTOP_CLEAR) return cmdEstopClear(ctx, json);

    // --- ESTOP (highest priority) ---
    if (type == RoverCmd::ESTOP || type == "estop") return cmdEstop(ctx, json);
    // --- Drive (car-style: both motors get same throttle, turn motor steers) ---
    if (type == RoverCmd::DRIVE) return cmdDrive(ctx, json);
    // --- GPIO (no pins wired yet — commands accepted but no-op) ---
    if (type == RoverCmd::GPIO) {
        return true;
    }
    // --- Audio ---
    if (type == RoverCmd::AUDIO) return cmdAudio(ctx, json);
    // --- OTA begin ---
    if (type == "ota_begin") return cmdOtaBegin(ctx, json);
    // --- OTA chunk ---
    if (type == RoverCmd::OTA) return cmdOtaChunk(ctx, json);
    // --- Status request ---
    if (type == RoverCmd::STATUS) return cmdStatus(ctx, json);

    // --- Teensy serial-link diagnostics ---
    if (type == RoverCmd::LINK_DIAG) return cmdLinkDiag(ctx, json);

    // --- Pin diagnostics (passthrough to Teensy) ---
    if (type == RoverCmd::PIN_DIAG) return cmdPinDiag(ctx, json);
    if (type == RoverCmd::PIN_SET) return cmdPinSet(ctx, json);

    // --- Reboot Pi ---
    if (type == RoverCmd::REBOOT) return cmdReboot(ctx, json);

    return false;  // not handled by core — let modules try
}

// ============================================================
//  main()
// ============================================================
int main(int argc, char* argv[]) {
    std::signal(SIGINT,  sigHandler);
    std::signal(SIGTERM, sigHandler);
    std::signal(SIGPIPE, SIG_IGN);  // ignore broken pipe (Teensy USB disconnect)

    std::string cfgPath = (argc > 1) ? argv[1] : "/etc/rover/rover.conf";
    RoverConfig cfg = loadConfig(cfgPath);

    std::cout << "=== Rover Starting ===\n";

    // ---- Teensy serial bridge -----
    TeensyBridge teensy(cfg.teensy_port, cfg.serial_baud);
    bool teensyOnline = teensy.open();
    if (!teensyOnline) {
        std::cerr << "[main] WARNING: Teensy not connected on " << cfg.teensy_port << "\n";
    } else if (cfg.teensy_push_fw_config) {
        // Let the Teensy finish USB CDC startup, then push runtime config.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        teensy.sendRaw(teensyFwConfigCommand(cfg));
        std::cout << "[main] pushed teensy fw config from rover.conf\n";
        teensy.sendRaw("{\"cmd\":\"disarm\"}");
        std::cout << "[main] drivetrain starts disarmed (explicit ignition required)\n";
    }

    // ---- GPIO controller ----------
    GpioController gpio(cfg.gpio_pins);
    gpio.init();

    // ---- OTA ----------------------
    TeensyOta ota(cfg.ota_work_dir, cfg.ota_flash_cmd, cfg.teensy_mmcu);

    // ---- Cameras ------------------
    CameraStream cam0(cfg.cam0_device, cfg.cam0_port,
                      cfg.cam_width, cfg.cam_height,
                      cfg.cam_fps, cfg.cam_jpeg_quality);
    CameraStream cam1(cfg.cam1_device, cfg.cam1_port,
                      cfg.cam_width, cfg.cam_height,
                      cfg.cam_fps, cfg.cam_jpeg_quality);
    cam0.start();
    cam1.start();

    // ---- WiFi WebSocket -----------
    WifiServer  ws(cfg.ws_port);

    // ---- Web UI server (HTTP + WebSocket on :8080) --------
    WebUiServer webui(cfg.webui_port, cfg.webui_dir);
    webui.setCredentials(cfg.webui_user, cfg.webui_pass);
    WebUiServer* webuiPtr = &webui;

    // ---- Shared runtime state ----
    PowerState power;
    std::mutex powerMtx;
    ControlState control;
    std::mutex controlMtx;
    control.invertLeftMotor = cfg.invert_left_motor;
    control.invertRightMotor = cfg.invert_right_motor;
    control.invertTurnMotor = cfg.invert_turn_motor;

    // ---- Seed initial tune so new WS clients get it immediately ----
    {
        std::ostringstream t;
        t << "{\"type\":\"" << RoverStatus::DRIVE_TUNE << "\","
          << "\"ok\":true,\"saved\":true,\"persist\":false,"
          << "\"max_pwm\":" << cfg.teensy_max_pwm << ","
          << "\"min_pwm\":" << cfg.teensy_min_pwm << ","
          << "\"ramp_sec\":" << cfg.teensy_ramp_sec << ","
          << "\"invert_left\":" << (cfg.invert_left_motor ? "true" : "false") << ","
          << "\"invert_right\":" << (cfg.invert_right_motor ? "true" : "false") << ","
          << "\"turn_max_pwm\":" << cfg.teensy_turn_max_pwm << ","
          << "\"invert_turn\":" << (cfg.invert_turn_motor ? "true" : "false") << ","
          << "\"turn_slowdown\":" << cfg.teensy_turn_slowdown << ","
          << "\"turn_ramp_sec\":" << cfg.teensy_turn_ramp_sec
          << "}";
        webui.setLatestTune(t.str());
    }

    // ---- Load modules -----------------------------------------
    auto modules = ModuleRegistry::createAll();
    {
        ModuleContext mctx;
        mctx.broadcast = [&](const std::string& j) { broadcastAll(ws, webuiPtr, j); };
        mctx.teensy = &teensy;
        mctx.gpio   = &gpio;
        for (auto& mod : modules) {
            auto conf = loadModuleConf("/etc/rover/modules/" + std::string(mod->name()) + ".conf");
            if (!mod->onLoad(conf, mctx))
                std::cerr << "[modules] " << mod->name() << " failed to load\n";
        }
    }

    // ---- Wire up Teensy reconnect → re-push fw config + disarm ----
    teensy.onReconnect([&]() {
        if (cfg.teensy_push_fw_config) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            teensy.sendRaw(teensyFwConfigCommand(cfg));
            std::cout << "[main] re-pushed teensy fw config after reconnect\n";
        }
        teensy.sendRaw("{\"cmd\":\"disarm\"}");
        {
            std::lock_guard<std::mutex> ck(controlMtx);
            control.started = false;
            control.estopLatched = false;
        }
    });

    // ---- Wire up sensor data → telemetry broadcast --------
    teensy.onRawLine([&](const std::string& line) {
        broadcastAll(ws, webuiPtr, line);
    });
    teensy.onSensors([&](const TeensySensors& s) {
        bool sleeping = false;
        {
            std::lock_guard<std::mutex> lk(powerMtx);
            sleeping = power.sleeping;
        }
        bool started = false;
        bool estopLatched = false;
        {
            std::lock_guard<std::mutex> ck(controlMtx);
            started = control.started;
            estopLatched = control.estopLatched;
        }
        const bool precheckOk = teensy.isOpen() && !sleeping;
        std::string json = buildTelemetry(s, gpio, started, estopLatched, precheckOk, teensy.isOpen());
        broadcastAll(ws, webuiPtr, json);
        webui.setLatestStatus(json);
    });

    // ---- Command handler shared by WiFi and WebUI ---
    CommandContext cmdCtx{teensy, gpio, ota, ws, webuiPtr, cfg,
                          cam0, cam1, power, powerMtx, control, controlMtx};

    auto cmdHandler = [&](const std::string& json) {
        if (dispatchCommand(json, cmdCtx))
            return;
        // Let modules handle unrecognised commands
        std::string type = jsonStr(json, "type");
        for (auto& mod : modules) {
            if (mod->onCommand(type, json)) return;
        }
        std::cerr << "[main] unknown command type: " << type << "\n";
    };
    ws.onMessage(cmdHandler);
    webui.onMessage(cmdHandler);

    // ---- Start servers ------------
    ws.start();
    webui.start();

    // ---- Telemetry request loop ---------------------------
    int telPeriodMs = (cfg.telemetry_hz > 0) ? (1000 / cfg.telemetry_hz) : 100;
    if (telPeriodMs < 20) telPeriodMs = 20;
    std::cout << "[main] All systems running. Press Ctrl+C to stop.\n";
    std::cout << "[main] Web UI:    http://<ip>:" << cfg.webui_port << "\n";
#if ROVER_WITH_CAMERA
    std::cout << "[main] Cameras:   http://<ip>:" << cfg.cam0_port
              << "  http://<ip>:" << cfg.cam1_port << "\n";
#else
    std::cout << "[main] Cameras:   not built (ROVER_WITH_CAMERA=OFF)\n";
#endif
    std::cout << "[main] WebSocket: ws://<ip>:" << cfg.ws_port << "\n";
    sd_notify(0, "READY=1");  // tell systemd we're up — start watchdog clock

    // Keep systemd watchdog independent from telemetry/serial work.
    std::thread watchdogThread([]() {
        while (gRunning) {
            sd_notify(0, "WATCHDOG=1");
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    });

    while (gRunning) {
        bool sleeping = false;
        {
            std::lock_guard<std::mutex> lk(powerMtx);
            sleeping = power.sleeping;
        }
        if (!sleeping) {
            if (teensy.isOpen()) {
                teensy.requestSensors();
            } else {
                // Teensy offline — still broadcast a status frame so
                // the WebUI knows the link is down.
                bool started, el;
                {
                    std::lock_guard<std::mutex> ck(controlMtx);
                    started = control.started;
                    el = control.estopLatched;
                }
                std::string json = buildTelemetry(
                    TeensySensors{}, gpio, started, el, false, false);
                broadcastAll(ws, webuiPtr, json);
                webui.setLatestStatus(json);
            }
        }
        for (auto& mod : modules) mod->onTick();
        std::this_thread::sleep_for(std::chrono::milliseconds(telPeriodMs));
    }

    if (watchdogThread.joinable()) watchdogThread.join();

    std::cout << "\n[main] Shutting down...\n";
    for (auto& mod : modules) mod->onShutdown();
    teensy.sendStop();
    teensy.sendRaw("{\"cmd\":\"disarm\"}");
    ws.stop();
    webui.stop();
    cam0.stop();
    cam1.stop();
    gpio.shutdown();
    teensy.close();
    return 0;
}
