#!/bin/sh
# Send a folder to /usr/local/src in the guest, over the emulated network.
# usage: leva.sh FOLDER WEBROOT     (WEBROOT is served on 127.0.0.1:8127)
set -e
n=$(basename "$1")
COPYFILE_DISABLE=1 tar --format ustar -cf "$2/$n.tar" -C "$(dirname "$1")" "$n"
exec python3 "$(dirname "$0")/sh.py" -s "${SOCK:-/tmp/cf27.sock}" "mkdir -p /usr/local/src && cd /usr/local/src && /usr/local/bin/pega.pl 10.0.2.2 8127 /$n.tar /tmp/$n.tar && tar xf /tmp/$n.tar"
