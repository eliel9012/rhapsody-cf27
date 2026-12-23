#!/bin/sh
# Run inside Rhapsody: build.sh DIR
# DIR is the folder made by fetch.sh.  Needs tls/ built and installed first
# (BearSSL and rhrand in /usr/local), and its sources in ./tls or ../tls.
# Makes DIR/Links.app; "build.sh DIR install" also copies it to
# /Local/Applications.
dir=$1
[ -f "$dir/links-2.30/links.h" ] || { echo "usage: $0 fetch-dir [install]"; exit 2; }
dir=`cd $dir && pwd`
here=`dirname $0`
here=`cd $here && pwd`
prefix=${PREFIX:-/usr/local}
bearssl=${BEARSSL:-$prefix/src/bearssl-0.6}
tls=$here/tls
[ -d $tls ] || tls=$here/../tls
[ -f $bearssl/inc/bearssl.h ] || { echo "no BearSSL at $bearssl"; exit 1; }
[ -f $tls/rhtls.c ] || { echo "no $tls/rhtls.c"; exit 1; }
[ -f $dir/out/libjpeg.a ] || sh $here/build-libs.sh $dir || exit 1

cd $dir/links-2.30 || exit 1
if [ ! -f .rhapsody-patched ]; then
	for p in $here/patches/*.patch; do
		patch -p2 < $p || exit 1
	done
	touch .rhapsody-patched
fi
cp $here/src/* . || exit 1

if [ ! -f .rhapsody-configured ]; then
	CC=cc CFLAGS="-O -traditional-cpp" ./configure --prefix=$prefix \
	    --without-ssl --without-zlib --without-bzip2 --without-lzma \
	    --without-brotli --without-zstd --without-libevent --without-gpm \
	    --without-x --without-ipv6 || exit 1
	# what configure cannot find out: our TLS, our driver, the libraries
	cat >> config.h <<END

#define HAVE_SSL 1
#define HAVE_RHSSL 1
#define G 1
#define GRDRV_RHAPSODY 1
#define HAVE_ZLIB 1
#define HAVE_ZLIB_H 1
#define HAVE_PNG_H 1
#define HAVE_PNG_GET_LIBPNG_VER 1
#define HAVE_PNG_SET_RGB_TO_GRAY 1
#define HAVE_JPEG 1
#define HAVE_JPEGLIB_H 1
END
	sed -e 's/https\.\$(OBJEXT)/https_bear.$(OBJEXT) rh_cocoa.o rhapsody_drv.$(OBJEXT)/' \
	    -e 's/ https\.o / https_bear.o rh_cocoa.o rhapsody_drv.o /' \
	    Makefile > Makefile.rh && mv Makefile.rh Makefile || exit 1
	grep rh_cocoa Makefile > /dev/null || { echo "Makefile not patched"; exit 1; }
	touch .rhapsody-configured
fi

# The Workspace launches only programs that carry their icon in an __ICON
# segment; without it a double click does nothing.
printf 'F\tLinks.app\tLinks\tapp\nF\tLinks\tLinks\tapp\n' > Links.iconheader
icon="-sectcreate __ICON __header Links.iconheader -sectcreate __ICON app $dir/Links.tiff -segprot __ICON r r"
rm -f links

# Objective-C with Apple's own preprocessor; the C files with -traditional-cpp
[ rh_cocoa.o -nt rh_cocoa.m ] 2>/dev/null || cc -O -c rh_cocoa.m || exit 1
make CPPFLAGS="-I$dir/out/include -I$tls -I$tls/compat -I$bearssl/inc -I$prefix/include -DPNG_NORETURN=" \
    LIBS="$prefix/lib/librhtls.a $prefix/lib/libbearssl.a $dir/out/libpng.a $dir/out/libjpeg.a $dir/out/libz.a -framework AppKit -framework Foundation $icon" \
    || exit 1

app=$dir/Links.app
rm -rf $app
mkdir -p $app/Resources
cp links $app/Links || exit 1
strip $app/Links
cp $here/app/Info-nextstep.plist $here/app/inicio.html $app/Resources/ || exit 1
cp $dir/Links.tiff $app/Resources/ || exit 1
cp COPYING $app/Resources/COPYING
echo "built $app"
if [ "$2" = install ]; then
	mkdir -p /Local/Applications
	rm -rf /Local/Applications/Links.app
	cp -r $app /Local/Applications/ || exit 1
	echo installed in /Local/Applications
fi
