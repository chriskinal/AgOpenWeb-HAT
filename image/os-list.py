#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The AgOpenWeb-HAT contributors
"""Writes a Raspberry Pi Imager repository (os_list) with the AOW HAT card image in it.

    os-list.py --os-json aow-hat-X.Y.Z-arm64.os.json --url URL --version X.Y.Z --agopenweb V

--os-json is the image's Imager fields as pi-gen writes them (sizes and checksums of the image
and of its download); --url is where Imager downloads the .img.xz from. The list goes to stdout.

Imager takes it as its repository (Imager 2.x: App Options, Content Repository; or
rpi-imager --repo URL). init_format cloudinit-rpi is stock Pi OS's: Imager writes its settings
(user, Wi-Fi, hostname, SSH, locale) for cloud-init to apply at the first boot. "pi4-64bit" is
Imager's tag for the Raspberry Pi 4 family, CM4 included. A repository names its own devices
(Imager's first step lists only those): here the one the HAT fits, chosen already.
"""
import argparse
import json
import sys

ICON = ("https://raw.githubusercontent.com/AgOpenGPS-Official/AgOpenWeb/main/"
        "Platforms/AgOpenWeb.Android/Resources/mipmap-mdpi/icon.png")
WEBSITE = "https://github.com/chriskinal/AgOpenWeb-HAT"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--os-json", required=True)
    ap.add_argument("--url", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--agopenweb", required=True)
    a = ap.parse_args()
    with open(a.os_json) as f:
        img = json.load(f)
    entry = {
        "name": "AgOpenWeb HAT",
        "description": (f"For a Pi 4B or CM4 with the AOW HAT: Raspberry Pi OS Lite "
                        f"(Trixie, 64-bit), AOW HAT "
                        f"{a.version} and AgOpenWeb {a.agopenweb}"),
        "icon": ICON,
        "website": WEBSITE,
        "url": a.url,
        "extract_size": img["extract_size"],
        "extract_sha256": img["extract_sha256"],
        "image_download_size": img["image_download_size"],
        "image_download_sha256": img["image_download_sha256"],
        "release_date": img["release_date"],
        "init_format": "cloudinit-rpi",
        "devices": ["pi4-64bit"],
    }
    device = {
        "name": "Raspberry Pi 4",
        "tags": ["pi4-64bit"],
        "default": True,
        "icon": "https://downloads.raspberrypi.com/imager/icons/RPi_4.png",
        "description": "Raspberry Pi 4 Model B or Compute Module 4, with the AOW HAT",
        "matching_type": "inclusive",
        "capabilities": [],
    }
    json.dump({"imager": {"devices": [device]}, "os_list": [entry]}, sys.stdout, indent=2)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
