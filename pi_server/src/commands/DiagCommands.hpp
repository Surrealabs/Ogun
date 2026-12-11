#pragma once
// ============================================================
//  Diagnostics commands — status, link_diag, pin_diag, pin_set
//  Read-outs and pin test passthrough to the Teensy.
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdStatus(CommandContext& ctx, const std::string& json);
bool cmdLinkDiag(CommandContext& ctx, const std::string& json);
bool cmdPinDiag(CommandContext& ctx, const std::string& json);
bool cmdPinSet(CommandContext& ctx, const std::string& json);
