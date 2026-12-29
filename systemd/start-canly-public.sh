#!/bin/sh
# Isolated example: never remount or edit OEM filesystems.
set -eu
umask 077
store=/var/opt/bosch/dynamic/canly-public
run_dir=/run/canly-public
[ ! -e "$store/disabled" ] || exit 0
[ -r "$store/canly-arm" ] || { echo 'Missing application binary' >&2; exit 1; }
[ -r "$store/config" ] || { echo 'Missing explicitly configured client ID and mode' >&2; exit 1; }
. "$store/config"
case "${CLIENT_ID:-}" in ''|*[!0-9]*) echo 'Set a verified unused CLIENT_ID' >&2; exit 1;; esac
case "${APP_MODE:-hello}" in hello) set -- --hello;; hud) set --;; *) exit 1;; esac
n=0
while [ ! -r /var/tmp/dbus_session.conf ]; do
 n=$((n+1)); [ "$n" -le 30 ] || exit 1; sleep 2
done
set -a
. /var/tmp/dbus_session.conf
set +a
[ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ] || exit 1
export XDG_RUNTIME_DIR=/tmp WAYLAND_DISPLAY=wayland-0
mkdir -p "$run_dir"
tmp="$run_dir/canly-arm.$$"
trap 'rm -f "$tmp"' 0
cp "$store/canly-arm" "$tmp"
chmod 700 "$tmp"
mv "$tmp" "$run_dir/canly-arm"
exec "$run_dir/canly-arm" "$@" --stage activate --client-id "$CLIENT_ID" --ilm-format 2 \
 --ack-unstable-ilm --ack-activation-reboot-risk --render egl --commit-destination-rectangle \
 --persistent --boot-hidden --evdev-coordinates
