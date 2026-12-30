#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The AgOpenWeb-HAT contributors
#
# Builds the AOW HAT's card image from a release bundle: Raspberry Pi OS Lite (Trixie, 64-bit)
# made by pi-gen, the tool that makes Pi OS itself, with one more stage (image/stage-aow) that
# runs the bundle's install.sh in the image (the RT kernel, the HAT's boot files, aow-hatd and
# its services, AgOpenWeb's HAT build). It is flashed with Raspberry Pi Imager, whose settings
# (user, Wi-Fi, hostname, SSH) cloud-init applies at first boot as on stock Pi OS.
#
#   image/build.sh --bundle dist/aow-hat-X.Y.Z-linux-arm64.tar.gz [--out dist] [--url BASE]
#
# Writes to --out (default dist/):
#   aow-hat-X.Y.Z-arm64.img.xz            the image
#   aow-hat-X.Y.Z-arm64.os.json           its Imager fields (sizes, checksums), from pi-gen
#   aow-hat-os-list.json                  an Imager repository listing it, when --url is given:
#                                         BASE is where the .img.xz will be downloaded from
#                                         (image/os-list.py)
#
# Needs Docker (OrbStack on the Mac) that runs privileged containers; arm64 builds natively,
# x64 through qemu (slower). pi-gen is fetched at PIGEN_COMMIT, below, into --work (default
# build/image), reused across builds. A build takes 20-40 minutes and about 10 GB in Docker.
set -euo pipefail

# pi-gen's arm64 branch (Pi OS 64-bit), pinned: move it to pick up Pi OS changes.
PIGEN_REPO=https://github.com/RPi-Distro/pi-gen.git
PIGEN_COMMIT=ac7da68984dee90bee0e581a3dd2af067ec824bd

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bundle=""
out="$REPO/dist"
work="$REPO/build/image"
url=""
while [ $# -gt 0 ]; do
  case "$1" in
    --bundle) bundle="$2"; shift 2 ;;
    --out) out="$2"; shift 2 ;;
    --work) work="$2"; shift 2 ;;
    --url) url="$2"; shift 2 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
done
[ -f "$bundle" ] || { echo "--bundle: a release bundle, aow-hat-X.Y.Z-linux-arm64.tar.gz" >&2; exit 2; }
bundle="$(cd "$(dirname "$bundle")" && pwd)/$(basename "$bundle")"
case "$(basename "$bundle")" in
  aow-hat-*-linux-arm64.tar.gz) ;;
  *) echo "--bundle: expected aow-hat-X.Y.Z-linux-arm64.tar.gz, got $(basename "$bundle")" >&2; exit 2 ;;
esac
meta="$(tar -xzOf "$bundle" ./VERSION)"
version="$(sed -n 's/^version=//p' <<<"$meta")"
app="$(sed -n 's/^agopenweb=//p' <<<"$meta")"
[ -n "$version" ] || { echo "$bundle has no VERSION" >&2; exit 1; }
[ -n "$app" ] || { echo "$bundle carries no AgOpenWeb: a card image needs a release bundle (package.sh --agopenweb)" >&2; exit 1; }
tar -xzOf "$bundle" ./install.sh | grep -q -- '--image)' ||
  { echo "$bundle's install.sh has no --image: a bundle made before card images can't make one" >&2; exit 1; }

name="aow-hat-$version-arm64"
mkdir -p "$out" "$work"
out="$(cd "$out" && pwd)"

# pi-gen at its pin, with nothing left from the last build's stage.
pg="$work/pi-gen"
[ -d "$pg/.git" ] || git clone -q --no-checkout "$PIGEN_REPO" "$pg"
if ! git -C "$pg" cat-file -e "$PIGEN_COMMIT^{commit}" 2>/dev/null; then
  git -C "$pg" fetch -q origin arm64
fi
git -C "$pg" checkout -q -f "$PIGEN_COMMIT"
git -C "$pg" clean -q -fdx

# Our stage, with the bundle in it; stage2 (Lite) is built but not exported.
cp -R "$REPO/image/stage-aow" "$pg/stage-aow"
install -d "$pg/stage-aow/00-aow-hat/files"
cp "$bundle" "$pg/stage-aow/00-aow-hat/files/"
touch "$pg/stage2/SKIP_IMAGES"

cat > "$pg/config" <<EOF
IMG_NAME=aow-hat
IMG_FILENAME=$name
ARCHIVE_FILENAME=$name
PI_GEN_RELEASE="AOW HAT $version, AgOpenWeb $app"
RELEASE=trixie
STAGE_LIST="stage0 stage1 stage2 stage-aow"
DEPLOY_COMPRESSION=xz
COMPRESSION_LEVEL=6
TARGET_HOSTNAME=agopenweb
CONTAINER_NAME=aow-hat-pigen
EOF

# A container left by a failed build would stop this one.
docker rm -v aow-hat-pigen >/dev/null 2>&1 || true
# pi-gen reads config from its own folder (build-docker.sh's -c is rewritten with a GNU sed
# pattern that the Mac's sed leaves alone).
(cd "$pg" && ./build-docker.sh)
docker rm -v aow-hat-pigen >/dev/null 2>&1 || true

for f in "$name.img.xz" "$name.os.json"; do
  [ -f "$pg/deploy/$f" ] || { echo "pi-gen made no $f (see $pg/deploy/build.log)" >&2; exit 1; }
  cp "$pg/deploy/$f" "$out/$f"
done
cp "$pg/deploy/build.log" "$out/$name.build.log" 2>/dev/null || true
echo "Image: $out/$name.img.xz"
if [ -n "$url" ]; then
  python3 "$REPO/image/os-list.py" --os-json "$out/$name.os.json" --url "${url%/}/$name.img.xz" \
    --version "$version" --agopenweb "$app" > "$out/aow-hat-os-list.json"
  echo "Imager repository: $out/aow-hat-os-list.json"
fi
