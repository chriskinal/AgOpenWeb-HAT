#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The AgOpenWeb-HAT contributors
#
# Installs the AOW HAT daemon. Asks once whether a HAT is fitted.
#
#   sudo ./install.sh            ask
#   sudo ./install.sh --hat      HAT fitted: install and enable the daemon
#   sudo ./install.sh --no-hat   no HAT (existing AiO board over Ethernet): leave it disabled
#
# With --hat, the AOW link gateway (aow-linkd, AgOpenWeb's virtual terminal on the ISOBUS
# channel) is installed too, and left as it was unless one of these is given (the ISOBUS page
# has the same switch):
#   --gateway      enable and start it
#   --no-gateway   stop and disable it
#
# A bundle that carries AgOpenWeb (a release: package.sh --agopenweb) installs it too, with
# AgOpenWeb's own installer, when it differs from what is in /opt/agopenweb; --no-app leaves the
# app as it is.
#
# The unit's hostname is its name on the network (http://NAME.local/, avahi-daemon, which is
# installed if missing). The first install sets it to "agopenweb"; --hostname NAME sets it to
# NAME, then or later (--hostname "$(hostname)" keeps the one it has). The Network page changes it
# too. Later installs and updates leave it alone.
#
# Run from a bundle (deploy/package.sh) or from the repo's deploy/ with a built aow-hatd beside
# it. From a bundle, the bundle is kept in /usr/local/lib/aow-hat/current and the one before it
# in .../previous, which is what the updater rolls back to. --no-record skips that (the
# updater's own rollback uses it).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONF=/etc/aow-hat.conf
LIB=/usr/local/lib/aow-hat
choice=""
record=yes
gateway=""
app=yes
hostname=""

while [ $# -gt 0 ]; do
  a="$1"
  shift
  case "$a" in
    --hostname) [ $# -gt 0 ] || { echo "--hostname needs a name" >&2; exit 2; }; hostname="$1"; shift ;;
    --hat) choice=yes ;;
    --no-hat) choice=no ;;
    --no-record) record=no ;;
    --gateway) gateway=yes ;;
    --no-gateway) gateway=no ;;
    --no-app) app=no ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done

[ "$(id -u)" -eq 0 ] || { echo "run as root (sudo)" >&2; exit 1; }
if [ -n "$hostname" ] && ! [[ "$hostname" =~ ^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$ ]]; then
  echo "--hostname: lowercase letters, digits and hyphens, at most 63, not starting or ending with a hyphen" >&2
  exit 2
fi

if [ -z "$choice" ]; then
  echo "Which hardware does this machine use?"
  echo "  1) AOW HAT fitted on the CM4 IO Board"
  echo "  2) An existing AiO board (v4.x / v5.x) connected by Ethernet"
  read -r -p "Enter 1 or 2: " n
  case "$n" in
    1) choice=yes ;;
    2) choice=no ;;
    *) echo "no choice made, nothing changed" >&2; exit 1 ;;
  esac
fi

# The first install on this unit names it, unless told otherwise.
[ -f "$CONF" ] || [ -n "$hostname" ] || hostname=agopenweb
echo "HAT_FITTED=$choice" > "$CONF"

# The unit's name on the network: avahi answers for NAME.local. Installed if missing; on an
# update without a network it is only a warning, and the unit works on without it.
if ! dpkg-query -W -f='${Status}' avahi-daemon 2>/dev/null | grep -q 'ok installed'; then
  export DEBIAN_FRONTEND=noninteractive
  if apt-get install -y -q avahi-daemon >/dev/null || { apt-get update -q >/dev/null && apt-get install -y -q avahi-daemon >/dev/null; }; then
    echo "avahi-daemon installed: the unit answers as $(hostname).local."
  else
    echo "warning: avahi-daemon could not be installed (no network?); NAME.local will not work until it is" >&2
  fi
fi
systemctl enable --now avahi-daemon.service 2>/dev/null || true
install -d "$LIB"
install -m 0755 "$HERE/aow-hostname" "$LIB/aow-hostname"
[ -z "$hostname" ] || "$LIB/aow-hostname" "$hostname"

# Wi-Fi power save off (issue #14): NetworkManager's setting keeps it off across reboots and
# reconnects; iw turns it off now on a link that is already up, without dropping it. Nothing to
# do on a unit with no Wi-Fi.
if [ -d /etc/NetworkManager ]; then
  install -d /etc/NetworkManager/conf.d
  install -m 0644 "$HERE/99-aow-hat-wifi.conf" /etc/NetworkManager/conf.d/99-aow-hat-wifi.conf
fi
for w in /sys/class/net/*/wireless; do
  [ -e "$w" ] || continue
  dev="$(basename "$(dirname "$w")")"
  if command -v iw >/dev/null; then
    iw dev "$dev" set power_save off 2>/dev/null || echo "warning: could not turn power save off on $dev now; it is off after the next reboot" >&2
  fi
done
# Energy-Efficient Ethernet off (issue #17): on the Pi 4 / CM4 PHY its idle wake-up loses packets
# under bursty load, enough to stall the browser link for seconds. The firmware's switch keeps it
# off from boot whatever the link partner offers; ethtool turns it off now. Every unit: one
# without the HAT reaches its AiO board over this cable.
cfg=/boot/firmware/config.txt
if [ -f "$cfg" ] && ! grep -q '^dtparam=eee=off' "$cfg"; then
  printf '# Energy-Efficient Ethernet off (AgOpenWeb-HAT install.sh, issue #17)\ndtparam=eee=off\n' >> "$cfg"
fi
if [ -e /sys/class/net/eth0 ] && command -v ethtool >/dev/null; then
  ethtool --set-eee eth0 eee off 2>/dev/null || true
fi
# The access point moved from NetworkManager's 10.42.0.1 to 192.168.5.126, where an AiO board's
# steer module was. A unit that saved it at the old address is moved; one set to another address
# on the Network page keeps it. Takes effect the next time the access point comes up.
if command -v nmcli >/dev/null &&
   [ "$(nmcli -g ipv4.addresses connection show aow-ap 2>/dev/null)" = "10.42.0.1/24" ]; then
  nmcli connection modify aow-ap ipv4.addresses 192.168.5.126/24 &&
    echo "Access point moved to 192.168.5.126 (from 10.42.0.1); in use from its next start."
fi
# Ethernet as a client (DHCP, as the OS sets it up): a link-local address when no router answers,
# so a laptop on the cable still finds NAME.local. The Network page's Ethernet card sets the same;
# its module network (a fixed address) is left as it is.
if command -v nmcli >/dev/null; then
  nmcli -t -f UUID,TYPE connection show 2>/dev/null | while IFS=: read -r uuid type; do
    [ "$type" = 802-3-ethernet ] || continue
    [ "$(nmcli -g ipv4.method connection show uuid "$uuid" 2>/dev/null)" = auto ] || continue
    case "$(nmcli -g connection.interface-name connection show uuid "$uuid" 2>/dev/null)" in ''|eth0) ;; *) continue ;; esac
    # DHCP never gives up: with a timeout, NetworkManager drops the link-local address with the
    # failed attempt every 45 s.
    nmcli connection modify uuid "$uuid" ipv4.link-local fallback ipv4.dhcp-timeout infinity 2>/dev/null || true
  done
fi

if [ "$choice" = yes ]; then
  [ -x "$HERE/aow-hatd" ] || { echo "aow-hatd binary not found next to install.sh" >&2; exit 1; }
  install -m 0755 "$HERE/aow-hatd" /usr/local/bin/aow-hatd
  install -m 0755 "$HERE/aow-hatctl" /usr/local/bin/aow-hatctl
  [ -x "$HERE/aow-linkd" ] || { echo "aow-linkd binary not found next to install.sh" >&2; exit 1; }
  install -m 0755 "$HERE/aow-linkd" /usr/local/bin/aow-linkd
  install -m 0644 "$HERE/aow-linkd.service" /etc/systemd/system/aow-linkd.service
  install -m 0644 "$HERE/aow-hatd.service" /etc/systemd/system/aow-hatd.service
  install -m 0755 "$HERE/aow-keymon.py" /usr/local/bin/aow-keymon.py
  install -m 0644 "$HERE/aow-keymon.service" /etc/systemd/system/aow-keymon.service
  # The updater behind the System Update page, and the key update packages must be signed with.
  install -d "$LIB" /var/lib/aow-hat/update
  install -m 0755 "$HERE/aow-hat-update" "$LIB/aow-hat-update"
  install -m 0644 "$HERE/update-key.pem" "$LIB/update-key.pem"
  install -m 0644 "$HERE/aow-hat-update.service" /etc/systemd/system/aow-hat-update.service
  # The firmware's CAN brand files, for the CAN upload page.
  install -d /usr/share/aow-hat/can-config
  install -m 0644 "$HERE"/can-config/*.json /usr/share/aow-hat/can-config/
  install -d /etc/aow-hat
  # Options that belong to this unit, not to the software: never overwritten by an update.
  if [ ! -f /etc/aow-hat/daemon.env ]; then
    cat > /etc/aow-hat/daemon.env <<'ENV'
# Extra aow-hatd options for this unit. Kept across updates.
# --adc-ref: the measured 5 V on J3 pin 3 (5V_MAIN), the ADC reference.
AOW_HATD_OPTS=--adc-ref 5.0
ENV
  fi
  if [ ! -f /etc/aow-hat/linkd.env ]; then
    cat > /etc/aow-hat/linkd.env <<'ENV'
# Extra aow-linkd options for this unit. Kept across updates.
# It listens on 127.0.0.1 (AgOpenWeb on this unit) unless the ISOBUS page lets tablets on the
# network connect: that writes network=1 to /etc/aow-hat/linkd.conf, the same as "--listen 0.0.0.0"
# here. Anyone who can reach port 2323 can then put frames on the implement's bus, so only on a
# network that is the user's own. An option here wins over linkd.conf.
# "--can IF" if the ISOBUS channel is not CAN2 (hatcan2).
AOW_LINKD_OPTS=
ENV
  fi

  # Boot configuration for the HAT: overlay, config.txt block, CAN interface names.
  # The overlay is compiled here when dtc is present, else aow-hat.dtbo next to this script.
  reboot_needed=no
  dts="$HERE/../boards/hat/aow-hat-overlay.dts"
  dtbo="$(mktemp)"
  if [ -f "$HERE/aow-hat.dtbo" ]; then
    cp "$HERE/aow-hat.dtbo" "$dtbo"
  elif command -v dtc >/dev/null && [ -f "$dts" ]; then
    dtc -@ -q -I dts -O dtb -o "$dtbo" "$dts"
  else
    echo "no aow-hat.dtbo next to install.sh and no dtc to build it (apt install device-tree-compiler)" >&2; exit 1
  fi
  if ! cmp -s "$dtbo" /boot/firmware/overlays/aow-hat.dtbo; then
    install -m 0644 "$dtbo" /boot/firmware/overlays/aow-hat.dtbo
    reboot_needed=yes
  fi
  rm -f "$dtbo"
  install -m 0644 "$HERE/80-aow-hat-can.rules" /etc/udev/rules.d/80-aow-hat-can.rules
  # The HAT's block in config.txt: added the first time, replaced when a new version changes it.
  cfg=/boot/firmware/config.txt
  if [ "$(sed -n '/^# --- AOW HAT/,/^# --- end AOW HAT/p' "$cfg")" != "$(cat "$HERE/config.txt.hat")" ]; then
    [ -f "$cfg.pre-hat" ] || cp "$cfg" "$cfg.pre-hat"
    tmp="$(mktemp)"
    sed '/^# --- AOW HAT/,/^# --- end AOW HAT/d' "$cfg" > "$tmp"
    cat "$HERE/config.txt.hat" >> "$tmp"
    cat "$tmp" > "$cfg"
    rm -f "$tmp"
    reboot_needed=yes
  fi
  # The PREEMPT_RT kernel (apt install linux-image-rpi-v8-rt), if it is there and not selected.
  if [ -f /boot/firmware/kernel8_rt.img ] && ! grep -q '^kernel=kernel8_rt.img' "$cfg"; then
    echo "kernel=kernel8_rt.img" >> "$cfg"
    reboot_needed=yes
  fi
  systemctl disable hciuart 2>/dev/null || true
  systemctl daemon-reload
  systemctl enable aow-hatd.service aow-keymon.service
  systemctl restart aow-keymon.service
  systemctl restart aow-hatd.service  # a reinstall must run the new binary
  echo "HAT daemon installed and started."
  case "$gateway" in
    yes) systemctl enable aow-linkd.service; systemctl restart aow-linkd.service; echo "AOW link gateway enabled and started." ;;
    no) systemctl disable --now aow-linkd.service 2>/dev/null || true
        rm -f /etc/avahi/services/aow-linkd.service  # its announcement (aow-hatd writes it)
        echo "AOW link gateway disabled." ;;
    *) systemctl try-restart aow-linkd.service ;;  # running: run the new binary
  esac
  # AgOpenWeb, when the bundle carries it: only when its files differ from /opt/agopenweb, so an
  # update that changes only the HAT software does not restart the app. Its installer keeps the
  # app's data (/home/agopenweb) and the copy it replaces (/opt/agopenweb.old).
  # /run/aow-hat-app-changed tells the updater the app was touched: it checks the new one runs,
  # and on a rollback puts the old one back.
  rm -f /run/aow-hat-app-changed
  if [ "$app" = yes ] && [ -f "$HERE/agopenweb-linux-arm64.tar.gz" ]; then
    app_version="$(sed -n 's/^agopenweb=//p' "$HERE/VERSION")"
    if [ "$(sed -n 's/^agopenweb_tree=//p' "$HERE/VERSION")" = "$("$HERE/aow-hat-app-tree" /opt/agopenweb)" ]; then
      echo "AgOpenWeb $app_version is already installed."
    else
      touch /run/aow-hat-app-changed
      app_tmp="$(mktemp -d /var/tmp/aow-hat-app.XXXXXX)"
      tar --no-same-owner -xzf "$HERE/agopenweb-linux-arm64.tar.gz" -C "$app_tmp"
      if ! "$app_tmp/agopenweb-linux-arm64/install.sh" --arch arm64 --from "$app_tmp/agopenweb-linux-arm64/app"; then
        rm -rf "$app_tmp"
        echo "AgOpenWeb $app_version could not be installed" >&2
        exit 1
      fi
      rm -rf "$app_tmp"
      echo "AgOpenWeb $app_version installed and started."
    fi
  fi
  if [ "$reboot_needed" = yes ]; then
    touch /run/aow-hat-reboot-needed
    echo "Boot files changed: reboot to load the HAT overlays and the RT kernel."
  fi
  # Keep this bundle as "current" and the one before as "previous" (the updater's rollback).
  if [ "$record" = yes ] && [ -f "$HERE/VERSION" ] && [ "$HERE" != "$LIB/current" ]; then
    rm -rf "$LIB/previous"
    [ -d "$LIB/current" ] && mv "$LIB/current" "$LIB/previous"
    cp -a "$HERE" "$LIB/current"
  fi
else
  if systemctl list-unit-files aow-hatd.service >/dev/null 2>&1; then
    systemctl disable --now aow-hatd.service 2>/dev/null || true
  fi
  if systemctl list-unit-files aow-linkd.service >/dev/null 2>&1; then
    systemctl disable --now aow-linkd.service 2>/dev/null || true
  fi
  rm -f /etc/avahi/services/aow-linkd.service /etc/avahi/services/aow-hat-pages.service
  echo "No HAT: daemon left disabled. AgOpenWeb will use the AiO board on the network."
fi
echo "Choice saved in $CONF. Run this script again to change it."
