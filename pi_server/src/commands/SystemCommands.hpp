#pragma once
// ============================================================
//  System commands — update check, audio, reboot
//  Shell out to systemd / aplay / reboot.
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdUpdateCheck(CommandContext& ctx, const std::string& json);
bool cmdAudio(CommandContext& ctx, const std::string& json);
bool cmdReboot(CommandContext& ctx, const std::string& json);
