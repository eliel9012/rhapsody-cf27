#!/bin/sh
# Make another copy of the VM, to work on something without disturbing vm/cf27.
# usage: vm-clone.sh NAME      then: tools/vm-start.sh vm/NAME /tmp/NAME.sock
set -e
cd "$(dirname "$0")/.."
[ -n "$1" ] && [ ! -e "vm/$1" ] || { echo "usage: $0 NAME (vm/NAME must not exist)"; exit 1; }
mkdir "vm/$1"
cp vm/cf27/86box.cfg "vm/$1/"
cp -c vm/cf27/hd-dev.img "vm/$1/hd.img"
