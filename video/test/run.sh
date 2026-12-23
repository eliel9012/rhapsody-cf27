#!/bin/sh
# Host tests (macOS; the flag test runs as x86_64, under Rosetta).
cd "$(dirname "$0")" || exit 1
T=${TMPDIR:-/tmp}
cc -arch x86_64 -mno-red-zone -std=gnu89 -O1 -o "$T/rm86_flags" flags_x86.c ../rm86.c &&
"$T/rm86_flags" &&
cc -std=gnu89 -O1 -o "$T/vbe_host" vbe_host.c ../vbe.c ../neomagic.c ../rm86.c &&
"$T/vbe_host"
