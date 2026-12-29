# Building

## Host checks

Use Linux (Debian or WSL) with a C/C++ compiler, make, Python 3, and standard
development headers. The host test suite also uses dynamically loaded
FreeType/Cairo and a DejaVu Sans font. A suitable Debian installation:

```sh
sudo apt install build-essential python3 pkg-config libcairo2 libfreetype6 fonts-dejavu-core
bash scripts/check-host.sh
```

This compiles and runs offline tests, including receiver replay, input key
state machines, dashboard state and model tests, and graphics mocks. No
vehicle, USB device or OEM files are accessed by these tests. A static receiver
self-test can run on a workstation. Host tests are not a substitute for ARM
ABI or real compositor validation.

## ARM cross-compile

Install ARM soft-float EABI tooling and compatible development headers:

```sh
sudo dpkg --add-architecture armel
sudo apt update
sudo apt install gcc-arm-linux-gnueabi g++-arm-linux-gnueabi binutils-arm-linux-gnueabi libwayland-dev libglib2.0-dev:armel
```

Provide your own legally obtained source root filesystem matching the SLDA
target, including preserved symlinks and shared library names under
`lib/` and `usr/lib/`. The supplied cross-build deliberately links against
that userspace rather than a modern Debian libc:

```sh
export SLDA_SYSROOT=/path/to/your/slda-factory-sysroot
bash scripts/build-arm.sh
```

The GUI build uses a custom ARM EABI start stub and legacy Wayland wrappers.
The build script validates the linked ELF ABI ceiling (GLIBC 2.18, GLIBCXX
3.4.19, CXXABI 1.3.7), no RPATH/RUNPATH, and matching Cairo/FreeType
exports. It does not download, bundle or extract OEM binaries for you.
Runtime ABI compatibility still needs verification against the target loader
in QEMU and on a parked test unit. The standalone CAN receiver is statically
cross-built; independently verify its target kernel compatibility.

Expected outputs in `build/arm/` include
`slda-mode-hello-ilm-arm`, `slda-screenbroker-probe-arm`,
`slda-evdev-touch-probe-arm`, and `usb-hud-receiver`.
Do not deploy x86 workstation outputs.

## Where to modify the application

- `ui/main.cpp`: `draw()` handles the visual layout. The `--hello` branch
  is a minimal drawing example. `setup()` and `show()` handle Wayland setup,
  registration, visibility and activation.
- `ui/screenbroker_activation.h`: independent ILM surface and OEM D-Bus
  integration. ScreenBroker request success alone does not guarantee visibility.
- `ui/egl_renderer.h`, `ui/canly_gpu_ui.h`: hardware graphics and rendering.
- `ui/key_logic.h`: passive key event state and long-hold detection.
- `ui/usb_can_ui.h`, `receiver/`: pipe-based receiver integration. The
  receiver is configured for VID:PID 1209:CA01, 500 kbit/s and its expected
  gs_usb firmware protocol; not all adapters implement the same features.
- `systemd/`: independently installed service and launcher examples.

The generated cluster background comes from `receiver/prepare-cluster-graphics.py`.
AWD artwork is a simple public schematic; the original private raster,
vehicle silhouettes, voice scripts and navigation runtime are not distributed.
Some optional functionality in the code is dormant without those materials.
