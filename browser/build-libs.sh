#!/bin/sh
# Run inside Rhapsody: build-libs.sh DIR
# DIR holds zlib-*, libpng-* and jpeg-* (see fetch.sh).  Makes libz.a,
# libpng.a and libjpeg.a in DIR/out, headers in DIR/out/include.
# -O only: GCC 2.7.2.1 miscompiles at -O2 -fomit-frame-pointer.
dir=$1
[ -d "$dir" ] || { echo "usage: $0 dir"; exit 2; }
cd "$dir" || exit 1
top=`pwd`
out=$top/out
mkdir -p $out/include

cd $top/zlib-* || exit 1
for f in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite \
    infback inffast inflate inftrees trees uncompr zutil; do
	echo zlib $f
	# Z_U8: cpp 2.7 cannot compare 64-bit constants and would pick a 32-bit type.
	cc -O -DHAVE_UNISTD_H -DHAVE_STDARG_H -DHAVE_VSNPRINTF "-DZ_U8=unsigned long long" \
	    -c $f.c || exit 1
done
rm -f $out/libz.a
ar cq $out/libz.a *.o || exit 1
ranlib $out/libz.a
cp zlib.h zconf.h $out/include/ || exit 1
# zlib's own round trip test (CRC, Adler, deflate, inflate, gzip file)
cc -O -DHAVE_UNISTD_H -DHAVE_VSNPRINTF -I. test/example.c $out/libz.a -o zexample || exit 1
./zexample /tmp/zlib.test || exit 1

cd $top/libpng-* || exit 1
cp scripts/pnglibconf.h.prebuilt pnglibconf.h || exit 1
for f in png pngerror pngget pngmem pngpread pngread pngrio pngrtran \
    pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil; do
	echo libpng $f
	# GCC 2.7 does not take the noreturn attribute where libpng puts it.
	cc -O -I$out/include -DPNG_NORETURN= -c $f.c || exit 1
done
rm -f $out/libpng.a
ar cq $out/libpng.a *.o || exit 1
ranlib $out/libpng.a
cp png.h pngconf.h pnglibconf.h $out/include/ || exit 1

cd $top/jpeg-* || exit 1
[ -f config.status ] || CC=cc CFLAGS=-O ./configure --disable-shared || exit 1
make libjpeg.la || exit 1
rm -f $out/libjpeg.a
cp .libs/libjpeg.a $out/libjpeg.a || exit 1
ranlib $out/libjpeg.a
cp jpeglib.h jmorecfg.h jerror.h jconfig.h $out/include/ || exit 1
cd $top/libpng-* || exit 1
# libpng's own write and read back test
cc -O -I$out/include -DPNG_NORETURN= pngtest.c $out/libpng.a $out/libz.a \
    -o pngtest || exit 1
./pngtest pngtest.png || exit 1
# and libjpeg's, which needs its programs
cd $top/jpeg-* && make cjpeg djpeg jpegtran && make test || exit 1
echo libs done
