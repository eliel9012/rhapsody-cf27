#!/bin/sh
# Install PPP on Rhapsody DR2, after "make" in kernel/ and pppd/.
cd `dirname $0` || exit 1
mkdir -p /usr/local/bin /usr/local/lib/ppp /etc/ppp /var/run
cp kernel/ppp_reloc /usr/local/lib/ppp/ppp_reloc || exit 1
cp pppd/pppd chat/chat dial/discar dial/desligar /usr/local/bin/ || exit 1
chown root /usr/local/bin/pppd /usr/local/bin/chat
chmod 755 /usr/local/bin/pppd /usr/local/bin/chat /usr/local/bin/discar /usr/local/bin/desligar
rm -f /etc/resolv.upstream.semppp
[ -f /etc/ppp/options ] || cp dial/options /etc/ppp/options
cp dial/ip-up dial/ip-down /etc/ppp/ && chmod 755 /etc/ppp/ip-up /etc/ppp/ip-down
[ -f /etc/ppp/pap-secrets ] || { echo '# login	server	password' > /etc/ppp/pap-secrets; chmod 600 /etc/ppp/pap-secrets; }
[ -f /etc/ppp/chap-secrets ] || { cp /etc/ppp/pap-secrets /etc/ppp/chap-secrets; chmod 600 /etc/ppp/chap-secrets; }
echo "PPP installed. Dial with: discar DEVICE NUMBER    for example: discar cuaa 5551234"
