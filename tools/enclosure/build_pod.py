"""Cute cat-ear DHT22 sensor pod (separate from the press cap; joined to the node by a short cable).
   python tools/enclosure/build_pod.py [outdir]     (pip install cadquery)
Layout (wall-mounted, upright): x = width, y = up, z = out of the wall. Board long axis along y.
Header + flat plug at the TOP edge, wires leave through the gap between the two cat ears.
Cat face engraved on the front. Vents (5 slots, 20 mm wide, y = 11..31 mm from the inner bottom) in the cover over the white sensor head. Depth between the two plates = 12 mm (user sketch).
(EST) = estimated from a photo of the board on the sketch: measure with a ruler/calipers, edit, rebuild."""
import sys, pathlib
import cadquery as cq

# ---- DHT22 / AM2302 module, upright (EST from photo: MEASURE) ----
PCB_W, PCB_L, PCB_T = 23.0, 38.0, 1.6        # width (x), length (y), thickness (EST except: board+head total 9.4 mm MEASURED with calipers)
HEAD_W, HEAD_L, HEAD_H = 15.1, 26.0, 7.8     # white sensor body; HEAD_H = 9.4 measured total - PCB_T
HEAD_TOP_FROM_EDGE = 10.4                    # head top edge is this far below the board's top edge (header edge)
HEAD_DX = 0.0                                # head centre offset from board centre in x
HOLE_D, HOLE_INSET_X, HOLE_INSET_Y = 3.0, 2.4, 2.4   # two mounting holes in the TOP corners
PLUG_W, PLUG_OUT, PLUG_H = 7.8, 12.5, 6.0    # flat plug: width, how far it sticks out past the top edge, height above board
# ---- pod ----
WALL, FLOOR, ROOF = 1.5, 1.5, 1.5
INNER_D = 12.0                               # depth between the two plates (user sketch: 12 mm)
CLEAR = 0.4
POST_H = 2.0
LIP_H, LIP_T, FIT = 1.8, 1.0, 0.25
NOTCH_W = 10.0                               # gap between the ears (user sketch: 10 mm)
EAR_H = 9.0
# cat face engraved into the front (roof) face, above the vents. Engraved, not raised: print the cover FRONT FACE DOWN on the bed.
FACE_DEPTH = 0.6                             # roof is 1.5 mm, so 0.9 mm stays solid
EYE_DX, EYE_W, EYE_H = 7.5, 4.0, 5.5         # eye centre offset from the middle, ellipse size
FACE_Y_EYE, FACE_Y_NOSE, FACE_Y_MOUTH = 43.5, 39.3, 36.9   # body coordinates (from the outer bottom edge)
MOUTH_R, MOUTH_LINE = 2.0, 0.8
# vents over the head
# user sketch: vent area 20 mm wide, from 11 mm above the INNER bottom edge up to 31 mm (20 mm tall)
VENT_X_W, VENT_Y0, VENT_Y1 = 20.0, 11.0, 31.0
SLOT_N, SLOT_W = 5, 2.0
SLOT_PITCH = (VENT_Y1 - VENT_Y0 - SLOT_W) / (SLOT_N - 1)

IN_W, IN_L = 30.0, 46.0                       # user sketch = INNER cavity (front view, wall-mounted): 30 wide x 46 tall x 12 deep
OUT_W, OUT_L = IN_W + 2 * WALL, IN_L + 2 * WALL   # outer 33 x 49 with 1.5 mm walls
TOP_ROOM = IN_L - PCB_L - CLEAR               # free space above the board's top edge inside the body (plug root)
PCB_X0 = WALL + (IN_W - PCB_W) / 2            # board centred in the width
PCB_Y0 = WALL + CLEAR                         # board bottom edge
PCB_Y1 = PCB_Y0 + PCB_L                       # board top edge (header edge)
PCB_Z0 = FLOOR + POST_H
CAVITY_TOP = FLOOR + INNER_D
ROOF_TOP = CAVITY_TOP + ROOF
cx = OUT_W / 2
hx0 = PCB_X0 + PCB_W / 2 + HEAD_DX - HEAD_W / 2
hy1 = PCB_Y1 - HEAD_TOP_FROM_EDGE
hy0 = hy1 - HEAD_L
HEAD_Z1 = PCB_Z0 + PCB_T + HEAD_H
holes = [(PCB_X0 + HOLE_INSET_X, PCB_Y1 - HOLE_INSET_Y), (PCB_X0 + PCB_W - HOLE_INSET_X, PCB_Y1 - HOLE_INSET_Y)]

def box(x0, y0, z0, x1, y1, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))
def rrect(w, h, r, z0, z1):
    return cq.Workplane("XY").box(w, h, z1 - z0, centered=False).translate((0, 0, z0)).edges("|Z").fillet(r)

def ghost_board():
    g = box(PCB_X0, PCB_Y0, PCB_Z0, PCB_X0 + PCB_W, PCB_Y1, PCB_Z0 + PCB_T)
    for (x, y) in holes:
        g = g.cut(cq.Workplane("XY").circle(HOLE_D / 2).extrude(PCB_T + 2).translate((x, y, PCB_Z0 - 1)))
    return g
def ghost_head():
    return box(hx0, hy0, PCB_Z0 + PCB_T, hx0 + HEAD_W, hy1, HEAD_Z1)
def ghost_plug():
    return box(cx - PLUG_W / 2, PCB_Y1 - 6.0, PCB_Z0 + PCB_T, cx + PLUG_W / 2, PCB_Y1 + PLUG_OUT, PCB_Z0 + PCB_T + PLUG_H)

R_OUT = 4.0
def make_base():
    b = rrect(OUT_W, OUT_L, R_OUT, 0, FLOOR)
    lo = rrect(OUT_W - 2 * WALL - 2 * FIT, OUT_L - 2 * WALL - 2 * FIT, 1.5, 0, FLOOR + LIP_H).translate((WALL + FIT, WALL + FIT, 0))
    li = rrect(OUT_W - 2 * WALL - 2 * FIT - 2 * LIP_T, OUT_L - 2 * WALL - 2 * FIT - 2 * LIP_T, 0.8, 0, FLOOR + LIP_H + 1).translate((WALL + FIT + LIP_T, WALL + FIT + LIP_T, FLOOR))
    b = b.union(lo.cut(li))
    for (x, y) in holes:                                       # standoffs + pins through the board holes
        b = b.union(cq.Workplane("XY").circle(HOLE_D / 2 + 1.5).extrude(FLOOR + POST_H).translate((x, y, 0)))
        b = b.union(cq.Workplane("XY").circle((HOLE_D - 0.4) / 2).extrude(PCB_T + 0.6).translate((x, y, PCB_Z0)))
    # two bottom-edge standoffs for the lower end of the board (no pins)
    for x in (PCB_X0 + 3.0, PCB_X0 + PCB_W - 3.0):
        b = b.union(box(x - 1.5, PCB_Y0 + 0.5, FLOOR, x + 1.5, PCB_Y0 + 3.5, PCB_Z0))
    # plug notch through the top lip
    b = b.cut(box(cx - NOTCH_W / 2, OUT_L - WALL - FIT - LIP_T - 1, FLOOR, cx + NOTCH_W / 2, OUT_L + 1, FLOOR + LIP_H + 1))
    return b

def make_cover():
    z_lo = FLOOR + LIP_H - 0.2
    c = rrect(OUT_W, OUT_L, R_OUT, z_lo, ROOF_TOP)
    # cat ears: two triangles on the top edge, either side of the plug notch
    ew = (OUT_W - NOTCH_W) / 2
    for side in (0, 1):
        x_out = 0 if side == 0 else OUT_W
        x_in = ew if side == 0 else OUT_W - ew
        x_pk = (x_out + x_in) / 2 + (0.0)
        tri = (cq.Workplane("XY").polyline([(x_out, OUT_L - 3), (x_in, OUT_L - 3), (x_pk, OUT_L + EAR_H)]).close()
               .extrude(ROOF_TOP - z_lo).translate((0, 0, z_lo)))
        tri = tri.edges("|Z").fillet(1.2)
        c = c.union(tri)
        inner = (cq.Workplane("XY").polyline([(x_pk - ew * 0.22, OUT_L - 1.5), (x_pk + ew * 0.22, OUT_L - 1.5), (x_pk, OUT_L + EAR_H * 0.45)]).close()
                 .extrude(0.7).translate((0, 0, ROOF_TOP - 0.6)))
        c = c.cut(inner)                                       # small inner-ear dimple on the front
    c = c.cut(rrect(IN_W, IN_L, 1.0, z_lo - 1, CAVITY_TOP).translate((WALL, WALL, 0)))   # cavity (after the ears are added)
    # plug notch cut through the whole top wall
    c = c.cut(box(cx - NOTCH_W / 2, OUT_L - WALL - 1, z_lo - 1, cx + NOTCH_W / 2, OUT_L + EAR_H + 2, ROOF_TOP + 1))
    # vent slots over the sensor head
    for i in range(SLOT_N):
        y0 = WALL + VENT_Y0 + i * SLOT_PITCH
        c = c.cut(box(cx - VENT_X_W / 2, y0, CAVITY_TOP - 1, cx + VENT_X_W / 2, y0 + SLOT_W, ROOF_TOP + 1))
    # --- cat face ---
    zf = ROOF_TOP - FACE_DEPTH
    for sx in (-1, 1):                                          # eyes
        eye = cq.Workplane("XY").ellipse(EYE_W / 2, EYE_H / 2).extrude(FACE_DEPTH + 1).translate((cx + sx * EYE_DX, FACE_Y_EYE, zf))
        c = c.cut(eye)
    nose = (cq.Workplane("XY").polyline([(cx - 1.6, FACE_Y_NOSE + 1.0), (cx + 1.6, FACE_Y_NOSE + 1.0), (cx, FACE_Y_NOSE - 1.0)]).close()
            .extrude(FACE_DEPTH + 1).translate((0, 0, zf)))
    c = c.cut(nose)
    for sx in (-1, 1):                                          # mouth: two small arcs, like the letter w
        ring = (cq.Workplane("XY").circle(MOUTH_R + MOUTH_LINE / 2).circle(MOUTH_R - MOUTH_LINE / 2).extrude(FACE_DEPTH + 1)
                .translate((cx + sx * MOUTH_R, FACE_Y_MOUTH, zf)))
        lower_half = box(cx + sx * MOUTH_R - MOUTH_R - 1, FACE_Y_MOUTH - MOUTH_R - 1, zf - 1, cx + sx * MOUTH_R + MOUTH_R + 1, FACE_Y_MOUTH, ROOF_TOP + 2)
        c = c.cut(ring.intersect(lower_half))
    return c

def vol(a, b):
    try: return a.intersect(b).val().Volume()
    except Exception: return 0.0

if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "pod_out"); out.mkdir(parents=True, exist_ok=True)
    base, cover = make_base(), make_cover()
    for name, part in (("dht22_pod_base", base), ("dht22_pod_cover", cover)):
        cq.exporters.export(part, str(out / (name + ".step"))); cq.exporters.export(part, str(out / (name + ".stl")))
        print(f"{name}: valid={part.val().isValid()} solids={len(part.solids().vals())} volume={part.val().Volume():.0f} mm3")
    print(f"inner {IN_W} x {IN_L} x {INNER_D} mm; head y {hy0 - WALL:.1f}..{hy1 - WALL:.1f} mm (inner coords), vents y {VENT_Y0}..{VENT_Y1} mm, plug-root room {TOP_ROOM:.1f} mm")
    print(f"body {OUT_W:.1f} x {OUT_L:.1f} mm, ears +{EAR_H} mm, depth {ROOF_TOP:.1f} mm; head-to-roof gap {CAVITY_TOP - HEAD_Z1:.1f} mm; plug-to-roof gap {CAVITY_TOP - (PCB_Z0 + PCB_T + PLUG_H):.1f} mm")
    bad = False
    for k, v in {"cover vs board": vol(cover, ghost_board()), "cover vs sensor head": vol(cover, ghost_head()),
                 "cover vs plug": vol(cover, ghost_plug()), "base vs board": vol(base, ghost_board()),
                 "base vs plug": vol(base, ghost_plug()), "base vs head": vol(base, ghost_head()),
                 "base vs cover": vol(base, cover)}.items():
        print(f"  {k}: {v:.2f} mm3"); bad |= v > 0.5
    sys.exit(1 if bad else 0)
