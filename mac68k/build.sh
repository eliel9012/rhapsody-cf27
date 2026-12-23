#!/bin/sh
# Builds Basilisk II (the 68k Mac) on Rhapsody DR2.
#	build.sh SRC OUT [install]      SRC: BasiliskII/src with patches/ applied
SRC=$1; OUT=$2
HERE=`cd \`dirname $0\` && pwd`
[ -f "$SRC/main.cpp" ] || { echo "usage: build.sh BasiliskII/src out"; exit 1; }
mkdir -p $OUT; cd $OUT || exit 1
F="-DX86_ASSEMBLY -DNO_STD_NAMESPACE -DRHAPSODY -I$OUT -I$HERE/src -I$SRC/include -I$SRC/uae_cpu -I$SRC/uae_cpu/fpu"
# No -fomit-frame-pointer: the DR2 compiler then reads arguments from the wrong place
O=-O2
run() { echo "$*" | sed 's/.* //'; "$@" || exit 1; }
if [ ! -f cpuemu.cpp ]; then
	run cc $F -o build68k $SRC/uae_cpu/build68k.c
	./build68k < $SRC/uae_cpu/table68k > cpudefs.cpp
	run cc $F -c $SRC/uae_cpu/readcpu.cpp cpudefs.cpp
	run cc $F -c $SRC/uae_cpu/gencpu.c
	run cc -o gencpu gencpu.o readcpu.o cpudefs.o
	./gencpu || exit 1
fi
for n in 1 2 3 4 5 6 7 8; do
	[ -f cpuemu$n.o ] || run cc $F $O -DPART_$n -o cpuemu$n.o -c cpuemu.cpp
done
# Copied, or they would take sysdeps.h from the Unix folder
for f in timer prefs xpram user_strings; do
	cmp -s $SRC/Unix/${f}_unix.cpp ${f}_unix.cpp || cp $SRC/Unix/${f}_unix.cpp .
done
for f in $OUT/cpustbl.cpp $SRC/uae_cpu/newcpu.cpp $SRC/uae_cpu/basilisk_glue.cpp $SRC/uae_cpu/fpu/fpu_uae.cpp \
    $SRC/main.cpp $SRC/adb.cpp $SRC/audio.cpp $SRC/cdrom.cpp $SRC/disk.cpp $SRC/emul_op.cpp $SRC/ether.cpp \
    $SRC/macos_util.cpp $SRC/prefs.cpp $SRC/prefs_items.cpp $SRC/rom_patches.cpp $SRC/rsrc_patches.cpp \
    $SRC/scsi.cpp $SRC/serial.cpp $SRC/slot_rom.cpp $SRC/sony.cpp $SRC/timer.cpp $SRC/user_strings.cpp \
    $SRC/video.cpp $SRC/xpram.cpp \
    $OUT/timer_unix.cpp $OUT/xpram_unix.cpp $OUT/prefs_unix.cpp $OUT/user_strings_unix.cpp \
    $SRC/dummy/clip_dummy.cpp \
    $SRC/dummy/prefs_editor_dummy.cpp $SRC/dummy/scsi_dummy.cpp $SRC/dummy/serial_dummy.cpp \
    $HERE/src/main_rhapsody.cpp $HERE/src/video_rhapsody.cpp $HERE/src/sys_rhapsody.cpp $HERE/src/ether_rhapsody.cpp $HERE/src/audio_rhapsody.cpp \
    $HERE/src/rh_window.m $HERE/src/rh_sound.m $SRC/slirp/*.c; do
	case $f in */slirp/*) I=-I$SRC/slirp; o=`basename $f .c`.o; [ $o -nt $HERE/src/config.h ] 2>/dev/null || rm -f $o;; *) I=;; esac
	o=`basename $f | sed 's/\.[a-z]*$/.o/'`
	objs="$objs $o"
	[ $o -nt $f ] 2>/dev/null || { echo $o; cc $I $F $O -o $o -c $f || bad="$bad $o"; }
done
[ -z "$bad" ] || { echo "failed:$bad"; exit 1; }
# The Workspace only opens programs that carry their icon in an __ICON segment
printf 'F\tMac68k.app\tMac68k\tapp\nF\tMac68k\tMac68k\tapp\n' > Mac68k.iconheader
run cc -o Mac68k $objs cpudefs.o readcpu.o cpuemu[1-8].o -framework SoundKit -framework AppKit -framework Foundation \
    -sectcreate __ICON __header Mac68k.iconheader -sectcreate __ICON app $HERE/Mac68k.tiff -segprot __ICON r r
A=$OUT/Mac68k.app
mkdir -p $A/Resources
cp Mac68k $A/ && cp $HERE/Info-nextstep.plist $HERE/Mac68k.tiff $A/Resources/ || exit 1
[ "$3" = install ] && { rm -rf /Local/Applications/Mac68k.app; cp -r $A /Local/Applications/ || exit 1; }
echo built $A
