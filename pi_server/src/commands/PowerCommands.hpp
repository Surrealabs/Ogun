#pragma once
// ============================================================
//  Power commands — cameras on/off, sleep, wake
//  Handlers take powerMtx (and, for sleep, controlMtx inside it).
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdCameras(CommandContext& ctx, const std::string& json);
bool cmdSleep(CommandContext& ctx, const std::string& json);
bool cmdWake(CommandContext& ctx, const std::string& json);
