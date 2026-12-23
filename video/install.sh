#!/bin/sh
# Install the driver and make it the active display driver.  Run as root
# in this directory, after "make".  "sh install.sh remove" undoes it.
#
# If the screen is unusable or the system panics after installing: at the
# "boot:" prompt type -s, then
#     /sbin/fsck -y
#     /sbin/mount -w /
#     sh /usr/local/src/video/install.sh remove
#     sync; exit
# Typing config=Default at "boot:" also starts with the plain VGA driver.
D=/private/Drivers/i386
N=VBEDisplayDriver
S=$D/System.config/Instance0.table
[ -f $S.novbe ] || cp $S $S.novbe
active() { sed -n 's/^"Active Drivers" *= *"\(.*\)";/\1/p' $1; }
display() {	# is driver $1 a display driver?
    f=`sed -n 's/^"Family" *= *"\(.*\)";.*/\1/p' $D/$1.config/Default.table 2>/dev/null`
    [ "$f" = Display ]
}
if [ "$1" = remove ]; then
    # put the old display driver back, and leave all the others alone
    old=
    for d in `active $S.novbe`; do
	[ $d != $N ] && display $d && old=$d
    done
    sed "/^\"Active Drivers\"/s/$N/$old/" $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
    rm -f /tmp/sys.$$ $S.novbe
    grep Active $S
    sync
    exit
fi
[ -f ${N}_reloc ] || { echo "run make first"; exit 1; }
mkdir -p $D/$N.config/English.lproj
cp ${N}_reloc $D/$N.config/
cp config/Default.table $D/$N.config/Default.table
cp config/Default.table $D/$N.config/Instance0.table
cp config/Localizable.strings $D/$N.config/English.lproj/
# replace every other display driver in "Active Drivers" with this one
out=
for d in `active $S`; do
    display $d || [ $d = $N ] || out="$out$d "
done
sed "/^\"Active Drivers\"/s/=.*/= \"$out$N\";/" $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
rm -f /tmp/sys.$$
grep Active $S
sync
