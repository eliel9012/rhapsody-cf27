#!/bin/sh
# Turn on a network driver with a fixed address. DR2 has no DHCP client.
# usage: rede.sh DRIVER TABLE IP ROUTER DNS HOSTNAME
D=/private/Drivers/i386
[ $# -eq 6 ] || { echo "usage: $0 DRIVER TABLE IP ROUTER DNS HOSTNAME"; exit 1; }
cp $D/$1.config/$2.table $D/$1.config/Instance0.table || exit 1
S=$D/System.config/Instance0.table
grep '"Active Drivers".*'$1 $S >/dev/null || {
  sed '/"Active Drivers"/s/ = "/ = "'$1' /' $S > /tmp/sys.$$ && cp /tmp/sys.$$ $S
  rm -f /tmp/sys.$$
}
[ -f /etc/iftab.orig ] || cp /etc/iftab /etc/iftab.orig
{ echo "lo0	inet	127.0.0.1 netmask 255.0.0.0 up"
  echo "en0	inet	$3 netmask 255.255.255.0 up"
  grep '^ppp' /etc/iftab.orig; } > /etc/iftab
sed -e "s/^HOSTNAME=.*/HOSTNAME=$6/" -e "s/^ROUTER=.*/ROUTER=$4/" /etc/hostconfig > /tmp/hc.$$ && cp /tmp/hc.$$ /etc/hostconfig
rm -f /tmp/hc.$$
if [ -x /usr/local/sbin/dnsrelay ]; then	# see net/dnsrelay
  echo "$5" > /etc/resolv.upstream
else
  echo "nameserver $5" > /etc/resolv.conf
fi
grep Active $S; grep -v '^#' /etc/iftab; egrep '^(HOST|ROUT)' /etc/hostconfig; cat /etc/resolv.conf /etc/resolv.upstream 2>/dev/null; sync
