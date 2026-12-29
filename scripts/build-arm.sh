#!/usr/bin/env bash
set -Eeuo pipefail
cd "$(dirname "$0")/.."
: "${SLDA_SYSROOT:?Set SLDA_SYSROOT to your own extracted matching factory root filesystem}"
export SLDA_SYSROOT="$(realpath "$SLDA_SYSROOT")"
out="$(realpath -m "${1:-build/arm}")"
mkdir -p "$out"
SLDA_BUILD_DIR="$out" bash ui/build-arm-factory.sh
cc="${SLDA_CC:-arm-linux-gnueabi-gcc}"
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -static receiver/slda_gsusb_rx_dash_cluster.c -lm -o "$out/usb-hud-receiver"
# Receiver build matches the original static approach; check actual target kernel compatibility before use.
"${SLDA_READELF:-arm-linux-gnueabi-readelf}" -h "$out/usb-hud-receiver"
echo "ARM build complete; not vehicle validated: $out"
