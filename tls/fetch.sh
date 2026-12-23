#!/bin/sh
# Run on the modern computer: download BearSSL and Mozilla's CA bundle and
# check them.  usage: tls/fetch.sh DIR     (DIR: a new, empty directory)
set -e
[ $# -eq 1 ] || { echo "usage: $0 dir"; exit 2; }
mkdir -p "$1"
cd "$1"
curl -fsSO https://bearssl.org/bearssl-0.6.tar.gz
curl -fsSO https://curl.se/ca/cacert.pem
curl -fsSO https://curl.se/ca/cacert.pem.sha256
# bearssl.org publishes no checksum; this is the one seen on 2026-12-22.
echo "6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14  bearssl-0.6.tar.gz" |
	shasum -a 256 -c -
shasum -a 256 -c cacert.pem.sha256
