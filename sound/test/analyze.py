"""Frequency and duration of each sound in a recorded WAV: analyze.py main.wav"""
import sys, wave, array, math
w = wave.open(sys.argv[1]); r = w.getframerate(); n = w.getnframes()
a = array.array('h', w.readframes(n))
L, R = a[0::2], a[1::2]
def segs(x):
    out = []; i = 0; gap = int(r*0.03)
    nz = [k for k, v in enumerate(x) if abs(v) > 100]
    if not nz: return out
    s = p = nz[0]
    for k in nz[1:]:
        if k - p > gap: out.append((s, p)); s = k
        p = k
    out.append((s, p)); return out
for name, x in (('L', L), ('R', R)):
    for s, e in segs(x):
        y = x[s:e+1]
        z = [k + (-y[k]) / (y[k+1]-y[k]) for k in range(len(y)-1) if y[k] < 0 <= y[k+1]]
        f = (len(z)-1) / (z[-1]-z[0]) * r if len(z) > 1 else 0
        per = [z[i+1]-z[i] for i in range(len(z)-1)]
        bad = sum(1 for q in per if f and abs(q - r/f) > 0.05*r/f + 1.5)
        rms = math.sqrt(sum(v*v for v in y)/len(y))
        print(f'{name}: start {s/r:7.3f}s dur {(e-s+1)/r:6.3f}s freq {f:8.2f} Hz peak {max(map(abs,y)):5d} rms {rms:6.0f} irregular {bad}/{len(per)}')
