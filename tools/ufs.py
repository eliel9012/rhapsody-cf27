# Read-only reader for little-endian 4.3BSD UFS inside NeXT-labelled images.
# usage: ufs.py IMAGE FSOFFSET ls PATH [depth] | find REGEX | cat PATH
import sys,struct,re
f=open(sys.argv[1],'rb'); B=int(sys.argv[2],0); E='<'
def rd(o,n): f.seek(B+o); return f.read(n)
sb=rd(8192,2048); u=lambda o:struct.unpack(E+'i',sb[o:o+4])[0]
iblkno,cgoff,cgmask,ncg,bsize,fsize,frag=u(16),u(24),u(28),u(44),u(48),u(52),u(56)
inopb,ipg,fpg=u(120),u(184),u(188)
def inode(n):
    cg=n//ipg; st=fpg*cg+cgoff*(cg&~cgmask)
    a=(st+iblkno)*fsize+(n%ipg)*128; return rd(a,128)
def data(n):
    i=inode(n); size=struct.unpack(E+'I',i[8:12])[0]; mode=struct.unpack(E+'H',i[:2])[0]
    p=list(struct.unpack(E+'15i',i[40:100]))
    if (mode&0xf000)==0xa000 and size<60: return i[40:40+size]
    out=[]; left=size
    def blk(b):
        nonlocal left
        n=min(left,bsize); out.append(rd(b*fsize,n) if b else bytes(n)); left-=n
    def ind(b,l):
        for x in struct.unpack(E+'%di'%(bsize//4),rd(b*fsize,bsize)):
            if left<=0: return
            blk(x) if l==0 else ind(x,l-1)
    for b in p[:12]:
        if left>0: blk(b)
    for l in range(3):
        if left>0: ind(p[12+l],l)
    return b''.join(out)
def ents(n):
    d=data(n); o=0
    while o+8<=len(d):
        ino,rl,nl=struct.unpack(E+'IHH',d[o:o+8])
        if rl==0: break
        nl>>=8
        if ino: 
            nm=d[o+8:o+8+nl].decode('latin1').rstrip('\0')
            if nm not in('.','..'): yield nm,ino
        o+=rl
def look(p):
    n=2
    for c in [x for x in p.split('/') if x]: n=dict(ents(n))[c]
    return n
def walk(n,p,depth):
    for nm,i in sorted(ents(n)):
        r=inode(i); m,=struct.unpack(E+'H',r[:2]); s,=struct.unpack(E+'I',r[8:12])
        yield p+'/'+nm,m,s,i
        if m&0xf000==0x4000 and depth>1: yield from walk(i,p+'/'+nm,depth-1)
if __name__=='__main__':
    c=sys.argv[3]
    if c=='ls':
        p=sys.argv[4]
        for q,m,s,i in walk(look(p),p.rstrip('/'),int(sys.argv[5]) if len(sys.argv)>5 else 1): print(oct(m),s,q)
    elif c=='find':
        r=re.compile(sys.argv[4])
        for q,m,s,i in walk(2,'',40):
            if r.search(q): print(oct(m),s,q)
    else: sys.stdout.buffer.write(data(look(sys.argv[4])))
