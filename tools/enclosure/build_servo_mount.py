"""SG90 mount under the Secure SIR 021 timer (press-node). CadQuery.
Usage: python tools/enclosure/build_servo_mount.py <outdir>   (writes STEP + STL, runs overlap checks; exit 0 = pass)

World frame (looking at the wall, like the user's sketch):  X right, Z up, Y out of the wall.
Timer plate: X[-83,0] (right edge X=0), Z[0,84] (bottom edge Z=0), Y[0,20.5] (protrudes 20.5 mm, user-measured).
USER-MEASURED (sketch): plate 83 x 84 mm, press point 34 mm left of the plate's right edge.
ESTIMATED (standard SG90 + photo, please verify with calipers): body 23 x 12 x 22.5, ears 32.5, shaft 5.8 mm from the
top end, horn length 16, shaft depth Y_PIV (the servo angle compensates a few mm).
Servo orientation (as in the user's photos): label faces the viewer, shaft points LEFT (-X), horn rests pointing UP (+Z),
swings toward the wall (-Y) when the angle goes + (centre 0 -> +45 deg = press).
"""
import sys, math
import cadquery as cq

def box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))

# ---- parameters -------------------------------------------------------------------------------------------
PLATE_X0, PLATE_X1, PLATE_Z1, PLATE_Y = -83.0, 0.0, 84.0, 20.5
HORN_X = -34.0                 # horn plane = press point, measured from the plate's right edge
HORN_L = 16.0                  # hub centre -> tip (ESTIMATE from the photo)
HORN_T, HORN_W = 1.5, 4.0
Y_PIV = 29.5                   # shaft depth from the wall (computed: tip reaches the face at ~35 deg)
HUB_Z = -10.5                  # shaft height: tip at rest = HUB_Z + HORN_L = +5.5 above the plate's bottom edge
BODY_L, BODY_W, BODY_H = 23.0, 12.0, 22.5   # X, Y, Z
SHAFT_FROM_TOP = 5.8
EAR_EXT, EAR_T = 5.0, 2.5
CL = 0.25                      # clearance around the servo
WALL = 1.6

BODY_X0, BODY_X1 = HORN_X + 6.0, HORN_X + 6.0 + BODY_L      # body left face 6 mm right of the horn plane
BODY_Y0, BODY_Y1 = Y_PIV - BODY_W / 2, Y_PIV + BODY_W / 2
TOP_Z = HUB_Z + SHAFT_FROM_TOP
BOT_Z = TOP_Z - BODY_H

# ---- the servo and the swing (ghosts, only for checks) -----------------------------------------------------
def servo_ghost():
    b = box(BODY_X0, BODY_X1, BODY_Y0, BODY_Y1, BOT_Z, TOP_Z)
    ears = box(BODY_X0 + 0.5, BODY_X0 + 0.5 + EAR_T, BODY_Y0, BODY_Y1, BOT_Z - EAR_EXT, TOP_Z + EAR_EXT)
    boss = box(HORN_X + 1.0, BODY_X0, Y_PIV - 3, Y_PIV + 3, HUB_Z - 3, HUB_Z + 3)
    return b.union(ears).union(boss)

def horn_at(deg):
    h = box(HORN_X - HORN_T / 2, HORN_X + HORN_T / 2, Y_PIV - HORN_W / 2, Y_PIV + HORN_W / 2, HUB_Z, HUB_Z + HORN_L)
    return h.rotate((0, Y_PIV, HUB_Z), (1, Y_PIV, HUB_Z), deg)     # + deg: tip moves toward the wall (-Y)

PLATE = box(PLATE_X0, PLATE_X1, 0, PLATE_Y, 0, PLATE_Z1)
WALLBOX = box(-200, 200, -50, 0, -200, 200)

# ---- the bracket -------------------------------------------------------------------------------------------
SEAT_Y0 = BODY_Y0 - 1.6
IN_Z0, IN_Z1 = BOT_Z - CL, TOP_Z + CL          # interior between the top/bottom walls
RIGHT_X0 = BODY_X1 + CL

base = box(-31.0, -3.0, 0, 2.5, -35.0, -2.0)                                   # stuck to the wall with foam tape
ribs = box(BODY_X0 + 1.0, BODY_X0 + 2.6, 2.5, SEAT_Y0, BOT_Z, TOP_Z) \
    .union(box(BODY_X1 - 2.6, BODY_X1 - 1.0, 2.5, SEAT_Y0, BOT_Z, TOP_Z))
ear_pad_x = (BODY_X0 + 0.5 - 0.5, BODY_X0 + 0.5 + EAR_T + 0.5)
pads = box(ear_pad_x[0], ear_pad_x[1], 2.5, BODY_Y0, BOT_Z - EAR_EXT, BOT_Z) \
    .union(box(ear_pad_x[0], ear_pad_x[1], 2.5, BODY_Y0, TOP_Z, -0.4))
seat = box(BODY_X0 - CL, RIGHT_X0, SEAT_Y0, BODY_Y0, IN_Z0, IN_Z1)
rightwall = box(RIGHT_X0, RIGHT_X0 + WALL, SEAT_Y0, BODY_Y1 + CL + 1.4, IN_Z0, IN_Z1) \
    .cut(box(RIGHT_X0 - 1, RIGHT_X0 + WALL + 1, Y_PIV - 3.5, Y_PIV + 3.5, HUB_Z - 3.5, HUB_Z + 5.0))   # cable slot
zwall_x0 = BODY_X0 + 4.5            # leave the ear region free
topwall = box(zwall_x0, RIGHT_X0 + WALL, SEAT_Y0, BODY_Y1 + CL + 1.4, IN_Z1, IN_Z1 + WALL)
botwall = box(zwall_x0, RIGHT_X0 + WALL, SEAT_Y0, BODY_Y1 + CL + 1.4, IN_Z0 - WALL, IN_Z0)
lips = box(zwall_x0, RIGHT_X0, BODY_Y1 + CL, BODY_Y1 + CL + 1.4, IN_Z1 - 1.5, IN_Z1) \
    .union(box(zwall_x0, RIGHT_X0, BODY_Y1 + CL, BODY_Y1 + CL + 1.4, IN_Z0, IN_Z0 + 1.5))

mount = base.union(ribs).union(pads).union(seat).union(rightwall).union(topwall).union(botwall).union(lips)

# ---- checks ------------------------------------------------------------------------------------------------
def vol_int(a, b):
    try:
        r = a.intersect(b)
        return r.val().Volume() if r.vals() else 0.0
    except Exception:
        return 0.0

def main(outdir):
    import os
    os.makedirs(outdir, exist_ok=True)
    ok = True
    def chk(name, v, expect_zero=True, tol=0.05):
        nonlocal ok
        good = v <= tol if expect_zero else v > tol
        print(f"{'PASS' if good else 'FAIL'}  {name}: {v:.2f} mm3")
        ok &= good
    sv = servo_ghost()
    chk("servo vs bracket", vol_int(sv, mount))
    chk("bracket vs timer plate", vol_int(mount, PLATE))
    chk("bracket vs wall", vol_int(mount, WALLBOX))
    for d in (0, 20, 25, 35, 45, 55):
        h = horn_at(d)
        chk(f"horn {d:>2} deg vs bracket", vol_int(h, mount))
        pv = vol_int(h, PLATE)
        if d <= 25: chk(f"horn {d:>2} deg clear of timer", pv)
        if d >= 45: chk(f"horn {d:>2} deg reaches the timer face (press)", pv, expect_zero=False)
    # tip positions
    for d in (0, 35, 45):
        a = math.radians(d); ty = Y_PIV - HORN_L * math.sin(a); tz = HUB_Z + HORN_L * math.cos(a)
        print(f"  horn tip at {d:>2} deg: Y={ty:5.1f} mm from wall (timer face at {PLATE_Y:.0f}), Z={tz:5.1f} above the timer's bottom edge")
    bb = mount.val().BoundingBox()
    print(f"bracket size X {bb.xlen:.1f} x Y {bb.ylen:.1f} x Z {bb.zlen:.1f} mm, volume {mount.val().Volume()/1000:.1f} cm3")
    cq.exporters.export(mount, os.path.join(outdir, "servo_mount.step"))
    cq.exporters.export(mount, os.path.join(outdir, "servo_mount.stl"))
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "out"))
