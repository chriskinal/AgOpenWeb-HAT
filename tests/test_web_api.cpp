// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "api.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "check.h"
#include "http_client.h"

using namespace aow;
using namespace aow::web;

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

void writeFile(const std::string& path, const std::string& bytes) { std::ofstream(path, std::ios::binary) << bytes; }

bool exists(const std::string& path) { return std::ifstream(path).good(); }

}  // namespace

struct FakeBackend : Backend {
    Settings s;
    Status st;
    int applied = 0, restarts = 0;
    bool failSave = false;
    Settings settings() override { return s; }
    bool applySettings(const Settings& n, std::string& err) override {
        if (failSave) { err = "disk full"; return false; }
        s = n;
        ++applied;
        return true;
    }
    Status status() override { return st; }
    IsobusStatus iso;
    IsobusStatus isobusStatus() override { return iso; }
    bool linkHeard = false;
    helper::LinkGateway link;
    bool linkGateway(helper::LinkGateway& g) override { g = link; return linkHeard; }
    bool linkInstalled = false, linkEnabled = false, linkFail = false;
    int linkSwitches = 0;
    bool linkGatewayInstalled() override { return linkInstalled; }
    bool linkGatewayEnabled() override { return linkEnabled; }
    bool setLinkGatewayEnabled(bool on, std::string& err) override {
        if (linkFail) { err = "systemctl failed"; return false; }
        linkEnabled = on;
        ++linkSwitches;
        return true;
    }
    LinkGatewaySettings linkSettings;
    int linkSettingsSaved = 0;
    LinkGatewaySettings linkGatewaySettings() override { return linkSettings; }
    std::string linkGatewayDefaultName() override { return "AOW HAT agopenweb"; }
    bool linkGatewayAnnounced() override { return linkEnabled && linkSettings.network; }
    bool setLinkGatewaySettings(const LinkGatewaySettings& in, std::string& err) override {
        if (in.name.size() > 63) { err = "The name is too long (at most 63 characters)"; return false; }
        linkSettings = in;
        ++linkSettingsSaved;
        return true;
    }
    bool wifiManaged = false;
    wifi::State wifiSt;
    std::vector<wifi::Seen> wifiNear;
    wifi::Request wifiReq;
    bool wifiActivate = false;
    int wifiSwitches = 0, wifiFallbacks = 0;
    bool wifiState(wifi::State& st) override { st = wifiSt; return wifiManaged; }
    std::vector<wifi::Seen> wifiSeen() override { return wifiNear; }
    bool setWifi(const wifi::Request& q, bool activate, std::string& err) override {
        err = wifi::requestError(q, q.mode == wifi::Mode::AccessPoint && wifiSt.apExists, wifiSt.country);
        if (!err.empty()) return false;
        wifiReq = q;
        wifiActivate = activate;
        ++wifiSwitches;
        return true;
    }
    bool setWifiFallback(bool on, std::string&) override { wifiSt.fallback = on; ++wifiFallbacks; return true; }
    eth::State ethSt;
    eth::Request ethReq;
    int ethChanges = 0;
    bool ethernetState(eth::State& st) override { st = ethSt; return true; }
    bool setEthernet(const eth::Request& q, std::string& err) override {
        err = eth::requestError(q, wifiSt.apAddress.empty() ? wifi::kApDefaultAddress : wifiSt.apAddress, "");
        if (!err.empty()) return false;
        ethReq = q;
        ++ethChanges;
        return true;
    }
    CpuHealth cpu;
    CpuHealth cpuHealth() override { return cpu; }
    bool setHostname(const std::string& name, std::string& err) override {
        err = wifi::hostnameError(name);
        if (!err.empty()) return false;
        wifiSt.hostname = name;
        return true;
    }
    void restart() override { ++restarts; }
    std::string updatePackage, updateJson;
    int reboots = 0;
    AppVersions app;
    std::string uploadFile = "/tmp/aow_test_web_api_upload";
    std::string updateUploadFile() override { return uploadFile; }
    bool startUpdate(const std::string& f, std::string&) override {
        updatePackage = readFile(f);
        std::remove(f.c_str());
        return true;
    }
    AppVersions agopenwebVersions() override { return app; }
    std::string updateStatus() override { return updateJson; }
    void reboot() override { ++reboots; }
    std::string canJson;
    std::string customCanConfig() override { return canJson; }
    bool writeCustomCanConfig(const std::string& j, std::string&) override { canJson = j; return true; }
    bool deleteCustomCanConfig(std::string&) override { canJson.clear(); return true; }
    Um98x::Config um;
    bool um98xRead(Um98x::Config& c, std::string&) override { c = um; return true; }
    bool um98xWrite(const Um98x::Config& c, std::string& e) override {
        if (c.modeSettings.empty()) { e = "no mode"; return false; }
        um = c;
        return true;
    }
    std::vector<Interface> interfaces() override {
        return {{"lo", "127.0.0.1", true, 0}, {"wlan0", "192.168.4.217", true, 0}, {"eth0", "", false, 0}};
    }
};

static std::string body(const std::string& resp) {
    const size_t p = resp.find("\r\n\r\n");
    return p == std::string::npos ? "" : resp.substr(p + 4);
}

static std::string post(Server& s, uint16_t port, const char* path, const std::string& json) {
    return request(s, port, std::string("POST ") + path + " HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: " +
                                std::to_string(json.size()) + "\r\n\r\n" + json);
}

static JsonDocument parse(const std::string& resp) {
    JsonDocument d;
    deserializeJson(d, body(resp));
    return d;
}

int main() {
    FakeBackend b;
    Server s;
    const uint16_t port = s.listenHttp(0);
    addRoutes(s, b, "0.1.0");

    // Pages are served, with the HAT's changes.
    std::string r = request(s, port, "GET / HTTP/1.1\r\n\r\n");
    CHECK(r.rfind("HTTP/1.1 200", 0) == 0 && r.find("AgOpenWeb HAT") != std::string::npos);
    CHECK(r.find("/analogworkswitch") == std::string::npos);
    r = request(s, port, "GET /device HTTP/1.1\r\n\r\n");
    CHECK(r.find("invertWorkSwitch") != std::string::npos && r.find("jdPWMEnabled") == std::string::npos);
    CHECK(request(s, port, "GET /touch.css HTTP/1.1\r\n\r\n").find("Content-Type: text/css") != std::string::npos);
    for (const char* p : {"/eventlogger", "/logs", "/network"})
        CHECK(request(s, port, std::string("GET ") + p + " HTTP/1.1\r\n\r\n").rfind("HTTP/1.1 200", 0) == 0);

    // Status: the first interface that is up, skipping loopback's place in the list is not
    // required, but the pages show one IP; the full list is there too.
    b.st.uptimeMs = 12345;
    b.st.fixQuality = 4;
    JsonDocument d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["version"] == "0.1.0" && d["uptime"] == 12345 && d["moduleId"] == 126);
    CHECK(d["network"]["interfaces"].size() == 3 && d["gnss"]["fixQuality"] == 4);
    CHECK(d["isobus"]["state"] == "disabled" && d["isobus"]["address"].isNull());
    CHECK(d["cpu"]["tempC"].isNull() && d["cpu"]["firmware"] == false && d["cpu"]["underVoltageAgoS"].isNull());
    b.cpu.haveTemp = b.cpu.haveThrottled = true;
    b.cpu.tempC = 61.27f;
    b.cpu.tempMaxC = 64.0f;
    b.cpu.underVoltage = true;
    b.cpu.underVoltageCount = 2;
    b.cpu.underVoltageAgoS = 3;
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["cpu"]["tempC"].as<float>() > 61.29f && d["cpu"]["tempC"].as<float>() < 61.31f && d["cpu"]["tempMaxC"] == 64);
    CHECK(d["cpu"]["firmware"] == true && d["cpu"]["underVoltage"] == true && d["cpu"]["underVoltageCount"] == 2);
    CHECK(d["cpu"]["underVoltageAgoS"] == 3 && d["cpu"]["throttling"] == false && d["cpu"]["throttleAgoS"].isNull());
    CHECK(d["cpu"]["warmC"] == 75 && d["cpu"]["underVoltageOccurred"] == false && d["cpu"]["throttleOccurred"] == false);
    b.iso.state = IsobusStatus::State::Claimed;
    b.iso.channel = 2;
    b.iso.address = 247;
    b.iso.name = 0xA00082000AFE0014ull;
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["isobus"]["state"] == "claimed" && d["isobus"]["address"] == 247 && d["isobus"]["channel"] == 2);
    CHECK(d["isobus"]["name"] == "A00082000AFE0014" && d["isobus"]["busActive"] == false);

    // The AOW link gateway: not running until it reports; then its terminal, counts and channel.
    CHECK(d["linkGateway"]["running"] == false && d["linkGateway"]["client"].isNull());
    CHECK(d["linkGateway"]["installed"] == false && d["linkGateway"]["enabled"] == false);

    // Its switch: refused when it is not installed, bad input refused, on and off, a failure said.
    std::string r0 = post(s, port, "/api/linkgateway", R"({"enabled":true})");
    CHECK(r0.find(" 409 ") != std::string::npos && b.linkSwitches == 0);
    b.linkInstalled = true;
    r0 = post(s, port, "/api/linkgateway", R"({"enabled":"yes"})");
    CHECK(r0.find(" 400 ") != std::string::npos && b.linkSwitches == 0);
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"enabled":true})"))["status"] == "on" && b.linkEnabled);
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["linkGateway"]["installed"] == true && d["linkGateway"]["enabled"] == true);
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"enabled":false})"))["status"] == "off" && !b.linkEnabled);
    b.linkFail = true;
    r0 = post(s, port, "/api/linkgateway", R"({"enabled":true})");
    CHECK(r0.find(" 500 ") != std::string::npos && parse(r0)["message"] == "systemctl failed" && !b.linkEnabled);
    b.linkFail = false;
    CHECK(request(s, port, "GET /api/linkgateway HTTP/1.1\r\n\r\n").find(" 405 ") != std::string::npos);
    CHECK(b.applied == 0);  // the switch saves no settings

    // Its settings: the name and the network, together; refused with the reason; shown with
    // the default name and whether it is announced.
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["linkGateway"]["name"] == "" && d["linkGateway"]["defaultName"] == "AOW HAT agopenweb");
    CHECK(d["linkGateway"]["network"] == false && d["linkGateway"]["announced"] == false);
    CHECK(d["linkGateway"]["proemion"] == true);  // the Proemion port: on by default
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab","network":true})"))["status"] == "saved");
    CHECK(b.linkSettingsSaved == 1 && b.linkSettings.name == "Sprayer cab" && b.linkSettings.network && b.linkSwitches == 2);
    CHECK(b.linkSettings.proemion);  // left out: kept
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab","network":true,"proemion":false})"))["status"] == "saved");
    CHECK(b.linkSettingsSaved == 2 && !b.linkSettings.proemion);
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab","network":true})"))["status"] == "saved");
    CHECK(b.linkSettingsSaved == 3 && !b.linkSettings.proemion);  // still off
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["linkGateway"]["proemion"] == false);
    r0 = post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab","network":true,"proemion":"yes"})");
    CHECK(r0.find(" 400 ") != std::string::npos && b.linkSettingsSaved == 3);
    CHECK(parse(post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab","network":true,"proemion":true})"))["status"] == "saved");
    CHECK(b.linkSettingsSaved == 4 && b.linkSettings.proemion);
    r0 = post(s, port, "/api/linkgateway", R"({"name":"Sprayer cab"})");  // half of it
    CHECK(r0.find(" 400 ") != std::string::npos && b.linkSettingsSaved == 4);
    r0 = post(s, port, "/api/linkgateway", R"({"name":")" + std::string(64, 'x') + R"(","network":true})");
    CHECK(r0.find(" 400 ") != std::string::npos && parse(r0)["message"] == "The name is too long (at most 63 characters)");
    b.linkEnabled = true;
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["linkGateway"]["name"] == "Sprayer cab" && d["linkGateway"]["network"] == true && d["linkGateway"]["announced"] == true);
    b.linkEnabled = false;
    CHECK(b.applied == 0);  // nor do they
    b.linkHeard = true;
    b.link.clientConnected = true;
    b.link.port = 2323;
    b.link.toClient = 24439;
    b.link.proemionPort = 30000;
    b.link.proemionClients = 1;
    std::snprintf(b.link.client, sizeof b.link.client, "AgOpenWeb");
    std::snprintf(b.link.clientAddress, sizeof b.link.clientAddress, "127.0.0.1");
    b.link.channelCount = 1;
    std::snprintf(b.link.channels[0].interface, sizeof b.link.channels[0].interface, "hatcan2");
    b.link.channels[0].bitrate = 250000;
    b.link.channels[0].state = 2;
    d = parse(request(s, port, "GET /api/status HTTP/1.1\r\n\r\n"));
    CHECK(d["linkGateway"]["running"] == true && d["linkGateway"]["clientConnected"] == true);
    CHECK(d["linkGateway"]["client"] == "AgOpenWeb" && d["linkGateway"]["clientAddress"] == "127.0.0.1");
    CHECK(d["linkGateway"]["port"] == 2323 && d["linkGateway"]["allNetworks"] == false && d["linkGateway"]["framesToClient"] == 24439);
    CHECK(d["linkGateway"]["proemionPort"] == 30000 && d["linkGateway"]["proemionClients"] == 1);
    CHECK(d["linkGateway"]["channels"].size() == 1 && d["linkGateway"]["channels"][0]["interface"] == "hatcan2");
    CHECK(d["linkGateway"]["channels"][0]["state"] == "error passive" && d["linkGateway"]["channels"][0]["bitrate"] == 250000);

    // The ISOBUS page: settings and the same state; a save says whether a restart is needed.
    b.iso.sections = 3;
    std::snprintf(b.iso.implement, sizeof b.iso.implement, "Sprayer 24 m");
    std::snprintf(b.iso.interface, sizeof b.iso.interface, "hatcan2");
    b.iso.setpoint = 0b101;
    b.iso.actual = 0b001;
    b.iso.tecu = IsobusStatus::Tecu::Active;
    b.iso.speedMmS = 2000;
    d = parse(request(s, port, "GET /api/isobus HTTP/1.1\r\n\r\n"));
    CHECK(d["enabled"] == false && d["channel"] == 2 && d["tractorEcu"] == true && d["terminal"] == true);
    CHECK(d["status"]["terminal"] == "off");
    CHECK(d["linkGateway"]["running"] == true && d["linkGateway"]["client"] == "AgOpenWeb");
    CHECK(d["status"]["state"] == "claimed" && d["status"]["taskController"]["setpoint"] == "101");
    CHECK(d["status"]["taskController"]["actual"] == "100" && d["status"]["tractorEcu"]["state"] == "active");
    // Strings are copied into the reply: the status they come from is a temporary.
    CHECK(d["status"]["taskController"]["implement"] == "Sprayer 24 m" && d["status"]["interface"] == "hatcan2");
    CHECK(d["status"]["tractorEcu"]["speed"].as<double>() > 7.19 && d["status"]["tractorEcu"]["speed"].as<double>() < 7.21);
    {
        const int applied = b.applied;
        r = post(s, port, "/api/isobus", R"({"enabled":true,"channel":3})");
        CHECK(parse(r)["restartRequired"] == true && b.applied == applied + 1);
        CHECK(b.s.isobus.enabled && b.s.isobus.channel == 3 && b.s.isobus.tractorEcu);
        r = post(s, port, "/api/isobus", R"({"enabled":true,"channel":9,"tractorEcu":"yes"})");  // bad values: ignored
        CHECK(parse(r)["restartRequired"] == false && b.s.isobus.channel == 3 && b.s.isobus.tractorEcu);
        r = post(s, port, "/api/isobus", R"({"terminal":false})");
        CHECK(parse(r)["restartRequired"] == true && !b.s.isobus.terminal);
        b.s.isobus.terminal = true;
        CHECK(request(s, port, "GET /isobus HTTP/1.1\r\n\r\n").find("/api/isobus") != std::string::npos);
        b.applied = applied;
    }

    // Device settings: GET shows the firmware field names.
    d = parse(request(s, port, "GET /api/device/settings HTTP/1.1\r\n\r\n"));
    CHECK(d["softStartDuration"] == 500 && d["serialRadioBaud"] == 115200 && d["buzzerVolume"] == 1);
    CHECK(d["ledBrightness"] == 25 && d["invertWorkSwitch"] == false);

    // POST: only the fields sent change; bad values are clamped or ignored.
    r = post(s, port, "/api/device/settings",
             R"({"softStartDuration":2500,"serialRadioBaud":12345,"buzzerVolume":2,"invertWorkSwitch":true,"ledBrightness":0})");
    CHECK(parse(r)["status"] == "saved" && b.applied == 1);
    CHECK(b.s.steer.softStartDurationMs == 1000 && b.s.ports.rate[0] == 0);
    CHECK(b.s.misc.buzzerVolume == 2 && b.s.misc.invertWorkSwitch && b.s.misc.ledBrightness == 5);
    CHECK(!b.s.gps.passThrough);
    post(s, port, "/api/device/settings", R"({"serialRadioBaud":38400})");
    CHECK(b.s.ports.rate[0] == 38400 && b.s.misc.buzzerVolume == 2);

    // Serial ports (/api/serial): the outputs and rates, live (never a restart); a bad value is
    // refused with a reason and nothing saved. The firmware's radio rate pins RS-232 #1.
    using P = Settings::Ports;
    d = parse(request(s, port, "GET /api/serial HTTP/1.1\r\n\r\n"));
    CHECK(d["nmeaOut"] == "none" && d["rtcmOut"] == "none" && d["rate"][0] == 38400 && d["rate"][1] == 0);
    CHECK(d["nmeaCorrected"] == true);
    CHECK(parse(request(s, port, "GET /api/device/settings HTTP/1.1\r\n\r\n"))["serialRadioBaud"] == 38400);
    r = post(s, port, "/api/serial", R"({"nmeaOut":"port2","rtcmOut":"port2","rate":[0,9600],"nmeaRateHz":5})");
    CHECK(parse(r)["restartRequired"] == false && b.s.ports.nmeaOut == P::kPort2 && b.s.ports.rtcmOut == P::kPort2);
    CHECK(b.s.ports.rate[0] == 0 && b.s.ports.rate[1] == 9600 && b.s.ports.nmeaRateHz == 5);
    CHECK(b.s.ports.nmeaCorrected);
    r = post(s, port, "/api/serial", R"({"nmeaCorrected":false})");
    CHECK(parse(r)["status"] == "saved" && !b.s.ports.nmeaCorrected && b.s.ports.nmeaOut == P::kPort2);
    const int beforeBad = b.applied;
    r = post(s, port, "/api/serial", R"({"nmeaOut":"usb"})");  // no device named
    CHECK(r.rfind("HTTP/1.1 400", 0) == 0 && !parse(r)["message"].as<std::string>().empty());
    CHECK(b.applied == beforeBad && b.s.ports.nmeaOut == P::kPort2);
    CHECK(post(s, port, "/api/serial", R"({"rtcmOut":"somewhere"})").rfind("HTTP/1.1 400", 0) == 0);
    CHECK(post(s, port, "/api/serial", R"({"rate":[14400,0]})").rfind("HTTP/1.1 400", 0) == 0);
    r = post(s, port, "/api/serial", R"({"nmeaOut":"usb","nmeaOutUsb":"usb-FTDI_FT232R_USB_UART_A1-if00-port0"})");
    CHECK(parse(r)["status"] == "saved" && b.s.ports.nmeaOut == P::kUsb && !std::strcmp(b.s.ports.nmeaOutUsb, "usb-FTDI_FT232R_USB_UART_A1-if00-port0"));
    post(s, port, "/api/device/settings", R"({"serialRadioBaud":57600})");
    CHECK(b.s.ports.rate[0] == 57600);
    r = post(s, port, "/api/serial", R"({"nmeaOut":"none","rtcmOut":"none","rate":[38400,0]})");
    CHECK(parse(r)["status"] == "saved");
    CHECK(request(s, port, "GET /serial HTTP/1.1\r\n\r\n").find("/api/serial") != std::string::npos);

    // Broken JSON and a failed save are reported, not applied.
    CHECK(post(s, port, "/api/device/settings", "{nope").rfind("HTTP/1.1 400", 0) == 0);
    b.failSave = true;
    r = post(s, port, "/api/device/settings", R"({"buzzerVolume":0})");
    CHECK(r.rfind("HTTP/1.1 500", 0) == 0 && parse(r)["message"] == "disk full" && b.s.misc.buzzerVolume == 2);
    b.failSave = false;

    // Event logger: numeric levels, as the page sends them.
    d = parse(request(s, port, "GET /api/eventlogger/config HTTP/1.1\r\n\r\n"));
    CHECK(d["serialLevel"] == 6 && d["udpLevel"] == 4 && d["serialEnabled"] == true);
    post(s, port, "/api/eventlogger/config", R"({"serialLevel":7,"udpEnabled":true,"udpLevel":9})");
    CHECK(b.s.log.consoleLevel == log::Severity::Debug && b.s.log.udpEnabled);
    CHECK(b.s.log.udpLevel == log::Severity::Warning);  // 9 is out of range: unchanged

    // Restart only on POST.
    CHECK(request(s, port, "GET /api/restart HTTP/1.1\r\n\r\n").rfind("HTTP/1.1 405", 0) == 0 && b.restarts == 0);
    CHECK(parse(post(s, port, "/api/restart", ""))["status"] == "restarting" && b.restarts == 1);

    // CAN: the pages, settings in the firmware's field names, duplicate bus names refused.
    CHECK(request(s, port, "GET /can HTTP/1.1\r\n\r\n").find("/api/can/info") != std::string::npos);
    CHECK(request(s, port, "GET /can/upload HTTP/1.1\r\n\r\n").find("/api/can/config/upload") != std::string::npos);
    d = parse(request(s, port, "GET /api/can/config HTTP/1.1\r\n\r\n"));
    CHECK(d["brand"] == 0 && d["moduleID"] == 0x1C && d["can3Function"] == 0);
    d = parse(post(s, port, "/api/can/config", R"({"brand":9,"can3Function":1,"can3Name":1,"can1Function":2,"can1Speed":1})"));
    CHECK(d["status"] == "ok" && b.s.can.brand == 9 && b.s.can.bus[2].function == 1 && b.s.can.bus[0].speed == 1);
    d = parse(post(s, port, "/api/can/config", R"({"can1Name":1})"));  // CAN3 already has name 1
    CHECK(d["status"] == "error" && b.s.can.bus[0].name == 0);

    // Brand file: the built-in list until one is uploaded; bad JSON refused; restore removes it.
    d = parse(request(s, port, "GET /api/can/info HTTP/1.1\r\n\r\n"));
    CHECK(d["brands"].size() >= 2);
    d = parse(request(s, port, "GET /api/can/config/status HTTP/1.1\r\n\r\n"));
    CHECK(d["custom"] == false);
    CHECK(post(s, port, "/api/can/config/upload", "{\"brands\": [").rfind("HTTP/1.1 400", 0) == 0 && b.canJson.empty());
    CHECK(body(post(s, port, "/api/can/config/upload", R"({"version":"2.1","brands":[{"id":9}]})")) == "Upload successful");
    d = parse(request(s, port, "GET /api/can/config/status HTTP/1.1\r\n\r\n"));
    CHECK(d["custom"] == true && d["version"] == "2.1" && d["size"] > 10);
    d = parse(request(s, port, "GET /api/can/info HTTP/1.1\r\n\r\n"));
    CHECK(d["version"] == "2.1");
    CHECK(body(post(s, port, "/api/can/config/restore", "")) == "Default configuration restored" && b.canJson.empty());

    // GPS (UM98x) page and API.
    CHECK(request(s, port, "GET /um98x-config HTTP/1.1\r\n\r\n").find("/api/um98x/read") != std::string::npos);
    CHECK(request(s, port, "GET /gps HTTP/1.1\r\n\r\n").rfind("HTTP/1.1 200", 0) == 0);
    d = parse(post(s, port, "/api/um98x/write", R"({"config":"CONFIG COM1 460800","mode":"MODE ROVER","messages":"GPGGA COM1 0.1"})"));
    CHECK(d["success"] == true && b.um.modeSettings == "MODE ROVER");
    d = parse(request(s, port, "GET /api/um98x/read HTTP/1.1\r\n\r\n"));
    CHECK(d["success"] == true && d["config"] == "CONFIG COM1 460800" && d["messages"] == "GPGGA COM1 0.1");
    d = parse(post(s, port, "/api/um98x/write", R"({"config":"x"})"));
    CHECK(d["success"] == false && d["error"] == "no mode");

    // Telemetry packet: 32 bytes, the firmware's offsets.
    Status st;
    st.uptimeMs = 0x01020304;
    st.wasAngle = 1.5f;
    st.targetAngle = -2.25f;
    st.currentAmps = 3.0f;
    st.speedKph = 8.0f;
    st.heading = 271.0f;
    st.autosteerActive = true;
    st.workSwitch = true;
    const std::string p = telemetryPacket(st);
    float f;
    uint32_t ts;
    CHECK(p.size() == 32);
    std::memcpy(&ts, &p[0], 4);
    CHECK(ts == 0x01020304);
    std::memcpy(&f, &p[4], 4);  CHECK(f == 1.5f);
    std::memcpy(&f, &p[8], 4);  CHECK(f == -2.25f);
    std::memcpy(&f, &p[14], 4); CHECK(f == 3.0f);
    std::memcpy(&f, &p[18], 4); CHECK(f == 8.0f);
    std::memcpy(&f, &p[22], 4); CHECK(f == 271.0f);
    CHECK(p[26] == 1 && p[27] == 0 && p[28] == 0 && p[29] == 1);

    // Log entries: the firmware's JSON, with quotes escaped.
    log::Entry e;
    e.timestampMs = 42;
    e.severity = log::Severity::Warning;
    e.source = log::Source::Can;
    std::strcpy(e.message, "valve \"not\" ready");
    JsonDocument le;
    CHECK(!deserializeJson(le, logEntryJson(e)));
    CHECK(le["timestamp"] == 42 && le["severity"] == 4 && le["source"] == 6);
    CHECK(le["severityName"] == "WARN" && le["sourceName"] == "CAN" && le["message"] == "valve \"not\" ready");

    // System update: only a package-shaped file, only with steering off; status passes through.
    std::string pkg = std::string("\x1f\x8b", 2) + std::string(200, 'x') + std::string(64, 's') + "AOWHAT1\n";
    const std::string probe = "/tmp/aow_test_web_api_pkg";
    writeFile(probe, pkg);
    CHECK(looksLikeUpdatePackage(probe));
    writeFile(probe, pkg.substr(1));
    CHECK(!looksLikeUpdatePackage(probe));
    writeFile(probe, ":10000000");
    CHECK(!looksLikeUpdatePackage(probe) && !looksLikeUpdatePackage("/nonexistent/x.aowpkg"));
    std::remove(probe.c_str());
    CHECK(request(s, port, "GET /ota HTTP/1.1\r\n\r\n").find(".aowpkg") != std::string::npos);
    CHECK(request(s, port, "GET /api/ota/upload HTTP/1.1\r\n\r\n").rfind("HTTP/1.1 405", 0) == 0);
    CHECK(post(s, port, "/api/ota/upload", "not a package").rfind("HTTP/1.1 400", 0) == 0 && b.updatePackage.empty());
    CHECK(!exists(b.uploadFile));  // a refused upload is not left behind
    b.st.autosteerActive = true;
    CHECK(post(s, port, "/api/ota/upload", pkg).rfind("HTTP/1.1 409", 0) == 0 && b.updatePackage.empty());
    CHECK(!exists(b.uploadFile));
    CHECK(post(s, port, "/api/ota/reboot", "").rfind("HTTP/1.1 409", 0) == 0 && b.reboots == 0);
    b.st.autosteerActive = false;
    CHECK(post(s, port, "/api/ota/upload", pkg).rfind("HTTP/1.1 200", 0) == 0 && b.updatePackage == pkg);
    CHECK(parse(request(s, port, "GET /api/ota/status HTTP/1.1\r\n\r\n"))["state"] == "idle");
    b.updateJson = R"({"state":"done","version":"9.9.9"})";
    CHECK(parse(request(s, port, "GET /api/ota/status HTTP/1.1\r\n\r\n"))["version"] == "9.9.9");
    CHECK(parse(post(s, port, "/api/ota/reboot", ""))["status"] == "rebooting" && b.reboots == 1);
    b.app = {"26.7.0+cf710ed", "26.7.0+abc1234"};
    d = parse(request(s, port, "GET /api/ota/versions HTTP/1.1\r\n\r\n"));
    CHECK(d["version"] == "0.1.0" && d["agopenweb"] == "26.7.0+cf710ed" && d["agopenwebPackaged"] == "26.7.0+abc1234");

    // AgOpenWeb's version, found in its DLL's bytes.
    using namespace std::string_literals;
    CHECK(findAppVersion("\0\x01 26.7.0.0\0\x15"s + "26.7.0+cf710ed\0"s + "1.2.3+aaaaaaa") == "26.7.0+cf710ed");
    CHECK(findAppVersion("x26.7.0+cf710ed2880a60da-dirty\0"s) == "26.7.0+cf710ed2880a60da-dirty");
    CHECK(findAppVersion("1.2.3.4+abcdef0 9.8+abcdef01") == "");  // four parts; two parts
    CHECK(findAppVersion("26.7.0+cf71\0 26.7.0"s) == "" && findAppVersion("") == "");

    // Wi-Fi: not managed (a desktop build) says so; then the state, a switch each way, refusals.
    r = request(s, port, "GET /network HTTP/1.1\r\n\r\n");
    CHECK(r.find("/api/wifi") != std::string::npos && r.find("Access point (in-cab)") != std::string::npos);
    d = parse(request(s, port, "GET /api/wifi HTTP/1.1\r\n\r\n"));
    CHECK(d["available"] == false && d["unavailable"] == "Wi-Fi is not managed on this unit");
    b.wifiManaged = true;
    b.wifiSt.available = true;
    b.wifiSt.connected = true;
    b.wifiSt.ssid = "Dry-Kreek";
    b.wifiSt.ip = "192.168.4.217";
    b.wifiSt.known = {"Dry-Kreek"};
    b.wifiSt.hostname = "agopenweb";
    b.wifiSt.country = "US";
    b.wifiNear = {{"Dry-Kreek", "WPA2", 71}};
    d = parse(request(s, port, "GET /api/wifi HTTP/1.1\r\n\r\n"));
    CHECK(d["available"] == true && d["mode"] == "client" && d["ssid"] == "Dry-Kreek" && d["ip"] == "192.168.4.217");
    CHECK(d["ap"]["exists"] == false && d["ap"]["ssid"] == "AgOpenWeb-agopenweb" && d["ap"]["address"] == "192.168.5.126");
    CHECK(d["ap"]["band"] == "2.4" && d["ap"]["channel"] == 6 && d["job"] == "idle");
    CHECK(d["known"][0] == "Dry-Kreek" && d["seen"][0]["signal"] == 71 && d["seen"][0]["security"] == "WPA2");
    r0 = post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab"})");
    CHECK(r0.find(" 400 ") != std::string::npos && parse(r0)["message"] == "Set a password for the access point (8 to 63 characters)");
    r0 = post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","password":"tractor123","channel":300})");
    CHECK(r0.find(" 400 ") != std::string::npos && b.wifiSwitches == 0);
    r0 = post(s, port, "/api/wifi", R"({"mode":"mesh","ssid":"x"})");
    CHECK(r0.find(" 400 ") != std::string::npos && b.wifiSwitches == 0);
    CHECK(parse(post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","password":"tractor123","band":"5","channel":40})"))["status"] == "switching");
    CHECK(b.wifiReq.mode == wifi::Mode::AccessPoint && b.wifiReq.band5 && b.wifiReq.channel == 40 && b.wifiActivate);
    CHECK(parse(post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","password":"tractor123","activate":false})"))["status"] == "saving");
    CHECK(!b.wifiActivate && !b.wifiReq.band5 && b.wifiReq.channel == 6 && b.wifiReq.address == "192.168.5.126");
    // The access point's address: given, refused, kept from the profile when left out, and shown.
    CHECK(parse(post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","password":"tractor123","address":"10.0.7.126","activate":false})"))["status"] == "saving");
    CHECK(b.wifiReq.address == "10.0.7.126");
    r0 = post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","password":"tractor123","address":"10.0.7.1"})");
    CHECK(r0.find(" 400 ") != std::string::npos && parse(r0)["message"] == "The access point address must end in .126");
    b.wifiSt.apExists = true;
    b.wifiSt.apAddress = "10.0.7.126";
    CHECK(parse(request(s, port, "GET /api/wifi HTTP/1.1\r\n\r\n"))["ap"]["address"] == "10.0.7.126");
    CHECK(parse(post(s, port, "/api/wifi", R"({"mode":"ap","ssid":"AgOpenWeb-cab","activate":false})"))["status"] == "saving");
    CHECK(b.wifiReq.address == "10.0.7.126");
    b.wifiSt.apExists = false;
    b.wifiSt.apAddress = "";
    CHECK(parse(post(s, port, "/api/wifi", R"({"mode":"client","ssid":"Dry-Kreek"})"))["status"] == "switching");
    CHECK(b.wifiReq.mode == wifi::Mode::Client && b.wifiReq.password.empty() && b.wifiSwitches == 5);
    CHECK(parse(post(s, port, "/api/wifi", R"({"fallback":false})"))["status"] == "saved" && !b.wifiSt.fallback);
    CHECK(b.wifiFallbacks == 1 && b.wifiSwitches == 5);
    d = parse(post(s, port, "/api/wifi", R"({"hostname":"Bad Name"})"));
    CHECK(d["status"] == "error" && d["message"] == "Use only lowercase letters, digits and hyphens");
    CHECK(parse(post(s, port, "/api/wifi", R"({"hostname":"tractor-2"})"))["status"] == "saved");
    CHECK(parse(request(s, port, "GET /api/wifi HTTP/1.1\r\n\r\n"))["hostname"] == "tractor-2");
    CHECK(b.wifiSwitches == 5 && b.wifiFallbacks == 1);
    r = request(s, port, "GET /network HTTP/1.1\r\n\r\n");
    CHECK(r.find("hostSave()") != std::string::npos && r.find("Unit name") != std::string::npos);
    CHECK(r.find("/api/ethernet") != std::string::npos && r.find("Module network") != std::string::npos);

    // Ethernet: the state, client, the module network (its own subnet), what is refused.
    b.ethSt.available = true;
    b.ethSt.carrier = true;
    b.ethSt.connected = true;
    b.ethSt.ip = "169.254.12.7";
    b.ethSt.speedMbps = 1000;
    d = parse(request(s, port, "GET /api/ethernet HTTP/1.1\r\n\r\n"));
    CHECK(d["available"] == true && d["mode"] == "client" && d["address"] == "192.168.6.126" && d["dhcp"] == false);
    CHECK(d["carrier"] == true && d["ip"] == "169.254.12.7" && d["dhcpFirst"] == 200 && d["dhcpLast"] == 250 && d["job"] == "idle");
    CHECK(d["speedMbps"] == 1000);
    CHECK(parse(post(s, port, "/api/ethernet", R"({"mode":"client"})"))["status"] == "switching");
    CHECK(b.ethReq.mode == eth::Mode::Client && b.ethChanges == 1);
    CHECK(parse(post(s, port, "/api/ethernet", R"({"mode":"modules","dhcp":true})"))["status"] == "switching");
    CHECK(b.ethReq.mode == eth::Mode::Modules && b.ethReq.address == "192.168.6.126" && b.ethReq.dhcp && b.ethChanges == 2);
    r0 = post(s, port, "/api/ethernet", R"({"mode":"modules","address":"192.168.5.126"})");
    CHECK(r0.find(" 400 ") != std::string::npos && parse(r0)["message"].as<std::string>().rfind("The access point is on 192.168.5.x too", 0) == 0);
    r0 = post(s, port, "/api/ethernet", R"({"mode":"modules","address":"192.168.7.1"})");
    CHECK(r0.find(" 400 ") != std::string::npos && parse(r0)["message"] == "The Ethernet address must end in .126");
    CHECK(post(s, port, "/api/ethernet", R"({"mode":"bridge"})").find(" 400 ") != std::string::npos && b.ethChanges == 2);
    // Set to the module network, the address left out keeps the one it has.
    b.ethSt.mode = eth::Mode::Modules;
    b.ethSt.address = "10.0.9.126";
    CHECK(parse(post(s, port, "/api/ethernet", R"({"mode":"modules"})"))["status"] == "switching" && b.ethReq.address == "10.0.9.126");

    return finish("web_api");
}
