#!/usr/bin/env python3
"""Run shell commands in the guest over its first serial port (root, no password).

usage: sh.py [-s SOCKET] [-t SECONDS] 'command'      run it, print its output, exit with its status
       sh.py [-s SOCKET] put LOCAL REMOTE            copy a file in (uuencoded, checked with cksum)
"""
import binascii, json, re, socket, subprocess, sys, time


class Serial:
    def __init__(self, path):
        self.path = path
        self.at = self.req('serial read 1 0 1')['pos']

    def req(self, line):
        # One connection per request: the VM serves a single client at a time.
        for tries in range(400):
            c = socket.socket(socket.AF_UNIX)
            try:
                c.connect(self.path)
                break
            except ConnectionRefusedError:
                c.close()
                time.sleep(0.02)
        else:
            raise SystemExit(f'{self.path} is busy or not answering')
        with c, c.makefile('rb') as f:
            c.sendall(line.encode() + b'\n')
            while True:
                r = json.loads(f.readline())
                if 'ok' not in r:
                    continue
                if not r['ok']:
                    raise SystemExit(f"{line[:40]}: {r['error']}")
                return r

    def read(self):
        r = self.req(f'serial read 1 {self.at}')
        self.at = r['next']
        return bytes.fromhex(r['data'])

    def write(self, data):
        for i in range(0, len(data), 512):
            self.req('serial write 1 ' + data[i:i + 512].hex())

    def until(self, pattern, secs):
        buf, end = b'', time.time() + secs
        while time.time() < end:
            buf += self.read()
            m = re.search(pattern, buf)
            if m:
                return buf, m
            time.sleep(0.05)
        return buf, None

    def login(self):
        """Reuse the shell a previous call left open, or log in."""
        self.write(b"\necho rea''dy\n")
        if self.until(rb'ready\r?\n', 2)[1]:
            return
        for _ in range(3):
            self.write(b'\r')
            buf, m = self.until(rb'(login: ?|[#%$] ?)$', 6)
            if m:
                break
        if m and b'login' in m.group(1):
            self.write(b'root\r')
            buf, m = self.until(rb'[#%$] ?$', 15)
        if not m:
            raise SystemExit(f'no prompt: {buf[-200:]!r}')
        self.write(b'exec /bin/sh\r')
        self.until(rb'# ?$', 5)
        self.write(b"stty -echo; PS1=; PS2=; echo rea''dy\r")
        if not self.until(rb'ready\r?\n', 5)[1]:
            raise SystemExit('the shell does not answer')

    def run(self, cmd, secs):
        self.write(cmd.encode() + b"\nrc=$?; echo; echo E''ND:$rc\n")
        buf, m = self.until(rb'\r?\nEND:(\d+)\r?\n', secs)
        if not m:
            raise SystemExit(f'timed out; so far: {buf.decode("latin-1")}')
        return buf[:m.start()].decode('latin-1').replace('\r', ''), int(m.group(1))


def main(a):
    path, secs = '/tmp/cf27.sock', 45
    while a and a[0] in ('-s', '-t'):
        if a[0] == '-s':
            path = a[1]
        else:
            secs = float(a[1])
        a = a[2:]
    if not a:
        raise SystemExit(__doc__)
    s = Serial(path)
    s.login()
    return work(s, a, secs)


def work(s, a, secs):
    if a[0] == 'put':
        data = open(a[1], 'rb').read()
        out = b'begin 644 ' + a[2].encode() + b'\n'
        out += b''.join(binascii.b2a_uu(data[i:i + 45]) for i in range(0, len(data), 45))
        s.write(b"uudecode <<'E_O_F'\n" + out + b"`\nend\nE_O_F\n")
        txt, rc = s.run(f'cksum {a[2]}', max(secs, len(data) / 500))
        want = subprocess.run(['cksum', a[1]], capture_output=True, text=True).stdout.split()[:2]
        if txt.split()[-3:-1] != want:
            raise SystemExit(f'copy differs: {txt[-300:]}')
        return 0
    txt, rc = s.run(' '.join(a), secs)
    print(txt.strip('\n'))
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
