#pragma once
// ============================================================
//  OTA commands — Teensy firmware upload + flash
//  Receives base64 chunks; flashes when the last one arrives.
//
//  Each handler returns true ("command consumed"), exactly like
//  the inline branch it replaces in dispatchCommand().
// ============================================================
#include "commands/CommandContext.hpp"
#include <string>

bool cmdOtaBegin(CommandContext& ctx, const std::string& json);
bool cmdOtaChunk(CommandContext& ctx, const std::string& json);
