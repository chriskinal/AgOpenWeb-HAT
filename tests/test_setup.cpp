// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "aow/setup.h"

#include <algorithm>

#include "check.h"

using namespace aow;
using namespace aow::setup;

static bool has(const wifi::Args& a, const std::string& key, const std::string& value) {
    for (size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == key && a[i + 1] == value) return true;
    return false;
}

int main() {
    // The setup network's name, from the Wi-Fi's MAC address.
    CHECK(ssidFor("dc:a6:32:12:ab:cd") == "AOWHAT-ABCD");
    CHECK(ssidFor("DC:A6:32:12:AB:0F\n") == "AOWHAT-AB0F");
    CHECK(ssidFor("") == "AOWHAT");
    CHECK(ssidFor("garbage") == "AOWHAT");

    // Every name answers with the unit.
    CHECK(captiveDnsConfig("192.168.5.126").find("\naddress=/#/192.168.5.126\n") != std::string::npos);

    // The open access point: no security at all, on the access point's own profile.
    const wifi::Args ap = openApArgs("AOWHAT-ABCD");
    CHECK(has(ap, "con-name", wifi::kApProfile));
    CHECK(has(ap, "802-11-wireless.ssid", "AOWHAT-ABCD"));
    CHECK(has(ap, "802-11-wireless.mode", "ap"));
    CHECK(has(ap, "ipv4.method", "shared"));
    CHECK(has(ap, "ipv4.addresses", "192.168.5.126/24"));
    CHECK(has(ap, "connection.autoconnect", "no"));
    CHECK(std::none_of(ap.begin(), ap.end(), [](const std::string& s) { return s.rfind("wifi-sec", 0) == 0; }));

    // Login names.
    CHECK(userError("farmer").empty());
    CHECK(userError("j_smith-2").empty());
    CHECK(!userError("").empty());
    CHECK(!userError("Farmer").empty());
    CHECK(!userError("2farmer").empty());
    CHECK(!userError("far mer").empty());
    CHECK(!userError(std::string(33, 'a')).empty());
    CHECK(!userError("root").empty());
    CHECK(!userError("agopenweb").empty());  // AgOpenWeb's own service account
    CHECK(!userError("systemd-network").empty());

    // Time zones.
    CHECK(timezoneError("America/Chicago").empty());
    CHECK(timezoneError("UTC").empty());
    CHECK(timezoneError("America/Argentina/Buenos_Aires").empty());
    CHECK(timezoneError("Etc/GMT+5").empty());
    CHECK(!timezoneError("").empty());
    CHECK(!timezoneError("../etc/passwd").empty());
    CHECK(!timezoneError("/etc/localtime").empty());
    CHECK(!timezoneError("Europe/London; reboot").empty());

    // A whole request.
    Request r;
    r.hostname = "agopenweb";
    r.user = "farmer";
    r.password = "harvest-2027";
    r.country = "US";
    r.timezone = "America/Chicago";
    r.mode = wifi::Mode::AccessPoint;
    r.apSsid = "AgOpenWeb-cab";
    r.apPassword = "tractor123";
    CHECK(requestError(r, true).empty());
    Request q = r;
    q.user = q.password = "";
    CHECK(!requestError(q, true).empty());
    CHECK(requestError(q, false).empty());  // the unit has a login (Imager's): none asked for
    q = r;
    q.password = "short";
    CHECK(requestError(q, true) == "The login password must be at least 8 characters");
    q = r;
    q.hostname = "Bad Name";
    CHECK(requestError(q, true).rfind("Unit name: ", 0) == 0);
    q = r;
    q.country = "us";
    CHECK(!requestError(q, true).empty());
    q.country = "";
    CHECK(!requestError(q, true).empty());
    q = r;
    q.apPassword = "";
    CHECK(requestError(q, true) == "Access point: Set a password for the access point (8 to 63 characters)");
    q = r;
    q.apSsid = "AOWHAT-ABCD";
    CHECK(!requestError(q, true).empty());  // not the open setup network's name
    // Client mode: the farm's network, and the access point beside it as the fallback.
    q = r;
    q.mode = wifi::Mode::Client;
    q.clientSsid = "Farm";
    q.clientPassword = "wheat-field";
    CHECK(requestError(q, true).empty());
    q.clientPassword = "";
    CHECK(requestError(q, true).empty());  // an open farm network
    q.clientSsid = "";
    CHECK(requestError(q, true).rfind("Farm Wi-Fi: ", 0) == 0);
    q.clientSsid = "AgOpenWeb-cab";
    CHECK(!requestError(q, true).empty());  // the same name as the access point
    q = r;
    q.mode = wifi::Mode::Client;
    q.clientSsid = "Farm";
    q.apPassword = "";
    CHECK(!requestError(q, true).empty());  // the fallback needs its password too

    // tzdata's tables.
    const std::string iso = "# comment\nGB\tBritain (UK)\nUS\tUnited States\nAU\tAustralia\nbad line\n";
    const auto countries = parseCountries(iso);
    CHECK(countries.size() == 3);
    CHECK(countries[0].first == "AU" && countries[1].first == "GB" && countries[2].first == "US");
    const std::string zones =
        "#codes\tcoordinates\tTZ\tcomments\n"
        "US\t+404251-0740023\tAmerica/New_York\tEastern (most areas)\n"
        "CA,US\t+4339-07923\tAmerica/Toronto\tEastern - ON & QC\n"
        "GB,GG,IM,JE\t+513030-0000731\tEurope/London\n";
    CHECK(countryForZone(zones, "America/New_York") == "US");
    CHECK(countryForZone(zones, "America/Toronto") == "CA");
    CHECK(countryForZone(zones, "Europe/London") == "GB");
    CHECK(countryForZone(zones, "UTC").empty());

    return finish("setup");
}
