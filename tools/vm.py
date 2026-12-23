#!/usr/bin/env python3
"""Drive the 86Box automation socket.

usage: vm.py [-s SOCKET] ITEM...
  t:TEXT    type text (US layout)      k:NAME[+NAME]  press a key or chord
  w:SECS    sleep in real time         shot:FILE.png  save the screen
  text      print the text screen      until:SECS:TEXT  wait for text on screen
  goto:X,Y  move the pointer in small steps      home  recalibrate at the corner next time
  click:X,Y[,N]  move there and click N times
  drag:X,Y  press the button here, move to X,Y and let go
  anything else is sent as a raw request
"""
import json, os, socket, sys, time

LOW = {'`': 0x29, '-': 0x0c, '=': 0x0d, '[': 0x1a, ']': 0x1b, '\\': 0x2b, ';': 0x27,
       "'": 0x28, ',': 0x33, '.': 0x34, '/': 0x35, ' ': 0x39, '\n': 0x1c, '\t': 0x0f}
for row, first in (('1234567890', 0x02), ('qwertyuiop', 0x10), ('asdfghjkl', 0x1e), ('zxcvbnm', 0x2c)):
    for i, c in enumerate(row):
        LOW[c] = first + i
SHIFT = dict(zip('~_+{}|:"<>?!@#$%^&*()', "`-=[]\\;',./1234567890"))
KEYS = {'ret': 0x1c, 'esc': 0x01, 'bs': 0x0e, 'tab': 0x0f, 'ctrl': 0x1d, 'alt': 0x38, 'shift': 0x2a,
        'up': 0x148, 'down': 0x150, 'left': 0x14b, 'right': 0x14d, 'del': 0x153, 'space': 0x39,
        'home': 0x147, 'end': 0x14f, 'pgup': 0x149, 'pgdn': 0x151}
KEYS.update({f'f{i}': 0x3a + i for i in range(1, 11)})


def chord(name):
    return [KEYS.get(n) or LOW[n] for n in name.split('+')]


def char(c):
    if c in SHIFT:
        return [0x2a, LOW[SHIFT[c]]]
    return [0x2a, LOW[c.lower()]] if c.isupper() else [LOW[c]]


class VM:
    def __init__(self, path):
        self.pos = path + '.pos'
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(120)
        self.s.connect(path)
        self.f = self.s.makefile('rb')

    def req(self, line):
        self.s.sendall(line.encode() + b'\n')
        r = json.loads(self.f.readline())
        if not r.get('ok'):
            raise SystemExit(f'{line!r}: {r}')
        return r

    def press(self, codes):
        self.req('key down ' + ' '.join(map(hex, codes)))
        time.sleep(0.04)
        self.req('key up ' + ' '.join(map(hex, reversed(codes))))
        time.sleep(0.04)

    def goto(self, x, y, button=0):
        """Move from the last known position; 'home' forgets it and starts at the corner."""
        x, y = round(x * 1.049), round(y * 1.049)  # measured on DR2
        try:
            px, py = map(int, open(self.pos).read().split())
        except (OSError, ValueError):
            for _ in range(40):
                self.req('mouse -60 -60 0')
                time.sleep(0.012)
            px = py = 0
        dx, dy = x - px, y - py
        while dx or dy:
            sx, sy = (dx > 0) - (dx < 0), (dy > 0) - (dy < 0)
            self.req(f'mouse {2 * sx} {2 * sy} {button}')  # DR2 halves slow motion
            dx, dy = dx - sx, dy - sy
            time.sleep(0.018)
        open(self.pos, 'w').write(f'{x} {y}')

    def home(self):
        if os.path.exists(self.pos):
            os.remove(self.pos)

    def click(self, x, y, n=1):
        self.goto(x, y)
        time.sleep(0.2)
        for _ in range(n):
            self.req('mouse 0 0 1')
            time.sleep(0.15)
            self.req('mouse 0 0 0')
            time.sleep(0.12)

    def drag(self, x, y):
        self.req('mouse 0 0 1')
        time.sleep(0.3)
        self.goto(x, y, 1)
        time.sleep(0.3)
        self.req('mouse 0 0 0')

    def text(self):
        rows = self.req('text')['chars']
        return '\n'.join(bytes.fromhex(r).decode('cp437').replace('\0', ' ').rstrip() for r in rows).rstrip()


def main(a):
    path = os.environ.get('VM_SOCK', '/tmp/cf27.sock')
    if a[:1] == ['-s']:
        path, a = a[1], a[2:]
    vm = VM(path)
    for i in a:
        if i.startswith('t:'):
            for c in i[2:]:
                vm.press(char(c))
        elif i.startswith('k:'):
            vm.press(chord(i[2:]))
        elif i.startswith('w:'):
            time.sleep(float(i[2:]))
        elif i.startswith('shot:'):
            print(vm.req('screenshot ' + os.path.abspath(i[5:])))
        elif i.startswith('goto:'):
            vm.goto(*map(int, i[5:].split(',')))
        elif i.startswith('click:'):
            vm.click(*map(int, i[6:].split(',')))
        elif i.startswith('drag:'):
            vm.drag(*map(int, i[5:].split(',')))
        elif i == 'home':
            vm.home()
        elif i == 'text':
            print(vm.text())
        elif i.startswith('until:'):
            _, secs, want = i.split(':', 2)
            end = time.time() + float(secs)
            while want not in vm.text():
                if time.time() > end:
                    print(vm.text())
                    raise SystemExit(f'not seen in {secs}s: {want}')
                time.sleep(0.5)
        else:
            print(vm.req(i))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    main(sys.argv[1:])
