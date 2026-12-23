#!/bin/sh
# Run inside Rhapsody: build.sh DROPBEAR_SOURCE_DIR
# Needs tls/ built and installed first (rhrand and BearSSL in /usr/local).
# Patches the source, configures, builds dbclient and dropbearkey.
src=$1
[ -f "$src/configure" ] || { echo "usage: $0 dropbear-source-dir"; exit 2; }
here=`dirname $0`
here=`cd $here && pwd`
prefix=${PREFIX:-/usr/local}
cd $src || exit 1
if [ ! -f .rhapsody-patched ]; then
	for p in $here/patches/*.patch; do
		patch -p1 < $p || exit 1
	done
	touch .rhapsody-patched
fi
cp $here/localoptions.h . || exit 1
mkdir -p rhinc
cp $here/../tls/compat/stdint.h $here/compat/stdbool.h $prefix/include/rhrand.h rhinc/ || exit 1
dir=`pwd`
# suseconds_t: DR2 has none.  O_NOFOLLOW: DR2 has none; every use here is with
# O_CREAT|O_EXCL, which already refuses a symbolic link.
# SHUT_*: not in the DR2 headers; 0, 1, 2 are the BSD values.
# -traditional-cpp: Apple's default preprocessor (cpp-precomp) cannot take the
# "::" of some asm statements nor a macro argument that expands to nothing.
if [ ! -f config.status ]; then
	CC=cc CFLAGS="-O -traditional-cpp" CPPFLAGS="-I$dir/rhinc -DDROPBEAR_RHRAND -Dsuseconds_t=long -DO_NOFOLLOW=0 -DSHUT_RD=0 -DSHUT_WR=1 -DSHUT_RDWR=2 -DIOV_MAX=16" \
	    ./configure --prefix=$prefix --disable-zlib --disable-harden \
	    --disable-static || exit 1
fi
# GNU make 3.74 has no order-only prerequisites (patch 0003): make obj/ here.
mkdir -p obj
make PROGRAMS="dbclient dropbearkey" \
    LIBS="$prefix/lib/librhtls.a $prefix/lib/libbearssl.a" || exit 1
strip dbclient dropbearkey
echo "built; install with: cp dbclient dropbearkey $prefix/bin"
