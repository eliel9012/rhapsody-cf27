# pppd 2.3.11 for Rhapsody DR2
CFLAGS = -O -I. -I../include -DHAVE_PATHS_H -D_BITYPES -DNO_DRAND48 -Dwarn=ppp_warn
OBJS = main.o magic.o fsm.o lcp.o ipcp.o upap.o chap.o md5.o ccp.o cbcp.o \
	auth.o options.o demand.o utils.o sys-bsd.o

all: pppd ../chat/chat

pppd: $(OBJS)
	$(CC) -o pppd $(OBJS)

../chat/chat: ../chat/chat.c
	$(CC) -O -DTERMIOS -o ../chat/chat ../chat/chat.c

clean:
	rm -f $(OBJS) pppd ../chat/chat
