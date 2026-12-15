// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// The unit's Ethernet on the Network page, beside the Wi-Fi (aow/wifi.h), each set on its own and
// both up at once. Client: an address from the cab's router by DHCP, else a link-local one
// (169.254.x.x), so a laptop on the cable still finds NAME.local. Modules: the unit is a.b.c.126 on
// the tractor's module network, with no gateway (the internet stays on the Wi-Fi), and may hand
// out addresses to modules that ask, from a range kept clear of the fixed ones (.200-.250).
// Its subnet must differ from the Wi-Fi's: with the access point on, NetworkManager routes the
// tablets' traffic to the modules (NAT), while broadcasts stay on their own side.
// NetworkManager does the work, on the Ethernet's own profile; this is the part with no Linux in
// it: what a request may say, and the nmcli commands that carry it out.
#pragma once

#include <cstdint>
#include <string>

#include "aow/wifi.h"

namespace aow::eth {

constexpr const char* kDevice = "eth0";
constexpr const char* kProfile = "aow-eth";  // made only if the unit has no Ethernet profile
constexpr const char* kDefaultAddress = "192.168.6.126";
constexpr int kDhcpFirst = 200, kDhcpLast = 250;  // modules mode: the addresses handed out

enum class Mode : uint8_t { Client, Modules };
inline const char* modeName(Mode m) { return m == Mode::Modules ? "modules" : "client"; }

struct Request {
    Mode mode = Mode::Client;
    std::string address = kDefaultAddress;  // modules: the unit's address, a.b.c.126
    bool dhcp = false;                      // modules: hand out a.b.c.200-250
};

// "" if the request can be carried out, else why not, for the page. apAddress is the access
// point's (its profile's, or the default when it has none); wifiIp is the Wi-Fi client's address
// now, "" if none. The module network may share a subnet with neither.
std::string requestError(const Request& r, const std::string& apAddress, const std::string& wifiIp);

// True if a and b are on the same /24 (the first three numbers match).
bool sameSubnet(const std::string& a, const std::string& b);

// What the Network page shows.
struct State {
    bool available = false;  // NetworkManager and eth0 are there
    std::string unavailable;  // else why not
    Mode mode = Mode::Client;  // as the profile is set
    std::string address = kDefaultAddress;  // modules mode: as set (the default in client mode)
    bool dhcp = false;
    bool carrier = false, connected = false;  // a cable with a link; the profile is up
    std::string ip;  // eth0's address now, "" if none
    int speedMbps = 0;  // the link's speed, 0 if unknown or no cable
    // The last change: "idle", "switching", "done" or "failed", and what happened.
    std::string job = "idle", message;
};

// The profile's settings for the request: changed (uuid given) or made (as kProfile, on eth0).
wifi::Args profileArgs(const Request& r, const std::string& uuid);

}  // namespace aow::eth
