#!/bin/bash -e
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The AgOpenWeb-HAT contributors
#
# Installs the AOW HAT release bundle (image/build.sh puts it in files/) in the image, as on a
# unit: its install.sh, in image mode, with AgOpenWeb's HAT build. /var/tmp, not /tmp: pi-gen
# mounts a tmpfs over the chroot's /tmp.
bundle="$(ls files/aow-hat-*-linux-arm64.tar.gz)"
dir="${ROOTFS_DIR}/var/tmp/aow-hat-bundle"
rm -rf "${dir}"
install -d "${dir}"
tar --no-same-owner -xzf "${bundle}" -C "${dir}"
on_chroot <<- CHROOT
	cd /var/tmp/aow-hat-bundle
	./install.sh --image
CHROOT
rm -rf "${dir}"
