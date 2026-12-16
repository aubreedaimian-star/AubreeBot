// Press-node cap for the Secure SIR 021 wall timer (DRAFT v0.1 - not yet printed, not rendered by the author)
// Slip-on cap: wraps the 20 mm proud faceplate, no glue, nothing touches the mains unit or the wall.
// Frame: x right, y UP, z toward the room. Face of the plate is z=0, wall is z=-PD. Origin = bottom-left corner of the faceplate.
// Numbers marked (EST) come from a photo, (SPEC) from datasheets: CHECK ALL WITH CALIPERS before printing the real cap.
// Print: PLA, 0.2 mm layers, 3 walls. Part = "ring" first (fit test), then "cap", "arm".

part = "cap";            // "ring" | "cap" | "arm" | "all" (preview only)

// ---- faceplate (user: 20 mm proud; W,H from earlier notes, flush-mount faceplate) ----
PW = 87; PH = 85; PD = 20;
PR = 3;                  // plate corner radius (EST - measure)
// ---- fit ----
CLEAR = 0.35;            // gap per side; ring tells you the right number (0.2 tight .. 0.5 loose)
WALL  = 2.4;             // side wall and top plate
GRIP  = 12;              // how far the side walls reach down the plate (<= PD)
// ---- controls on the face (EST, origin bottom-left, mm) ----
BTN = [69, 16];          // BOOST button centre
BTN_TOP = 1.5;           // button top above the face (EST). 0 if flush
LEDS = [[38,14],[45,30],[57,42]];   // 30/60/120 min LEDs, kept clear for the later LDRs
LED_CLEAR_Y = 45;        // window covers everything below this y on the right side
WIN_X0 = 24;
// ---- servo SG90 (SPEC; measure yours) ----
SV_L = 22.5; SV_W = 12.2; SV_H = 22.7;   // body: L along y, W along z, H along shaft (x)
SV_TAB = 32.5; SV_SHAFT_FROM_END = 6;     // shaft sits 6 mm from one end of L
SV_CLEAR = 0.3;
// ---- arm (printed, screws onto the SG90 single horn) ----
ARM_L = 40;              // pivot to fingertip
ARM_W = 7; ARM_T = 3.2;
ZP = 14;                 // pivot height above the face when arm hangs straight (clear of window frame)
HORN_D = 7.2;            // hole for the horn boss (check)
// derived: arm reaches the button top when tilted by PHI_P
PHI_P = asin((ZP - BTN_TOP) / ARM_L);     // press angle (about 19 deg for the defaults)
PIV_Y = BTN[1] + ARM_L * cos(PHI_P);      // pivot y so the fingertip lands on the button centre
PIV_X = BTN[0];
echo("servo swing needed (deg):", PHI_P, " pivot y:", PIV_Y);
assert(PIV_Y + SV_L < PH + 12, "servo too high: shorten ARM_L");

$fn = 48;
e = 0.01;

module rrect(w, h, r, t) { translate([r, r, 0]) linear_extrude(t) offset(r) square([w - 2*r, h - 2*r]); }

// the cavity the plate sits in
module plate_cavity() {
  translate([-CLEAR, -CLEAR, -GRIP - e]) rrect(PW + 2*CLEAR, PH + 2*CLEAR, PR + CLEAR, GRIP + e);
}

module ring() {          // fit test: wall only, no top
  difference() {
    translate([-CLEAR - WALL, -CLEAR - WALL, -GRIP]) rrect(PW + 2*(CLEAR + WALL), PH + 2*(CLEAR + WALL), PR + CLEAR + WALL, GRIP + 3);
    plate_cavity();
    translate([-CLEAR, -CLEAR, -GRIP - 1]) rrect(PW + 2*CLEAR, PH + 2*CLEAR, PR + CLEAR, GRIP + 5);
  }
}

module servo_pocket() {  // servo lies with its shaft along +x; shaft axis at (PIV_Y, ZP)
  y0 = PIV_Y - SV_SHAFT_FROM_END;                 // lower end of the body
  x1 = PIV_X - 3;                                  // horn side face of the body
  translate([x1 - SV_H - SV_CLEAR, y0 - SV_CLEAR, ZP - SV_W/2 - SV_CLEAR])
    cube([SV_H + 2*SV_CLEAR, SV_L + 2*SV_CLEAR, SV_W + 2*SV_CLEAR]);
  // mounting tabs run along y beyond the body (tab span SV_TAB): relief slot
  translate([x1 - SV_H*0.45, PIV_Y - SV_TAB/2, ZP - 1.3]) cube([5, SV_TAB, 2.6]);
}

module cap() {
  difference() {
    union() {
      // shell
      difference() {
        translate([-CLEAR - WALL, -CLEAR - WALL, -GRIP]) rrect(PW + 2*(CLEAR + WALL), PH + 2*(CLEAR + WALL), PR + CLEAR + WALL, GRIP + WALL);
        plate_cavity();
      }
      // servo housing block on the top plate (open to the lower side for the arm)
      translate([PIV_X - 3 - SV_H - 5, PIV_Y - SV_SHAFT_FROM_END - 2.4, 0])
        cube([SV_H + 8 + 5, SV_L + 4.8, ZP + SV_W/2 + 2.4]);
      // board tray (ESP32-S3 Zero 23.5 x 18) left of the servo, on stand-offs
      translate([4, PH - 28, 0]) cube([27, 24, 5]);
    }
    // window: button + LEDs stay free, plus 1.5 mm margin
    translate([WIN_X0, -CLEAR - WALL - 1, -1]) cube([PW, LED_CLEAR_Y + CLEAR + WALL + 1, WALL + 5]);
    servo_pocket();
    // arm slot: lets the arm swing from hanging to pressing
    translate([PIV_X - 0.5, BTN[1] - 1, 0.4]) cube([ARM_T + 1.5, ARM_L + 4, ZP + 1]);
    // USB-C of the ESP32 board points out of the left side wall
    translate([-CLEAR - WALL - 1, PH - 22, 2.4 + 5]) cube([WALL + 4, 10, 4]);
    // DS18B20 cable exit, top
    translate([PW/2 + 8, PH + CLEAR - 1, 1.2]) cube([6, WALL + 3, 3.5]);
    // cable hole servo wire to the board
    translate([PIV_X - 3 - SV_H - 8, PIV_Y, 2.4]) cube([6, 6, 4]);
  }
}

module arm() {           // print flat; horn hole at the pivot end, rounded fingertip with a pad
  difference() {
    union() {
      hull() { cylinder(d = 11, h = ARM_T); translate([0, -ARM_L, 0]) cylinder(d = ARM_W, h = ARM_T); }
      translate([0, -ARM_L, 0]) cylinder(d = ARM_W + 2, h = ARM_T);
    }
    translate([0, 0, -e]) cylinder(d = HORN_D, h = ARM_T + 1);
    for (a = [0, 90, 180, 270]) translate([0, 0, -e]) rotate(a) translate([4.2, 0, 0]) cylinder(d = 1.6, h = ARM_T + 1);
  }
}

if (part == "ring") ring();
else if (part == "cap") cap();
else if (part == "arm") arm();
else { color("silver") translate([0, 0, -PD]) rrect(PW, PH, PR, PD); cap(); }
