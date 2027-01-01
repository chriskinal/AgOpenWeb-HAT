// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
// Ported from Firmware_Teensy_AiO-New-Dawn, copyright 2025 by the AOG Group.
//
// The firmware's web API (SimpleWebManager) on top of aow::web::Server. Request and response
// fields keep the firmware's names so its pages work unchanged.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "aow/cpu_health.h"
#include "aow/helper_status.h"
#include "aow/log.h"
#include "aow/settings.h"
#include "aow/status.h"
#include "aow/um98x.h"
#include "aow/ethernet.h"
#include "aow/setup.h"
#include "aow/wifi.h"
#include "server.h"

namespace aow::web {

// What the API needs from the daemon. Called on the web thread; implementations lock as needed.
struct Backend {
    virtual ~Backend() = default;
    virtual Settings settings() = 0;
    // Saves and applies. Returns false with a reason if the settings could not be saved.
    virtual bool applySettings(const Settings& s, std::string& error) = 0;
    virtual Status status() = 0;
    virtual IsobusStatus isobusStatus() { return {}; }
    // The AOW link gateway's last report (aow-linkd), if one came within helper::kStaleMs.
    virtual bool linkGateway(helper::LinkGateway&) { return false; }
    // Its service: whether it is installed and switched on (enabled), and switching it, which
    // starts or stops it at once. Nothing else restarts.
    virtual bool linkGatewayInstalled() { return false; }
    virtual bool linkGatewayEnabled() { return false; }
    virtual bool setLinkGatewayEnabled(bool, std::string& error) { error = "not available"; return false; }
    // Its settings on the ISOBUS page: the name it gives itself (its HELLO and its announcement on
    // the network; empty: the default) and whether tablets on the network may connect (it listens
    // beyond loopback, and announces itself by DNS-SD while it is on). Saving restarts it if it runs.
    // proemion: the gateway also serves Proemion's Byte Command Protocol (TCP 30000), on by default.
    struct LinkGatewaySettings { std::string name; bool network = false; bool proemion = true; };
    virtual LinkGatewaySettings linkGatewaySettings() { return {}; }
    virtual std::string linkGatewayDefaultName() { return ""; }
    virtual bool linkGatewayAnnounced() { return false; }
    virtual bool setLinkGatewaySettings(const LinkGatewaySettings&, std::string& error) { error = "not available"; return false; }
    // The CM4's Wi-Fi on the Network page: a client of known networks or the cab's access point
    // (aow/wifi.h). A switch is queued and carried out after the reply; the state says how it went.
    virtual bool wifiState(wifi::State&) { return false; }
    virtual std::vector<wifi::Seen> wifiSeen() { return {}; }
    virtual bool setWifi(const wifi::Request&, bool /*activate*/, std::string& error) { error = "not available"; return false; }
    virtual bool setWifiFallback(bool, std::string& error) { error = "not available"; return false; }
    virtual bool setHostname(const std::string&, std::string& error) { error = "not available"; return false; }
    // The Ethernet beside it: client or the module network (aow/ethernet.h), queued the same way.
    virtual bool ethernetState(eth::State&) { return false; }
    virtual bool setEthernet(const eth::Request&, std::string& error) { error = "not available"; return false; }
    // AOW HAT: the first-boot setup of a unit from the card image (aow/setup.h, the /setup page).
    struct SetupInfo {
        bool pending = false;   // not set up: the page may apply
        bool needUser = true;   // no login yet; else user is the one the unit has
        std::string user, ssid;  // ssid: the open setup network's, "" if it is not up
        std::string hostname, country, timezone;  // as the unit has them now
        std::vector<wifi::Seen> seen;  // networks in range when the setup network started
        std::string job = "idle", message;  // the request: idle, working, done or failed
    };
    virtual bool setupInfo(SetupInfo&) { return false; }
    virtual bool setupPending() { return false; }  // cheap: asked for every request
    // Checks the request and queues it; false with the reason if it cannot.
    virtual bool applySetup(const setup::Request&, std::string& error) { error = "not available"; return false; }
    virtual std::vector<std::pair<std::string, std::string>> countries() { return {}; }  // code, name
    virtual std::string countryForZone(const std::string&) { return ""; }
    // AOW HAT: the host's CPU temperature, under-voltage and throttling (aow/cpu_health.h).
    virtual CpuHealth cpuHealth() { return {}; }
    virtual void restart() = 0;  // restart the daemon (the firmware rebooted the Teensy)

    // The uploaded CAN brand file (the firmware's LittleFS /can_config.json). "" if none.
    virtual std::string customCanConfig() = 0;
    virtual bool writeCustomCanConfig(const std::string& json, std::string& error) = 0;
    virtual bool deleteCustomCanConfig(std::string& error) = 0;

    // UM98x receiver setup (blocks for seconds; the web thread may).
    virtual bool um98xRead(Um98x::Config& c, std::string& error) = 0;
    virtual bool um98xWrite(const Um98x::Config& c, std::string& error) = 0;

    // System update (the firmware's OTA page). The package is a signed bundle from
    // deploy/package.sh; a separate root service verifies and installs it. An upload is written
    // to updateUploadFile() as it arrives (it can be larger than memory should hold); startUpdate
    // takes that file over.
    virtual std::string updateUploadFile() = 0;
    virtual bool startUpdate(const std::string& uploadedFile, std::string& error) = 0;
    virtual std::string updateStatus() = 0;  // the updater's status JSON; "" if it never ran
    virtual void reboot() = 0;               // restart the whole unit
    // AgOpenWeb on this unit ("26.7.0+cf710ed", or "" if none is found), and the one the
    // installed package carried ("" if it carried none).
    struct AppVersions { std::string installed, packaged; };
    virtual AppVersions agopenwebVersions() { return {}; }
    // The receiver's INS lever arm from the app's vehicle geometry: what is happening ("" if
    // nothing to report).
    virtual std::string insLeverArm() { return ""; }

    struct Interface { std::string name, ip; bool up; int speedMbps; };
    virtual std::vector<Interface> interfaces() = 0;
};

// Ports the pages expect: HTTP 80, telemetry WebSocket 8082, log WebSocket 8083.
constexpr uint16_t kHttpPort = 80;
constexpr uint16_t kTelemetryPort = 8082;
constexpr uint16_t kLogPort = 8083;

void addRoutes(Server& server, Backend& backend, const char* version);

// True if the file has the shape of an update package: a gzip stream, a 64-byte signature and
// the trailer "AOWHAT1\n". The signature itself is checked by the updater, not here.
bool looksLikeUpdatePackage(const std::string& file);
constexpr size_t kMaxUpdatePackage = 256 * 1024 * 1024;  // the HAT software and AgOpenWeb: ~70 MB

// AgOpenWeb's version as its build stamps it in AgOpenWeb.Desktop.dll (the informational
// version, "<version>+<commit>"), found in the file's bytes; "" if there is none.
std::string findAppVersion(const std::string& bytes);

// The firmware's 32-byte little-endian TelemetryPacket, sent on 8082.
std::string telemetryPacket(const Status& s);

// One log entry as the firmware's log WebSocket sends it on 8083.
std::string logEntryJson(const log::Entry& e);
// AOW HAT: the entries already sent, for a viewer that has just connected. The firmware's page
// handles this message ({"type":"history","logs":[...]}) though the firmware never sends it.
std::string logHistoryJson();

}  // namespace aow::web
