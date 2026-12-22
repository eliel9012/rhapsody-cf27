#!/bin/sh
# Turn on DR2's own PC Card (PCMCIA) support, for 82365-compatible controllers.
# Then: rede.sh EtherLink3 EtherLink3PCMCIA IP ROUTER DNS HOSTNAME   (3Com 3C589)
D=/private/Drivers/i386
S=$D/System.config/Instance0.table
for d in PCMCIABus PCIC; do
  [ -f $D/$d.config/Instance0.table ] || cp $D/$d.config/Default.table $D/$d.config/Instance0.table
done
grep '"Boot Drivers".*PCMCIABus' $S >/dev/null || {
  sed '/"Boot Drivers"/s/";$/ PCMCIABus PCIC";/' $S > /tmp/pc.$$ && cp /tmp/pc.$$ $S
  rm -f /tmp/pc.$$
}
grep '"Boot Drivers"' $S
