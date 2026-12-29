# Application lifecycle and installation

This is source/reference code, not a ready-to-install package. The source
baseline is based on a privately developed HUD, but the public partition,
launcher, simplified artwork and hello mode are new. They have not been
validated on a physical SLDA. Test only while parked. Keep a separate working
SSH session and confirm the OEM home screen can be restored. Do not run the
private CANly and public example simultaneously: both interact with one
factory compositor.

## Start with passive probes

On a unit you own, establish authorized SSH access. In our original setup
the direct ASIX USB Ethernet interface was 172.17.0.1, with SSH supplied by
the factory firmware. Check firmware and permissions on your own device.
Use the read-only evdev and ScreenBroker probes before any graphical
activation. The OEM D-Bus session environment and Wayland socket vary by unit.

The built graphical app defaults to the inspect stage; it will not register
or activate a surface at that stage. Run a bounded test first. On our
development unit the session environment was supplied by
`/var/tmp/dbus_session.conf`, with `XDG_RUNTIME_DIR=/tmp` and
`WAYLAND_DISPLAY=wayland-0`. Verify rather than blindly assuming these
values. The default stage observes compositor globals and steering input.

## Optional independent service

The example keeps its state under `/var/opt/bosch/dynamic/canly-public/`
and copies only its own executable into `/run/canly-public/` at startup.
No changes to OEM executable files, partitions, firmware, or service units
are performed by the launcher. It does not remount a filesystem.

Once you have verified compatibility and rollback, transfer these files to the
public application directory above using SSH/SCP from your build host:

| Local artifact | SLDA name |
| --- | --- |
| build/arm/slda-mode-hello-ilm-arm | canly-arm |
| build/arm/usb-hud-receiver | usb-hud-receiver |
| systemd/start-canly-public.sh | start-canly-public.sh |
| systemd/config.example | config |

Edit `config`: choose an independently verified unused ScreenBroker client
identity. Do not copy IDs from another application or from examples without
checking. Keep `APP_MODE=hello` for the first test. The service starts hidden,
waits for an OEM D-Bus session, and uses a deliberate steering-wheel MUTE
hold (approximately 1.5 seconds) to request activation. HOME is handled by
the OEM system. If the system returns to OEM HOME, hold MUTE again to return
to the custom surface. Neither key is grabbed exclusively by this example.

Only if its manually tested launch works and service storage is writable on
your unit, install `systemd/canly-public.service` in an appropriate systemd
unit directory (normally `/etc/systemd/system/`). Confirm that the target
`late-services.target` exists on your firmware. Test manual start and stop
before enabling automatic boot:

```sh
systemctl daemon-reload
systemctl start canly-public.service
systemctl status canly-public.service
systemctl stop canly-public.service
```

If the parked manual test, OEM HOME restoration and restart work, the optional
boot setup is `systemctl enable canly-public.service`. The service is not
configured to restart automatically after a failure. Never remount or modify
an unknown OEM root filesystem merely to install this service.

To disable and stop:

```sh
systemctl disable canly-public.service
systemctl stop canly-public.service
touch /var/opt/bosch/dynamic/canly-public/disabled
```

The disabled marker blocks the launcher on future starts. Remove only this
example's own unit and files if uninstalling. If presentation fails, return to
OEM HOME and stop the process through the separate SSH session. A reboot may
be needed; do not repeatedly issue compositor operations blindly.

## HUD and data

Change the example config to `APP_MODE=hud` after validating hello mode.
Virtual Dash and its receiver START action are independent of the OEM
instrument cluster. Receiver data are limited to the supported Suzuki CAN
mapping, and calculated torque share is an estimate rather than a measurement.
The receiver requires hardware listen-only mode and does not send diagnostic
CAN messages. No voice assets are included; optional audio features will
not play as shipped. Optional local position and recording functionality is
not required for hello mode. Any recording created by a user may contain
their location, and should never be committed publicly.
