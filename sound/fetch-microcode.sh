#!/bin/sh
# Download the Yamaha DSP microcode header from OpenBSD (run on a machine
# with a current TLS, not in DR2).  It is not part of this repository.
set -e
cd "$(dirname "$0")"
URL=https://raw.githubusercontent.com/openbsd/src/master/sys/dev/microcode/yds/yds_hwmcode.h
SUM=$(shasum -a 256 /dev/null >/dev/null 2>&1 && echo shasum -a 256 || echo sha256sum)
mkdir -p microcode
curl -fsSL -o microcode/yds_hwmcode.h.new "$URL"
echo "42665dce8c2049c74a98a6011c660d6924fc183d154bd136395d1caa703f46c3  microcode/yds_hwmcode.h.new" | $SUM -c - || {
	rm -f microcode/yds_hwmcode.h.new
	echo "the file changed upstream; check it before using it" >&2
	exit 1
}
mv microcode/yds_hwmcode.h.new microcode/yds_hwmcode.h
