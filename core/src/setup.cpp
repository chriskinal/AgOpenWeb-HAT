// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "aow/setup.h"

#include <algorithm>
#include <cctype>

namespace aow::setup {

namespace {

// Names the system, its packages and this project's services use: a login by one of them would
// take over that account.
const char* const kReserved[] = {
    "root", "daemon", "bin", "sys", "sync", "games", "man", "lp", "mail", "news", "uucp", "proxy",
    "www-data", "backup", "list", "irc", "gnats", "nobody", "nogroup", "messagebus", "avahi",
    "sshd", "polkitd", "dnsmasq", "tss", "_apt", "statd", "agopenweb", "admin", "sudo", "adm",
    "staff", "users", "input", "netdev", "video", "audio", "plugdev", "dialout", "gpio", "i2c",
    "spi", "rpi-first-boot-wizard",
};

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        out.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

std::vector<std::string> tabs(const std::string& line) {
    std::vector<std::string> f(1);
    for (char c : line) {
        if (c == '\t') f.emplace_back();
        else f.back() += c;
    }
    return f;
}

}  // namespace

std::string ssidFor(const std::string& mac) {
    std::string hex;
    for (char c : mac)
        if (std::isxdigit(static_cast<unsigned char>(c))) hex += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (hex.size() != 12) return "AOWHAT";
    return kSsidPrefix + hex.substr(8);
}

std::string captiveDnsConfig(const std::string& address) {
    return "# AOW HAT first-boot setup (aow-hatd): every name answers with the unit, so a phone that\n"
           "# joins the setup access point shows the setup page. Removed when the setup is done.\n"
           "address=/#/" + address + "\n";
}

wifi::Args openApArgs(const std::string& ssid) {
    return {"nmcli", "connection", "add", "type", "wifi", "ifname", wifi::kDevice, "con-name", wifi::kApProfile,
            "connection.autoconnect", "no",
            "connection.autoconnect-priority", std::to_string(wifi::kApPriority),
            "802-11-wireless.ssid", ssid,
            "802-11-wireless.mode", "ap",
            "802-11-wireless.band", "bg",
            "802-11-wireless.channel", "6",
            "ipv4.method", "shared",
            "ipv4.addresses", std::string(wifi::kApDefaultAddress) + "/" + std::to_string(wifi::kApPrefix),
            "ipv6.method", "disabled"};
}

std::string userError(const std::string& name) {
    if (name.empty()) return "Enter a login name";
    if (name.size() > 32) return "The login name is too long (at most 32 characters)";
    if (!(name[0] >= 'a' && name[0] <= 'z')) return "The login name must start with a lowercase letter";
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return "Use only lowercase letters, digits, - and _ in the login name";
    for (const char* r : kReserved)
        if (name == r) return "\"" + name + "\" is used by the system: pick another login name";
    if (name.rfind("systemd-", 0) == 0) return "\"" + name + "\" is used by the system: pick another login name";
    return "";
}

std::string timezoneError(const std::string& zone) {
    if (zone.empty() || zone.size() > 64) return "Pick a time zone";
    if (zone.front() == '/' || zone.find("..") != std::string::npos) return "That is not a time zone";
    for (char c : zone)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '/' || c == '_' || c == '-' || c == '+'))
            return "That is not a time zone";
    return "";
}

std::string requestError(const Request& r, bool needUser) {
    std::string e = wifi::hostnameError(r.hostname);
    if (!e.empty()) return "Unit name: " + e;
    if (needUser) {
        e = userError(r.user);
        if (!e.empty()) return e;
        if (r.password.size() < 8) return "The login password must be at least 8 characters";
        if (r.password.size() > 128) return "The login password is too long (at most 128 characters)";
        for (char c : r.password)
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return "The login password has a character that cannot be used";
    }
    if (r.country.size() != 2 || !std::isupper(static_cast<unsigned char>(r.country[0])) ||
        !std::isupper(static_cast<unsigned char>(r.country[1])))
        return "Pick the country the unit is used in (it sets the Wi-Fi channels allowed)";
    e = timezoneError(r.timezone);
    if (!e.empty()) return e;
    // The cab's access point: always set, as the unit's network or, in client mode, its fallback.
    wifi::Request ap;
    ap.mode = wifi::Mode::AccessPoint;
    ap.ssid = r.apSsid;
    ap.password = r.apPassword;
    e = wifi::requestError(ap, false, r.country);
    if (!e.empty()) return "Access point: " + e;
    if (r.apSsid.rfind(kSsidPrefix, 0) == 0) return "Access point: pick a name of your own, not the setup network's";
    if (r.mode == wifi::Mode::Client) {
        wifi::Request c;
        c.ssid = r.clientSsid;
        c.password = r.clientPassword;
        e = wifi::requestError(c, false, r.country);
        if (!e.empty()) return "Farm Wi-Fi: " + e;
        if (r.clientSsid == r.apSsid) return "The access point needs a name different from the farm's network";
    }
    return "";
}

std::vector<std::pair<std::string, std::string>> parseCountries(const std::string& tab) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& l : lines(tab)) {
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = tabs(l);
        if (f.size() < 2 || f[0].size() != 2) continue;
        out.emplace_back(f[0], f[1]);
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return out;
}

std::string countryForZone(const std::string& tab, const std::string& zone) {
    for (const std::string& l : lines(tab)) {
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = tabs(l);
        if (f.size() >= 3 && f[2] == zone) return f[0].substr(0, 2);
    }
    return "";
}

}  // namespace aow::setup
