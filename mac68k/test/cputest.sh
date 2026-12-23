#!/bin/sh
# Builds the CPU core of Basilisk II and its test.
#	cputest.sh SRC OUT [flags]     SRC: BasiliskII/src, OUT: work folder
SRC=$1; OUT=$2; shift 2
HERE=`cd \`dirname $0\`/.. && pwd`
CC=${CC-cc}
CXX=${CXX-$CC}
F="-DDIRECT_ADDRESSING=1 -I$OUT -I$HERE/src -I$SRC/include -I$SRC/uae_cpu -I$SRC/uae_cpu/fpu $*"
mkdir -p $OUT; cd $OUT || exit 1
set -e
$CC $F -o build68k $SRC/uae_cpu/build68k.c
./build68k < $SRC/uae_cpu/table68k > cpudefs.cpp
$CXX $F -c $SRC/uae_cpu/readcpu.cpp cpudefs.cpp
$CC $F -c $SRC/uae_cpu/gencpu.c
$CXX $F -o gencpu gencpu.o readcpu.o cpudefs.o
./gencpu
# No -fomit-frame-pointer: the DR2 compiler then reads arguments from the wrong place
O="${OPT--O2}"
for n in 1 2 3 4 5 6 7 8; do
	echo cpuemu $n; $CXX $F $O -DPART_$n -c -o cpuemu$n.o cpuemu.cpp
done
$CXX $F $O -c cpustbl.cpp $SRC/uae_cpu/newcpu.cpp $SRC/uae_cpu/basilisk_glue.cpp $SRC/uae_cpu/fpu/fpu_uae.cpp $HERE/test/cputest.cpp
$CXX -o cputest *emu?.o cpustbl.o newcpu.o basilisk_glue.o fpu_uae.o cputest.o readcpu.o cpudefs.o $LIBS
