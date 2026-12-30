// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors

#include "setup.h"

#include <crypt.h>
#include <fcntl.h>
#include <linux/rfkill.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "aow/log.h"
#include "proc.h"
#include "shared.h"

namespace aow::setup {

namespace {

constexpr const char* kZoneinfo = "/usr/share/zoneinfo/";
constexpr const char* kUserconf = "/usr/lib/userconf-pi/userconf";
constexpr uid_t kFirstUid = 1000;

std::string readAll(const std::string& path) {
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

bool exists(const std::string& path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0;
}

}  // namespace

bool pending() { return exists(kPendingFile); }

void clearPending() {
    if (::unlink(kPendingFile) != 0 && errno != ENOENT)
        LOG_WARNING(Network, "Setup: %s not removed (%s)", kPendingFile, std::strerror(errno));
}

Login login() {
    Login l;
    const passwd* pw = ::getpwuid(kFirstUid);
    if (!pw) return l;
    l.name = pw->pw_name;
    std::ifstream in("/etc/shadow");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, l.name.size() + 1, l.name + ":") != 0) continue;
        const std::string hash = line.substr(l.name.size() + 1, line.find(':', l.name.size() + 1) - l.name.size() - 1);
        l.ready = !hash.empty() && hash[0] != '!' && hash[0] != '*';
    }
    return l;
}

std::string wlanMac() {
    std::string mac;
    std::ifstream("/sys/class/net/wlan0/address") >> mac;
    return mac;
}

void unblockWifi() {
    const int fd = ::open("/dev/rfkill", O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        LOG_WARNING(Network, "Setup: /dev/rfkill: %s", std::strerror(errno));
        return;
    }
    rfkill_event ev{};
    ev.type = RFKILL_TYPE_WLAN;
    ev.op = RFKILL_OP_CHANGE_ALL;
    ev.soft = 0;
    if (::write(fd, &ev, RFKILL_EVENT_SIZE_V1) != static_cast<ssize_t>(RFKILL_EVENT_SIZE_V1))
        LOG_WARNING(Network, "Setup: Wi-Fi not unblocked (%s)", std::strerror(errno));
    ::close(fd);
    // NetworkManager keeps its own switch (pi-gen leaves it off until a country is set).
    proc::run({"nmcli", "radio", "wifi", "on"});
}

bool writeCaptiveDns(std::string& error) {
    const std::string path = kCaptiveDnsFile;
    ::mkdir(path.substr(0, path.rfind('/')).c_str(), 0755);
    return writeFileAtomically(path, captiveDnsConfig(wifi::kApDefaultAddress), error);
}

void removeCaptiveDns() { ::unlink(kCaptiveDnsFile); }

std::vector<std::pair<std::string, std::string>> countries() {
    return parseCountries(readAll(std::string(kZoneinfo) + "iso3166.tab"));
}

std::string countryForZone(const std::string& zone) {
    return setup::countryForZone(readAll(std::string(kZoneinfo) + "zone1970.tab"), zone);
}

std::string systemError(const Request& r, bool needUser) {
    bool known = false;
    for (const auto& c : countries()) known = known || c.first == r.country;
    if (!known) return "Pick the country the unit is used in";
    struct stat st{};
    if (::stat((std::string(kZoneinfo) + r.timezone).c_str(), &st) != 0 || !S_ISREG(st.st_mode))
        return "\"" + r.timezone + "\" is not a time zone this unit knows";
    if (needUser) {
        const passwd* pw = ::getpwnam(r.user.c_str());
        if (pw && pw->pw_uid != kFirstUid) return "\"" + r.user + "\" is already an account on this unit: pick another login name";
        if (::access(kUserconf, X_OK) != 0) return "This unit has no userconf (Pi OS's first-boot tool): the login cannot be made";
    }
    return "";
}

bool setTimezone(const std::string& zone, std::string& error) {
    std::string out;
    if (proc::run({"timedatectl", "set-timezone", zone}, &out, 20) != 0) {
        error = "The time zone was not set: " + proc::message(out);
        return false;
    }
    return true;
}

bool setCountry(const std::string& country, std::string& error) {
    std::string out;
    if (proc::run({"raspi-config", "nonint", "do_wifi_country", country}, &out, 30) != 0) {
        error = "The Wi-Fi country was not set: " + proc::message(out);
        return false;
    }
    return true;
}

bool makeLogin(const std::string& user, const std::string& password, std::string& error) {
    // The system's default method (yescrypt on Debian), as passwd would; userconf takes the hash.
    char* salt = crypt_gensalt_ra(nullptr, 0, nullptr, 0);
    if (!salt) {
        error = std::string("The password could not be hashed: ") + std::strerror(errno);
        return false;
    }
    void* data = nullptr;
    int size = 0;
    const char* hash = crypt_ra(password.c_str(), salt, &data, &size);
    std::string h = hash && hash[0] != '*' ? hash : "";
    std::free(salt);
    std::free(data);
    if (h.empty()) {
        error = "The password could not be hashed";
        return false;
    }
    std::string out;
    const int rc = proc::run({kUserconf, user, h}, &out, 60);
    if (rc != 0 || !login().ready) {
        error = "The login was not made: " + proc::message(out);
        return false;
    }
    return true;
}

bool enableSsh(std::string& error) {
    std::string out;
    if (proc::run({"systemctl", "enable", "--now", "ssh"}, &out, 60) != 0) {
        error = "SSH was not switched on: " + proc::message(out);
        return false;
    }
    return true;
}

}  // namespace aow::setup
