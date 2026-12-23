#!/bin/sh
# Run inside Rhapsody: build-bearssl.sh BEARSSL_SOURCE_DIR
# Makes libbearssl.a in the current directory.
# no set -e: the DR2 shell leaves at the first false test
src=$1
here=`dirname $0`
here=`cd $here && pwd`
INC="-I$here/compat -I$src/inc -I$src/src
 -DBR_USE_UNIX_TIME=1 -DBR_USE_URANDOM=0 -DBR_USE_WIN32_RAND=0 -DBR_RDRAND=0
 -DBR_SSE2=0 -DBR_AES_X86NI=0"
# GCC 2.7.2.1 must not optimise harder than -O here: at "-O2
# -fomit-frame-pointer" it miscompiles the hash functions (bus error or wrong
# MD5) and stops with an internal error on ec_c25519_m31.c.  Check the result
# with test-bearssl.sh.
mkdir -p obj
for f in $src/src/*.c $src/src/*/*.c; do
	o=obj/`basename $f .c`.o
	if [ -f $o ]; then continue; fi
	echo $f
	ok=
	for opt in "-O" "-O0"; do
		if cc $opt $INC -c $f -o $o.tmp.o; then ok=1; break; fi
		echo "RETRY $f without $opt"
	done
	[ $ok ] || exit 1
	mv $o.tmp.o $o
done
rm -f libbearssl.a
ar cq libbearssl.a obj/*.o
ranlib libbearssl.a
echo libbearssl.a done
