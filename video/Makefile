# VBEDisplayDriver for Rhapsody DR2 (Intel).  Build inside Rhapsody.
NAME = VBEDisplayDriver
CFLAGS = -O2 -g -static -fno-builtin -Wall -DKERNEL -D_KERNEL \
	-DMACH_USER_API -DNeXT -Di386 -I. \
	-DKERNEL_SERVER_INSTANCE=$(NAME)_instance
OBJS = $(NAME).o $(NAME)_instance.o rm86.o vbe.o neomagic.o

all: $(NAME)_reloc

$(NAME)_reloc: $(OBJS) Load_Commands.sect
	kl_ld -n $(NAME) -l Load_Commands.sect -i $(NAME)_instance -o $@ $(OBJS)

.m.o:
	cc $(CFLAGS) -c $< -o $@

$(NAME).o: $(NAME).h vbe.h rm86.h neomagic.h
rm86.o: rm86.h
vbe.o: vbe.h rm86.h
neomagic.o: neomagic.h

clean:
	rm -f $(OBJS) $(NAME)_reloc
