#pragma once
// ============================================================
//  Tuning commands — drive_tune / drive_tune_save
//  Pushes runtime tuning to the Teensy; optionally persists it
//  to /etc/rover/rover.conf.
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdDriveTune(CommandContext& ctx, const std::string& type, const std::string& json);
