#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
H='Handheld_F103/工程'
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc -std=c99 -Wall -Wextra -Werror -pedantic -Itests/r2/host -I"$H/Core/Inc" -I"$H/Config/Inc" \
  tests/r2/test_handset.c "$H/Core/Src/Rocker.c" "$H/Core/Src/Menu.c" -o "$tmp/test_handset"
"$tmp/test_handset"
