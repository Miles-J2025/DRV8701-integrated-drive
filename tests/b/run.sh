#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
car="$root/车载电驱_v1.6.0_Keil5"
host="$root/tests/b/host"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
"${CC:-gcc}" -std=c99 -Wall -Wextra -Werror -g -fsanitize=undefined -fno-sanitize-recover=all \
  -I"$host" -I"$car/Config/Inc" -I"$car/Services/Inc" -I"$car/BSP/Inc" -I"$car/Devices/Inc" \
  "$host/test_data.c" "$car/Services/Src/parameters.c" "$car/BSP/Src/bsp_encoder.c" \
  "$car/Services/Src/power_monitor.c" "$car/Devices/Src/ina3221.c" -o "$tmp/b_test"
"$tmp/b_test"
