#!/usr/bin/env python3
"""FlyOS icon compiler: Bootstrap-style SVGs -> compact polygon blob (icons.fic).
usage: mkicons.py <svg-dir> <out.fic> [names.txt to restrict]
Record: u8 flags(bit0 evenodd) u8 nsub | per sub: u16 n, n*(u8 x,u8 y). Coord q = round((v+0.5)*15), v in 16-unit space.
Blob: 'FIC1' u32 count | count*{u32 fnv1a(name) u32 offset} sorted by hash | records."""
import sys, os, re, math, struct, glob
import xml.etree.ElementTree as ET

def fnv(s):
    h = 2166136261
    for c in s.encode(): h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h

NUM = re.compile(r'[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?')
def tokens(d):
    i = 0; n = len(d)
    while i < n:
        c = d[i]
        if c.isalpha(): yield c; i += 1
        elif c in ' ,\t\r\n': i += 1
        else:
            m = NUM.match(d, i)
            if not m: i += 1; continue
            yield float(m.group()); i = m.end()

def flat_cubic(p0, p1, p2, p3, out):
    L = sum(math.dist(a, b) for a, b in ((p0, p1), (p1, p2), (p2, p3)))
    n = max(3, min(24, int(L * 1.6)))
    for i in range(1, n + 1):
        t = i / n; u = 1 - t
        out.append((u**3*p0[0]+3*u*u*t*p1[0]+3*u*t*t*p2[0]+t**3*p3[0], u**3*p0[1]+3*u*u*t*p1[1]+3*u*t*t*p2[1]+t**3*p3[1]))

def flat_arc(p0, rx, ry, phi, fa, fs, p1, out):
    x1, y1 = p0; x2, y2 = p1
    if rx == 0 or ry == 0 or p0 == p1: out.append(p1); return
    rx, ry = abs(rx), abs(ry); ph = math.radians(phi); cp, sp = math.cos(ph), math.sin(ph)
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    x1p = cp * dx + sp * dy; y1p = -sp * dx + cp * dy
    lam = x1p**2 / rx**2 + y1p**2 / ry**2
    if lam > 1: s = math.sqrt(lam); rx *= s; ry *= s
    num = rx**2*ry**2 - rx**2*y1p**2 - ry**2*x1p**2; den = rx**2*y1p**2 + ry**2*x1p**2
    co = math.sqrt(max(0, num / den)) if den else 0
    if fa == fs: co = -co
    cxp = co * rx * y1p / ry; cyp = -co * ry * x1p / rx
    cx = cp * cxp - sp * cyp + (x1 + x2) / 2; cy = sp * cxp + cp * cyp + (y1 + y2) / 2
    def ang(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy); return a
    t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not fs and dt > 0: dt -= 2 * math.pi
    elif fs and dt < 0: dt += 2 * math.pi
    n = max(4, min(40, int(abs(dt) * max(rx, ry) * 1.2)))
    for i in range(1, n + 1):
        t = t1 + dt * i / n; x = rx * math.cos(t); y = ry * math.sin(t)
        out.append((cp * x - sp * y + cx, sp * x + cp * y + cy))

def parse_path(d):
    subs = []; cur = []; x = y = sx = sy = 0.0; cmd = None; lastc = None; lastq = None
    t = list(tokens(d)); i = 0
    def num():
        nonlocal i; v = t[i]; i += 1; return v
    while i < len(t):
        if isinstance(t[i], str): cmd = t[i]; i += 1
        elif cmd is None: break
        c = cmd; rel = c.islower(); C = c.upper()
        if C == 'Z':
            if cur: subs.append(cur); cur = []
            x, y = sx, sy; lastc = lastq = None; continue
        if C == 'M':
            if cur: subs.append(cur)
            nx, ny = num(), num()
            if rel: nx += x; ny += y
            x, y = nx, ny; sx, sy = x, y; cur = [(x, y)]; cmd = 'l' if rel else 'L'; lastc = lastq = None
        elif C == 'L':
            nx, ny = num(), num()
            if rel: nx += x; ny += y
            x, y = nx, ny; cur.append((x, y)); lastc = lastq = None
        elif C == 'H':
            nx = num(); x = nx + x if rel else nx; cur.append((x, y)); lastc = lastq = None
        elif C == 'V':
            ny = num(); y = ny + y if rel else ny; cur.append((x, y)); lastc = lastq = None
        elif C == 'C':
            a = [num() for _ in range(6)]
            if rel: a = [a[0]+x,a[1]+y,a[2]+x,a[3]+y,a[4]+x,a[5]+y]
            flat_cubic((x, y), (a[0], a[1]), (a[2], a[3]), (a[4], a[5]), cur); lastc = (a[2], a[3]); lastq = None; x, y = a[4], a[5]
        elif C == 'S':
            a = [num() for _ in range(4)]
            if rel: a = [a[0]+x,a[1]+y,a[2]+x,a[3]+y]
            c1 = (2*x-lastc[0], 2*y-lastc[1]) if lastc else (x, y)
            flat_cubic((x, y), c1, (a[0], a[1]), (a[2], a[3]), cur); lastc = (a[0], a[1]); lastq = None; x, y = a[2], a[3]
        elif C in 'QT':
            if C == 'Q':
                a = [num() for _ in range(4)]
                if rel: a = [a[0]+x,a[1]+y,a[2]+x,a[3]+y]
                q = (a[0], a[1]); e = (a[2], a[3])
            else:
                a = [num(), num()]
                if rel: a = [a[0]+x, a[1]+y]
                q = (2*x-lastq[0], 2*y-lastq[1]) if lastq else (x, y); e = (a[0], a[1])
            c1 = (x+2/3*(q[0]-x), y+2/3*(q[1]-y)); c2 = (e[0]+2/3*(q[0]-e[0]), e[1]+2/3*(q[1]-e[1]))
            flat_cubic((x, y), c1, c2, e, cur); lastq = q; lastc = None; x, y = e
        elif C == 'A':
            rx, ry, phi = num(), num(), num()
            # flags may be glued to the next number in compact SVG; tokenizer yields them as floats 0/1 or e.g. 1.5 for "01.5"
            fa = int(num()); fs = int(num()); nx, ny = num(), num()
            if rel: nx += x; ny += y
            flat_arc((x, y), rx, ry, phi, fa, fs, (nx, ny), cur); x, y = nx, ny; lastc = lastq = None
        else: break
    if cur: subs.append(cur)
    return subs

def fix_flags(d):
    # separate compact arc flags: "a1 1 0 01.5 2" -> flags are single chars 0/1 as 4th/5th args
    out = []; i = 0; n = len(d); cmd = None; argc = 0
    toks = []
    j = 0
    while j < n:
        c = d[j]
        if c.isalpha(): toks.append(c); j += 1
        elif c in ' ,\t\r\n': j += 1
        else:
            m = NUM.match(d, j)
            if not m: j += 1; continue
            toks.append(m.group()); j = m.end()
    # re-tokenise arc flags
    res = []; cmd = None; k = 0; idx = 0
    k = 0
    while k < len(toks):
        tk = toks[k]
        if tk.isalpha() and len(tk) == 1: cmd = tk; idx = 0; res.append(tk); k += 1; continue
        if cmd in ('a', 'A'):
            pos = idx % 7
            if pos in (3, 4) and len(tk) > 1 and tk[0] in '01' and not tk.startswith(('0.', '1.')) :
                res.append(tk[0]); toks[k] = tk[1:]; idx += 1; continue
        res.append(tk); idx += 1; k += 1
    return ' '.join(res)

def shape_polys(el):
    tag = el.tag.split('}')[1]; g = lambda k, dflt=0.0: float(el.get(k, dflt))
    if tag == 'path': return parse_path(fix_flags(el.get('d', '')))
    if tag == 'circle':
        cx, cy, r = g('cx'), g('cy'), g('r'); n = max(12, min(48, int(r * 6)))
        return [[(cx + r*math.cos(2*math.pi*i/n), cy + r*math.sin(2*math.pi*i/n)) for i in range(n)]]
    if tag == 'ellipse':
        cx, cy, rx, ry = g('cx'), g('cy'), g('rx'), g('ry'); n = 32
        return [[(cx + rx*math.cos(2*math.pi*i/n), cy + ry*math.sin(2*math.pi*i/n)) for i in range(n)]]
    if tag == 'rect':
        x, y, w, h = g('x'), g('y'), g('width'), g('height'); return [[(x, y), (x+w, y), (x+w, y+h), (x, y+h)]]
    if tag in ('polygon', 'polyline'):
        v = [float(a) for a in NUM.findall(el.get('points', ''))]; return [list(zip(v[0::2], v[1::2]))]
    return []

def simplify(poly):
    q = []
    for x, y in poly:
        p = (max(0, min(255, round((x + 0.5) * 15))), max(0, min(255, round((y + 0.5) * 15))))
        if not q or q[-1] != p: q.append(p)
    if len(q) > 1 and q[0] == q[-1]: q.pop()
    changed = True
    while changed and len(q) > 3:     # drop exactly collinear points
        changed = False; r = [q[0]]
        for i in range(1, len(q) - 1):
            a, b, c = r[-1], q[i], q[i+1]
            if (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0]) == 0 and (b[0]-a[0])*(c[0]-b[0]) + (b[1]-a[1])*(c[1]-b[1]) >= 0: changed = True; continue
            r.append(b)
        r.append(q[-1]); q = r
    return q

def compile_svg(path):
    root = ET.parse(path).getroot(); subs = []; eo = 0
    for el in root.iter():
        if not isinstance(el.tag, str): continue
        if el.tag.split('}')[1] in ('path', 'circle', 'ellipse', 'rect', 'polygon'):
            if el.get('fill-rule') == 'evenodd' or el.get('clip-rule') == 'evenodd': eo = 1
            for p in shape_polys(el):
                s = simplify(p)
                if len(s) >= 3: subs.append(s)
    out = bytearray([eo, min(len(subs), 255)])
    for s in subs[:255]:
        out += struct.pack('<H', len(s))
        for x, y in s: out += bytes((x, y))
    return bytes(out)

def main():
    src, dst = sys.argv[1], sys.argv[2]
    only = set(open(sys.argv[3]).read().split()) if len(sys.argv) > 3 else None
    files = sorted(glob.glob(os.path.join(src, '*.svg'))); recs = []; seen = {}
    for f in files:
        name = os.path.basename(f)[:-4]
        if only and name not in only: continue
        h = fnv(name)
        if h in seen: sys.exit('hash collision %s %s' % (name, seen[h]))
        seen[h] = name; recs.append((h, compile_svg(f)))
    recs.sort(key=lambda r: r[0]); n = len(recs); off = 8 + n * 8; idx = b''; data = b''
    for h, r in recs: idx += struct.pack('<II', h, off + len(data)); data += r
    open(dst, 'wb').write(b'FIC1' + struct.pack('<I', n) + idx + data)
    print('%d icons, %d bytes' % (n, 8 + len(idx) + len(data)))
main()
