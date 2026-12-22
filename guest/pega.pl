#!/usr/bin/perl
# Fetch http://HOST:PORT/PATH into a file: pega.pl HOST PORT PATH FILE
use Socket;
($h, $p, $path, $out) = @ARGV;
$ip = inet_aton($h) || die "unknown host $h\n";
socket(S, PF_INET, SOCK_STREAM, getprotobyname('tcp')) || die "socket: $!\n";
connect(S, sockaddr_in($p, $ip)) || die "connect: $!\n";
select(S); $| = 1; select(STDOUT);
print S "GET $path HTTP/1.0\r\nHost: $h\r\n\r\n";
$st = <S>; while (<S>) { last if /^\r?\n$/; }
$st =~ / 200 / || die $st;
open(O, ">$out") || die "$out: $!\n";
while (read(S, $b, 16384)) { print O $b; $n += length $b; }
close(O); print "$n bytes\n";
