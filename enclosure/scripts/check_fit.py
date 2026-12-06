import make_box as mb
from make_box import box, cyl, P, derived
base, D = mb.make_base(P)
H, t, oy, ox = D['H'], P['lid_t'], D['oy'], D['ox']
L = mb.lid_layout(P, D)
res = {}
for clr in (0.25, 0.40, 0.60):
    lid = mb.make_lid(P, clr).rotate([180, 0, 0]).translate([0, oy, H + t])
    res[f'lid{clr} vs base overlap cm3'] = round(( lid ^ base).volume() / 1000, 4)
lid = mb.make_lid(P, 0.40).rotate([180, 0, 0]).translate([0, oy, H + t])
bx0, by0, bz = D['bx0'], D['by0'], D['board_z']
rx, ry = L['rc']; olx, oly = L['oled']; bzx, bzy = L['buz']
parts = {
 'perfboard': box(P['pcb_l'], P['pcb_w'], P['pcb_t'], bx0, by0, bz),
 'ESP32 on dupont (high)': box(51.5, 28.5, 4.8, bx0 + 2, oy/2 - 14.25, D['board_top'] + 14),
 'ESP32 flat (low)': box(51.5, 28.5, 4.8, bx0 + 2, oy/2 - 14.25, D['board_top'] + 0.2),
 'RC522 board': box(P['rc_w'], P['rc_l'], P['rc_t'], rx - P['rc_w']/2, ry - P['rc_l']/2, H - P['rc_t']),
 'RC522 header+dupont': box(22, 2.6, 22.5, rx - 11, ry + P['rc_l']/2 - 4, H - P['rc_t'] - 22.5),
 'OLED pcb': box(P['oled_l'], P['oled_w'], 1.6, olx - P['oled_l']/2, oly - P['oled_w']/2, H - 1.5 - 1.6),
 'OLED glass': box(26, 19, 1.5, olx - 13, oly - 9.5, H - 1.5),
 'buzzer': cyl(P['buz_d'], P['buz_h'], bzx, bzy, H - P['buz_h']),
}
enc = base + lid
for k, m in parts.items():
    res[f'{k} hits box (cm3)'] = round((m ^ enc).volume() / 1000, 4)
# parts that must not touch each other
res['ESP32 high vs OLED header zone'] = round((parts['ESP32 on dupont (high)'] ^ box(30, 30, 25, olx-15, oly-15, H-28)).volume(), 3)
res['RC522 header vs ESP32 high'] = round((parts['RC522 header+dupont'] ^ parts['ESP32 on dupont (high)']).volume(), 3)
# room left above the high ESP32 for wires
res['gap ESP32 top -> lid underside (mm)'] = round(H - (D['board_top'] + 14 + 4.8), 1)
# USB slot covers both ESP32 heights?
uz0 = D['board_top'] + P['usb_gap']; uz1 = uz0 + P['usb_h']
for name, zc in (('high', D['board_top'] + 14 + 1.6 + 1.6), ('low', D['board_top'] + 0.2 + 1.6 + 1.6)):
    res[f'USB plug ({name}) inside slot'] = (zc - 4 >= uz0) and (zc + 4 <= uz1)
for k, v in res.items(): print(f'{k:42s} {v}')
