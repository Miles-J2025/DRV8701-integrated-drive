#!/bin/sh
# Linux host, no hardware. Nonzero exit when any safety assertion fails.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
c="$root/车载电驱_v1.6.0_Keil5"
h="$root/Handheld_F103/工程"
t="$root/tests/d/r1"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
failed=0
for pulse in 0 1; do
  printf '\nCAL_PULSE=%s\n' "$pulse"
  "${CC:-cc}" -std=c99 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all \
    -DAPP_V17_ENABLE_CAL_PULSE="$pulse" -I"$t/stubs" -I"$h/Core/Inc" -I"$h/Config/Inc" \
    -I"$c/Config/Inc" -I"$c/Services/Inc" -I"$c/BSP/Inc" \
    "$h/Core/Src/Rocker.c" "$h/Core/Src/Menu.c" "$c/Services/Src/vehicle_control.c" \
    "$c/Services/Src/parameters.c" "$t/joint.c" -o "$tmp/joint"
  for case in cal_fail dma_fail not_ready recover valid safety fault_between loss flash cal; do
    rc=0
    "$tmp/joint" "$case" || rc=$?
    printf 'case=%s exit=%s\n' "$case" "$rc"
    if [ "$rc" -ne 0 ]; then failed=1; fi
  done
done
exit "$failed"
