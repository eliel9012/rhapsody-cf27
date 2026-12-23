#!/bin/sh
# Run on the modern computer: download Dropbear and check it.
# usage: ssh/fetch.sh DIR     (DIR: a new, empty directory)
set -e
[ $# -eq 1 ] || { echo "usage: $0 dir"; exit 2; }
V=2026.95
B=https://matt.ucc.asn.au/dropbear/releases
mkdir -p "$1"
cd "$1"
curl -fsSO $B/dropbear-$V.tar.bz2
# SHA-256 from the signed SHA256SUM.asc of the release site; the signature
# was checked with key F734 7EF2 EE2E 07A2 6762  8CA9 4493 1494 F29C 6773.
echo "931b8ed5e8f5493951af656bf0e52164e7cc49a073f8942fabb580472680ad36  dropbear-$V.tar.bz2" |
	shasum -a 256 -c -
