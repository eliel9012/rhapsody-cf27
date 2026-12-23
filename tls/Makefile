# Run inside Rhapsody (make is GNU make).
# BEARSSL: BearSSL source; BSSL: where build-bearssl.sh left libbearssl.a
BEARSSL=/usr/local/src/bearssl-0.6
BSSL=/usr/local/src/bs
PREFIX=/usr/local
# CA: Mozilla bundle to install, e.g. make install CA=/tmp/cacert.pem
CA=
CFLAGS=-O -Wall -Icompat -I$(BEARSSL)/inc
LIB=$(BSSL)/libbearssl.a

all: rhrand-init hget librhtls.a

$(LIB):
	mkdir -p $(BSSL)
	top=`pwd` && cd $(BSSL) && sh $$top/build-bearssl.sh $(BEARSSL)

rhrand.o: rhrand.c rhrand.h
rhtls.o: rhtls.c rhtls.h rhrand.h
rhrand-init.o: rhrand-init.c rhrand.h
hget.o: hget.c rhtls.h

librhtls.a: rhtls.o rhrand.o
	rm -f $@
	ar cq $@ rhtls.o rhrand.o
	ranlib $@

rhrand-init: rhrand-init.o rhrand.o $(LIB)
	cc -o $@ rhrand-init.o rhrand.o $(LIB)

hget: hget.o rhtls.o rhrand.o $(LIB)
	cc -o $@ hget.o rhtls.o rhrand.o $(LIB)

install: all
	mkdir -p $(PREFIX)/bin $(PREFIX)/lib $(PREFIX)/include $(PREFIX)/etc/ssl
	cp hget rhrand-init $(PREFIX)/bin
	cp librhtls.a $(LIB) $(PREFIX)/lib
	ranlib $(PREFIX)/lib/librhtls.a $(PREFIX)/lib/libbearssl.a
	cp rhtls.h rhrand.h $(PREFIX)/include
	test -z "$(CA)" || cp $(CA) $(PREFIX)/etc/ssl/cacert.pem

clean:
	rm -f *.o librhtls.a hget rhrand-init
