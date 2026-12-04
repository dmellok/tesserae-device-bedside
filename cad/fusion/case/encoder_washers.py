#!/usr/bin/env python3
"""A row of spacer washers for the rotary encoder, as one STL.

    python3 encoder_washers.py

Runs in plain Python, not in Fusion; it needs manifold3d and numpy.

A washer goes over the encoder's threaded bushing before the bushing goes through the bracket, so it ends up between the encoder's body and the bracket's
inner face. The whole encoder then sits further into the case by the washer's thickness, and the shaft, and the knob on it, stick out that much less.

Each washer is 12 mm across with a 7.4 mm hole (the thread is 7 mm). The notches in its rim say which it is: one notch for the thinnest, one more for each
step up. They can be stacked.

Limits, from the model:
  - the knob. Its back face is 1 mm off the side of the case (2 mm with a knob printed before 3 December 2026) and it moves 0.5 mm when pressed, so the
    washers must add up to less than 0.5 mm with the current knob, or 1.5 mm with the older one, or the knob rubs the case.
  - the nut. 3.8 mm of thread stands through the bracket and the nut is 2 mm thick, so more than about 1.6 mm leaves the nut short of thread.
  - the bracket splint (encoder_splint.py), if one is fitted: the encoder's board is 0.8 mm from it, so no more than 0.6 mm.
"""
import os, struct
import numpy as np
from manifold3d import Manifold

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..', '..', 'print', 'encoder-washers.stl'))
THICK = [0.4, 0.6, 0.8, 1.0, 1.2, 1.6]     # all multiples of a 0.2 mm layer
OD, BORE, PITCH, SEG = 12.0, 7.4, 15.0, 96
NOTCH = (0.9, 0.7)                         # each notch in the rim: width, depth

def washer(t, notches):
    w = Manifold.cylinder(t, OD/2, OD/2, SEG) - Manifold.cylinder(t + 2, BORE/2, BORE/2, SEG).translate((0, 0, -1))
    for k in range(notches):
        a = (k - (notches - 1)/2)*18.0      # degrees apart, the group centred on the +Y side
        n = Manifold.cube((NOTCH[0], NOTCH[1] + 1, t + 2), True).translate((0, OD/2 - NOTCH[1] + (NOTCH[1] + 1)/2, t/2)).rotate((0, 0, a))
        w -= n
    return w

def write_stl(path, m):
    mesh = m.to_mesh(); v = np.asarray(mesh.vert_properties)[:, :3]; t = np.asarray(mesh.tri_verts)
    tri = v[t]; nrm = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); L = np.linalg.norm(nrm, axis=1); nrm[L > 0] /= L[L > 0][:, None]
    out = np.zeros(len(tri), dtype=np.dtype([('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')])); out['n'] = nrm; out['v'] = tri
    with open(path, 'wb') as f:
        f.write(b'Bedside Dashboard encoder washers'.ljust(80, b' ')); f.write(struct.pack('<I', len(tri))); f.write(out.tobytes())

if __name__ == '__main__':
    parts = []
    for i, t in enumerate(THICK):
        w = washer(t, i + 1); assert len(w.decompose()) == 1
        parts.append(w.translate(((i - (len(THICK) - 1)/2)*PITCH, 0, 0)))
        print('%d notch%s  %.1f mm thick' % (i + 1, '' if i == 0 else 'es', t))
    plate = Manifold.compose(parts); b = plate.bounding_box()
    write_stl(OUT, plate); print('wrote %s: %.1f x %.1f x %.1f mm' % (os.path.basename(OUT), b[3] - b[0], b[4] - b[1], b[5] - b[2]))
