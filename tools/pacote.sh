#!/bin/sh
# Run on the modern computer: gather everything Rhapsody needs in one file,
# downloading and checking the outside sources.  Copy it to DR2, then there:
#   mkdir -p /usr/local/src; cd /usr/local/src; tar xf /path/pacote.tar
#   sh guest/instalar-tudo.sh HOSTNAME
# usage: tools/pacote.sh DIR      (DIR: a new directory; makes DIR/pacote.tar)
set -e
[ $# -eq 1 ] && [ ! -e "$1" ] || { echo "usage: $0 DIR (must not exist)"; exit 2; }
repo=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$1/baixados" "$1/src"
out=$(cd "$1" && pwd)
sh "$repo/tls/fetch.sh" "$out/baixados/tls"
sh "$repo/ssh/fetch.sh" "$out/baixados/ssh"
sh "$repo/browser/fetch.sh" "$out/src/links-src"
[ -f "$repo/sound/microcode/yds_hwmcode.h" ] || sh "$repo/sound/fetch-microcode.sh"
rm -f "$out"/src/links-src/*.tar.*
tar xf "$out/baixados/tls/bearssl-0.6.tar.gz" -C "$out/src"
tar xf "$out/baixados/ssh/dropbear-2026.95.tar.bz2" -C "$out/src"
cp "$out/baixados/tls/cacert.pem" "$out/src/"
for d in guest net ppp usb video sound tls ssh browser; do cp -R "$repo/$d" "$out/src/"; done
# old tar: no extended headers, no Mac metadata
cd "$out/src" && COPYFILE_DISABLE=1 tar --format ustar -cf "$out/pacote.tar" *
ls -l "$out/pacote.tar"
