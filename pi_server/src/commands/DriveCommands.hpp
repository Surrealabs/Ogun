#pragma once
// ============================================================
//  Drive commands — ignition, E-STOP, E-STOP clear, drive
//  The arming path. Handlers take controlMtx; none takes powerMtx
//  (the sleep gate stays in dispatchCommand()).
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdIgnitionStart(CommandContext& ctx, const std::string& json);
bool cmdEstopClear(CommandContext& ctx, const std::string& json);
bool cmdEstop(CommandContext& ctx, const std::string& json);
bool cmdDrive(CommandContext& ctx, const std::string& json);
