// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// First-boot setup of a unit made from the card image (image/). A card flashed without Raspberry
// Pi Imager's settings (balenaEtcher, or Imager's "Use custom") knows no Wi-Fi: the unit starts
// an open access point of its own, AOWHAT-XXXX, at once, and answers every name looked up on it
// with its own address, so a phone or tablet that joins is shown the setup page (/setup) as a
// network sign-in page. The page sets the unit's name, a login, the Wi-Fi country and time
// zone, and how tablets reach it: the cab's access point (now with a password) or the farm's
// Wi-Fi. The setup ends when that network is up.
//
// The image marks the unit as not set up (kPendingFile, made by install.sh --image). At its
// first start the daemon clears the mark if Imager's settings gave the unit a Wi-Fi network
// (cloud-init has then made its profile): such a unit never sees the setup.
//
// This is the part with no Linux in it: what the page may ask for, and the access point's profile.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "aow/wifi.h"

namespace aow::setup {

constexpr const char* kPendingFile = "/etc/aow-hat/setup-pending";
// NetworkManager's dnsmasq for shared connections (the access point) reads this directory when
// it starts: every name answers with the unit's address, which makes phones show the sign-in page.
constexpr const char* kCaptiveDnsFile = "/etc/NetworkManager/dnsmasq-shared.d/aow-hat-setup.conf";
constexpr const char* kSsidPrefix = "AOWHAT-";

// The setup access point's name: AOWHAT- and the last four hex digits of the Wi-Fi's MAC
// address ("dc:a6:32:12:ab:cd" gives "AOWHAT-ABCD"), so two new units in one yard differ.
// "AOWHAT" alone if the address cannot be read.
std::string ssidFor(const std::string& mac);

// The contents of kCaptiveDnsFile for an access point at this address.
std::string captiveDnsConfig(const std::string& address);

// The open setup access point's profile, made new (any old one is deleted first) on the
// access point's own profile name (wifi::kApProfile), at wifi::kApDefaultAddress, 2.4 GHz
// channel 6. The page's choice later modifies the same profile.
wifi::Args openApArgs(const std::string& ssid);

// What the setup page sends.
struct Request {
    std::string hostname;          // the unit's name on the network (NAME.local)
    std::string user, password;    // the login, made from the image's first user; skipped if
                                   // the unit already has one (Imager's settings gave it)
    bool ssh = false;              // the SSH server on, for that login
    std::string country;           // the Wi-Fi country, two capital letters (ISO 3166)
    std::string timezone;          // "Europe/London"
    wifi::Mode mode = wifi::Mode::AccessPoint;  // how tablets reach the unit
    std::string apSsid, apPassword;            // the cab's access point (also the fallback in client mode)
    std::string clientSsid, clientPassword;    // client mode: the farm's network ("" password: open)
};

// "" if the request can be carried out, else why not, for the page. needUser: the unit has no
// login yet, so one must be given.
std::string requestError(const Request& r, bool needUser);

// A login name: "" if it can be used, else why not. Lowercase letter first, then lowercase
// letters, digits, '-' or '_', at most 32. The names the system and its services use are refused.
std::string userError(const std::string& name);
// A time zone name as tzdata spells it ("America/Chicago", "UTC"): "" if it has that shape. The
// daemon also checks that the zone exists.
std::string timezoneError(const std::string& zone);

// The countries the Wi-Fi may be set to, from tzdata's iso3166.tab ("CC<tab>Name" lines),
// sorted by name.
std::vector<std::pair<std::string, std::string>> parseCountries(const std::string& iso3166Tab);
// The country a time zone is in, from tzdata's zone1970.tab ("CC[,CC...]<tab>coords<tab>Zone"):
// the first one listed, "" if the zone is not there.
std::string countryForZone(const std::string& zone1970Tab, const std::string& zone);

}  // namespace aow::setup
