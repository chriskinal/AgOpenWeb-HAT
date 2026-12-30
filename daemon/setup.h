// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// The first-boot setup's steps on the unit itself (core/include/aow/setup.h says what the setup
// is): the mark, the login, the Wi-Fi country, the time zone, SSH, the captive DNS file. The
// network part is daemon/wifi.cpp's (WifiControl), which runs these in order on its thread.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "aow/setup.h"

namespace aow::setup {

bool pending();     // the image's mark is there
void clearPending();

// The image's first user (uid 1000): its name, and whether it can log in yet (a password set,
// by Raspberry Pi Imager's settings or by the setup). Pi OS's image has it locked until then.
struct Login { std::string name; bool ready = false; };
Login login();

std::string wlanMac();  // wlan0's MAC address, "" if none
// Lifts the soft block Pi OS puts on the Wi-Fi until a country is set (rfkill), so the setup
// access point can start; the world regulatory domain allows 2.4 GHz channels 1-11.
void unblockWifi();
bool writeCaptiveDns(std::string& error);
void removeCaptiveDns();

// The checks needing the unit: the country is one tzdata knows, the zone exists, the login name
// is not another account's. "" if all pass.
std::string systemError(const Request& r, bool needUser);

std::vector<std::pair<std::string, std::string>> countries();  // code, name; sorted by name
std::string countryForZone(const std::string& zone);           // "" if unknown

// Each step: false with the reason if it failed.
bool setTimezone(const std::string& zone, std::string& error);
bool setCountry(const std::string& country, std::string& error);  // raspi-config's, as Imager's
// The image's first user renamed to user, with this password (Pi OS's userconf, as its own
// first-boot wizard does): the login for SSH and the console.
bool makeLogin(const std::string& user, const std::string& password, std::string& error);
bool enableSsh(std::string& error);

}  // namespace aow::setup
