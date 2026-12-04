# A splint for a cracked encoder bracket, to glue into a case that is already built. Run after case_mk3.py in the same script.
#
# The bracket is the wall on the frame plate that the encoder's threaded bushing bolts through. It stands on the edge of the opening in the plate for the
# encoder board, with a rib at each end. The splint is one U-shaped piece that glues against the bracket's inner face (the face the encoder's body sits
# against): a block in each corner between the bracket and a rib, the full height of the bracket, joined by a rail that runs under the encoder's body and
# down into the opening, across the line where the bracket meets the plate. It adds nothing to the outside, and the encoder sits exactly where it did.
#
# It prints with its big flat face, the one that glues to the bracket, on the bed, with no supports.
SOUT = '/Users/kayden/Developer/PlatformIO/tesserae-device-bedside/cad/'
SP_U0, SP_U1 = 232.4, 238.1          # from 0.8 mm off the encoder board to the bracket's inner face
SP_V0, SP_V1 = 133.3, 166.7          # between the two ribs, 0.1 mm off each
SP_W0, SP_W1 = 6.1, 27.3             # from just behind the bezel, inside the plate's opening, to just under the top of the bracket
SP_BLOCK, SP_RAIL = 7.9, 9.9         # how far each block reaches in from its rib (the encoder's body and legs start 0.5 mm further in), and the top of the rail (0.5 mm under them)
def splint():
    s = U([obox(SP_U0, SP_V0, SP_W0, SP_U1, SP_V0 + SP_BLOCK, SP_W1), obox(SP_U0, SP_V1 - SP_BLOCK, SP_W0, SP_U1, SP_V1, SP_W1), obox(SP_U0, SP_V0, SP_W0, SP_U1, SP_V1, SP_RAIL)])
    # the two upright corners that go into the corners between bracket and rib are cut back, for glue and for any blob the print left there
    k = 0.8
    cuts = [obox(SP_U1 - k, SP_V0 - 1, SP_W0 - 1, SP_U1 + 1, SP_V0 + k, SP_W1 + 1), obox(SP_U1 - k, SP_V1 - k, SP_W0 - 1, SP_U1 + 1, SP_V1 + 1, SP_W1 + 1)]
    # below the plate's back face (W 8.0) the opening is narrower at each end than the gap between the ribs, so the blocks are stepped to sit on the plate
    cuts += [obox(SP_U0 - 1, SP_V0 - 1, SP_W0 - 1, SP_U1 + 1, 135.0, 8.1), obox(SP_U0 - 1, 165.0, SP_W0 - 1, SP_U1 + 1, SP_V1 + 1, 8.1)]
    return SUB(s, cuts)
def run(_context: str):
    case = doc_named('Bedside case'); case.activate()
    design = adsk.fusion.Design.cast(app.activeProduct); rc = design.rootComponent
    for o in [o for o in rc.occurrences if o.name.startswith('Encoder splint')]: o.deleteMe()
    occ = rc.occurrences.addNewComponent(adsk.core.Matrix3D.create()); occ.component.name = 'Encoder splint'
    add_bodies(occ.component, [('Splint', splint(), (230, 120, 30))], design)
    # anything it runs into
    oc = adsk.core.ObjectCollection.create()
    for o in rc.occurrences:
        if not o.name.startswith(('MK I ', 'MK II ', 'MK II.I ', 'Test fit', 'Print parts')): oc.add(o)
    ii = design.createInterferenceInput(oc); ii.areCoincidentFacesIncluded = False
    res = design.analyzeInterference(ii); n = 0
    for i in range(res.count):
        r = res.item(i); a, c = r.entityOne, r.entityTwo
        if (a.name == 'Splint') != (c.name == 'Splint'):
            pts = [(lambda p: (p.x/MM, math.sin(math.radians(15))*p.y/MM + math.cos(math.radians(15))*(p.z/MM - 12), math.cos(math.radians(15))*p.y/MM - math.sin(math.radians(15))*(p.z/MM - 12)))(v.geometry) for v in r.interferenceBody.vertices]
            print('   at', ' '.join('%s %.2f..%.2f' % (k, min(q[i] for q in pts), max(q[i] for q in pts)) for i, k in enumerate('uvw')))
            n += 1; print('CLASH', a.parentComponent.name + '/' + a.name, '<->', c.parentComponent.name + '/' + c.name, round(r.interferenceBody.volume*1000, 2), 'mm3')
    print('splint clashes:', n)
    # the print file: the face that glues to the bracket on the bed
    b = splint(); m = adsk.core.Matrix3D.create()
    m.setToRotation(math.radians(15), adsk.core.Vector3D.create(1, 0, 0), adsk.core.Point3D.create(0, 0, 0)); tbm.transform(b, m)      # stand the frame upright
    m.setToRotation(math.radians(90), adsk.core.Vector3D.create(0, 1, 0), adsk.core.Point3D.create(0, 0, 0)); tbm.transform(b, m)       # then lay the bracket's face on the bed
    bb = b.boundingBox
    if abs(bb.maxPoint.z - bb.minPoint.z)/MM > SP_U1 - SP_U0 + 0.01: m.setToRotation(math.radians(180), adsk.core.Vector3D.create(0, 1, 0), adsk.core.Point3D.create(0, 0, 0)); tbm.transform(b, m); bb = b.boundingBox
    t = adsk.core.Matrix3D.create(); t.translation = adsk.core.Vector3D.create(-(bb.minPoint.x + bb.maxPoint.x)/2, -(bb.minPoint.y + bb.maxPoint.y)/2, -bb.minPoint.z); tbm.transform(b, t)
    tmp = rc.occurrences.addNewComponent(adsk.core.Matrix3D.create()); tmp.component.name = 'Splint export'
    bf = tmp.component.features.baseFeatures.add(); bf.startEdit(); tmp.component.bRepBodies.add(b, bf); bf.finishEdit()
    body = tmp.component.bRepBodies.item(0); bb = body.boundingBox; em = design.exportManager
    opt = em.createSTLExportOptions(body, SOUT + 'print/encoder-bracket-splint.stl'); opt.meshRefinement = adsk.fusion.MeshRefinementSettings.MeshRefinementHigh
    print('splint %.1f x %.1f x %.1f mm  %.2f cm3  lumps %d  stl %s' % ((bb.maxPoint.x - bb.minPoint.x)/MM, (bb.maxPoint.y - bb.minPoint.y)/MM, (bb.maxPoint.z - bb.minPoint.z)/MM, body.volume, body.lumps.count, em.execute(opt)))
    # which face is down: the area of the faces lying on the bed
    print('on the bed: %.0f mm2' % sum(f.area*100 for f in body.faces if abs(f.boundingBox.maxPoint.z) < 1e-4 and abs(f.boundingBox.minPoint.z) < 1e-4))
    tmp.deleteMe(); occ.deleteMe()
