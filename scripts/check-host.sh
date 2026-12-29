#!/usr/bin/env bash
set -Eeuo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
make -C ui check
for src in ui/test_*.cpp; do
 name="$(basename "$src" .cpp)"
 g++ -std=c++17 -O2 -Wall -Wextra -Werror "$src" -ldl -pthread -o "build/host/$name"
 if [[ "$name" == test_canly_stat_abi ]]; then
  fixture="$(mktemp -d)"
  mkfifo "$fixture/fifo"
  ln -s fifo "$fixture/link"
  "build/host/$name" "$fixture/fifo" "$fixture/link" "$fixture"
  rm -rf "$fixture"
 else
  "build/host/$name"
 fi
done
for src in receiver/test_*.c; do
 name="$(basename "$src" .c)"
 gcc -std=gnu11 -O2 -Wall -Wextra -Werror "$src" -lm -o "build/host/$name"
 (cd receiver && "../build/host/$name")
done
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Iui receiver/test_cluster_pipe.cpp -o build/host/test_cluster_pipe
build/host/test_cluster_pipe
gcc -std=gnu11 -O2 -Wall -Wextra -Werror receiver/slda_gsusb_rx_dash_cluster.c -lm -o build/host/usb-hud-receiver
build/host/usb-hud-receiver --selftest
