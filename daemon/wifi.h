// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// The CM4's Wi-Fi and Ethernet through NetworkManager (nmcli): Wi-Fi client or the cab's access
// point (core/include/aow/wifi.h), Ethernet client or the module network (aow/ethernet.h).
// nmcli takes tens of milliseconds a call, so it runs on a thread of its own, never on the web
// thread: that thread keeps the state the page reads, carries out a change (after the page has
// had its reply, since a change may take the page's own connection away; a Wi-Fi switch goes back
// to the connection the unit had if it fails), and the fallback after boot. One thread for both,
// so the two never change NetworkManager at once. Each refresh of the state is about eight nmcli
// runs, so it is every 3 s only while the Network page reads it, else every 60 s (issue #16).
// The first-boot setup of a unit made from the card image (aow/setup.h) runs here too: its open
// access point at start, and the setup page's choices, network last.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "aow/ethernet.h"
#include "aow/setup.h"
#include "aow/wifi.h"

namespace aow {

class WifiControl {
public:
    WifiControl();
    ~WifiControl();

    wifi::State state();
    std::vector<wifi::Seen> seen();  // the last scan's networks (client mode)
    // Checks the request and queues the switch; false with the reason if it cannot. With
    // activate false only the access point's profile is written (client mode: for the fallback).
    bool apply(const wifi::Request& r, bool activate, std::string& error);
    bool setFallback(bool on, std::string& error);
    eth::State ethState();
    // Checks the request and queues the change; false with the reason if it cannot.
    bool applyEthernet(const eth::Request& r, std::string& error);
    // The unit's hostname, through deploy/aow-hostname (wifi::kHostnameTool); waits for it, about
    // a second (it restarts avahi).
    bool setHostname(const std::string& name, std::string& error);

    // The first-boot setup (aow/setup.h).
    struct SetupState {
        bool pending = false;   // the unit is not set up: the setup page may apply
        bool needUser = true;   // it has no login yet; else user is the one it has
        std::string user;
        std::string ssid;       // the open setup access point's name, "" if it is not up
        std::string hostname, country, timezone;
        std::vector<wifi::Seen> seen;  // networks in range before the access point started
        // The setup page's request: "idle", "working", "done" or "failed", and what happened.
        std::string job = "idle", message;
    };
    SetupState setupState();
    bool setupPending();  // cheap: for every request in setup mode (the captive redirect)
    // Checks the request and queues it (the hostname is set already, by the caller); false with
    // the reason if it cannot.
    bool applySetup(const setup::Request& r, std::string& error);

private:
    struct Profile {
        std::string uuid, name, ssid, mode, band, address;  // address: ipv4.addresses, without the /24
        int channel = 0;
        bool autoconnect = false;
    };
    struct Job { wifi::Request request; bool activate = true; };
    struct EthProfile { std::string uuid, method, address, range; };

    void run();
    void noteRead();
    bool watched() const;
    void refresh();
    std::vector<Profile> profiles();
    std::string activeState(const std::string& uuid);
    void carryOut(const Job& job);
    void watchFallback();
    EthProfile ethProfile();  // eth0's profile: the active one, else the one bound to eth0; uuid "" if none
    void refreshEthernet(bool nmcli);
    void carryOutEthernet(const eth::Request& r);
    void finishEthernet(const char* job, const std::string& message);
    void finish(const char* job, const std::string& message);
    bool busy() const;
    void startSetup();
    bool openSetupAp();
    void carryOutSetup(const setup::Request& r);
    void finishSetup(const char* job, const std::string& message);

    std::mutex mutex_;  // everything below; shared by the web thread and this one's
    std::condition_variable wake_;
    wifi::State state_;
    std::vector<wifi::Seen> seen_;
    std::optional<Job> pending_;
    eth::State ethState_;
    std::optional<eth::Request> pendingEth_;
    bool stopping_ = false;
    bool fallbackDone_ = false;
    SetupState setup_;
    std::optional<setup::Request> pendingSetup_;
    bool refreshNow_ = false;                              // the page came back: refresh now
    std::chrono::steady_clock::time_point lastRead_{};     // when the page last read the state
    std::thread thread_;
};

}  // namespace aow
