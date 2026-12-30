// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "wifi.h"

#include <pthread.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "aow/log.h"
#include "proc.h"
#include "setup.h"
#include "shared.h"

namespace aow {

namespace {

constexpr const char* kConf = "/etc/aow-hat/wifi.conf";  // fallback=1|0
constexpr const char* kRegdom = "/sys/module/cfg80211/parameters/ieee80211_regdom";
constexpr int kRefreshS = 3;          // while the Network page is open, and in the boot window
constexpr int kIdleRefreshS = 60;      // otherwise: each refresh is ~8 nmcli runs (issue #16)
constexpr int kWatchedS = 15;          // the page asks every 5 s: open if it asked this recently
constexpr int kScanEvery = 5;          // refreshes, while the page is open
constexpr int kFallbackAfterS = 90;    // after boot, with no known network found
constexpr int kBootWindowS = 300;      // a daemon started later than this is not after a boot

// nmcli and friends, without a shell (daemon/proc.h).
int spawn(const wifi::Args& args, std::string* out = nullptr, int timeoutS = 10) { return proc::run(args, out, timeoutS); }
std::string message(std::string s) { return proc::message(std::move(s)); }

double uptimeS() {
    std::ifstream in("/proc/uptime");
    double s = 0;
    in >> s;
    return s;
}

bool readFallback() {
    std::ifstream in(kConf);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("fallback=", 0) == 0) return line.substr(9) != "0";
    return true;  // on unless switched off
}

std::string readCountry() {
    std::ifstream in(kRegdom);
    std::string c;
    in >> c;
    return c;
}

}  // namespace

WifiControl::WifiControl() {
    thread_ = std::thread([this] { run(); });
}

WifiControl::~WifiControl() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

// Under mutex_. The page is reading: after a while unread, refresh at once (the state is up to
// kIdleRefreshS old), and every kRefreshS from now on.
void WifiControl::noteRead() {
    const auto now = std::chrono::steady_clock::now();
    if (now - lastRead_ > std::chrono::seconds(kWatchedS)) {
        refreshNow_ = true;
        wake_.notify_all();
    }
    lastRead_ = now;
}

bool WifiControl::watched() const {
    return std::chrono::steady_clock::now() - lastRead_ <= std::chrono::seconds(kWatchedS);
}

wifi::State WifiControl::state() {
    std::lock_guard<std::mutex> lock(mutex_);
    noteRead();
    return state_;
}

std::vector<wifi::Seen> WifiControl::seen() {
    std::lock_guard<std::mutex> lock(mutex_);
    noteRead();
    return seen_;
}

bool WifiControl::apply(const wifi::Request& r, bool activate, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!state_.available) {
        error = state_.unavailable.empty() ? "Wi-Fi is not available" : state_.unavailable;
        return false;
    }
    if (busy()) {
        error = "A network change is already under way";
        return false;
    }
    bool known = false;
    if (r.mode == wifi::Mode::AccessPoint) known = state_.apExists;
    error = wifi::requestError(r, known, state_.country);
    if (!error.empty()) return false;
    if (r.mode == wifi::Mode::AccessPoint && ethState_.mode == eth::Mode::Modules && eth::sameSubnet(r.address, ethState_.address)) {
        error = "The Ethernet's module network is on " + ethState_.address.substr(0, ethState_.address.rfind('.')) +
                ".x too: the access point needs a subnet of its own. Pick another address";
        return false;
    }
    if (r.mode == wifi::Mode::Client && !activate) {
        error = "Nothing to do";
        return false;
    }
    pending_ = Job{r, activate};
    state_.job = "switching";
    state_.message = activate ? "Switching shortly" : "Saving";
    wake_.notify_all();
    return true;
}

eth::State WifiControl::ethState() {
    std::lock_guard<std::mutex> lock(mutex_);
    noteRead();
    return ethState_;
}

bool WifiControl::applyEthernet(const eth::Request& r, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ethState_.available) {
        error = ethState_.unavailable.empty() ? "Ethernet is not available" : ethState_.unavailable;
        return false;
    }
    if (busy()) {
        error = "A network change is already under way";
        return false;
    }
    const std::string ap = state_.apExists && !state_.apAddress.empty() ? state_.apAddress : wifi::kApDefaultAddress;
    error = eth::requestError(r, ap, state_.connected && !state_.apActive ? state_.ip : "");
    if (!error.empty()) return false;
    pendingEth_ = r;
    ethState_.job = "switching";
    ethState_.message = "Changing shortly";
    wake_.notify_all();
    return true;
}

// Under mutex_.
bool WifiControl::busy() const {
    return pending_ || pendingEth_ || pendingSetup_ || state_.job == "switching" || ethState_.job == "switching" ||
           setup_.job == "working";
}

bool WifiControl::setFallback(bool on, std::string& error) {
    if (!writeFileAtomically(kConf, std::string("fallback=") + (on ? "1" : "0") + "\n", error)) return false;
    LOG_NOTICE(Network, "Wi-Fi: access point fallback after boot %s", on ? "on" : "off");
    std::lock_guard<std::mutex> lock(mutex_);
    state_.fallback = on;
    return true;
}

bool WifiControl::setHostname(const std::string& name, std::string& error) {
    error = wifi::hostnameError(name);
    if (!error.empty()) return false;
    if (access(wifi::kHostnameTool, X_OK) != 0) {
        error = "The hostname cannot be changed here (aow-hostname is not installed)";
        return false;
    }
    std::string out;
    if (spawn({wifi::kHostnameTool, name}, &out, 30) != 0) {
        error = "The hostname was not changed: " + message(out);
        LOG_WARNING(Network, "%s", error.c_str());
        return false;
    }
    LOG_NOTICE(Network, "Hostname set to \"%s\" from the Network page (http://%s.local/)", name.c_str(), name.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    state_.hostname = name;
    return true;
}

void WifiControl::run() {
    pthread_setname_np(pthread_self(), "aow-wifi");
    const bool afterBoot = uptimeS() < kBootWindowS;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fallbackDone_ = !afterBoot;
    }
    startSetup();
    int refreshes = 0;
    for (;;) {
        std::optional<Job> job;
        std::optional<eth::Request> ethJob;
        std::optional<setup::Request> setupJob;
        bool scanNow = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            // Fast while the page is open or the boot fallback is still to be decided (it acts on
            // the state at kFallbackAfterS); else slow, with nothing looking.
            const int waitS = watched() || !fallbackDone_ ? kRefreshS : kIdleRefreshS;
            wake_.wait_for(lock, std::chrono::seconds(waitS),
                           [this] { return stopping_ || refreshNow_ || pending_ || pendingEth_ || pendingSetup_; });
            if (stopping_) return;
            // The networks seen are only for the page: scanned while it is open.
            scanNow = refreshNow_ || (watched() && refreshes++ % kScanEvery == 0);
            refreshNow_ = false;
            if (pending_ || pendingEth_ || pendingSetup_) {
                // The page's reply goes out before the connection it came on may go.
                wake_.wait_for(lock, std::chrono::seconds(2), [this] { return stopping_; });
                if (stopping_) return;
                job = std::move(pending_);
                pending_.reset();
                ethJob = std::move(pendingEth_);
                pendingEth_.reset();
                setupJob = std::move(pendingSetup_);
                pendingSetup_.reset();
            }
        }
        if (job) carryOut(*job);
        if (ethJob) carryOutEthernet(*ethJob);
        if (setupJob) carryOutSetup(*setupJob);
        scanNow = scanNow || job.has_value();
        refresh();
        if (scanNow) {
            bool ap = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                ap = state_.apActive || !state_.available;
            }
            if (!ap) {
                std::string out;
                if (spawn({"nmcli", "-t", "-f", "SSID,SIGNAL,SECURITY", "device", "wifi", "list", "ifname", wifi::kDevice,
                         "--rescan", "no"}, &out) == 0) {
                    std::vector<wifi::Seen> s = wifi::parseScan(out);
                    std::lock_guard<std::mutex> lock(mutex_);
                    seen_ = std::move(s);
                }
            }
        }
        watchFallback();
    }
}

std::vector<WifiControl::Profile> WifiControl::profiles() {
    std::vector<Profile> out;
    std::string list;
    if (spawn({"nmcli", "-t", "-f", "UUID,TYPE,AUTOCONNECT,NAME", "connection", "show"}, &list) != 0) return out;
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find('\n', at);
        if (end == std::string::npos) end = list.size();
        const std::vector<std::string> f = wifi::splitTerse(list.substr(at, end - at));
        at = end + 1;
        if (f.size() < 4 || f[1] != "802-11-wireless") continue;
        Profile p;
        p.uuid = f[0];
        p.autoconnect = f[2] == "yes";
        p.name = f[3];
        std::string detail;
        if (spawn({"nmcli", "-t", "-f", "802-11-wireless.ssid,802-11-wireless.mode,802-11-wireless.band,802-11-wireless.channel,ipv4.addresses",
                 "connection", "show", "uuid", p.uuid}, &detail) != 0)
            continue;
        p.ssid = wifi::field(detail, "802-11-wireless.ssid");
        p.mode = wifi::field(detail, "802-11-wireless.mode");
        p.band = wifi::field(detail, "802-11-wireless.band");
        p.channel = std::atoi(wifi::field(detail, "802-11-wireless.channel").c_str());
        p.address = wifi::field(detail, "ipv4.addresses");
        p.address = p.address.substr(0, p.address.find_first_of("/,"));
        out.push_back(p);
    }
    return out;
}

void WifiControl::refresh() {
    wifi::State s;
    char host[64] = {};
    gethostname(host, sizeof host - 1);
    s.hostname = host;
    s.country = readCountry();
    s.fallback = readFallback();
    std::string devices;
    if (access("/usr/bin/nmcli", X_OK) != 0) {
        s.unavailable = "NetworkManager (nmcli) is not installed on this unit";
    } else if (spawn({"nmcli", "-t", "-f", "DEVICE,TYPE,STATE", "device"}, &devices) != 0) {
        s.unavailable = "NetworkManager is not running";
    } else if (devices.find(std::string(wifi::kDevice) + ":wifi:") == std::string::npos) {
        s.unavailable = "This unit has no Wi-Fi (wlan0)";
    } else {
        s.available = true;
    }
    if (s.available) {
        std::string active, dev;
        std::string activeUuid;
        if (spawn({"nmcli", "-t", "-f", "UUID,DEVICE", "connection", "show", "--active"}, &active) == 0) {
            size_t at = 0;
            while (at < active.size()) {
                size_t end = active.find('\n', at);
                if (end == std::string::npos) end = active.size();
                const std::vector<std::string> f = wifi::splitTerse(active.substr(at, end - at));
                at = end + 1;
                if (f.size() >= 2 && f[1] == wifi::kDevice) activeUuid = f[0];
            }
        }
        if (spawn({"nmcli", "-t", "-f", "GENERAL.STATE,IP4.ADDRESS", "device", "show", wifi::kDevice}, &dev) == 0) {
            s.connected = wifi::field(dev, "GENERAL.STATE").rfind("100", 0) == 0;
            s.ip = wifi::field(dev, "IP4.ADDRESS[1]");
            const size_t slash = s.ip.find('/');
            if (slash != std::string::npos) s.ip.resize(slash);
        }
        for (const Profile& p : profiles()) {
            const bool isAp = p.name == wifi::kApProfile;
            if (isAp) {
                s.apExists = true;
                s.apSsid = p.ssid;
                s.apBand5 = p.band == "a";
                s.apChannel = static_cast<uint8_t>(p.channel);
                s.apAddress = p.address;
                s.mode = p.autoconnect ? wifi::Mode::AccessPoint : wifi::Mode::Client;
            } else if (p.mode != "ap" && p.mode != "adhoc") {
                s.known.push_back(p.ssid);
            }
            if (p.uuid == activeUuid) {
                s.ssid = p.ssid;
                s.apActive = isAp;
            }
        }
        if (!s.connected) s.ssid.clear();
    }
    const bool nmcli = s.available || s.unavailable != "NetworkManager (nmcli) is not installed on this unit";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        s.job = state_.job;
        s.message = state_.message;
        s.fallbackActive = state_.fallbackActive && s.apActive && s.mode == wifi::Mode::Client;
        if (pending_) s.job = "switching";
        state_ = std::move(s);
    }
    refreshEthernet(nmcli);
}

void WifiControl::finish(const char* job, const std::string& msg) {
    if (!std::strcmp(job, "failed")) LOG_WARNING(Network, "Wi-Fi: %s", msg.c_str());
    else LOG_NOTICE(Network, "Wi-Fi: %s", msg.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    state_.job = job;
    state_.message = msg;
}

// The state of a profile active on wlan0: "activating", "activated", ...; "" if it is not.
std::string WifiControl::activeState(const std::string& uuid) {
    std::string out;
    if (spawn({"nmcli", "-t", "-f", "UUID,DEVICE,STATE", "connection", "show", "--active"}, &out) != 0) return "";
    size_t at = 0;
    while (at < out.size()) {
        size_t end = out.find('\n', at);
        if (end == std::string::npos) end = out.size();
        const std::vector<std::string> f = wifi::splitTerse(out.substr(at, end - at));
        at = end + 1;
        if (f.size() >= 3 && f[0] == uuid && f[1] == wifi::kDevice) return f[2];
    }
    return "";
}

void WifiControl::carryOut(const Job& job) {
    const wifi::Request& r = job.request;
    std::vector<Profile> all = profiles();
    const Profile* ap = nullptr;
    for (const Profile& p : all)
        if (p.name == wifi::kApProfile) ap = &p;
    std::string previous, previousSsid;
    bool previousAp = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        previousSsid = state_.connected ? state_.ssid : "";
        previousAp = state_.apActive;
    }
    std::string active;
    if (spawn({"nmcli", "-t", "-f", "UUID,DEVICE", "connection", "show", "--active"}, &active) == 0) {
        for (const Profile& p : all)
            if (active.find(p.uuid + ":" + wifi::kDevice) != std::string::npos) previous = p.uuid;
    }
    std::string out;
    // Back to what the unit had; "" if it had nothing.
    auto goBack = [&]() -> std::string {
        if (previous.empty()) return "";
        if (spawn(wifi::upArgs(previous, 45), nullptr, 60) == 0) {
            return previousAp ? "back on the access point" : "back on \"" + previousSsid + "\"";
        }
        return "and the connection before it did not come back either";
    };

    if (r.mode == wifi::Mode::AccessPoint) {
        if (spawn(wifi::apProfileArgs(r, ap != nullptr), &out) != 0) {
            finish("failed", "The access point could not be saved: " + message(out));
            return;
        }
        if (!job.activate) {
            finish("done", "Access point \"" + r.ssid + "\" saved; it comes up only in access point mode or as the fallback");
            return;
        }
        std::string apUuid;
        for (const Profile& p : profiles())
            if (p.name == wifi::kApProfile) apUuid = p.uuid;
        out.clear();
        if (!apUuid.empty() && spawn(wifi::upArgs(apUuid, 30), &out, 45) == 0) {
            spawn(wifi::apAutoconnectArgs(true));
            {
                std::lock_guard<std::mutex> lock(mutex_);
                state_.fallbackActive = false;
            }
            finish("done", "Access point \"" + r.ssid + "\" is on. Tablets join it and open http://" +
                               r.address + ":5174 for AgOpenWeb");
            return;
        }
        spawn(wifi::apAutoconnectArgs(false));
        const std::string back = goBack();
        finish("failed", "The access point did not start (" + message(out) + ")" + (back.empty() ? "" : "; " + back));
        return;
    }

    // Client: the network the unit knows by that SSID, or a new one.
    std::string uuid;
    for (const Profile& p : all)
        if (p.name != wifi::kApProfile && p.mode != "ap" && p.ssid == r.ssid) uuid = p.uuid;
    const bool created = uuid.empty();
    if (spawn(wifi::clientProfileArgs(r, uuid), &out) != 0) {
        finish("failed", "\"" + r.ssid + "\" could not be saved: " + message(out));
        return;
    }
    if (created)
        for (const Profile& p : profiles())
            if (p.name != wifi::kApProfile && p.mode != "ap" && p.ssid == r.ssid) uuid = p.uuid;
    if (uuid.empty()) {
        finish("failed", "\"" + r.ssid + "\" was saved but cannot be found again");
        return;
    }
    if (previousAp) {
        // An access point does not scan: take it down and look around first.
        spawn({"nmcli", "connection", "down", "uuid", previous}, nullptr, 15);
        spawn({"nmcli", "device", "wifi", "rescan", "ifname", wifi::kDevice});
    }
    // With the Wi-Fi free, NetworkManager joins the network by itself (the profile autoconnects).
    // Bringing it up again then would drop that and start over, and a router may refuse the quick
    // re-association (seen at the first setup on hardware: status 16 for 45 s). So wait for it
    // first; "up" only if it has not started within 10 s.
    bool joined = false;
    if (previous.empty() || previousAp) {
        for (int i = 0; i < 60; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            const std::string st = activeState(uuid);
            if (st == "activated") {
                joined = true;
                break;
            }
            if (st.empty() && i >= 10) break;
        }
    }
    out.clear();
    if (joined || spawn(wifi::upArgs(uuid, 45), &out, 60) == 0) {
        if (ap) spawn(wifi::apAutoconnectArgs(false));
        {
            std::lock_guard<std::mutex> lock(mutex_);
            state_.fallbackActive = false;
        }
        finish("done", "Joined \"" + r.ssid + "\"");
        return;
    }
    if (created) spawn({"nmcli", "connection", "delete", "uuid", uuid});
    const std::string back = goBack();
    // A wrong password ends as "Secrets were required, but not provided".
    const std::string why = out.find("Secrets were required") != std::string::npos || out.find("no-secrets") != std::string::npos
                                ? "the network did not accept the password"
                                : message(out);
    finish("failed", "Could not join \"" + r.ssid + "\" (" + why + ")" + (back.empty() ? "" : "; " + back));
}

WifiControl::EthProfile WifiControl::ethProfile() {
    EthProfile best;
    std::string list;
    if (spawn({"nmcli", "-t", "-f", "UUID,TYPE,DEVICE,NAME", "connection", "show"}, &list) != 0) return best;
    int bestRank = 0;
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find('\n', at);
        if (end == std::string::npos) end = list.size();
        const std::vector<std::string> f = wifi::splitTerse(list.substr(at, end - at));
        at = end + 1;
        if (f.size() < 4 || f[1] != "802-3-ethernet") continue;
        std::string detail;
        if (spawn({"nmcli", "-t", "-f", "connection.interface-name,ipv4.method,ipv4.addresses,ipv4.shared-dhcp-range",
                   "connection", "show", "uuid", f[0]}, &detail) != 0)
            continue;
        const std::string ifname = wifi::field(detail, "connection.interface-name");
        if (!ifname.empty() && ifname != eth::kDevice) continue;
        // Up on eth0 first, then bound to eth0, then ours, then any Ethernet profile.
        const int rank = f[2] == eth::kDevice ? 4 : ifname == eth::kDevice ? 3 : f[3] == eth::kProfile ? 2 : 1;
        if (rank <= bestRank) continue;
        bestRank = rank;
        best.uuid = f[0];
        best.method = wifi::field(detail, "ipv4.method");
        best.address = wifi::field(detail, "ipv4.addresses");
        best.address = best.address.substr(0, best.address.find_first_of("/,"));
        best.range = wifi::field(detail, "ipv4.shared-dhcp-range");
    }
    return best;
}

void WifiControl::refreshEthernet(bool nmcli) {
    eth::State s;
    std::string dev;
    if (!nmcli) {
        s.unavailable = "NetworkManager (nmcli) is not installed on this unit";
    } else if (spawn({"nmcli", "-t", "-f", "GENERAL.STATE,IP4.ADDRESS,WIRED-PROPERTIES.CARRIER,CAPABILITIES.SPEED", "device", "show", eth::kDevice}, &dev) != 0) {
        s.unavailable = "This unit has no Ethernet (eth0)";
    } else {
        s.available = true;
        s.connected = wifi::field(dev, "GENERAL.STATE").rfind("100", 0) == 0;
        s.carrier = wifi::field(dev, "WIRED-PROPERTIES.CARRIER") == "on";
        s.ip = wifi::field(dev, "IP4.ADDRESS[1]");
        s.ip = s.ip.substr(0, s.ip.find('/'));
        s.speedMbps = std::atoi(wifi::field(dev, "CAPABILITIES.SPEED").c_str());  // "1000 Mb/s", or "unknown"
        const EthProfile p = ethProfile();
        if (p.method == "manual" || p.method == "shared") {
            s.mode = eth::Mode::Modules;
            s.dhcp = p.method == "shared";
            if (!p.address.empty()) s.address = p.address;
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    s.job = ethState_.job;
    s.message = ethState_.message;
    if (pendingEth_) s.job = "switching";
    ethState_ = std::move(s);
}

void WifiControl::finishEthernet(const char* job, const std::string& msg) {
    if (!std::strcmp(job, "failed")) LOG_WARNING(Network, "Ethernet: %s", msg.c_str());
    else LOG_NOTICE(Network, "Ethernet: %s", msg.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    ethState_.job = job;
    ethState_.message = msg;
}

// Writes the profile, then brings it up if a cable is in; without one, the settings wait for it.
// Nothing to go back to: a change here leaves the Wi-Fi, and the page reached over it, as they are.
void WifiControl::carryOutEthernet(const eth::Request& r) {
    std::string uuid = ethProfile().uuid;
    std::string out;
    if (spawn(eth::profileArgs(r, uuid), &out) != 0) {
        finishEthernet("failed", "The Ethernet settings could not be saved: " + message(out));
        return;
    }
    if (uuid.empty()) uuid = ethProfile().uuid;
    const std::string what = r.mode == eth::Mode::Client
                                 ? std::string("client (DHCP, else 169.254.x.x)")
                                 : "module network at " + r.address +
                                       (r.dhcp ? ", handing out ." + std::to_string(eth::kDhcpFirst) + "-." +
                                                     std::to_string(eth::kDhcpLast)
                                               : "");
    std::string dev;
    spawn({"nmcli", "-t", "-f", "WIRED-PROPERTIES.CARRIER", "device", "show", eth::kDevice}, &dev);
    if (uuid.empty() || wifi::field(dev, "WIRED-PROPERTIES.CARRIER") != "on") {
        finishEthernet("done", "Ethernet set to " + what + "; it applies when a cable is plugged in");
        return;
    }
    out.clear();
    if (r.mode == eth::Mode::Client) {
        // Not waited for: DHCP never gives up, so NetworkManager reports "connecting" until a
        // router answers. The address it has after a while is what counts.
        spawn({"nmcli", "--wait", "0", "connection", "up", "uuid", uuid}, &out, 15);
        std::this_thread::sleep_for(std::chrono::seconds(10));
    } else if (spawn(wifi::upArgs(uuid, 20), &out, 35) != 0) {
        finishEthernet("failed", "Ethernet set to " + what + ", but it did not come up (" + message(out) + ")");
        return;
    }
    dev.clear();
    spawn({"nmcli", "-t", "-f", "IP4.ADDRESS", "device", "show", eth::kDevice}, &dev);
    std::string ip = wifi::field(dev, "IP4.ADDRESS[1]");
    ip = ip.substr(0, ip.find('/'));
    finishEthernet("done", "Ethernet set to " + what + (!ip.empty() ? "; now " + ip : r.mode == eth::Mode::Client ? "; no address yet" : ""));
}

// In client mode, after boot: no known network found in kFallbackAfterS, the access point comes
// up (its autoconnect stays off, so the next boot tries the known networks again).
void WifiControl::watchFallback() {
    wifi::State s;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (fallbackDone_) return;
        if (uptimeS() < kFallbackAfterS) return;
        fallbackDone_ = true;
        s = state_;
    }
    if (!s.available || s.mode != wifi::Mode::Client || !s.fallback || s.connected || s.job == "switching") return;
    if (!s.apExists) {
        LOG_WARNING(Network, "Wi-Fi: no known network found after boot, and no access point set up to fall back to");
        return;
    }
    std::string out;
    if (spawn({"nmcli", "--wait", "30", "connection", "up", wifi::kApProfile}, &out, 45) == 0) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            state_.fallbackActive = true;
        }
        finish("done", "No known network found after boot: access point \"" + s.apSsid + "\" is on as the fallback");
        refresh();
    } else {
        finish("failed", "No known network found after boot, and the fallback access point did not start (" + message(out) + ")");
    }
}

// The first-boot setup (aow/setup.h). A unit from the card image, at its first start: Imager's
// settings gave it a Wi-Fi network (no setup), or the open setup access point comes up.
void WifiControl::startSetup() {
    if (!setup::pending()) return;
    // cloud-init applies Imager's settings early in the first boot: wait for it, so a Wi-Fi
    // network it set up is seen (quick once it has run; at most 3 minutes).
    if (access("/usr/bin/cloud-init", X_OK) == 0) spawn({"cloud-init", "status", "--wait"}, nullptr, 180);
    // NetworkManager, and the Wi-Fi in it, may come up after the daemon at boot: up to a minute.
    wifi::State s;
    for (int i = 0; i < 30; ++i) {
        refresh();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            s = state_;
            if (stopping_) return;
        }
        if (s.available || s.unavailable == "NetworkManager (nmcli) is not installed on this unit") break;
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    const setup::Login login = setup::login();
    if (!s.known.empty()) {
        setup::clearPending();
        LOG_NOTICE(Network, "Setup: Raspberry Pi Imager's settings gave this unit its Wi-Fi (\"%s\"): no setup needed",
                   s.known.front().c_str());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        setup_.pending = true;
        setup_.needUser = !login.ready;
        setup_.user = login.ready ? login.name : "";
        fallbackDone_ = true;  // the setup's own access point instead of the fallback
    }
    if (!s.available) {
        LOG_WARNING(Network, "Setup: this unit is not set up and has no Wi-Fi for the setup network (%s): open http://%s.local/setup over the Ethernet",
                    s.unavailable.c_str(), s.hostname.c_str());
        return;
    }
    setup::unblockWifi();
    // The networks in range, for the page's farm Wi-Fi list. An access point does not scan, and
    // one may be up when the daemon restarts in setup mode (after an update, or a setup that
    // failed): the Wi-Fi is freed first. Scanned twice if the first finds nothing.
    spawn({"nmcli", "device", "disconnect", wifi::kDevice}, nullptr, 15);
    std::this_thread::sleep_for(std::chrono::seconds(3));
    for (int attempt = 0; attempt < 2; ++attempt) {
        spawn({"nmcli", "device", "wifi", "rescan", "ifname", wifi::kDevice});
        std::this_thread::sleep_for(std::chrono::seconds(6));
        std::string out;
        if (spawn({"nmcli", "-t", "-f", "SSID,SIGNAL,SECURITY", "device", "wifi", "list", "ifname", wifi::kDevice, "--rescan", "no"}, &out) != 0)
            continue;
        std::vector<wifi::Seen> seen = wifi::parseScan(out);
        if (seen.empty()) continue;
        LOG_NOTICE(Network, "Setup: %zu Wi-Fi networks in range", seen.size());
        std::lock_guard<std::mutex> lock(mutex_);
        setup_.seen = std::move(seen);
        break;
    }
    openSetupAp();
}

// The open setup network, with the sign-in page for phones; again after a setup that failed, so
// the way back in is the one the user already knows.
bool WifiControl::openSetupAp() {
    std::string error, out;
    if (!setup::writeCaptiveDns(error)) LOG_WARNING(Network, "Setup: no sign-in page for phones (%s)", error.c_str());
    spawn({"nmcli", "connection", "delete", wifi::kApProfile});  // a new, open one
    const std::string ssid = setup::ssidFor(setup::wlanMac());
    if (spawn(setup::openApArgs(ssid), &out) != 0 ||
        (out.clear(), spawn({"nmcli", "--wait", "30", "connection", "up", wifi::kApProfile}, &out, 45)) != 0) {
        LOG_ERROR(Network, "Setup: the setup network \"%s\" did not start (%s)", ssid.c_str(), message(out).c_str());
        refresh();
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        setup_.ssid = ssid;
    }
    LOG_NOTICE(Network, "Setup: this unit is not set up. Join Wi-Fi \"%s\" (open) and open http://%s/setup",
               ssid.c_str(), wifi::kApDefaultAddress);
    refresh();
    return true;
}

WifiControl::SetupState WifiControl::setupState() {
    std::string zone;
    char link[256] = {};
    const ssize_t n = readlink("/etc/localtime", link, sizeof link - 1);
    if (n > 0) {
        zone.assign(link, static_cast<size_t>(n));
        const size_t at = zone.find("zoneinfo/");
        zone = at == std::string::npos ? "" : zone.substr(at + 9);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    SetupState s = setup_;
    s.hostname = state_.hostname;
    s.country = state_.country == "00" ? "" : state_.country;
    s.timezone = zone;
    return s;
}

bool WifiControl::setupPending() {
    std::lock_guard<std::mutex> lock(mutex_);
    return setup_.pending;
}

bool WifiControl::applySetup(const setup::Request& r, std::string& error) {
    bool needUser;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!setup_.pending) {
            error = "This unit is set up already: change its settings on the Network page";
            return false;
        }
        if (busy()) {
            error = "A network change is already under way";
            return false;
        }
        needUser = setup_.needUser;
    }
    error = setup::requestError(r, needUser);
    if (error.empty()) error = setup::systemError(r, needUser);
    if (!error.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    pendingSetup_ = r;
    setup_.job = "working";
    setup_.message = "Setting up";
    wake_.notify_all();
    return true;
}

void WifiControl::finishSetup(const char* job, const std::string& msg) {
    if (!std::strcmp(job, "failed")) LOG_WARNING(Network, "Setup: %s", msg.c_str());
    else LOG_NOTICE(Network, "Setup: %s", msg.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    setup_.job = job;
    setup_.message = msg;
}

// The setup page's choices, the network last: it takes the page's own connection away. A step
// that fails stops it there, with the unit still not set up; so does a network that does not
// come up (the unit goes back to the open setup network, to be tried again from the start).
void WifiControl::carryOutSetup(const setup::Request& r) {
    std::string error;
    if (!setup::setTimezone(r.timezone, error) || !setup::setCountry(r.country, error)) {
        finishSetup("failed", error);
        return;
    }
    bool needUser;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        needUser = setup_.needUser;
    }
    if (needUser) {
        if (!setup::makeLogin(r.user, r.password, error)) {
            finishSetup("failed", error);
            return;
        }
        LOG_NOTICE(Network, "Setup: login \"%s\" made", r.user.c_str());
        std::lock_guard<std::mutex> lock(mutex_);
        setup_.needUser = false;
        setup_.user = r.user;
    }
    if (r.ssh) {
        if (!setup::enableSsh(error)) {
            finishSetup("failed", error);
            return;
        }
        LOG_NOTICE(Network, "Setup: SSH on");
    }
    LOG_NOTICE(Network, "Setup: time zone %s, Wi-Fi country %s", r.timezone.c_str(), r.country.c_str());

    setup::removeCaptiveDns();  // read when the access point next starts
    refresh();
    wifi::Request ap;
    ap.mode = wifi::Mode::AccessPoint;
    ap.ssid = r.apSsid;
    ap.password = r.apPassword;
    if (r.mode == wifi::Mode::Client) {
        carryOut(Job{ap, false});  // the fallback, saved first
        bool saved;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            saved = state_.job == "done";
        }
        if (saved) {
            wifi::Request c;
            c.mode = wifi::Mode::Client;
            c.ssid = r.clientSsid;
            c.password = r.clientPassword;
            refresh();
            carryOut(Job{c, true});
        }
    } else {
        carryOut(Job{ap, true});
    }
    std::string job, msg;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        job = state_.job;
        msg = state_.message;
    }
    if (job != "done") {
        // Back to the open setup network, not the one just saved with its password.
        finishSetup("failed", msg);
        openSetupAp();
        return;
    }
    setup::clearPending();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        setup_.pending = false;
        setup_.ssid.clear();
    }
    finishSetup("done", "The unit is set up. " + msg);
    refresh();
}

}  // namespace aow
