#!/bin/sh
# Turn on a network driver, with a fixed address or with DHCP (net/dhcpc).
# usage: rede.sh DRIVER TABLE IP ROUTER DNS HOSTNAME
#        rede.sh DRIVER TABLE dhcp HOSTNAME
# IRQ=11 before the command changes the interrupt written in the table.  A PC
# Card does not share its interrupt: a PCI device on the same one stays off.
D=/private/Drivers/i386
if [ $# -eq 4 -a "$3" = dhcp ]; then
  [ -x /usr/local/sbin/dhcpc ] || { echo "install net/dhcpc first"; exit 1; }
  set $1 $2 dhcp -NO- "" $4
elif [ $# -ne 6 ]; then
  echo "usage: $0 DRIVER TABLE IP ROUTER DNS HOSTNAME"
  echo "       $0 DRIVER TABLE dhcp HOSTNAME"
  exit 1
fi
cp $D/$1.config/$2.table $D/$1.config/Instance0.table || exit 1
if [ -n "$IRQ" ]; then
  sed 's/^"IRQ Levels" = .*/"IRQ Levels" = "'$IRQ'";/' $D/$1.config/$2.table > $D/$1.config/Instance0.table
fi
S=$D/System.config/Instance0.table
grep '"Active Drivers".*'$1 $S >/dev/null || {
  sed '/"Active Drivers"/s/ = "/ = "'$1' /' $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
  rm -f /tmp/sys.$$
}
[ -f /etc/iftab.orig ] || cp /etc/iftab /etc/iftab.orig
{ echo "lo0	inet	127.0.0.1 netmask 255.0.0.0 up"
  if [ $3 = dhcp ]; then
    echo 'en0	inet	!/usr/local/sbin/dhcpc $if'
  else
    echo "en0	inet	$3 netmask 255.255.255.0 up"
  fi
  grep '^ppp' /etc/iftab.orig; } > /etc/iftab
sed -e "s/^HOSTNAME=.*/HOSTNAME=$6/" -e "s/^ROUTER=.*/ROUTER=$4/" /etc/hostconfig > /tmp/hc.$$ && cp /tmp/hc.$$ /etc/hostconfig
rm -f /tmp/hc.$$
if [ -z "$5" ]; then
  :
elif [ -x /usr/local/sbin/dnsrelay ]; then	# see net/dnsrelay
  echo "$5" > /etc/resolv.upstream
else
  echo "nameserver $5" > /etc/resolv.conf
fi
grep Active $S; grep -v '^#' /etc/iftab; egrep '^(HOST|ROUT)' /etc/hostconfig; cat /etc/resolv.conf /etc/resolv.upstream 2>/dev/null; sync
