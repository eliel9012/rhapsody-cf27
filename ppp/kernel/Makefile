# PPP for Rhapsody DR2 (Intel), as a kernel module for kern_loader.
CFLAGS = -O -g -static -fno-builtin -DKERNEL -D_KERNEL -DMACH_USER_API -DNeXT -Di386 -I.
OBJS = ppp_load.o if_ppp.o ppp_tty.o slcompress.o

all: ppp_reloc

ppp_reloc: $(OBJS) Load_Commands.sect Unload_Commands.sect
	kl_ld -n ppp -l Load_Commands.sect -u Unload_Commands.sect \
	    -d ppp_loadable -i instance -o $@ $(OBJS)

$(OBJS): compat.h net/if_ppp.h net/if_pppvar.h

clean:
	rm -f $(OBJS) ppp_reloc ppp_loadable
