// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "aow/ethernet.h"

#include "check.h"

using namespace aow;
using namespace aow::eth;

static bool has(const wifi::Args& a, const std::string& key, const std::string& value) {
    for (size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == key && a[i + 1] == value) return true;
    return false;
}

int main() {
    CHECK(sameSubnet("192.168.5.126", "192.168.5.7"));
    CHECK(!sameSubnet("192.168.5.126", "192.168.6.126"));
    CHECK(!sameSubnet("192.168.5.126", "192.168.55.126"));
    CHECK(!sameSubnet("10.0.0.126", "10.0.0"));  // only the first three numbers count
    CHECK(!sameSubnet("192.168.5.126", ""));

    // Client mode is always allowed; its address is not looked at.
    Request client;
    client.address = "";
    CHECK(requestError(client, "192.168.5.126", "192.168.4.214").empty());

    // Modules: a.b.c.126, on a subnet of its own.
    Request m;
    m.mode = Mode::Modules;
    CHECK(m.address == "192.168.6.126" && !m.dhcp);
    CHECK(requestError(m, "192.168.5.126", "192.168.4.214").empty());
    CHECK(requestError(m, "192.168.5.126", "").empty());
    m.address = "192.168.6.7";
    CHECK(requestError(m, "192.168.5.126", "") == "The Ethernet address must end in .126");
    m.address = "127.0.0.126";
    CHECK(!requestError(m, "192.168.5.126", "").empty());
    m.address = "192.168.5.126";
    CHECK(requestError(m, "192.168.5.126", "").rfind("The access point is on 192.168.5.x too", 0) == 0);
    CHECK(requestError(m, "10.0.7.126", "").empty());  // the access point moved
    m.address = "192.168.4.126";
    CHECK(requestError(m, "192.168.5.126", "192.168.4.214").rfind("The Wi-Fi network this unit is on is 192.168.4.x", 0) == 0);

    // The profile: client is DHCP with the link-local fallback, modules mode cleared.
    wifi::Args a = profileArgs(client, "uuid-1");
    CHECK(a[0] == "nmcli" && a[2] == "modify" && a[4] == "uuid-1");
    CHECK(has(a, "ipv4.method", "auto") && has(a, "ipv4.link-local", "fallback") && has(a, "ipv4.addresses", ""));
    CHECK(has(a, "ipv4.never-default", "no") && has(a, "ipv4.shared-dhcp-range", "") && has(a, "ipv4.dhcp-timeout", "infinity"));
    // Modules, no DHCP: the address alone, never the default route.
    Request mod;
    mod.mode = Mode::Modules;
    a = profileArgs(mod, "uuid-1");
    CHECK(has(a, "ipv4.method", "manual") && has(a, "ipv4.addresses", "192.168.6.126/24"));
    CHECK(has(a, "ipv4.gateway", "") && has(a, "ipv4.never-default", "yes") && has(a, "ipv4.link-local", "disabled"));
    CHECK(has(a, "ipv4.shared-dhcp-range", "") && has(a, "ipv4.dhcp-timeout", "0"));
    // Modules with DHCP: NetworkManager's shared mode, handing out .200-.250 only.
    mod.dhcp = true;
    mod.address = "192.168.5.126";
    a = profileArgs(mod, "uuid-1");
    CHECK(has(a, "ipv4.method", "shared") && has(a, "ipv4.addresses", "192.168.5.126/24"));
    CHECK(has(a, "ipv4.shared-dhcp-range", "192.168.5.200,192.168.5.250"));
    // No Ethernet profile yet: one is made, on eth0.
    a = profileArgs(mod, "");
    CHECK(a[2] == "add" && has(a, "ifname", "eth0") && has(a, "con-name", "aow-eth") && has(a, "connection.autoconnect", "yes"));

    return finish("ethernet");
}
