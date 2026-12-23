#!/bin/sh
# Build and install every driver and network piece of this project, in DR2,
# as root.  The folders must be side by side, for example in /usr/local/src:
#   guest net ppp usb video sound      (see docs/INSTALAR.md)
# With tls, ssh, browser and the outside sources too (tools/pacote.sh gathers
# everything), it also builds HTTPS, the SSH client and the Links browser.
# usage: sh guest/instalar-tudo.sh HOSTNAME       then restart
# The PC Card gets IRQ 11; put IRQ=10 (or 3) before the command to change it.
H=${1:?usage: $0 HOSTNAME}
cd `dirname $0`/.. || exit 1
SRC=`pwd`
mkdir -p /usr/local/bin /usr/local/sbin
cp guest/rede.sh guest/pega.pl /usr/local/bin
chmod 755 /usr/local/bin/rede.sh /usr/local/bin/pega.pl
fail() { echo "FAILED: $1"; exit 1; }
step() { echo "== $1"; }
step "name server relay and DHCP"
sh net/dnsrelay/install.sh || fail dnsrelay
sh net/dhcpc/install.sh || fail dhcpc
step PPP
(cd ppp/kernel && make) >/tmp/ppp.log 2>&1 && (cd ppp/pppd && make) >>/tmp/ppp.log 2>&1 || fail "ppp, see /tmp/ppp.log"
sh ppp/install.sh || fail ppp
step USB
(cd usb && make >/tmp/usb.log 2>&1 && sh install.sh) || fail "usb, see /tmp/usb.log"
step sound
if [ -f sound/microcode/yds_hwmcode.h ]; then
  (cd sound && sh install.sh >/tmp/sound.log 2>&1) || fail "sound, see /tmp/sound.log"
else
  echo "skipped: run sound/fetch-microcode.sh on a modern computer first"
fi
step video
(cd video && gnumake >/tmp/video.log 2>&1 && sh install.sh) || fail "video, see /tmp/video.log"
step "3Com 3C589 PC Card, with DHCP"
sh guest/pccard.sh
IRQ=${IRQ:-11} sh guest/rede.sh EtherLink3 EtherLink3PCMCIA dhcp $H
if [ -d bearssl-0.6 ]; then
  step "HTTPS (BearSSL; takes many minutes)"
  (cd tls && make && make install CA=$SRC/cacert.pem) >/tmp/tls.log 2>&1 || fail "tls, see /tmp/tls.log"
  step "SSH client"
  (sh ssh/build.sh $SRC/dropbear-2026.95 && cp dropbear-2026.95/dbclient \
    dropbear-2026.95/dropbearkey /usr/local/bin) >/tmp/ssh.log 2>&1 || fail "ssh, see /tmp/ssh.log"
  step "Links browser"
  sh browser/build.sh $SRC/links-src install >/tmp/links.log 2>&1 || fail "links, see /tmp/links.log"
  echo "each user must run /usr/local/bin/rhrand-init once, with the clock right"
else
  echo "skipped HTTPS, SSH and the browser: no bearssl-0.6 folder here"
fi
sync
echo "all installed: restart"
