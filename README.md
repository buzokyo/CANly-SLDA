# CANly-SLDA

A one-time native application development reference for the Bosch Suzuki SLDA
infotainment system (Linux on i.MX6). This repository is intended for independent
developers who want to build their own applications, not as an official CANly
release or a replacement for the factory firmware.

<img src="screenshots/development-hud.jpg" alt="CANly running on a development SLDA" width="560">

*Photo of the private development HUD on a real Suzuki Vitara. The public
snapshot is a separate, older source baseline with simplified artwork and
without private navigation, speech, calibration or installation resources.
This is not a screenshot of the precise public build.*

## What is here

- Native C++ UI, Wayland/ILM/ScreenBroker interaction, EGL and SHM rendering,
  touchscreen handling, passive evdev steering-wheel key monitoring.
- A simple graphical `--hello` mode and the more advanced CANly dashboard
  source as a development reference.
- Passive 500 kbit/s CAN receiver for compatible gs_usb USB adapters, with
  hardware listen-only capability checked before receiving. Adapter firmware
  is not distributed here.
- Example systemd service and isolated launcher; existing OEM services and
  applications are not replaced.
- Host tests, cross-compilation scripts and documentation.

## Compatibility

The original integration was developed on a Bosch Suzuki SLDA in a Vitara LY.
The inspected original SOP10 Linux userspace uses ARM EABI5, glibc 2.18 and a
legacy Wayland API. Other firmware versions can have different libraries,
compositor behavior, client identities or SSH authorization settings.
The public snapshot has not been installed or tested on a physical SLDA.

On the development unit, SSH access was factory-provided through compatible
ASIX USB Ethernet hardware. No rooting exploit or modified firmware was
required. A different unit may have its SSH/root access disabled. Use only a
device you own or are authorized to work on. Do not expose its SSH service to
untrusted networks.

## Start here

1. Read [Build and compatibility](docs/BUILD.md).
2. Run the offline tests: `bash scripts/check-host.sh`.
3. Build against your own legally obtained matching factory userspace.
4. Read [Application lifecycle and installation](docs/INSTALL.md) before
   running anything on the head unit; begin parked with a retained SSH session.
5. Use `--hello` to learn the application's rendering and lifecycle.
   In normal factory operation HOME returns to the OEM home screen; a
   deliberate steering-wheel MUTE hold requests the app again.

The code includes version-specific integration assumptions and historical
experiments. Do not use it as a safety-critical instrument, replace the
instrument cluster, or interact with it while driving. Unsupported firmware
or compositor calls can cause a black screen or reboot. Park before testing.

## Source and licensing

This is a standalone snapshot of original Project YFA code, offered as-is
under MIT. No development Git history, private telemetry, firmware images,
OEM fonts/libraries, proprietary audio, map data or modified OEM executables
are included. Obtain any required libraries from your own authorized firmware
and comply with their separate licenses. Suzuki, Bosch and any other third-party
marks belong to their respective owners. No affiliation or endorsement implied.
There is no commitment to sync this snapshot with ongoing private development.
