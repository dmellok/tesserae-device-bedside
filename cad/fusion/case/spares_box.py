#!/usr/bin/env python3
"""A box for the spare parts that go with the device: eight Cherry MX switches and a set of printed keycaps, under a sliding lid.

    python3 spares_box.py [preview.png]

Like keycap_plates.py this runs in plain Python, not in Fusion. It needs fonttools, manifold3d and numpy (and pillow for the optional
preview picture). It writes spares-box-tray.stl and spares-box-lid.stl to ../../print, each turned to the way it prints.

The tray has a row of square wells along the front, one for each switch, and behind it a grid of shallow pockets, one for each keycap. A switch
drops into its well as far as the flange round its housing, pins down. A keycap sits top up on the edge of its skirt, with its post in a
recess, so the mark on it can be read. The lid's underside is 0.5 mm above the caps and 0.6 mm above the switches' sliders, so nothing can leave
its place while the lid is on.

The lid slides in from the right-hand end, in a dovetail down both long sides and across the left end. A low ridge under its tail drops inside the
right-hand wall as it closes, which holds it shut; pull on the grooves in its top to open it.

Coordinates: x across, y front to back, z up, in mm, with the tray's outside corner at the origin.
"""
import os, struct, sys
import numpy as np
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
from manifold3d import CrossSection, FillRule, Manifold, Mesh

HERE = os.path.dirname(os.path.abspath(__file__))
PRINT = os.path.normpath(os.path.join(HERE, '..', '..', 'print'))
FONT = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'tools', 'BarlowCondensed-Medium.ttf'))

# What it holds. The box is as wide as the longer of one row of caps and the row of switches.
SWITCHES = 8
CAP_COLS, CAP_ROWS = 8, 4       # 32 caps: a whole plate of 30 (keycap_plates.py) with two to spare

# The keycap, from case_mk3.py: 17.5 wide, 19.1 front to back, 5.5 from its top to the edge of its skirt, and the post 1.9 longer than the skirt.
CAP = (17.5, 19.1); CAP_SKIRT, CAP_POST = 5.5, 1.9
CAP_GAP = 0.2                   # room round a cap in its pocket, each side
CAP_PITCH = (19.5, 22.6)        # 2 mm between caps across and 3.5 mm front to back, where a fingertip goes to lift one
CAP_LEDGE = 1.8                 # width of the floor round the edge of a pocket, which the skirt (1.2 mm thick) stands on
CAP_NEST = 2.5                  # how far a cap sits down into its pocket

# The switch, from Cherry's drawing: a 14 mm square body 5 mm deep under the flange, pins and pegs 3.3 mm longer, and the top of the slider
# 11.6 mm above the flange's underside. The flange is 15.6 mm square.
SW_HOLE = 14.3                  # the well, for the 14 mm body
SW_DEEP = 5.0 + 3.3 + 0.3       # its depth under the flange
SW_UP = 11.6
SW_PITCH = 19.5
SW_ROW = 19.5                   # depth of the strip the wells are in

WALL, FLOOR = 3.2, 1.2
LID_T = 2.4                     # the lid's thickness
LID_BEVEL = 2.4                 # how far its edges lean in from bottom to top: a 45 degree dovetail, so the lid can lift no further than the gap at its edges
LID_IN = 1.8                    # how far its bottom edge reaches into each wall
LID_GAP, LID_PLAY = 0.2, 0.15   # room at each edge of the lid, and between its underside and the top of the right-hand wall
END = 2.6                       # clear floor inside the right-hand wall, where the ridge under the lid drops in
RIDGE = (0.8, 30.0)             # that ridge: height, and length across the lid. The lid can lift 0.2, so it has to bow 0.6 mm to pass
SLATS = (5, 2.0, 4.5, 1.0)      # finger grooves in the lid's top: how many, width, pitch, depth. The same 2 mm at 4.5 mm as the rear shell's slats
LABEL, LABEL_H, LABEL_DEEP = 'SPARES', 14.0, 0.4      # sunk into the lid's top: the text, the height of its capitals, how deep
STEPS = 8

# Worked out from the above
IN_W = max(CAP_COLS*CAP_PITCH[0], SWITCHES*SW_PITCH) + END
IN_D = SW_ROW + CAP_ROWS*CAP_PITCH[1]
OUT_W, OUT_D = IN_W + 2*WALL, IN_D + 2*WALL
Z_FLANGE = FLOOR + SW_DEEP                     # top of the switch strip, which the flanges sit on
Z_LID = Z_FLANGE + SW_UP + 0.6                 # the lid's underside
Z_CAP = Z_LID - 0.5 - CAP_SKIRT                # the floor the caps' skirts stand on
Z_TOP = Z_LID + LID_T                          # top of the box

def box(x0, y0, z0, x1, y1, z1): return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))
def prism_x(profile, x0, x1):
    # a (y, z) outline pulled along x
    return CrossSection([profile], FillRule.NonZero).extrude(x1 - x0).rotate((90, 0, 90)).translate((x0, 0, 0))
def prism_y(profile, y0, y1):
    # an (x, z) outline pulled along y
    return CrossSection([[(x, z) for x, z in profile]], FillRule.NonZero).extrude(y1 - y0).rotate((90, 0, 0)).translate((0, y1, 0))

def cap_centres():
    x0 = WALL + (IN_W - END - CAP_COLS*CAP_PITCH[0])/2; y0 = WALL + SW_ROW
    return [(x0 + (c + 0.5)*CAP_PITCH[0], y0 + (r + 0.5)*CAP_PITCH[1]) for r in range(CAP_ROWS) for c in range(CAP_COLS)]
def switch_centres():
    x0 = WALL + (IN_W - END - SWITCHES*SW_PITCH)/2
    return [(x0 + (i + 0.5)*SW_PITCH, WALL + SW_ROW/2) for i in range(SWITCHES)]

def lid_solid(grow=0.0, long=0.0):
    # The lid as a plain slab with its left, front and back edges leaning in. grow makes it bigger all round, for the slot it runs in; long carries
    # it out past the right-hand end, so that slot is open there.
    x0, x1 = WALL - LID_IN + LID_GAP - grow, OUT_W + long
    y0, y1 = WALL - LID_IN + LID_GAP - grow, OUT_D - (WALL - LID_IN + LID_GAP) + grow
    z0, z1 = Z_LID, Z_TOP + (1.0 if grow else 0)                # the slot is open at the top: only its leaning sides hold the lid down
    k = LID_BEVEL/LID_T; b = k*(z1 - z0)
    slab = prism_x([(y0, z0), (y1, z0), (y1 - b, z1), (y0 + b, z1)], x0, x1)
    lean = prism_y([(x0 - 0.01, z0 - 0.01), (x0 + b, z1 + 0.01), (x0 - 0.01, z1 + 0.01)], y0 - 1, y1 + 1)      # the wedge the left end loses
    return slab - lean

def tray():
    body = box(0, 0, 0, OUT_W, OUT_D, Z_TOP)
    # the inside, down to the caps' floor, and the lid's slot above it
    body -= box(WALL, WALL, Z_CAP, WALL + IN_W, WALL + IN_D, Z_LID + 0.01)
    body -= lid_solid(LID_GAP, 1.0)
    body -= box(OUT_W - WALL - 0.01, WALL, Z_LID - LID_PLAY, OUT_W + 1, OUT_D - WALL, Z_TOP + 1)      # the right-hand wall stops just under the lid
    # the strip of wells for the switches is lower than the caps' floor
    body -= box(WALL, WALL, Z_FLANGE, WALL + IN_W, WALL + SW_ROW, Z_CAP + 0.01)
    for x, y in switch_centres(): body -= box(x - SW_HOLE/2, y - SW_HOLE/2, FLOOR, x + SW_HOLE/2, y + SW_HOLE/2, Z_FLANGE + 0.01)
    # a pocket for each cap: its skirt stands on the edge and its post hangs in the recess in the middle
    w, d = CAP[0]/2 + CAP_GAP, CAP[1]/2 + CAP_GAP
    cuts = []
    for x, y in cap_centres():
        cuts.append(box(x - w + CAP_LEDGE, y - d + CAP_LEDGE, Z_CAP - CAP_POST - 0.4, x + w - CAP_LEDGE, y + d - CAP_LEDGE, Z_CAP + 0.01))
    body -= Manifold.compose(cuts)
    # the ribs between the pockets, which keep each cap in its place
    ribs = []
    x0, y0 = cap_centres()[0]; x0 -= CAP_PITCH[0]/2; y0 -= CAP_PITCH[1]/2
    xr, yr = CAP_PITCH[0] - 2*w, CAP_PITCH[1] - 2*d
    for c in range(1, CAP_COLS): ribs.append(box(x0 + c*CAP_PITCH[0] - xr/2, WALL + SW_ROW, Z_CAP - 0.01, x0 + c*CAP_PITCH[0] + xr/2, WALL + IN_D, Z_CAP + CAP_NEST))
    for r in range(0, CAP_ROWS + 1):
        ya, yb = y0 + r*CAP_PITCH[1] - yr/2, y0 + r*CAP_PITCH[1] + yr/2
        ribs.append(box(WALL, max(ya, WALL + SW_ROW), Z_CAP - 0.01, WALL + IN_W, min(yb, WALL + IN_D), Z_CAP + CAP_NEST))
    ribs.append(box(WALL, WALL + SW_ROW, Z_CAP - 0.01, x0 + xr/2, WALL + IN_D, Z_CAP + CAP_NEST))                                      # left of the first column
    ribs.append(box(x0 + CAP_COLS*CAP_PITCH[0] - xr/2, WALL + SW_ROW, Z_CAP - 0.01, WALL + IN_W - END, WALL + IN_D, Z_CAP + CAP_NEST)) # right of the last, short of the lid's ridge
    for rib in ribs: body += rib
    # between the caps in a column the rib is cut down to the floor in the middle, so a fingertip can get under a cap's front and back edges
    for x, y in cap_centres():
        for s in (-1, 1): body -= box(x - 5, y + s*CAP_PITCH[1]/2 - yr/2 - 0.01, Z_CAP, x + 5, y + s*CAP_PITCH[1]/2 + yr/2 + 0.01, Z_CAP + CAP_NEST + 0.01)
    return body

class Outline(BasePen):
    def __init__(self, gs): super().__init__(gs); self.contours = []
    def _moveTo(self, p): self.contours.append([p])
    def _lineTo(self, p): self.contours[-1].append(p)
    def _curveToOne(self, b, c, d):
        a = self.contours[-1][-1]
        for i in range(1, STEPS + 1):
            t = i/STEPS; s = 1 - t
            self.contours[-1].append(tuple(s*s*s*a[k] + 3*s*s*t*b[k] + 3*s*t*t*c[k] + t*t*t*d[k] for k in (0, 1)))

def text(s, cap_h):
    # the word as a flat shape, capitals cap_h tall, its lower left corner on the origin; and its width
    font = TTFont(FONT); gs = font.getGlyphSet(); cmap = font.getBestCmap()
    k = cap_h/font['OS/2'].sCapHeight; polys = []; x = 0.0
    for ch in s:
        g = gs[cmap[ord(ch)]]; pen = Outline(gs); g.draw(pen)
        polys += [(np.array(c, dtype=np.float64) + (x, 0))*k for c in pen.contours if len(c) > 2]
        x += g.width + 40          # a little letterspacing, as capitals want
    return CrossSection(polys, FillRule.NonZero), (x - 40)*k

def lid():
    body = lid_solid()
    n, sw, sp, sd = SLATS
    xs = OUT_W - 9.0 - (n - 1)*sp           # the first groove; the last is 9 mm from the lid's tail
    for i in range(n): body -= box(xs + i*sp - sw/2, OUT_D/2 - 20, Z_TOP - sd, xs + i*sp + sw/2, OUT_D/2 + 20, Z_TOP + 1)
    shape, tw = text(LABEL, LABEL_H)
    body -= shape.extrude(LABEL_DEEP + 1).translate((WALL + 12.0, OUT_D/2 - LABEL_H/2, Z_TOP - LABEL_DEEP))
    # the ridge under the tail, just inside the right-hand wall, with a ramp on both sides
    h, L = RIDGE; xr = OUT_W - WALL - 0.3
    body += prism_y([(xr - 2*h - 0.6, Z_LID + 0.01), (xr, Z_LID + 0.01), (xr - h, Z_LID - h), (xr - h - 0.6, Z_LID - h)], OUT_D/2 - L/2, OUT_D/2 + L/2)
    return body

def write_stl(path, m):
    mesh = m.to_mesh(); v = np.asarray(mesh.vert_properties)[:, :3]; t = np.asarray(mesh.tri_verts)
    tri = v[t]; nrm = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); L = np.linalg.norm(nrm, axis=1); nrm[L > 0] /= L[L > 0][:, None]
    out = np.zeros(len(tri), dtype=np.dtype([('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')])); out['n'] = nrm; out['v'] = tri
    with open(path, 'wb') as f:
        f.write(b'Bedside Dashboard spares box'.ljust(80, b' ')); f.write(struct.pack('<I', len(tri))); f.write(out.tobytes())

def read_stl(path):
    d = open(path, 'rb').read(); n = struct.unpack('<I', d[80:84])[0]
    a = np.frombuffer(d, dtype=np.dtype([('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')]), count=n, offset=84)
    verts, idx = np.unique(np.round(a['v'].reshape(-1, 3).astype(np.float64), 4), axis=0, return_inverse=True)
    return Manifold(Mesh(vert_properties=verts.astype(np.float32), tri_verts=idx.reshape(-1, 3).astype(np.uint32)))

def contents():
    # the real keycap in every pocket, and a plain stand-in for each switch, where they sit in the box
    cap = read_stl(os.path.join(PRINT, 'keycap-bar.stl')).rotate((180, 0, 0))      # top up; its post is on the origin, 3.1 mm off the middle
    lo, hi = cap.bounding_box()[:3], cap.bounding_box()[3:]
    cap = cap.translate((0, -(lo[1] + hi[1])/2, -hi[2]))
    caps = [cap.translate((x, y, Z_CAP + CAP_SKIRT)) for x, y in cap_centres()]
    sw = box(-7, -7, -5, 7, 7, 0) + box(-7.8, -7.8, 0, 7.8, 7.8, 1.0) + box(-7, -7, 1.0, 7, 7, 6.6) + box(-3.6, -2.8, 6.6, 3.6, 2.8, 11.6) + Manifold.cylinder(3.3, 2.0, 2.0, 24).translate((0, 0, -8.3))
    return caps, [sw.translate((x, y, Z_FLANGE)) for x, y in switch_centres()]

def check(t, l):
    # nothing may cut into anything else, and the lid has to slide all the way out
    assert t.status().name == 'NoError' and l.status().name == 'NoError'
    assert len(t.decompose()) == 1 and len(l.decompose()) == 1
    caps, sws = contents()
    for name, part in (('tray', t), ('lid', l)):
        for kind, things in (('cap', caps), ('switch', sws)):
            worst = max((part ^ x).volume() for x in things)
            assert worst < 0.01, (name, kind, worst)
    plain = lid_solid()         # without the ridge, which is meant to ride over the right-hand wall
    worst = max((t ^ plain.translate((dx, 0, 0))).volume() for dx in np.arange(0, OUT_W + 1, 4.0))
    assert worst < 0.01, ('lid in its slot', worst)
    assert (t ^ l).volume() < 0.01, 'the ridge, lid shut'
    assert (t ^ l.translate((0, 0, LID_GAP - 0.05))).volume() < 0.01, 'the lid has a little play'
    assert (t ^ l.translate((0, 0, LID_GAP + 0.1))).volume() > 0.5, 'the dovetail holds the lid down'
    print('checked: %d caps and %d switches clear the tray and the lid; the lid slides out freely and cannot lift' % (len(caps), len(sws)))

def preview(path, t, l):
    # A picture of the box with everything in it and the lid slid part of the way off, drawn with a depth buffer: no perspective, lit from the upper left.
    from PIL import Image
    caps, sws = contents()
    parts = [(t, (62, 62, 66))] + [(c, (226, 120, 60) if i % CAP_COLS == CAP_COLS - 1 else (158, 158, 158)) for i, c in enumerate(caps)]
    parts += [(s, (34, 34, 36)) for s in sws] + [(l.translate((OUT_W*0.55, 0, 0)), (222, 212, 190))]
    az, el = np.radians(24), np.radians(50)
    right = np.array([np.cos(az), np.sin(az), 0]); fwd = np.array([-np.sin(az)*np.cos(el), np.cos(az)*np.cos(el), -np.sin(el)]); up = np.cross(right, fwd)
    light = np.array([-0.5, -0.3, 0.82]); light /= np.linalg.norm(light)
    tris, cols = [], []
    for m, colour in parts:
        mesh = m.to_mesh(); tri = np.asarray(mesh.vert_properties)[:, :3].astype(np.float64)[np.asarray(mesh.tri_verts)]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
        keep = n @ fwd < 0
        tris.append(tri[keep]); cols.append(np.outer(0.38 + 0.62*np.clip(n[keep] @ light, 0, 1), colour))
    tri = np.vstack(tris); col = np.vstack(cols)
    P = np.stack([tri @ right, -(tri @ up), tri @ fwd], axis=2)
    SS = 3; scale = 6.0*SS; lo = P[:, :, :2].reshape(-1, 2).min(axis=0) - 6; hi = P[:, :, :2].reshape(-1, 2).max(axis=0) + 6
    W, H = int((hi[0] - lo[0])*scale), int((hi[1] - lo[1])*scale)
    P[:, :, :2] = (P[:, :, :2] - lo)*scale
    img = np.full((H, W, 3), (245.0, 243.0, 238.0)); zb = np.full((H, W), np.inf)
    for (a, b, c), k in zip(P, col):
        x0, x1 = max(int(min(a[0], b[0], c[0])), 0), min(int(max(a[0], b[0], c[0])) + 1, W - 1)
        y0, y1 = max(int(min(a[1], b[1], c[1])), 0), min(int(max(a[1], b[1], c[1])) + 1, H - 1)
        d = (b[1] - c[1])*(a[0] - c[0]) + (c[0] - b[0])*(a[1] - c[1])
        if x1 < x0 or y1 < y0 or abs(d) < 1e-9: continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        u = ((b[1] - c[1])*(xs - c[0]) + (c[0] - b[0])*(ys - c[1]))/d; v = ((c[1] - a[1])*(xs - c[0]) + (a[0] - c[0])*(ys - c[1]))/d; w = 1 - u - v
        z = u*a[2] + v*b[2] + w*c[2]; view = zb[y0:y1 + 1, x0:x1 + 1]
        hit = (u >= -1e-6) & (v >= -1e-6) & (w >= -1e-6) & (z < view)
        view[hit] = z[hit]; img[y0:y1 + 1, x0:x1 + 1][hit] = k
    Image.fromarray(img.clip(0, 255).astype(np.uint8)).resize((W//SS, H//SS), Image.LANCZOS).save(path); print('wrote', path)

if __name__ == '__main__':
    t, l = tray(), lid(); check(t, l)
    # the tray prints as it stands; the lid prints top down, so the ridge under its tail points up
    lf = l.rotate((180, 0, 0)); lo = lf.bounding_box()[:3]; lf = lf.translate((-lo[0], -lo[1], -lo[2]))
    for name, m in (('spares-box-tray', t), ('spares-box-lid', lf)):
        lo, hi = m.bounding_box()[:3], m.bounding_box()[3:]
        write_stl(os.path.join(PRINT, name + '.stl'), m)
        print('%-16s %.1f x %.1f x %.1f mm, %.1f cm3' % (name, hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], m.volume()/1000))
    if len(sys.argv) > 1: preview(sys.argv[1], t, l)
