"""Slip-on press-node cap for the Secure SIR 021 timer. Builds STEP + STL with CadQuery and runs fit checks.
   python tools/enclosure/build_cap.py [outdir]     (pip install cadquery)
Frame: x right, y UP, z toward the room. Plate face z=0, wall z=-PD. Origin = bottom-left of the faceplate.
(EST) = estimated from a photo: measure with calipers and edit the numbers below, then rebuild."""
import math, sys, pathlib
import cadquery as cq

# ---- faceplate ----
PW, PH, PD, PR = 87.0, 85.0, 20.0, 3.0      # PD=20 confirmed by user; PW/PH from notes; PR (EST)
CLEAR, WALL, GRIP = 0.35, 2.4, 12.0
BTN, BTN_TOP, BTN_D = (69.0, 16.0), 1.5, 12.0   # BOOST centre (EST), height above face (EST), diameter (EST)
LEDS = [(38.0, 14.0), (45.0, 30.0), (57.0, 42.0)]  # (EST)
LED_D = 5.0
LED_CLEAR_Y, WIN_X0 = 45.0, 24.0
# ---- servo SG90 (SPEC) ----
SV_L, SV_W, SV_H, SV_TAB, SV_SHAFT_FROM_END, SV_CLEAR = 22.5, 12.2, 22.7, 32.5, 6.0, 0.3
# ---- arm ----
ARM_L, ARM_W, ARM_T, ZP, HORN_D = 40.0, 7.0, 3.2, 14.0, 7.2
TIP_R = ARM_W / 2 + 1.0                       # fingertip radius; its lowest point must land on the button top
PHI_P = math.degrees(math.asin((ZP - BTN_TOP - TIP_R) / ARM_L))
PIV_Y = BTN[1] + ARM_L * math.cos(math.radians(PHI_P))
PIV_X = BTN[0]

def box(x0, y0, z0, x1, y1, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))

def rrect(x0, y0, w, h, r, z0, z1):
    s = cq.Workplane("XY").box(w, h, z1 - z0, centered=False).translate((x0, y0, z0))
    return s.edges("|Z").fillet(r)

def cap():
    o = CLEAR + WALL
    shell = rrect(-o, -o, PW + 2*o, PH + 2*o, PR + o, -GRIP, WALL)
    cav = rrect(-CLEAR, -CLEAR, PW + 2*CLEAR, PH + 2*CLEAR, PR + CLEAR, -GRIP - 1, 0)
    c = shell.cut(cav)
    hx0 = PIV_X - 3 - SV_H - 5
    c = c.union(box(hx0, PIV_Y - SV_SHAFT_FROM_END - WALL, 0, hx0 + SV_H + 13, PIV_Y - SV_SHAFT_FROM_END + SV_L + WALL, ZP + SV_W/2 + WALL))
    c = c.union(box(4, PH - 28, 0, 31, PH - 4, 5))                         # board tray
    c = c.cut(box(WIN_X0, -o - 1, -1, PW + o + 1, LED_CLEAR_Y, WALL + 5))   # window: button + LEDs
    x1 = PIV_X - 3; y0 = PIV_Y - SV_SHAFT_FROM_END
    c = c.cut(box(x1 - SV_H - SV_CLEAR, y0 - SV_CLEAR, ZP - SV_W/2 - SV_CLEAR, x1 + SV_CLEAR, y0 + SV_L + SV_CLEAR, ZP + SV_W/2 + SV_CLEAR))
    c = c.cut(box(x1 - SV_H*0.45, PIV_Y - SV_TAB/2, ZP - 1.3, x1 - SV_H*0.45 + 5, PIV_Y + SV_TAB/2, ZP + 1.3))
    c = c.cut(box(PIV_X - 1.0, BTN[1] - TIP_R - 1, 0.4, PIV_X + ARM_T + 1.5, PIV_Y + 6.5, ZP + 6.5))   # arm swing slot
    c = c.cut(box(-o - 1, PH - 22, 7.4, -o + WALL + 3, PH - 12, 11.4))        # USB-C
    c = c.cut(box(PW/2 + 8, PH + CLEAR - 1, 1.2, PW/2 + 14, PH + o + 2, 4.7))  # probe cable
    c = c.cut(box(x1 - SV_H - 8, PIV_Y, 2.4, x1 - SV_H - 2, PIV_Y + 6, 6.4))   # servo wire
    return c

def ring():
    o = CLEAR + WALL
    r = rrect(-o, -o, PW + 2*o, PH + 2*o, PR + o, -GRIP, 3)
    return r.cut(rrect(-CLEAR, -CLEAR, PW + 2*CLEAR, PH + 2*CLEAR, PR + CLEAR, -GRIP - 1, 4))

def arm_flat():       # lies in XY, pivot at origin, tip toward -y; ARM_T thick in z
    a = cq.Workplane("XY").circle(5.5).extrude(ARM_T)
    bar = cq.Workplane("XY").center(0, -ARM_L / 2).rect(ARM_W, ARM_L).extrude(ARM_T)
    tip = cq.Workplane("XY").center(0, -ARM_L).circle(ARM_W / 2 + 1).extrude(ARM_T)
    a = a.union(bar).union(tip)
    a = a.cut(cq.Workplane("XY").circle(HORN_D / 2).extrude(ARM_T))
    return a

def arm_pose(phi_deg):  # arm in the box frame: hangs from the pivot, swings in the y-z plane
    a = arm_flat().rotate((0, 0, 0), (0, 1, 0), 90)        # thickness along +x (0..ARM_T), bar along -y
    a = a.rotate((0, 0, 0), (1, 0, 0), phi_deg)            # swing about the shaft (x axis)
    return a.translate((PIV_X, PIV_Y, ZP))      # horn plane 3 mm outboard of the servo face (x1 + 3)

def vol(s): return s.val().Volume()
def inter(a, b): return a.intersect(b).val().Volume() if a.intersect(b).vals() else 0.0

if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    out.mkdir(parents=True, exist_ok=True)
    C, R, A = cap(), ring(), arm_flat()
    for name, s in (("sir021_cap", C), ("sir021_fit_ring", R), ("sir021_arm", A)):
        cq.exporters.export(s, str(out / f"{name}.step")); cq.exporters.export(s, str(out / f"{name}.stl"))
    plate = rrect(0, 0, PW, PH, PR, -PD, 0)
    button = cq.Workplane("XY").center(*BTN).circle(BTN_D / 2).extrude(BTN_TOP)
    leds = [cq.Workplane("XY").center(*p).circle(LED_D / 2).extrude(0.8) for p in LEDS]
    x1 = PIV_X - 3; y0 = PIV_Y - SV_SHAFT_FROM_END
    servo = box(x1 - SV_H, y0, ZP - SV_W/2, x1, y0 + SV_L, ZP + SV_W/2)
    print("press angle %.1f deg, pivot (%.1f, %.1f), arm L %.0f" % (PHI_P, PIV_X, PIV_Y, ARM_L))
    for n, s in (("cap", C), ("ring", R), ("arm", A)):
        bb = s.val().BoundingBox()
        print("%-5s valid=%s solids=%d vol=%.0f mm3 bbox %.1f x %.1f x %.1f" % (n, s.val().isValid(), len(s.solids().vals()), vol(s), bb.xlen, bb.ylen, bb.zlen))
    print("fit checks (overlap volumes, mm3, want 0):")
    print("  cap vs faceplate      ", round(inter(C, plate), 3))
    print("  cap vs BOOST button   ", round(inter(C, button), 3))
    print("  cap vs LEDs           ", round(sum(inter(C, l) for l in leds), 3))
    print("  cap vs servo body     ", round(inter(C, servo), 3))
    for phi in (0, PHI_P / 2, PHI_P):
        print("  cap vs arm at %4.1f deg " % phi, round(inter(C, arm_pose(phi)), 3))
    tip = arm_pose(PHI_P).val().BoundingBox()
    print("  fingertip lowest z at press: %.2f mm (button top %.2f)" % (tip.zmin, BTN_TOP))
    pb = arm_pose(PHI_P).intersect(button).vals()
    print("  arm touches button at press angle:", bool(pb))
