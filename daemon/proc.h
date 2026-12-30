// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// Running a system program (nmcli, timedatectl, ...) without a shell, for the network thread
// (daemon/wifi.cpp) and the first-boot setup (daemon/setup.cpp): an argument list, so a name or
// password from a page is never parsed.
#pragma once

#include <string>
#include <vector>

namespace aow::proc {

// Runs a program; its output (stdout and stderr) in out, in English whatever the unit's locale
// (it is shown on the pages). Its exit status, or -1 if it could not be run or took longer than
// timeoutS (it is then killed).
int run(const std::vector<std::string>& args, std::string* out = nullptr, int timeoutS = 10);

// A program's message, one line, for a page: the last line, "Error: " and trailing whitespace
// dropped; "no reason given" if there is none.
std::string message(std::string s);

}  // namespace aow::proc
