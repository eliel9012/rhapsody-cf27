#!/bin/sh
# Build and install the sound driver.  Run as root inside DR2, in this folder.
# usage: sh install.sh           sh install.sh remove
D=/private/Drivers/i386
N=YMFAudio
S=$D/System.config/Instance0.table
[ -f $S.pre-sound ] || cp $S $S.pre-sound || exit 1
if [ "$1" = remove ]; then
	sed "/\"Active Drivers\"/s/ $N//" $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
else
	make || exit 1
	mkdir -p $D/$N.config/English.lproj
	cp ${N}_reloc Default.table $D/$N.config/
	cp Default.table $D/$N.config/Instance0.table
	cp Localizable.strings $D/$N.config/English.lproj/
	grep "\"Active Drivers\".*$N" $S >/dev/null || {
		sed "/\"Active Drivers\"/s/\";\$/ $N\";/" $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
	}
fi
rm -f /tmp/sys.$$
grep '"Active Drivers"' $S
sync
echo "restart to apply"
