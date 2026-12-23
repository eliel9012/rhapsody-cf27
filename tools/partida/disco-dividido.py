#!/usr/bin/env python3
"""Make a test disk like the CF-27's: three foreign partitions and Rhapsody in
the fourth, to rehearse the installation beside Windows without touching one.

usage: disco-dividido.py cria WHOLE_DISK.img NEW.img [START_GB]
       disco-dividido.py confere NEW.img
       disco-dividido.py particao WHOLE_DISK.img START_SECTOR PARTITION.img

"particao" makes the contents for a real partition of type A7 that starts at
START_SECTOR of the disk, and next to it RHAP.BIN, the file for BOOT.INI.

WHOLE_DISK.img is a working Rhapsody disk of the emulator.  The foreign
partitions hold a known pattern, which "confere" checks for changes.  The first
one starts the disk and, as Windows' NTLDR does with a line of BOOT.INI, loads
a copy of Rhapsody's boot1 kept in a file and jumps to it: Rhapsody's own
partition is never the active one.
"""
import hashlib, os, struct, sys

SEC, HEADS, SPT = 512, 255, 63
CYL = HEADS * SPT
MB = 1 << 20


def chs(lba):
    c, r = divmod(lba, CYL)
    h, s = divmod(r, SPT)
    if c > 1023:
        return b'\xfe\xff\xff'
    return bytes((h, (s + 1) | (c >> 2 & 0xc0), c & 0xff))


def entry(active, kind, start, count):
    return (bytes((0x80 if active else 0,)) + chs(start) + bytes((kind,)) +
            chs(start + count - 1) + struct.pack('<II', start, count))


def pattern(n, start):
    return b''.join(hashlib.sha256(b'%d %d %d' % (n, start, i)).digest() * 32
                    for i in range(MB // 1024))


# Load one sector from an absolute place with INT 13h extensions and jump to
# it at 0:7C00, from a copy of ourselves at 0:0600.
def loader(lba):
    code = bytearray.fromhex(
        'fa31c08ed0bc007c8ed88ec0fb'    # cli; ss=ds=es=0; sp=7c00; sti
        'be007cbf0006b90001fcf3a5'      # copy 512 bytes to 0600
        'ea1e060000'                    # jmp 0:061e
        'be3006b442b280cd13'            # si=packet; ah=42; dl=80; int 13
        '72fe'                          # jc self
        'ea007c0000')                   # jmp 0:7c00
    assert len(code) <= 0x30
    code += bytes(0x30 - len(code))
    return code + struct.pack('<BBHHHQ', 16, 0, 1, 0x7c00, 0, lba)


def label(block, start):
    """The disk label for a partition that starts at sector START.  The boot
    code reads the places of its second stage and of the file system as they
    are, without adding the partition's.  They count 1 KB blocks.  The kernel
    wants the label to know its own sector on the disk."""
    b = bytearray(block)
    assert b[:4] == b'dlV3' and start % 2 == 0
    assert struct.unpack('>H', b[558:560])[0] == checksum(b)
    for at in (0x7c, 0x80, 0xbe):
        n, = struct.unpack('>I', b[at:at + 4])
        b[at:at + 4] = struct.pack('>I', n + start // 2)
    b[4:8] = struct.pack('>I', struct.unpack('>I', b[4:8])[0] + start)
    b[558:560] = struct.pack('>H', checksum(b))
    return bytes(b)


def checksum(b):
    """Ones' complement sum of the label, its own place (bytes 4-7) as zero."""
    n = sum(struct.unpack('>279H', b[:4] + bytes(4) + b[8:558]))
    n = (n >> 16) + (n & 0xffff)
    return n - 65535 if n > 65535 else n


def table(f):
    f.seek(0)
    m = f.read(SEC)
    return [struct.unpack('<B3sB3sII', m[446 + 16 * i:462 + 16 * i]) for i in range(4)]


def cria(src, dst, gb=5.7):
    size = os.path.getsize(src) // SEC
    a7 = round(gb * 2097152 / CYL / 2) * 2 * CYL
    first = a7 // CYL // 3 * CYL
    if a7 + size > 1024 * CYL:
        sys.exit('Rhapsody would end past 8.4 GB, where its boot code cannot read')
    parts = [(1, 0x0c, SPT, first - SPT), (0, 0x07, first, first),
             (0, 0x0b, 2 * first, a7 - 2 * first), (0, 0xa7, a7, size)]
    with open(src, 'rb') as s, open(dst, 'xb') as d:
        boot1 = s.read(SEC)
        d.truncate((-(-(a7 + size) // CYL) * CYL + CYL) * SEC)
        mbr = loader(SPT).ljust(446, b'\0') + b''.join(entry(*p) for p in parts) + b'\x55\xaa'
        d.write(mbr)
        for n, (_, _, start, count) in enumerate(parts[:3]):
            for at in (start, start + count // 2, start + count - MB // SEC):
                d.seek(at * SEC)
                d.write(pattern(n, at))
        d.seek(SPT * SEC)                       # "Windows": its boot sector
        d.write(loader(SPT + 100).ljust(510, b'\0') + b'\x55\xaa')
        d.seek((SPT + 100) * SEC)               # and the file it loads
        d.write(boot1)
        s.seek(0)
        at = a7 * SEC
        while True:
            b = s.read(MB)
            if not b:
                break
            if b.count(0) != len(b):
                d.seek(at)
                d.write(b)
            at += MB
        for n in (15, 30, 45):
            s.seek(n * SEC)
            b = label(s.read(2 * SEC), a7)
            d.seek((a7 + n) * SEC)
            d.write(b)
    print('Rhapsody at sector', a7, 'of', os.path.getsize(dst) // SEC)
    print('cylinders for 86Box (63 sectors, 16 heads):', os.path.getsize(dst) // SEC // 1008)


def particao(src, start, dst):
    size = os.path.getsize(src) // SEC
    if start % 2 or start + size > 1024 * CYL:
        sys.exit('the start must be even, and the end below 8.4 GB (sector %d)' % (1024 * CYL))
    with open(src, 'rb') as s, open(dst, 'xb') as d:
        boot1 = s.read(SEC)
        s.seek(0)
        while True:
            b = s.read(MB)
            if not b:
                break
            d.write(b)
        for n in (15, 30, 45):
            s.seek(n * SEC)
            b = label(s.read(2 * SEC), start)
            d.seek(n * SEC)
            d.write(b)
    with open(os.path.join(os.path.dirname(dst) or '.', 'RHAP.BIN'), 'xb') as f:
        f.write(boot1)
    print('partition of type A7: start %d, at least %d sectors' % (start, size))


def confere(dst):
    bad = 0
    with open(dst, 'rb') as f:
        for n, (_, _, kind, _, start, count) in enumerate(table(f)[:3]):
            for at in (start, start + count // 2, start + count - MB // SEC):
                f.seek(at * SEC)
                got, want = f.read(MB), pattern(n, at)
                if n == 0 and at == start:      # past the two boot sectors
                    got, want = got[101 * SEC:], want[101 * SEC:]
                ok = got == want
                bad += not ok
                print(f'partition {n + 1} type {kind:02x} sector {at}:', 'same' if ok else 'CHANGED')
    return bad


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['cria'] and len(a) in (3, 4):
        cria(a[1], a[2], *map(float, a[3:]))
    elif a[:1] == ['particao'] and len(a) == 4:
        particao(a[1], int(a[2]), a[3])
    elif a[:1] == ['confere'] and len(a) == 2:
        sys.exit(1 if confere(a[1]) else 0)
    else:
        sys.exit(__doc__)
