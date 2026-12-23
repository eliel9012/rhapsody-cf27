#!/bin/sh
# Run inside Rhapsody, after the build: test-bearssl.sh BEARSSL_SOURCE_DIR
# (in the directory that holds libbearssl.a).  Takes a long time.
src=$1
here=`dirname $0`
here=`cd $here && pwd`
lib=`pwd`/libbearssl.a
INC="-I$here/compat -I$src/inc -I$src/src -DBR_USE_UNIX_TIME=1 -DBR_USE_URANDOM=0"
cc $INC $src/test/test_crypto.c $lib -o test_crypto || exit 1
./test_crypto all > test_crypto.log 2>&1
echo "test_crypto exit $?"
cc $INC $src/test/test_x509.c $lib -o test_x509 || exit 1
top=`pwd`
(cd $src && $top/test_x509 > $top/test_x509.log 2>&1)
echo "test_x509 exit $?"
