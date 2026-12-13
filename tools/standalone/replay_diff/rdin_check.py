#!/usr/bin/env py
"""rdin_check.py - RD-INPUT trace check. usage: py -I rdin_check.py <trace> [--max N]
Prints: F frames, I lines, 'pass-through' check (the NewState hash the tick sees at frame k == the hash injected at frame k-1, i.e. the pad the game consumed is exactly the injected one),
CJ displacement (max distance from the first F position, path length) and the position at frames 0/N/last. F line: F fc tms rng ncalls px py pz hp peds vehs scr (px.. = float bits, hex)."""
import sys, struct, math
def fl(h): return struct.unpack('<f', struct.pack('<I', int(h, 16)))[0]
a = [x for x in sys.argv[1:] if not x.startswith('--')]
mx = int(sys.argv[sys.argv.index('--max') + 1]) if '--max' in sys.argv else None
if mx is not None: a.remove(str(mx))
F, I = [], {}
for ln in open(a[0], errors='replace'):
    t = ln.split()
    if not t: continue
    if t[0] == 'F' and len(t) == 12: F.append((fl(t[5]), fl(t[6]), fl(t[7])))
    elif t[0] == 'I' and len(t) >= 4: I[int(t[1])] = (t[2], t[3])
if mx is not None: F = F[:mx]
ks = sorted(k for k in I if mx is None or k < mx)
bad = [k for k in ks if k >= 1 and k - 1 in I and I[k][1] != I[k - 1][0]]
print('F=%d I=%d passthrough_mismatch=%d%s' % (len(F), len(ks), len(bad), (' first@%d' % bad[0]) if bad else ''))
if F:
    p0 = F[0]; mxd = max(math.dist(p, p0) for p in F); path = sum(math.dist(F[i], F[i + 1]) for i in range(len(F) - 1))
    print('displacement max=%.1f m path=%.1f m  p0=(%.1f,%.1f,%.1f) pLast=(%.1f,%.1f,%.1f)' % (mxd, path, *p0, *F[-1]))
