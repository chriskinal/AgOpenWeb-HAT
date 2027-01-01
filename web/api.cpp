// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
// Ported from Firmware_Teensy_AiO-New-Dawn, copyright 2025 by the AOG Group.

#include "api.h"

#define PROGMEM  // the firmware's pages are Arduino flash strings; plain const here

#include <ArduinoJson.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include <unistd.h>

#include "pages/CANConfigUploadPage.h"
#include "pages/CANInfoJSON.h"
#include "pages/Dialog.h"
#include "pages/DragDropCANConfigPage.h"
#include "pages/IsobusPage.h"
#include "pages/SerialPage.h"
#include "pages/SetupPage.h"
#include "pages/TouchFriendlyDeviceSettingsPage.h"
#include "pages/TouchFriendlyEventLoggerPage.h"
#include "pages/TouchFriendlyGPSConfigPage.h"
#include "pages/TouchFriendlyHomePage.h"
#include "pages/TouchFriendlyLogViewerPage.h"
#include "pages/TouchFriendlyNetworkPage.h"
#include "pages/TouchFriendlyOTAPage.h"
#include "pages/TouchFriendlyStyles.h"

namespace aow::web {

namespace {

std::string toString(const JsonDocument& doc) {
    std::string out;
    serializeJson(doc, out);
    return out;
}

Response invalidJson() { return Response::json(R"({"status":"error","message":"Invalid JSON"})", 400); }
Response methodNotAllowed() { return Response::text("Method Not Allowed", 405); }

Response error500(const std::string& message) {
    JsonDocument doc;
    doc["status"] = "error";
    doc["message"] = message;
    return Response::json(toString(doc), 500);
}

Response saveOr500(Backend& b, const Settings& s, const char* okBody) {
    std::string err;
    if (b.applySettings(s, err)) return Response::json(okBody);
    return error500(err);
}

// A page: the firmware's PROGMEM strings, compiled in.
void page(Server& server, const char* path, const char* html) {
    server.route(path, [html](const Request&) { return Response::html(html); });
}

// The ISOBUS state, for /api/status and the ISOBUS page.
void isobusStatusJson(const IsobusStatus& is, JsonObject iso) {
    iso["state"] = isobusStateName(is.state);
    iso["channel"] = is.channel;
    iso["interface"] = std::string(is.interface);  // copied: the document outlives is
    iso["busActive"] = is.busActive;
    if (is.state == IsobusStatus::State::Claimed) iso["address"] = is.address;
    char name[17];
    std::snprintf(name, sizeof name, "%016llX", static_cast<unsigned long long>(is.name));
    iso["name"] = name;
    JsonObject tc = iso["taskController"].to<JsonObject>();
    tc["clients"] = is.clients;
    tc["implement"] = std::string(is.implement);
    tc["sections"] = is.sections;
    tc["width"] = is.widthM;
    tc["sectionControl"] = is.sectionControl;
    std::string setpoint, actual;  // one character a section, section 1 first
    for (uint8_t i = 0; i < is.sections && i < 64; ++i) {
        setpoint += (is.setpoint >> i) & 1 ? '1' : '0';
        actual += (is.actual >> i) & 1 ? '1' : '0';
    }
    tc["setpoint"] = setpoint;
    tc["actual"] = actual;
    JsonObject tecu = iso["tractorEcu"].to<JsonObject>();
    tecu["state"] = isobusTecuName(is.tecu);
    tecu["speed"] = is.speedMmS * 0.0036;  // km/h
    iso["terminal"] = isobusTerminalName(is.terminal);
}

// The AOW link gateway (aow-linkd), for /api/status and the ISOBUS page. Not heard from: not running.
void linkGatewayJson(Backend& b, JsonObject o) {
    helper::LinkGateway g;
    o["installed"] = b.linkGatewayInstalled();
    o["enabled"] = b.linkGatewayEnabled();
    const Backend::LinkGatewaySettings s = b.linkGatewaySettings();
    o["name"] = s.name;
    o["defaultName"] = b.linkGatewayDefaultName();
    o["network"] = s.network;
    o["proemion"] = s.proemion;
    o["announced"] = b.linkGatewayAnnounced();
    o["running"] = b.linkGateway(g);
    if (!o["running"]) return;
    o["port"] = g.port;
    o["allNetworks"] = g.allNetworks;
    o["clientConnected"] = g.clientConnected;
    o["client"] = std::string(g.client);  // copied: the document outlives g
    o["clientAddress"] = std::string(g.clientAddress);
    o["monitors"] = g.monitors;
    o["connections"] = g.connections;
    o["proemionPort"] = g.proemionPort;  // 0: not served (switched off, or its port was taken)
    o["proemionClients"] = g.proemionClients;
    o["framesToClient"] = g.toClient;
    o["framesToBus"] = g.toBus;
    o["txDropped"] = g.txDropped;
    o["rxDropped"] = g.rxDropped;
    JsonArray channels = o["channels"].to<JsonArray>();
    for (uint8_t i = 0; i < g.channelCount; ++i) {
        const helper::LinkGateway::Channel& c = g.channels[i];
        JsonObject ch = channels.add<JsonObject>();
        ch["interface"] = std::string(c.interface);
        ch["bitrate"] = c.bitrate;
        ch["state"] = helper::busStateName(c.state);
        ch["txErrors"] = c.txErrors;
        ch["rxErrors"] = c.rxErrors;
    }
}

Response status(Backend& b, const char* version) {
    const Status st = b.status();
    JsonDocument doc;
    doc["version"] = version;
    doc["uptime"] = st.uptimeMs;  // the firmware sends millis()
    doc["freeMemory"] = 0;
    JsonObject net = doc["network"].to<JsonObject>();
    const auto ifs = b.interfaces();
    const Backend::Interface* first = nullptr;
    for (const auto& i : ifs)
        if (i.up && !i.ip.empty()) { first = &i; break; }
    net["ip"] = first ? first->ip : "";
    net["connected"] = first != nullptr;
    net["linkSpeed"] = first ? first->speedMbps : 0;
    JsonArray all = net["interfaces"].to<JsonArray>();
    for (const auto& i : ifs) {
        JsonObject o = all.add<JsonObject>();
        o["name"] = i.name;
        o["ip"] = i.ip;
        o["up"] = i.up;
    }
    doc["deviceType"] = "Steer";
    doc["moduleId"] = 126;
    doc["esp32Detected"] = false;
    doc["esp32Active"] = false;
    doc["systemHealthy"] = true;
    JsonObject gnss = doc["gnss"].to<JsonObject>();
    gnss["fixQuality"] = st.fixQuality;
    gnss["satellites"] = st.satellites;
    doc["appConnected"] = st.haveAppLink;
    JsonObject imu = doc["imu"].to<JsonObject>();  // AOW HAT: not in the firmware's status
    imu["type"] = st.imuType;
    imu["valid"] = st.imuValid;
    imu["port"] = st.imuPort;
    if (st.imuValid) {
        imu["heading"] = st.imuHeading;
        imu["roll"] = st.imuRoll;
        imu["pitch"] = st.imuPitch;
        imu["yawRate"] = st.imuYawRate;
    }
    JsonObject serial = doc["serial"].to<JsonObject>();  // AOW HAT: the Serial Communications page
    serial["gnssPort"] = st.gnssPort;
    serial["radioBytes"] = st.radioBytes;
    serial["nmeaOutSent"] = st.nmeaOutSent;
    serial["nmeaSource"] = st.nmeaCorrected ? "corrected" : "receiver";
    serial["correctedFixes"] = st.correctedFixes;
    serial["correctedSent"] = st.correctedSent;
    serial["nmeaOutDropped"] = st.nmeaOutDropped;
    JsonArray nmeaLast = serial["nmeaOutLast"].to<JsonArray>();  // Going Out Now
    for (const auto& line : st.nmeaOutLast)
        if (line[0]) nmeaLast.add(std::string(line));
    JsonArray rtcmTypes = serial["rtcmOutTypes"].to<JsonArray>();
    for (int t = 0; t < st.rtcmOutCount; ++t) rtcmTypes.add(st.rtcmOutTypes[t]);
    serial["rtcmOutBytes"] = st.rtcmOutBytes;
    JsonArray ports = serial["ports"].to<JsonArray>();
    for (int i = 0; i < st.serialCount; ++i) {
        const Status::Serial& v = st.serial[i];
        JsonObject o = ports.add<JsonObject>();
        o["name"] = std::string(v.name);  // copied: the document outlives st
        o["place"] = v.place;
        o["kind"] = v.kind;
        o["open"] = v.open;
        o["inUse"] = v.inUse;
        o["nmeaOut"] = v.nmeaOut;
        o["rtcmOut"] = v.rtcmOut;
        o["baud"] = v.baud;
        o["autoBaud"] = v.autoBaud;
        o["bytesIn"] = v.bytesIn;
        if (v.msSinceIn != UINT32_MAX) o["msSinceIn"] = v.msSinceIn;
        JsonArray lines = o["lines"].to<JsonArray>();
        for (int l = 0; l < v.lineCount; ++l) lines.add(std::string(v.lines[l]));
        JsonArray types = o["rtcm"].to<JsonArray>();
        for (int t = 0; t < v.rtcmCount; ++t) types.add(v.rtcm[t]);
    }
    JsonArray canRestarts = doc["canRestarts"].to<JsonArray>();  // AOW HAT: see daemon/can_watch.h
    for (uint32_t n : st.canRestarts) canRestarts.add(n);
    JsonObject loop = doc["loop"].to<JsonObject>();  // AOW HAT: the control loop's timing (aow/loop_timing.h)
    loop["periodUs"] = st.loop.periodUs;
    loop["ticks"] = st.loop.ticks;
    loop["missed"] = st.loop.missed;
    loop["lateOver1ms"] = st.loop.lateOver1ms;
    // Seconds since the last tick missed or over 1 ms late; null when none yet.
    if (st.loop.lastLateTick)
        loop["lateAgoS"] = (st.loop.ticks - st.loop.lastLateTick) * st.loop.periodUs / 1'000'000u;
    else
        loop["lateAgoS"] = nullptr;
    loop["windowS"] = st.loop.windowS;
    loop["lateMaxUs"] = st.loop.lateMaxUs;
    loop["workMaxUs"] = st.loop.workMaxUs;
    loop["inputsMaxUs"] = st.loop.inputsMaxUs;
    loop["lateMaxEverUs"] = st.loop.lateMaxEverUs;
    loop["workMaxEverUs"] = st.loop.workMaxEverUs;
    loop["inputsMaxEverUs"] = st.loop.inputsMaxEverUs;
    loop["policy"] = st.loopSetup.policy;
    loop["priority"] = st.loopSetup.priority;
    loop["rtKernel"] = st.loopSetup.rtKernel;
    loop["memoryLocked"] = st.loopSetup.memoryLocked;
    // AOW HAT: the host's CPU temperature, and the Pi firmware's under-voltage and throttling,
    // each "now" (seen in the last 10 s), episodes since start, seconds since the last one, and
    // the firmware's own record ("Occurred": since boot).
    const CpuHealth cpu = b.cpuHealth();
    JsonObject c = doc["cpu"].to<JsonObject>();
    if (cpu.haveTemp) {
        c["tempC"] = std::round(cpu.tempC * 10) / 10;
        c["tempMaxC"] = std::round(cpu.tempMaxC * 10) / 10;
    } else {
        c["tempC"] = nullptr;
        c["tempMaxC"] = nullptr;
    }
    c["warmC"] = kCpuWarmC;
    c["firmware"] = cpu.haveThrottled;  // false: not a Pi, nothing known about voltage
    c["underVoltage"] = cpu.underVoltage;
    c["underVoltageCount"] = cpu.underVoltageCount;
    if (cpu.underVoltageAgoS >= 0) c["underVoltageAgoS"] = cpu.underVoltageAgoS;
    else c["underVoltageAgoS"] = nullptr;
    c["underVoltageOccurred"] = cpu.underVoltageOccurred;
    c["throttling"] = cpu.throttling;
    c["throttleOccurred"] = cpu.throttleOccurred;
    c["throttleCount"] = cpu.throttleCount;
    if (cpu.throttleAgoS >= 0) c["throttleAgoS"] = cpu.throttleAgoS;
    else c["throttleAgoS"] = nullptr;
    isobusStatusJson(b.isobusStatus(), doc["isobus"].to<JsonObject>());  // AOW HAT: not in the firmware's status
    linkGatewayJson(b, doc["linkGateway"].to<JsonObject>());               // AOW HAT: docs/PLAN_VT.md section 2
    doc["insLeverArm"] = b.insLeverArm();                                  // AOW HAT: PGN 247 to the UM981 (aow/ins_setup.h)
    doc["gnssIns"] = st.gnssIns;
    static const char* const kColors[] = {"off", "red", "amber", "green", "blue"};
    JsonArray leds = doc["leds"].to<JsonArray>();
    for (uint8_t c : st.leds) leds.add(kColors[c < 5 ? c : 0]);
    return Response::json(toString(doc));
}

Response eventLogger(Backend& b, const Request& r) {
    Settings s = b.settings();
    if (r.method == "GET") {
        JsonDocument doc;
        doc["serialEnabled"] = s.log.consoleEnabled;
        doc["serialLevel"] = static_cast<int>(s.log.consoleLevel);
        doc["udpEnabled"] = s.log.udpEnabled;
        doc["udpLevel"] = static_cast<int>(s.log.udpLevel);
        doc["rateLimitDisabled"] = s.log.rateLimitDisabled;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    if (doc["serialEnabled"].is<bool>()) s.log.consoleEnabled = doc["serialEnabled"];
    if (doc["udpEnabled"].is<bool>()) s.log.udpEnabled = doc["udpEnabled"];
    if (doc["rateLimitDisabled"].is<bool>()) s.log.rateLimitDisabled = doc["rateLimitDisabled"];
    if (doc["serialLevel"].is<int>()) {
        const int v = doc["serialLevel"];
        if (v >= 0 && v <= 7) s.log.consoleLevel = static_cast<log::Severity>(v);
    }
    if (doc["udpLevel"].is<int>()) {
        const int v = doc["udpLevel"];
        if (v >= 0 && v <= 7) s.log.udpLevel = static_cast<log::Severity>(v);
    }
    return saveOr500(b, s, R"({"status":"saved"})");
}

void putLogs(JsonDocument& doc, const log::Entry* entries, size_t n) {
    JsonArray logs = doc["logs"].to<JsonArray>();
    for (size_t i = 0; i < n; ++i) {
        const log::Entry& e = entries[i];
        JsonObject o = logs.add<JsonObject>();
        o["timestamp"] = e.timestampMs;
        o["severity"] = static_cast<int>(e.severity);
        o["source"] = static_cast<int>(e.source);
        o["severityName"] = log::severityName(e.severity);
        o["sourceName"] = log::sourceName(e.source);
        o["message"] = e.message;
    }
}

Response logData() {
    static log::Entry entries[log::Logger::kHistory];
    const size_t n = log::global().history(entries, log::Logger::kHistory);
    JsonDocument doc;
    putLogs(doc, entries, n);
    return Response::json(toString(doc));
}

Response deviceSettings(Backend& b, const Request& r) {
    Settings s = b.settings();
    if (r.method == "GET") {
        JsonDocument doc;
        doc["deviceType"] = "Steer";
        doc["moduleId"] = 126;
        doc["udpPassthrough"] = s.gps.passThrough;
        doc["pwmBrakeMode"] = s.steer.pwmBrakeMode;
        doc["softStartDuration"] = s.steer.softStartDurationMs;
        doc["serialRadioBaud"] = s.ports.rate[0] ? s.ports.rate[0] : 115200;  // RS-232 #1's (0: auto)
        doc["buzzerVolume"] = s.misc.buzzerVolume;
        doc["invertWorkSwitch"] = s.misc.invertWorkSwitch;
        doc["ledBrightness"] = s.misc.ledBrightness;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    // Unlike the firmware, a field left out keeps its value rather than reverting to default.
    if (doc["udpPassthrough"].is<bool>()) s.gps.passThrough = doc["udpPassthrough"];
    if (doc["pwmBrakeMode"].is<bool>()) s.steer.pwmBrakeMode = doc["pwmBrakeMode"];
    if (doc["softStartDuration"].is<int>()) {
        const int v = doc["softStartDuration"];
        s.steer.softStartDurationMs = static_cast<uint16_t>(v < 0 ? 0 : v > 1000 ? 1000 : v);
    }
    if (doc["buzzerVolume"].is<int>()) {
        const int v = doc["buzzerVolume"];
        if (v >= 0 && v <= 2) s.misc.buzzerVolume = static_cast<uint8_t>(v);
    }
    if (doc["invertWorkSwitch"].is<bool>()) s.misc.invertWorkSwitch = doc["invertWorkSwitch"];
    if (doc["ledBrightness"].is<int>()) {
        const int v = doc["ledBrightness"];
        s.misc.ledBrightness = static_cast<uint8_t>(v < 5 ? 5 : v > 100 ? 100 : v);
    }
    // The firmware's radio rate, no longer on this page: pins RS-232 #1 (/api/serial).
    if (doc["serialRadioBaud"].is<uint32_t>() && validBaud(doc["serialRadioBaud"].as<uint32_t>()))
        s.ports.rate[0] = doc["serialRadioBaud"];
    return saveOr500(b, s, R"({"status":"saved"})");
}

// AOW HAT: the Serial Communications page: the outputs and the RS-232 rates (what is plugged in
// is found by listening). In the settings file's form; refused whole, with the reason, if it
// does not fit. All of it applies live.
Response serial(Backend& b, const Request& r) {
    using P = Settings::Ports;
    Settings s = b.settings();
    if (r.method == "GET") {
        JsonDocument doc;
        doc["nmeaOut"] = P::outName(s.ports.nmeaOut);
        doc["nmeaOutUsb"] = s.ports.nmeaOutUsb;
        doc["rtcmOut"] = P::outName(s.ports.rtcmOut);
        doc["rtcmOutUsb"] = s.ports.rtcmOutUsb;
        JsonArray rate = doc["rate"].to<JsonArray>();
        for (uint32_t v : s.ports.rate) rate.add(v);
        doc["nmeaSentences"] = s.ports.nmeaSentences;
        doc["nmeaRateHz"] = s.ports.nmeaRateHz;
        doc["nmeaCorrected"] = s.ports.nmeaCorrected;
        doc["keya"] = P::outName(s.ports.keya);
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    for (const char* key : {"nmeaOut", "rtcmOut"}) {
        JsonVariantConst v = doc[key];
        if (!v.is<const char*>()) continue;
        uint8_t& out = !std::strcmp(key, "nmeaOut") ? s.ports.nmeaOut : s.ports.rtcmOut;
        if (!P::parseOut(v.as<const char*>(), out)) out = 0xFF;  // portsError() names it
    }
    if (doc["nmeaOutUsb"].is<const char*>()) std::snprintf(s.ports.nmeaOutUsb, P::kUsbName, "%s", doc["nmeaOutUsb"].as<const char*>());
    if (doc["rtcmOutUsb"].is<const char*>()) std::snprintf(s.ports.rtcmOutUsb, P::kUsbName, "%s", doc["rtcmOutUsb"].as<const char*>());
    JsonArrayConst rate = doc["rate"];
    for (size_t i = 0; i < 2 && i < rate.size(); ++i)
        if (rate[i].is<uint32_t>()) s.ports.rate[i] = rate[i];
    if (doc["nmeaSentences"].is<int>()) s.ports.nmeaSentences = static_cast<uint8_t>(doc["nmeaSentences"].as<int>() & 0x1F);
    if (doc["nmeaRateHz"].is<int>()) {
        const int v = doc["nmeaRateHz"];
        if (v == 0 || v == 1 || v == 2 || v == 5 || v == 10) s.ports.nmeaRateHz = static_cast<uint8_t>(v);
    }
    if (doc["nmeaCorrected"].is<bool>()) s.ports.nmeaCorrected = doc["nmeaCorrected"];
    const std::string err = portsError(s.ports);
    if (!err.empty()) {
        JsonDocument e;
        e["status"] = "error";
        e["message"] = err;
        return Response::json(toString(e), 400);
    }
    return saveOr500(b, s, R"({"status":"saved","restartRequired":false})");
}

// AOW HAT: the ISOBUS page's settings and live state. The settings apply at the next start of
// the daemon, so a save says whether anything changed.
Response isobus(Backend& b, const Request& r) {
    Settings s = b.settings();
    if (r.method == "GET") {
        JsonDocument doc;
        doc["enabled"] = s.isobus.enabled;
        doc["channel"] = s.isobus.channel;
        doc["tractorEcu"] = s.isobus.tractorEcu;
        doc["terminal"] = s.isobus.terminal;
        isobusStatusJson(b.isobusStatus(), doc["status"].to<JsonObject>());
        linkGatewayJson(b, doc["linkGateway"].to<JsonObject>());
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    const Settings::Isobus before = s.isobus;
    if (doc["enabled"].is<bool>()) s.isobus.enabled = doc["enabled"];
    if (doc["tractorEcu"].is<bool>()) s.isobus.tractorEcu = doc["tractorEcu"];
    if (doc["terminal"].is<bool>()) s.isobus.terminal = doc["terminal"];
    if (doc["channel"].is<int>()) {
        const int v = doc["channel"];
        if (v >= 1 && v <= 3) s.isobus.channel = static_cast<uint8_t>(v);
    }
    const bool changed = before.enabled != s.isobus.enabled || before.channel != s.isobus.channel ||
                         before.tractorEcu != s.isobus.tractorEcu || before.terminal != s.isobus.terminal;
    return saveOr500(b, s, changed ? R"({"status":"saved","restartRequired":true})"
                                   : R"({"status":"saved","restartRequired":false})");
}

// The AOW link gateway on the ISOBUS page: its switch, {"enabled": true|false}, acting at once; or
// its settings, {"name": "...", "network": true|false, "proemion": true|false}, saved and taken by a
// restart if it runs (proemion left out: kept as it is).
Response linkGatewaySwitch(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body)) return invalidJson();
    const bool settings = doc["name"].is<const char*>() && doc["network"].is<bool>();
    if (!settings && !doc["enabled"].is<bool>()) return invalidJson();
    if (!b.linkGatewayInstalled())
        return Response::json(R"({"status":"error","message":"The gateway is not installed on this unit"})", 409);
    std::string err;
    if (settings) {
        Backend::LinkGatewaySettings s;
        s.name = doc["name"].as<std::string>();
        s.network = doc["network"].as<bool>();
        if (!doc["proemion"].isNull() && !doc["proemion"].is<bool>()) return invalidJson();
        s.proemion = doc["proemion"].is<bool>() ? doc["proemion"].as<bool>() : b.linkGatewaySettings().proemion;
        if (!b.setLinkGatewaySettings(s, err)) {
            JsonDocument reply;
            reply["status"] = "error";
            reply["message"] = err;
            return Response::json(toString(reply), 400);
        }
        return Response::json(R"({"status":"saved"})");
    }
    if (!b.setLinkGatewayEnabled(doc["enabled"].as<bool>(), err)) return error500(err);
    return Response::json(doc["enabled"].as<bool>() ? R"({"status":"on"})" : R"({"status":"off"})");
}

// AOW HAT: the Network page's Wi-Fi section. GET: the state; POST {"hostname": "name"} (the
// unit's name on the network), {"fallback": bool}, or a switch:
// {"mode": "client", "ssid", "password"} or {"mode": "ap", "ssid", "password", "band": "2.4"|"5",
// "channel", "address": "a.b.c.126", "activate": false to save the access point without
// switching to it}.
Response wifiConfig(Backend& b, const Request& r) {
    wifi::State st;
    const bool have = b.wifiState(st);
    if (r.method == "GET") {
        JsonDocument doc;
        doc["available"] = have && st.available;
        doc["unavailable"] = have ? st.unavailable : std::string("Wi-Fi is not managed on this unit");
        doc["mode"] = wifi::modeName(st.mode);
        doc["fallback"] = st.fallback;
        doc["fallbackActive"] = st.fallbackActive;
        doc["connected"] = st.connected;
        doc["apActive"] = st.apActive;
        doc["ssid"] = st.ssid;
        doc["ip"] = st.ip;
        JsonObject ap = doc["ap"].to<JsonObject>();
        ap["exists"] = st.apExists;
        ap["ssid"] = st.apExists ? st.apSsid : wifi::defaultApSsid(st.hostname);
        ap["band"] = st.apBand5 ? "5" : "2.4";
        ap["channel"] = st.apChannel ? st.apChannel : 6;
        ap["address"] = st.apAddress.empty() ? std::string(wifi::kApDefaultAddress) : st.apAddress;
        JsonArray known = doc["known"].to<JsonArray>();
        for (const auto& k : st.known) known.add(k);
        JsonArray seen = doc["seen"].to<JsonArray>();
        for (const auto& n : b.wifiSeen()) {
            JsonObject o = seen.add<JsonObject>();
            o["ssid"] = n.ssid;
            o["signal"] = n.signal;
            o["security"] = n.security;
        }
        doc["country"] = st.country;
        doc["hostname"] = st.hostname;
        doc["job"] = st.job;
        doc["message"] = st.message;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    std::string err;
    auto refused = [&err]() {
        JsonDocument e;
        e["status"] = "error";
        e["message"] = err;
        return Response::json(toString(e), 400);
    };
    if (doc["hostname"].is<const char*>() && doc["mode"].isNull()) {
        if (!b.setHostname(doc["hostname"].as<std::string>(), err)) return refused();
        return Response::json(R"({"status":"saved"})");
    }
    if (doc["fallback"].is<bool>() && doc["mode"].isNull()) {
        if (!b.setWifiFallback(doc["fallback"].as<bool>(), err)) return error500(err);
        return Response::json(R"({"status":"saved"})");
    }
    const std::string mode = doc["mode"] | "";
    if (mode != "client" && mode != "ap") return invalidJson();
    wifi::Request q;
    q.mode = mode == "ap" ? wifi::Mode::AccessPoint : wifi::Mode::Client;
    q.ssid = doc["ssid"] | "";
    q.password = doc["password"] | "";
    q.band5 = std::string(doc["band"] | "2.4") == "5";
    const int channel = doc["channel"].is<int>() ? doc["channel"].as<int>() : (q.band5 ? 36 : 6);
    q.channel = static_cast<uint8_t>(channel >= 0 && channel <= 255 ? channel : 0);  // 0: refused
    q.address = doc["address"] | (st.apAddress.empty() ? std::string(wifi::kApDefaultAddress) : st.apAddress);
    const bool activate = doc["activate"] | true;
    if (!b.setWifi(q, activate, err)) return refused();
    LOG_NOTICE(Network, "Wi-Fi: %s \"%s\" from the Network page", !activate ? "saving access point" : q.mode == wifi::Mode::AccessPoint ? "switching to access point" : "joining", q.ssid.c_str());
    return Response::json(activate ? R"({"status":"switching"})" : R"({"status":"saving"})");
}

// AOW HAT: the first-boot setup page (aow/setup.h). GET: the unit as it is, the countries, and
// with ?zone=Area/City (the browser's time zone) the country it is in. POST: the page's choices
// {"hostname", "user", "password", "ssh", "country", "timezone", "mode": "ap"|"client",
// "apSsid", "apPassword", "clientSsid", "clientPassword"}, queued; refused once the unit is set up.
std::string queryValue(const std::string& query, const std::string& name) {
    size_t at = 0;
    while (at <= query.size()) {
        size_t end = query.find('&', at);
        if (end == std::string::npos) end = query.size();
        const std::string kv = query.substr(at, end - at);
        if (kv.compare(0, name.size() + 1, name + "=") == 0) {
            std::string v;
            for (size_t i = name.size() + 1; i < kv.size(); ++i) {
                if (kv[i] == '%' && i + 2 < kv.size() && std::isxdigit(static_cast<unsigned char>(kv[i + 1])) &&
                    std::isxdigit(static_cast<unsigned char>(kv[i + 2]))) {
                    v += static_cast<char>(std::stoi(kv.substr(i + 1, 2), nullptr, 16));
                    i += 2;
                } else {
                    v += kv[i] == '+' ? ' ' : kv[i];
                }
            }
            return v;
        }
        at = end + 1;
    }
    return "";
}

Response setupConfig(Backend& b, const Request& r) {
    Backend::SetupInfo st;
    const bool have = b.setupInfo(st);
    if (r.method == "GET") {
        JsonDocument doc;
        doc["pending"] = have && st.pending;
        doc["needUser"] = st.needUser;
        doc["user"] = st.user;
        doc["ssid"] = st.ssid;
        doc["hostname"] = st.hostname;
        doc["country"] = st.country;
        doc["timezone"] = st.timezone;
        doc["address"] = wifi::kApDefaultAddress;
        doc["apSsid"] = wifi::defaultApSsid(st.hostname.empty() ? std::string("agopenweb") : st.hostname);
        const std::string zone = queryValue(r.query, "zone");
        if (!zone.empty() && setup::timezoneError(zone).empty()) doc["zoneCountry"] = b.countryForZone(zone);
        JsonArray countries = doc["countries"].to<JsonArray>();
        for (const auto& c : b.countries()) {
            JsonArray e = countries.add<JsonArray>();
            e.add(c.first);
            e.add(c.second);
        }
        JsonArray seen = doc["seen"].to<JsonArray>();
        for (const auto& n : st.seen) {
            JsonObject o = seen.add<JsonObject>();
            o["ssid"] = n.ssid;
            o["signal"] = n.signal;
            o["security"] = n.security;
        }
        doc["job"] = st.job;
        doc["message"] = st.message;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    setup::Request q;
    q.hostname = doc["hostname"] | "";
    q.user = doc["user"] | "";
    q.password = doc["password"] | "";
    q.ssh = doc["ssh"] | false;
    q.country = doc["country"] | "";
    q.timezone = doc["timezone"] | "";
    q.mode = std::string(doc["mode"] | "ap") == "client" ? wifi::Mode::Client : wifi::Mode::AccessPoint;
    q.apSsid = doc["apSsid"] | "";
    q.apPassword = doc["apPassword"] | "";
    q.clientSsid = doc["clientSsid"] | "";
    q.clientPassword = doc["clientPassword"] | "";
    std::string err;
    if (!b.applySetup(q, err)) {
        JsonDocument e;
        e["status"] = "error";
        e["message"] = err;
        return Response::json(toString(e), 400);
    }
    LOG_NOTICE(Network, "Setup: applying (%s \"%s\")", q.mode == wifi::Mode::Client ? "farm Wi-Fi" : "access point",
               (q.mode == wifi::Mode::Client ? q.clientSsid : q.apSsid).c_str());
    return Response::json(R"({"status":"working"})");
}

// AOW HAT: while the unit is not set up, a phone that joins the setup network looks up some
// name to see whether it is online, and gets the unit's address (the captive DNS file): sent on
// to the setup page, which it shows as the network's sign-in page. The unit's own pages answer
// by its address or name as ever, apart from the home page, which is the setup page until then.
bool setupRedirect(Backend& b, const Request& r, Response& resp) {
    if (!b.setupPending()) return false;
    if (r.path == "/") {
        resp = Response::redirect("/setup");
        return true;
    }
    std::string host = r.header("host");
    host = host.substr(0, host.find(':'));
    if (host.empty() || host.find_first_not_of("0123456789.") == std::string::npos) return false;  // an address
    char name[64] = {};
    gethostname(name, sizeof name - 1);
    if (host == name || host == std::string(name) + ".local") return false;
    resp = Response::redirect(std::string("http://") + wifi::kApDefaultAddress + "/setup");
    return true;
}

// AOW HAT: the Network page's Ethernet section. GET: the state; POST {"mode": "client"} or
// {"mode": "modules", "address": "a.b.c.126", "dhcp": bool}.
Response ethernetConfig(Backend& b, const Request& r) {
    eth::State st;
    const bool have = b.ethernetState(st);
    if (r.method == "GET") {
        JsonDocument doc;
        doc["available"] = have && st.available;
        doc["unavailable"] = have ? st.unavailable : std::string("Ethernet is not managed on this unit");
        doc["mode"] = eth::modeName(st.mode);
        doc["address"] = st.address;
        doc["dhcp"] = st.dhcp;
        doc["dhcpFirst"] = eth::kDhcpFirst;
        doc["dhcpLast"] = eth::kDhcpLast;
        doc["carrier"] = st.carrier;
        doc["connected"] = st.connected;
        doc["ip"] = st.ip;
        doc["speedMbps"] = st.speedMbps;
        doc["job"] = st.job;
        doc["message"] = st.message;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return invalidJson();
    const std::string mode = doc["mode"] | "";
    if (mode != "client" && mode != "modules") return invalidJson();
    eth::Request q;
    q.mode = mode == "modules" ? eth::Mode::Modules : eth::Mode::Client;
    q.address = doc["address"] | (have && st.mode == eth::Mode::Modules ? st.address : std::string(eth::kDefaultAddress));
    q.dhcp = doc["dhcp"] | false;
    std::string err;
    if (!b.setEthernet(q, err)) {
        JsonDocument e;
        e["status"] = "error";
        e["message"] = err;
        return Response::json(toString(e), 400);
    }
    LOG_NOTICE(Network, "Ethernet: %s from the Network page", q.mode == eth::Mode::Modules ? ("module network at " + q.address).c_str() : "client");
    return Response::json(R"({"status":"switching"})");
}

Response canConfig(Backend& b, const Request& r) {
    Settings s = b.settings();
    if (r.method == "GET") {
        JsonDocument doc;
        doc["brand"] = s.can.brand;
        for (int i = 0; i < 3; ++i) {
            const std::string n = "can" + std::to_string(i + 1);
            doc[n + "Speed"] = s.can.bus[i].speed;
            doc[n + "Function"] = s.can.bus[i].function;
            doc[n + "Name"] = s.can.bus[i].name;
        }
        doc["moduleID"] = s.can.moduleId;
        return Response::json(toString(doc));
    }
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument doc;
    if (deserializeJson(doc, r.body) || !doc.is<JsonObject>()) return Response::json(R"({"status":"error","message":"Invalid JSON"})");
    auto take = [&](const std::string& key, uint8_t& v) {
        if (doc[key].is<uint8_t>()) v = doc[key].as<uint8_t>();
    };
    take("brand", s.can.brand);
    for (int i = 0; i < 3; ++i) {
        const std::string n = "can" + std::to_string(i + 1);
        take(n + "Speed", s.can.bus[i].speed);
        take(n + "Function", s.can.bus[i].function);
        take(n + "Name", s.can.bus[i].name);
    }
    take("moduleID", s.can.moduleId);
    for (int i = 0; i < 3; ++i)
        for (int j = i + 1; j < 3; ++j)
            if (s.can.bus[i].name != 0 && s.can.bus[i].name == s.can.bus[j].name)
                return Response::json(R"({"status":"error","message":"Each bus name can only be used once"})");
    std::string err;
    if (!b.applySettings(s, err)) return Response::json(R"({"status":"error","message":"Could not save"})", 500);
    LOG_INFO(Network, "CAN config saved - Brand: %u, CAN1: %u/%u, CAN2: %u/%u, CAN3: %u/%u", s.can.brand,
             s.can.bus[0].speed, s.can.bus[0].function, s.can.bus[1].speed, s.can.bus[1].function,
             s.can.bus[2].speed, s.can.bus[2].function);
    return Response::json(R"({"status":"ok","message":"Configuration saved. Restart required."})");
}

Response canInfo(Backend& b) {
    const std::string custom = b.customCanConfig();
    return Response::json(custom.empty() ? std::string(CAN_INFO_JSON) : custom);
}

Response canUpload(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    if (r.body.empty()) return Response::text("No content received", 400);
    JsonDocument test;
    const DeserializationError e = deserializeJson(test, r.body, DeserializationOption::NestingLimit(20));
    if (e) return Response::text(std::string("Invalid JSON: ") + e.c_str(), 400);
    std::string err;
    if (!b.writeCustomCanConfig(r.body, err)) return Response::text("Failed to write: " + err, 500);
    LOG_INFO(Network, "Custom CAN config uploaded (%zu bytes)", r.body.size());
    return Response::text("Upload successful");
}

// System update. The daemon only takes delivery: steering must be off, and the file must look
// like a package. Verifying the signature and installing is the updater service's job.
Response otaUpload(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    const auto refuse = [&r](Response resp) {
        std::remove(r.bodyFile.c_str());
        return resp;
    };
    if (b.status().autosteerActive) return refuse(Response::text("Steering is engaged. Disengage it, then update.", 409));
    if (!looksLikeUpdatePackage(r.bodyFile)) return refuse(Response::text("This is not an AgOpenWeb HAT update file (.aowpkg).", 400));
    std::string err;
    if (!b.startUpdate(r.bodyFile, err)) return refuse(Response::text(err, 500));
    LOG_NOTICE(System, "Update package received (%s bytes); handed to the updater", r.header("content-length").c_str());
    return Response::text("Package received");
}

Response otaStatus(Backend& b) {
    const std::string s = b.updateStatus();
    return Response::json(s.empty() ? R"({"state":"idle","message":""})" : s);
}

Response otaVersions(Backend& b, const char* version) {
    const Backend::AppVersions app = b.agopenwebVersions();
    JsonDocument doc;
    doc["version"] = version;
    doc["agopenweb"] = app.installed;
    doc["agopenwebPackaged"] = app.packaged;
    return Response::json(doc.as<std::string>());
}

Response otaReboot(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    if (b.status().autosteerActive) return Response::text("Steering is engaged. Disengage it first.", 409);
    b.reboot();
    return Response::json(R"({"status":"rebooting"})");
}

Response canRestore(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    std::string err;
    if (!b.deleteCustomCanConfig(err)) return Response::text("Failed to restore default: " + err, 500);
    LOG_INFO(Network, "Custom CAN config deleted, restored to default");
    return Response::text("Default configuration restored");
}

Response canStatus(Backend& b) {
    const std::string custom = b.customCanConfig();
    JsonDocument doc;
    doc["custom"] = !custom.empty();
    if (custom.empty()) {
        doc["version"] = "2.0";
    } else {
        JsonDocument cfg;
        doc["version"] = !deserializeJson(cfg, custom) && !cfg["version"].isNull() ? cfg["version"].as<std::string>()
                                                                                   : std::string("Unknown");
        doc["size"] = custom.size();
    }
    return Response::json(toString(doc));
}

Response um98xRead(Backend& b) {
    Um98x::Config cfg;
    std::string err;
    JsonDocument doc;
    const bool ok = b.um98xRead(cfg, err);
    doc["success"] = ok;
    if (ok) {
        doc["config"] = cfg.configCommands;
        doc["mode"] = cfg.modeSettings;
        doc["messages"] = cfg.messageSettings;
    } else {
        doc["error"] = err.empty() ? "Failed to read GPS configuration" : err;
    }
    return Response::json(toString(doc), ok ? 200 : 500);
}

Response um98xWrite(Backend& b, const Request& r) {
    if (r.method != "POST") return methodNotAllowed();
    JsonDocument in;
    if (deserializeJson(in, r.body) || !in.is<JsonObject>())
        return Response::json(R"({"success":false,"error":"Invalid JSON"})", 400);
    Um98x::Config cfg;
    cfg.configCommands = in["config"] | "";
    cfg.modeSettings = in["mode"] | "";
    cfg.messageSettings = in["messages"] | "";
    std::string err;
    JsonDocument doc;
    const bool ok = b.um98xWrite(cfg, err);
    doc["success"] = ok;
    if (!ok) doc["error"] = err.empty() ? "Failed to write GPS configuration" : err;
    return Response::json(toString(doc), ok ? 200 : 500);
}

void put(std::string& out, size_t at, const void* v, size_t n) { std::memcpy(&out[at], v, n); }

}  // namespace

bool looksLikeUpdatePackage(const std::string& file) {
    static const char kTrailer[] = "AOWHAT1\n";
    const size_t trailer = sizeof kTrailer - 1, signature = 64;
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto size = static_cast<size_t>(in.tellg());
    if (size < 2 + signature + trailer + 64 || size > kMaxUpdatePackage) return false;
    char head[2], tail[sizeof kTrailer - 1];
    in.seekg(0);
    in.read(head, sizeof head);
    in.seekg(static_cast<std::streamoff>(size - trailer));
    in.read(tail, sizeof tail);
    if (!in || static_cast<uint8_t>(head[0]) != 0x1f || static_cast<uint8_t>(head[1]) != 0x8b) return false;  // gzip
    return std::memcmp(tail, kTrailer, trailer) == 0;
}

std::string findAppVersion(const std::string& bytes) {
    // The first "<digits>.<digits>.<digits>+<7 or more hex digits>", with "-dirty" if it follows.
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto hex = [&digit](char c) { return digit(c) || (c >= 'a' && c <= 'f'); };
    for (size_t start = 0; start < bytes.size(); ++start) {
        if (!digit(bytes[start]) || (start > 0 && (digit(bytes[start - 1]) || bytes[start - 1] == '.'))) continue;
        size_t i = start;
        bool ok = true;
        for (int part = 0; part < 3 && ok; ++part) {
            const size_t from = i;
            while (i < bytes.size() && digit(bytes[i])) ++i;
            ok = i > from && i < bytes.size() && bytes[i] == (part < 2 ? '.' : '+');
            ++i;
        }
        if (!ok) continue;
        const size_t from = i;
        while (i < bytes.size() && hex(bytes[i])) ++i;
        if (i - from < 7) continue;
        if (bytes.compare(i, 6, "-dirty") == 0) i += 6;
        return bytes.substr(start, i - start);
    }
    return "";
}

void addRoutes(Server& server, Backend& b, const char* version) {
    page(server, "/", TOUCH_FRIENDLY_HOME_PAGE);
    server.route("/touch.css", [](const Request&) {
        Response r;
        r.contentType = "text/css";
        r.body = TOUCH_FRIENDLY_CSS;
        return r;
    });
    server.route("/dialog.js", [](const Request&) {  // AOW HAT: alert/confirm that work in a web card
        Response r;
        r.contentType = "text/javascript";
        r.body = AOW_DIALOG_JS;
        return r;
    });
    page(server, "/device", TOUCH_FRIENDLY_DEVICE_SETTINGS_PAGE);
    page(server, "/eventlogger", TOUCH_FRIENDLY_EVENT_LOGGER_PAGE);
    page(server, "/logs", TOUCH_FRIENDLY_LOG_VIEWER_PAGE);
    page(server, "/network", TOUCH_FRIENDLY_NETWORK_PAGE);
    page(server, "/can", DRAG_DROP_CAN_CONFIG_PAGE);
    page(server, "/isobus", ISOBUS_PAGE);
    page(server, "/serial", SERIAL_PAGE);
    server.route("/api/isobus", [&b](const Request& r) { return isobus(b, r); });
    server.route("/api/linkgateway", [&b](const Request& r) { return linkGatewaySwitch(b, r); });
    server.route("/api/serial", [&b](const Request& r) { return serial(b, r); });
    page(server, "/um98x-config", TOUCH_FRIENDLY_GPS_CONFIG_PAGE);
    page(server, "/gps", TOUCH_FRIENDLY_GPS_CONFIG_PAGE);
    server.route("/api/um98x/read", [&b](const Request&) { return um98xRead(b); });
    server.route("/api/um98x/write", [&b](const Request& r) { return um98xWrite(b, r); });
    page(server, "/can/upload", CAN_CONFIG_UPLOAD_PAGE);
    server.route("/api/can/config", [&b](const Request& r) { return canConfig(b, r); });
    server.route("/api/can/info", [&b](const Request&) { return canInfo(b); });
    server.route("/api/can/config/upload", [&b](const Request& r) { return canUpload(b, r); });
    server.route("/api/can/config/restore", [&b](const Request& r) { return canRestore(b, r); });
    server.route("/api/can/config/status", [&b](const Request&) { return canStatus(b); });

    server.route("/api/status", [&b, version](const Request&) { return status(b, version); });
    server.route("/api/restart", [&b](const Request& r) {
        if (r.method != "POST") return methodNotAllowed();
        b.restart();
        return Response::json(R"({"status":"restarting"})");
    });
    page(server, "/ota", TOUCH_FRIENDLY_OTA_PAGE);
    server.uploadRoute("/api/ota/upload", b.updateUploadFile(), kMaxUpdatePackage,
                       [&b](const Request& r) { return otaUpload(b, r); });
    server.route("/api/ota/status", [&b](const Request&) { return otaStatus(b); });
    server.route("/api/ota/versions", [&b, version](const Request&) { return otaVersions(b, version); });
    server.route("/api/ota/reboot", [&b](const Request& r) { return otaReboot(b, r); });
    server.route("/api/eventlogger/config", [&b](const Request& r) { return eventLogger(b, r); });
    server.route("/api/logs/data", [](const Request&) { return logData(); });
    server.route("/api/device/settings", [&b](const Request& r) { return deviceSettings(b, r); });
    server.route("/api/wifi", [&b](const Request& r) { return wifiConfig(b, r); });
    server.route("/api/ethernet", [&b](const Request& r) { return ethernetConfig(b, r); });
    page(server, "/setup", AOW_SETUP_PAGE);
    server.route("/api/setup", [&b](const Request& r) { return setupConfig(b, r); });
    server.intercept = [&b](const Request& r, Response& resp) { return setupRedirect(b, r, resp); };
}

std::string telemetryPacket(const Status& s) {
    std::string p(32, '\0');  // little-endian, packed, as the firmware's struct on the Teensy
    const uint32_t ts = static_cast<uint32_t>(s.uptimeMs);
    const int16_t encoder = 0;  // no encoder on the HAT
    const uint16_t flags = s.autosteerActive ? 1 : 0;
    const uint8_t steer = s.steerSwitch, work = s.workSwitch, workPct = 0;
    put(p, 0, &ts, 4);
    put(p, 4, &s.wasAngle, 4);
    put(p, 8, &s.targetAngle, 4);
    put(p, 12, &encoder, 2);
    put(p, 14, &s.currentAmps, 4);
    put(p, 18, &s.speedKph, 4);
    put(p, 22, &s.heading, 4);
    put(p, 26, &flags, 2);
    put(p, 28, &steer, 1);
    put(p, 29, &work, 1);
    put(p, 30, &workPct, 1);
    return p;
}

std::string logHistoryJson() {
    static log::Entry entries[log::Logger::kHistory];
    const size_t n = log::global().drainedHistory(entries, log::Logger::kHistory);
    JsonDocument doc;
    doc["type"] = "history";
    putLogs(doc, entries, n);
    return toString(doc);
}

std::string logEntryJson(const log::Entry& e) {
    JsonDocument doc;
    doc["timestamp"] = e.timestampMs;
    doc["severity"] = static_cast<int>(e.severity);
    doc["source"] = static_cast<int>(e.source);
    doc["severityName"] = log::severityName(e.severity);
    doc["sourceName"] = log::sourceName(e.source);
    doc["message"] = e.message;
    return toString(doc);
}

}  // namespace aow::web
