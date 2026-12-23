#!/bin/sh
# Run as root inside DR2, in this folder, after "make".
# Copies the driver and adds it to the drivers loaded at boot.
# usage: sh install.sh           sh install.sh remove
S=/private/Drivers/i386/System.config/Instance0.table
[ -f $S.pre-usb ] || cp $S $S.pre-usb || exit 1
if [ "$1" = remove ]; then
	sed '/"Active Drivers"/s/ UHCIUSB//' $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
else
	make install || exit 1
	grep '"Active Drivers".*UHCIUSB' $S >/dev/null || {
		sed '/"Active Drivers"/s/";$/ UHCIUSB";/' $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
	}
fi
rm -f /tmp/sys.$$
grep '"Active Drivers"' $S
sync
