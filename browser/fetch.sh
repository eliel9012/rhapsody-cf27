#!/bin/sh
# Run on the modern computer: download Links, zlib, libpng and libjpeg, check
# them and unpack them.  usage: browser/fetch.sh DIR   (DIR: a new, empty one)
# DIR then also has what build.sh needs from this folder, ready to be sent to
# Rhapsody.
set -e
[ $# -eq 1 ] || { echo "usage: $0 dir"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
cd "$1"
curl -fsSLO http://links.twibright.com/download/links-2.30.tar.bz2
curl -fsSLO https://zlib.net/fossils/zlib-1.4.tar.gz
curl -fsSLO https://download.sourceforge.net/libpng/libpng-1.6.59.tar.gz
curl -fsSLO https://ijg.org/files/jpegsrc.v10.tar.gz
# zlib's checksum is the one published on zlib.net; the others are those
# seen on 2026-12-22.
shasum -a 256 -c "$here/SHA256SUMS"
for f in *.tar.*; do tar xf "$f"; done
python3 -I "$here/app/xpm2tiff.py" links-2.30/links-48x48.xpm Links.tiff
