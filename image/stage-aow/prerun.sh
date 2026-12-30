#!/bin/bash -e
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The AgOpenWeb-HAT contributors
#
# pi-gen stage after stage2 (Pi OS Lite): starts from stage2's root filesystem.
if [ ! -d "${ROOTFS_DIR}" ]; then
	copy_previous
fi
