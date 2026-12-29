# Public snapshot validation

Host-only: original test suite, synthetic NMEA fixtures, added standalone
test runner, receiver self-test and mock tests were run on Debian x86-64.
ARM cross-toolchain, matching factory sysroot and physical SLDA were not
available here, so ARM linkage, the new hello rendering mode, service startup
and hardware behavior have not been tested in this export.

The original private HUD had working systemd startup and MUTE/HOME switching;
the new public package is not identical to the private installed binary.
No private firmware images, extracted system libraries, captures, actual
position fixtures, machine paths or old commit history are included.
The public schematic replaces uncertain-origin AWD raster artwork.
