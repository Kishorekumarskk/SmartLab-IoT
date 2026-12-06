SMARTLAB READER NODE - 3D PRINTED BOX (Team 11)
================================================
Made from your ruler measurements:
  perfboard 150 x 90 mm | RC522 60 x 40 mm | OLED 27.8 x 27.5 mm | buzzer 12 mm | ESP32 DevKit V1 30-pin
Outside size of the closed box: 170.8 x 110.8 x 53.8 mm (fits any 220 x 220 mm printer bed)

FILES
  SmartLab_Box_Base.stl            the box (print open side UP)
  SmartLab_Box_Lid_normal_0.40.stl the lid (print flat face DOWN, pockets UP)  <- default
  SmartLab_Box_Lid_tight_0.25.stl  same lid, tighter fit (use if the normal lid is loose)
  SmartLab_Box_Lid_loose_0.60.stl  same lid, looser fit (use if the normal lid will not go in)
  FitTest_1_modules.stl            30-min test: RC522 / OLED / buzzer pockets + OLED window
  FitTest_2_lid_corner.stl         20-min test: a wall + 3 lid lips (1 notch = 0.25, 2 = 0.40, 3 = 0.60)
  make_box.py / check_fit.py       the model itself: change a number, run "python make_box.py out"

PRINT ORDER (saves filament if a size is off)
  1. FitTest_1 + FitTest_2 together. Press the real RC522, OLED, buzzer into the pockets.
     Push the 3 lid lips into the test wall -> pick the lip that slides in with light friction.
  2. Base, then the lid file with the matching clearance.

PRINT SETTINGS (PLA)
  0.2 mm layers, 3 walls, 15-20 % infill, NO supports needed for any file.
  Base: about 115 cm3 / 140 g. Lid: about 45 cm3 / 55 g.

WHAT GOES WHERE
  BASE
   - Perfboard sits on 4 corner standoffs (10 mm tall, room for the solder joints underneath)
     plus 4 edge pads, and is boxed in by 4 L-shaped corner fences -> it cannot slide, no screws needed.
     Optional: M3 x 6 self-tapping screws through the perfboard corner holes into the standoffs.
   - USB slot (40 x 25 mm) in the middle of one short wall. Put the ESP32 at that end with its
     USB port facing the slot. The slot is tall enough whether the ESP32 lies flat or sits on dupont plugs.
   - Vent slots on both long walls (the ESP32 gets warm with Wi-Fi on).
   - 4 shallow circles underneath for rubber feet.
  LID (the modules hang under the lid, the wires go down to the perfboard)
   - RC522 pocket at the far end (away from the USB). Put the RC522 in with its 8 pins pointing DOWN
     into the box. The plate over it is only 1.4 mm thick, and the "tap here" rings on top mark the spot.
   - OLED pocket in the middle + a 25 x 16 mm window. Glass side against the lid, pins pointing DOWN.
   - Buzzer pocket with 7 sound holes next to it.
   - Small friction ribs hold the RC522 and OLED. A dot of hot glue on each corner makes it permanent.
   - Wire notches in each pocket wall so the jumpers can leave sideways.
   - 4 x M3 screws (10-12 mm) through the lid corners into the base posts.

CHECKED IN THE COMPUTER MODEL (check_fit.py)
   - lid (all 3 versions) vs base: 0 overlap
   - perfboard, ESP32 (flat AND on dupont plugs), RC522 + its header and plugs, OLED, buzzer: 0 overlap with the box
   - 19 mm of free space above the ESP32 for the jumper wires
   - USB plug fits the slot at both ESP32 heights

IF SOMETHING IS OFF
   Measure the part, then change the matching number at the top of make_box.py:
     rc_l / rc_w (RC522), oled_l / oled_w, buz_d, pcb_l / pcb_w, pcb_hole_inset,
     clr_part (pocket gap, default 0.45), above_board (box height), usb_w / usb_h.
   Then: pip install trimesh manifold3d ; python make_box.py out
