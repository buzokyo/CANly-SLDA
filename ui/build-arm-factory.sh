#!/usr/bin/env bash
# Cross-build ARM graphical prototypes against original SLDA glibc 2.18.
# Never touches head unit. Rejects binaries needing newer GLIBC / GLIBCXX.
set -Eeuo pipefail
cd "$(dirname "$0")"
ROOT="${SLDA_SYSROOT:-$HOME/slda-factory-sysroot}"
OUT="${SLDA_BUILD_DIR:-build-arm}"
CC="${SLDA_CXX:-arm-linux-gnueabi-g++}"
RE="${SLDA_READELF:-arm-linux-gnueabi-readelf}"
[[ -r "$ROOT/lib/libc.so.6" && -r "$ROOT/usr/lib/libstdc++.so" ]] || { echo "Missing factory libraries: $ROOT" >&2; exit 2; }
command -v "$CC" >/dev/null
command -v "$RE" >/dev/null
mkdir -p "$OUT"
COMMON=( -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti
  -D_GLIBCXX_USE_CXX11_ABI=0 -fno-stack-protector -fno-pie
  -U_TIME_BITS -U_FILE_OFFSET_BITS
  -I/usr/include/glib-2.0 -I/usr/lib/arm-linux-gnueabi/glib-2.0/include )
# Require ARM-specific glibconfig.h (gsize/ABI is 32-bit). Never use host x86-64 glibconfig.
[[ -r /usr/lib/arm-linux-gnueabi/glib-2.0/include/glibconfig.h ]] || {
  echo "Missing ARM glibconfig.h. Install armel GLib development headers:" >&2
  echo "  sudo dpkg --add-architecture armel && sudo apt update" >&2
  echo "  sudo apt install libglib2.0-dev:armel" >&2
  exit 4
}
[[ -r /usr/include/wayland-client.h ]] || { echo "Install libwayland-dev headers" >&2; exit 4; }
# Check *defined* dynamic exports, not imported UND references.
# awk reads the COMPLETE readelf stream. In a pipefail shell, grep -q
# exits on its first match and can SIGPIPE readelf, causing false failures.
for entry in \
 "usr/lib/libcairo.so.2:cairo_ft_font_face_create_for_ft_face" \
 "usr/lib/libcairo.so.2:cairo_font_face_status" \
 "usr/lib/libcairo.so.2:cairo_font_face_destroy" \
 "usr/lib/libcairo.so.2:cairo_image_surface_create_for_data" \
 "usr/lib/libcairo.so.2:cairo_surface_status" \
 "usr/lib/libcairo.so.2:cairo_surface_destroy" \
 "usr/lib/libcairo.so.2:cairo_surface_flush" \
 "usr/lib/libcairo.so.2:cairo_create" \
 "usr/lib/libcairo.so.2:cairo_status" \
 "usr/lib/libcairo.so.2:cairo_destroy" \
 "usr/lib/libcairo.so.2:cairo_set_font_face" \
 "usr/lib/libcairo.so.2:cairo_set_font_size" \
 "usr/lib/libcairo.so.2:cairo_set_source_rgb" \
 "usr/lib/libcairo.so.2:cairo_text_extents" \
 "usr/lib/libcairo.so.2:cairo_move_to" \
 "usr/lib/libcairo.so.2:cairo_show_text" \
 "usr/lib/libfreetype.so.6:FT_Init_FreeType" \
 "usr/lib/libfreetype.so.6:FT_New_Face" \
 "usr/lib/libfreetype.so.6:FT_Done_Face" \
 "usr/lib/libfreetype.so.6:FT_Done_FreeType"; do
  file="${entry%%:*}";symbol="${entry#*:}"
  [[ -r "$ROOT/$file" ]] || { echo "Missing factory font DSO: $ROOT/$file" >&2;exit 5; }
  if ! "$RE" -W --dyn-syms "$ROOT/$file" | awk -v wanted="$symbol" '
    $4=="FUNC" && $5=="GLOBAL" && $7!="UND" {
      name=$8
      sub(/@.*/,"",name)
      if(name==wanted)found=1
    }
    END {exit found?0:1}
  '; then
    echo "Factory font renderer lacks defined export: $file:$symbol" >&2
    exit 5
  fi
done
echo "Factory direct Cairo/FreeType symbol preflight PASS"
echo "Compiling ARM target objects (factory Wayland ABI, legacy C++ ABI)"
COMMON+=( -DSLDA_LEGACY_WAYLAND )
"$CC" -c factory_start.S -o "$OUT/factory_start.o"
"$CC" "${COMMON[@]}" -c main.cpp -o "$OUT/main.o"
"$CC" "${COMMON[@]}" -DSLDA_WITH_ILM -c main.cpp -o "$OUT/main-ilm.o"
"$CC" "${COMMON[@]}" -c screenbroker_probe.cpp -o "$OUT/probe.o"
"$CC" "${COMMON[@]}" -c evdev-touch-probe.cpp -o "$OUT/evdev-touch-probe.o"
link() {
  local output="$1" object="$2"; shift 2
  # No Debian crt1/crti/crtn: they are compiled against glibc 2.41, not factory 2.18.
  # Factory DSOs use GLIBC_PRIVATE between libc, ld.so and pthread; allow DSO
  # internal references at static link, then require runtime/QEMU validation.
  "$CC" -nostdlib -no-pie -Wl,-e,_start -Wl,--allow-shlib-undefined \
    -Wl,--dynamic-linker=/lib/ld-linux.so.3 \
    -Wl,-rpath-link,"$ROOT/usr/lib" -Wl,-rpath-link,"$ROOT/lib" \
    "$OUT/factory_start.o" "$object" \
    -L"$ROOT/usr/lib" -L"$ROOT/lib" \
    "$@" -lstdc++ -lm -ldl -lpthread -lgcc_s -lgcc -lc \
    -o "$output"
}
echo "Linking factory-compatible read-only evdev touch probe"
link "$OUT/slda-evdev-touch-probe-arm" "$OUT/evdev-touch-probe.o"
echo "Linking factory-compatible Wayland-only target"
link "$OUT/slda-mode-hello-arm" "$OUT/main.o" -lwayland-client
echo "Linking factory-compatible ScreenBroker probe"
link "$OUT/slda-screenbroker-probe-arm" "$OUT/probe.o" -lgio-2.0 -lgobject-2.0 -lglib-2.0
echo "Linking opt-in ILM + ScreenBroker display target"
link "$OUT/slda-mode-hello-ilm-arm" "$OUT/main-ilm.o" -lwayland-client -lgio-2.0 -lgobject-2.0 -lglib-2.0
python3 - "$ROOT" "$RE" "$OUT" <<'PY'
import re, subprocess, sys, pathlib
root, tool, out = sys.argv[1:]
def parse(v): return tuple(int(x) for x in v.split('.'))
ceilings = {'GLIBC': parse('2.18'), 'GLIBCXX': parse('3.4.19'), 'CXXABI': parse('1.3.7')}
failed=False
for p in sorted(pathlib.Path(out).glob('*-arm')):
 print('\n==',p,'==')
 header=subprocess.check_output([tool,'-h',str(p)],text=True)
 if 'ARM' not in header or 'ELF32' not in header:
  print('FAIL: not ELF32 ARM'); failed=True
 dyn=subprocess.check_output([tool,'-d',str(p)],text=True)
 versions=subprocess.check_output([tool,'--version-info',str(p)],text=True)
 for line in dyn.splitlines():
  if any(x in line for x in ('NEEDED','RPATH','RUNPATH')): print(line.strip())
 for family,ver in sorted(set(re.findall(r'\b(GLIBCXX|GLIBC|CXXABI)_([0-9]+(?:\.[0-9]+)+)',versions))):
  ceiling=ceilings[family]
  if parse(ver)>ceiling:
   print('FAIL: requires '+family+'_'+ver+' beyond factory '+'.'.join(map(str,ceiling)));failed=True
 if 'RUNPATH' in dyn or 'RPATH' in dyn:
  print('FAIL: unexpected runtime search path');failed=True
print('\nResult:', 'FAIL' if failed else 'ELF ABI check PASS; actual SLDA runtime is NOT validated')
sys.exit(1 if failed else 0)
PY

