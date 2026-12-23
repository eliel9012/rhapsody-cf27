#!/bin/sh
# Build and install dhcpc. Then: rede.sh DRIVER TABLE dhcp HOSTNAME
cd `dirname $0` || exit 1
cc -O -Wall -o dhcpc dhcpc.c || exit 1
mkdir -p /usr/local/sbin
cp dhcpc /usr/local/sbin/dhcpc
sync
