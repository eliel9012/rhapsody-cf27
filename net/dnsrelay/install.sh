#!/bin/sh
# Build and install dnsrelay, and make it the system's name server.
cd `dirname $0` || exit 1
cc -O -o dnsrelay dnsrelay.c || exit 1
mkdir -p /usr/local/sbin
cp dnsrelay /usr/local/sbin/dnsrelay
[ -f /etc/resolv.upstream ] || {
  awk '/^nameserver/ && $2 != "127.0.0.1" {print $2}' /etc/resolv.conf > /etc/resolv.upstream 2>/dev/null
}
echo 'nameserver 127.0.0.1' > /etc/resolv.conf
cat > /etc/startup/1250_DNSRelay <<'S'
#!/bin/sh
. /etc/rc.common
ConsoleMessage "Starting DNS relay"
/usr/local/sbin/dnsrelay
S
chmod 755 /etc/startup/1250_DNSRelay
sync
