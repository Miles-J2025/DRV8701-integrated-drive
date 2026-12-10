#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
C='车载电驱_v1.6.0_Keil5'
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for pulse in 0 1; do
  cc -std=c99 -Wall -Wextra -Werror -pedantic -DAPP_V17_ENABLE_CAL_PULSE="$pulse" \
    -Itests/a/stubs -I"$C/Config/Inc" -I"$C/Services/Inc" -I"$C/BSP/Inc" -I"$C/Devices/Inc" \
    tests/a/test_control.c "$C/Services/Src/vehicle_control.c" "$C/Services/Src/motor_control.c" \
    "$C/Services/Src/communication.c" "$C/Services/Src/fault_manager.c" "$C/BSP/Src/bsp_input.c" \
    -o "$tmp/test"
  for case in boot boot_key arm_reject link key_overflow fault_between limits mix reverse overrun calibration cli radio wrap save_later; do
    "$tmp/test" "$case"
  done
done
