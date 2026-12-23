# YMFAudio for Rhapsody DR2 (Intel).  Build inside Rhapsody:  make
# microcode/yds_hwmcode.h comes from fetch-microcode.sh.
NAME = YMFAudio
CFLAGS = -O2 -g -static -fno-builtin -no-precomp -Wall -DKERNEL -D_KERNEL \
	-DMACH_USER_API -DNeXT -Di386 -I. \
	-DKERNEL_SERVER_INSTANCE=$(NAME)_instance
OBJS = $(NAME).o $(NAME)_instance.o ymf.o

all: $(NAME)_reloc

$(NAME)_reloc: $(OBJS) Load_Commands.sect
	kl_ld -n $(NAME) -l Load_Commands.sect -i $(NAME)_instance \
	    -d $(NAME)_loadable -o $@ $(OBJS)

.m.o:
	cc $(CFLAGS) -c $< -o $@

$(NAME).o: $(NAME).h ymf.h
ymf.o: ymf.h microcode/yds_hwmcode.h

microcode/yds_hwmcode.h:
	@echo "missing $@: run sh fetch-microcode.sh (see README.md)"; false

clean:
	rm -f $(OBJS) $(NAME)_reloc $(NAME)_loadable

.SUFFIXES: .m
