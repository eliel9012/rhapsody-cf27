#!/bin/bash
# usage: vm-start.sh VMDIR SOCKET   (86Box development build with AUTOMATION=ON)
cd "$(dirname "$0")/../$1" || exit 1
rm -f "$2"
exec "${BOX86:-$HOME/86box-dev/build/src/86Box.app/Contents/MacOS/86Box}" -N -P "$PWD" --automation "unix:$2" 86box.cfg
