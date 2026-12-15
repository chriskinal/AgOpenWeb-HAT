// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "aow/ethernet.h"

namespace aow::eth {

bool sameSubnet(const std::string& a, const std::string& b) {
    const size_t da = a.rfind('.'), db = b.rfind('.');
    if (da == std::string::npos || db == std::string::npos) return false;
    return a.compare(0, da, b, 0, db) == 0 && da == db;
}

std::string requestError(const Request& r, const std::string& apAddress, const std::string& wifiIp) {
    if (r.mode == Mode::Client) return "";
    std::string e = wifi::unitAddressError(r.address, "Ethernet");
    if (!e.empty()) return e;
    const std::string net = r.address.substr(0, r.address.rfind('.'));
    if (sameSubnet(r.address, apAddress))
        return "The access point is on " + net + ".x too: the module network needs a subnet of its own. "
               "Move the access point first (Wi-Fi, Access point, Address), or pick another address here";
    if (!wifiIp.empty() && sameSubnet(r.address, wifiIp))
        return "The Wi-Fi network this unit is on is " + net + ".x too: pick another address for the module network";
    return "";
}

wifi::Args profileArgs(const Request& r, const std::string& uuid) {
    wifi::Args a = uuid.empty() ? wifi::Args{"nmcli", "connection", "add", "type", "ethernet", "ifname", kDevice,
                                             "con-name", kProfile, "connection.autoconnect", "yes"}
                                : wifi::Args{"nmcli", "connection", "modify", "uuid", uuid};
    if (r.mode == Mode::Client) {
        // DHCP, then link-local if no one answers. DHCP never gives up: with a timeout,
        // NetworkManager counts the link as failed when it runs out and takes the link-local
        // address down with it, every 45 s; without, the link-local address stays while DHCP
        // carries on, so a router plugged in later still gives an address. Clear what modules
        // mode set.
        a.insert(a.end(), {"ipv4.method", "auto", "ipv4.addresses", "", "ipv4.gateway", "",
                           "ipv4.never-default", "no", "ipv4.link-local", "fallback", "ipv4.dhcp-timeout", "infinity",
                           "ipv4.shared-dhcp-range", ""});
        return a;
    }
    const std::string net = r.address.substr(0, r.address.rfind('.') + 1);
    // shared: NetworkManager's DHCP (dnsmasq) for the modules; manual: the address alone.
    a.insert(a.end(), {"ipv4.method", r.dhcp ? "shared" : "manual", "ipv4.addresses", r.address + "/24",
                       "ipv4.gateway", "", "ipv4.never-default", "yes", "ipv4.link-local", "disabled", "ipv4.dhcp-timeout", "0",
                       "ipv4.shared-dhcp-range",
                       r.dhcp ? net + std::to_string(kDhcpFirst) + "," + net + std::to_string(kDhcpLast) : ""});
    return a;
}

}  // namespace aow::eth
