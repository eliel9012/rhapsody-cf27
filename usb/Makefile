# USB driver for Rhapsody DR2 (Intel).  Build inside DR2:  make
# Install: make install (copies to /private/Drivers/i386/UHCIUSB.config)
CFLAGS = -O -g -static -fno-builtin -no-precomp -DKERNEL -D_KERNEL -DMACH_USER_API \
	-DNeXT -Di386 -DKERNEL_SERVER_INSTANCE=UHCIUSB_instance -I. -Wall
OBJS = instance.o USBDriver.o input.o usb.o uhci.o msc.o rndis.o RndisEther.o
BUNDLE = /private/Drivers/i386/UHCIUSB.config

all: UHCIUSB_reloc

UHCIUSB_reloc: $(OBJS) Load_Commands.sect
	kl_ld -n UHCIUSB -l Load_Commands.sect -i UHCIUSB_instance \
	    -d UHCIUSB_loadable -o $@ $(OBJS)

.m.o:
	cc $(CFLAGS) -c $<
.c.o:
	cc $(CFLAGS) -c $<

$(OBJS): uhci.h msc.h usb.h USBDriver.h rndis.h RndisEther.h

install: UHCIUSB_reloc
	mkdir -p $(BUNDLE)
	cp UHCIUSB_reloc Default.table $(BUNDLE)
	cp Default.table $(BUNDLE)/Instance0.table

clean:
	rm -f $(OBJS) UHCIUSB_reloc UHCIUSB_loadable

.SUFFIXES: .m
