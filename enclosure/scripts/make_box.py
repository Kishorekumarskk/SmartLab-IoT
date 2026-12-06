"""
SmartLab reader node enclosure - parametric generator (Team 11)
Measured parts (mm, from SK's ruler photos):
  perfboard  LABTECH 9x15 : 150 x 90 x 1.6
  RC522 (HW-126)          : 60 x 40 x 1.6, 8-pin header on one 40 mm edge
  OLED 0.96" SSD1306      : 27.5 x 27.8, glass about 1.5 mm thick on the front
  buzzer                  : dia 12, about 9.5 tall
  ESP32 DevKit V1 30-pin  : about 51.5 x 28.5, micro-USB on one short end
Everything is a parameter at the top: change a number, run again, new STLs.
"""
import math, sys, json
import numpy as np
import trimesh
from manifold3d import Manifold, CrossSection
import manifold3d as m3d

# ------------------------------------------------------------------ PARAMETERS
P = dict(
    # parts
    pcb_l=150.0, pcb_w=90.0, pcb_t=1.6,
    pcb_hole_inset=4.5, pcb_hole_d=3.2,      # corner holes of the perfboard (centre from edges)
    rc_l=60.0, rc_w=40.0, rc_t=1.6,
    oled_l=27.8, oled_w=27.5,
    oled_win_l=25.0, oled_win_w=16.0,        # window over the glass (active area is ~22 x 11)
    buz_d=12.0, buz_h=9.5,
    # fit clearances
    clr_part=0.45,        # gap per side around RC522 / OLED / buzzer pockets
    clr_board=0.6,        # gap per side around the perfboard inside its fences
    # box
    wall=2.4, floor=2.0, lid_t=2.2,
    margin=8.0,           # space between perfboard edge and inner wall (corner screw posts live here)
    standoff_h=10.0,      # room under the perfboard for solder joints + wires
    above_board=38.0,     # room above the perfboard for ESP32 + dupont wires + wires to the lid
    post=7.0,             # corner screw post size (M3)
    screw_pilot=2.6,      # M3 self-tapping pilot hole
    screw_clear=3.4,      # M3 clearance hole in the lid
    lip_h=5.0, lip_t=1.6, # lid lip that drops inside the walls
    usb_w=40.0, usb_h=25.0, usb_gap=-2.5,   # USB slot on the short wall (above the board top)
    rim_h_rc=4.0, rim_h_oled=4.0, rim_h_buz=7.0, rim_t=1.6,
)

def box(x, y, z, cx=0, cy=0, cz=0):
    return Manifold.cube([x, y, z]).translate([cx, cy, cz])

def cyl(d, h, cx=0, cy=0, cz=0, n=64):
    return Manifold.cylinder(h, d / 2, d / 2, n).translate([cx, cy, cz])

def rounded_rect_prism(x, y, h, r, cx, cy, cz):
    """axis-aligned rounded rectangle prism, (cx,cy) = lower-left corner"""
    if r < 0.05:
        return box(x, y, h, cx, cy, cz)
    cs = CrossSection.square([x - 2 * r, y - 2 * r]).translate([r, r]).offset(r, m3d.JoinType.Round, circular_segments=32)
    return cs.extrude(h).translate([cx, cy, cz])

def U(parts):
    out = parts[0]
    for p in parts[1:]:
        out = out + p
    return out

def derived(P):
    D = {}
    D['ix'] = P['pcb_l'] + 2 * P['margin']          # inner length
    D['iy'] = P['pcb_w'] + 2 * P['margin']          # inner width
    D['ox'] = D['ix'] + 2 * P['wall']
    D['oy'] = D['iy'] + 2 * P['wall']
    D['board_z'] = P['floor'] + P['standoff_h']      # underside of perfboard
    D['board_top'] = D['board_z'] + P['pcb_t']
    D['H'] = D['board_top'] + P['above_board']       # base height (lid sits on top)
    D['bx0'] = P['wall'] + P['margin']               # perfboard lower-left corner (outer coords)
    D['by0'] = P['wall'] + P['margin']
    return D

# ------------------------------------------------------------------ BASE
def make_base(P):
    D = derived(P)
    w, f = P['wall'], P['floor']
    ox, oy, H = D['ox'], D['oy'], D['H']
    shell = rounded_rect_prism(ox, oy, H, 3.0, 0, 0, 0) - box(D['ix'], D['iy'], H, w, w, f)

    parts = [shell]
    # corner screw posts (M3) for the lid
    s = P['post']
    posts = []
    for (px, py) in [(w, w), (w + D['ix'] - s, w), (w, w + D['iy'] - s), (w + D['ix'] - s, w + D['iy'] - s)]:
        posts.append(box(s, s, H - f, px, py, f) - cyl(P['screw_pilot'], 14, px + s / 2, py + s / 2, H - 14))
    parts += posts

    # perfboard standoffs at the 4 corner holes (+ pilot for M3 self-tapping screw)
    bx0, by0, bz = D['bx0'], D['by0'], D['board_z']
    ins = P['pcb_hole_inset']
    for hx in (bx0 + ins, bx0 + P['pcb_l'] - ins):
        for hy in (by0 + ins, by0 + P['pcb_w'] - ins):
            parts.append(cyl(7.0, P['standoff_h'], hx, hy, f) - cyl(P['screw_pilot'], P['standoff_h'] + 1, hx, hy, f))
    # extra support pads under the middle of each long edge (board rests here even if holes don't line up)
    for hy in (by0 + 2.5, by0 + P['pcb_w'] - 2.5):
        parts.append(box(12, 5, P['standoff_h'], bx0 + P['pcb_l'] / 2 - 6, hy - 2.5, f))
    for hx in (bx0 + 2.5, bx0 + P['pcb_l'] - 2.5):
        parts.append(box(5, 12, P['standoff_h'], hx - 2.5, by0 + P['pcb_w'] / 2 - 6, f))

    # L-shaped corner fences: hold the perfboard in place (no screws needed)
    c = P['clr_board']
    fh = P['standoff_h'] + P['pcb_t'] + 3.0          # 3 mm above the board top
    L, t = 12.0, 2.0
    x0, x1 = bx0 - c, bx0 + P['pcb_l'] + c
    y0, y1 = by0 - c, by0 + P['pcb_w'] + c
    for (cx, sx) in ((x0, -1), (x1, 1)):
        for (cy, sy) in ((y0, -1), (y1, 1)):
            ax = cx if sx > 0 else cx - t       # fence along y
            parts.append(box(t, L, fh, ax, (cy - L) if sy > 0 else cy, f))
            ay = cy if sy > 0 else cy - t       # fence along x
            parts.append(box(L, t, fh, (cx - L) if sx > 0 else cx, ay, f))
    base = U(parts)

    # USB slot on the short wall at x=0, centred on the box width, starting just above the board top
    uz = D['board_top'] + P['usb_gap']
    slot = CrossSection.square([P['usb_w'] - 6, P['usb_h'] - 6]).translate([3, 3]).offset(3, m3d.JoinType.Round, circular_segments=32)
    base = base - slot.extrude(w + 2).rotate([90, 0, 90]).translate([-1, oy / 2 - P['usb_w'] / 2, uz])

    # ventilation slots on both long walls (upper half)
    for i in range(9):
        sx = w + 30 + i * 12
        for wy in (-1, oy - w - 1):
            base = base - rounded_rect_prism(3.0, w + 2, 18.0, 0.01, sx, wy, H - 26)
    # rubber-foot circles on the bottom (0.6 mm deep recesses, 10 mm dia)
    for fx in (12, ox - 12):
        for fy in (12, oy - 12):
            base = base - cyl(10.4, 0.6, fx, fy, -0.01)
    return base, D

# ------------------------------------------------------------------ LID (modelled in print orientation: outer face on the bed, z=0)
def lid_layout(P, D):
    """centres of the lid parts in BOX coordinates (x along length, y along width)"""
    ox, oy = D['ox'], D['oy']
    return dict(
        rc=(ox - P['wall'] - P['margin'] - 2 - P['rc_w'] / 2 - 4, oy / 2),   # RC522 at the far end (away from the USB)
        oled=(ox * 0.50, oy / 2 + 14),
        buz=(ox * 0.50, oy / 2 - 22),
    )

def make_lid(P, clr_lip):
    D = derived(P)
    w, t = P['wall'], P['lid_t']
    ox, oy = D['ox'], D['oy']
    # lid is printed upside down; mirror y so that it lands correctly when flipped onto the base
    plate = rounded_rect_prism(ox, oy, t, 3.0, 0, 0, 0)
    parts = [plate]
    # lip ring that drops inside the walls, notched at the 4 corner posts
    ix, iy = D['ix'], D['iy']
    lo_x, lo_y = ix - 2 * clr_lip, iy - 2 * clr_lip
    lip = box(lo_x, lo_y, P['lip_h'], w + clr_lip, w + clr_lip, t) - box(lo_x - 2 * P['lip_t'], lo_y - 2 * P['lip_t'], P['lip_h'] + 1, w + clr_lip + P['lip_t'], w + clr_lip + P['lip_t'], t - 0.5)
    s = P['post'] + 0.6
    for (px, py) in [(w, w), (w + ix - s, w), (w, w + iy - s), (w + ix - s, w + iy - s)]:
        lip = lip - box(s, s, P['lip_h'] + 2, px, py, t - 1)
    parts.append(lip)

    L = lid_layout(P, D)
    def flip(x, y):  # box coords -> lid print coords (mirror in y)
        return x, oy - y

    c, rt = P['clr_part'], P['rim_t']
    # RC522 pocket: rim around the board (60 along y, 40 along x), board's flat side against the lid
    rx, ry = flip(*L['rc'])
    pl_x, pl_y = P['rc_w'] + 2 * c, P['rc_l'] + 2 * c
    rim = box(pl_x + 2 * rt, pl_y + 2 * rt, P['rim_h_rc'], rx - pl_x / 2 - rt, ry - pl_y / 2 - rt, t) - box(pl_x, pl_y, P['rim_h_rc'] + 1, rx - pl_x / 2, ry - pl_y / 2, t - 0.5)
    # friction ribs (take up the clearance at 8 points)
    for sx in (-1, 1):
        for yy in (-pl_y / 4, pl_y / 4):
            rim = rim + box(c - 0.1, 2.0, P['rim_h_rc'], rx + sx * pl_x / 2 - (c - 0.1 if sx > 0 else 0), ry + yy - 1, t)
    for sy in (-1, 1):
        for xx in (-pl_x / 4, pl_x / 4):
            rim = rim + box(2.0, c - 0.1, P['rim_h_rc'], rx + xx - 1, ry + sy * pl_y / 2 - (c - 0.1 if sy > 0 else 0), t)
    # wire exit notch on the header end (8 pins sit on one 40 mm edge)
    rim = rim - box(24, rt + 2, P['rim_h_rc'] + 1, rx - 12, ry + pl_y / 2 - 1, t + 1.2)
    rim = rim - box(24, rt + 2, P['rim_h_rc'] + 1, rx - 12, ry - pl_y / 2 - rt - 1, t + 1.2)
    parts.append(rim)

    # OLED pocket + window
    oxx, oyy = flip(*L['oled'])
    ol_x, ol_y = P['oled_l'] + 2 * c, P['oled_w'] + 2 * c
    orim = box(ol_x + 2 * rt, ol_y + 2 * rt, P['rim_h_oled'], oxx - ol_x / 2 - rt, oyy - ol_y / 2 - rt, t) - box(ol_x, ol_y, P['rim_h_oled'] + 1, oxx - ol_x / 2, oyy - ol_y / 2, t - 0.5)
    for sx in (-1, 1):
        orim = orim + box(c - 0.1, 2.0, P['rim_h_oled'], oxx + sx * ol_x / 2 - (c - 0.1 if sx > 0 else 0), oyy - 1, t)
    orim = orim - box(14, rt + 2, P['rim_h_oled'] + 1, oxx - 7, oyy + ol_y / 2 - 1, t + 1.2)   # header side notch
    parts.append(orim)

    # buzzer pocket
    bxx, byy = flip(*L['buz'])
    bd = P['buz_d'] + 2 * c
    brim = cyl(bd + 2 * rt, P['rim_h_buz'], bxx, byy, t) - cyl(bd, P['rim_h_buz'] + 1, bxx, byy, t - 0.5)
    brim = brim - box(6, bd + 2 * rt + 2, 3.5, bxx - 3, byy - bd / 2 - rt - 1, t + P['rim_h_buz'] - 3.5)   # wire notch
    parts.append(brim)
    lid = U(parts)

    # cut-outs through the plate
    lid = lid - box(P['oled_win_l'], P['oled_win_w'], t + 2, oxx - P['oled_win_l'] / 2, oyy - P['oled_win_w'] / 2, -1)
    for k in range(6):                                   # buzzer sound holes
        a = k * math.pi / 3
        lid = lid - cyl(1.8, t + 2, bxx + 3.3 * math.cos(a), byy + 3.3 * math.sin(a), -1, 24)
    lid = lid - cyl(2.4, t + 2, bxx, byy, -1, 24)
    # thin the plate over the RC522 to 1.4 mm (better read range), from the inside
    lid = lid - box(pl_x - 2, pl_y - 2, 1.0, rx - pl_x / 2 + 1, ry - pl_y / 2 + 1, t - 0.8)
    # "tap here" target rings on the outside face (0.6 mm deep)
    for r_out, r_in in ((14, 12.6), (8, 6.6)):
        lid = lid - (cyl(2 * r_out, 0.6, rx, ry, -0.01) - cyl(2 * r_in, 0.8, rx, ry, -0.1))
    lid = lid - cyl(3.0, 0.6, rx, ry, -0.01)
    # screw holes at the 4 posts
    sp = P['post']
    for (px, py) in [(w + sp / 2, w + sp / 2), (w + ix - sp / 2, w + sp / 2), (w + sp / 2, w + iy - sp / 2), (w + ix - sp / 2, w + iy - sp / 2)]:
        px, py = flip(px, py)
        lid = lid - cyl(P['screw_clear'], t + 2, px, py, -1, 32)
        lid = lid - Manifold.cylinder(1.6, 3.3, 1.7, 32).translate([px, py, -0.01])   # small countersink
    return lid

# ------------------------------------------------------------------ FIT TEST PIECES (fast prints, ~30-40 min)
def make_fit_test(P):
    c, rt, t = P['clr_part'], P['rim_t'], 1.2
    plate = box(118, 52, t, 0, 0, 0)
    parts = [plate]
    # RC522 pocket
    pl_x, pl_y = P['rc_w'] + 2 * c, P['rc_l'] + 2 * c   # 40 along x, 60 along y -> lay 60 along x here
    pl_x, pl_y = P['rc_l'] + 2 * c, P['rc_w'] + 2 * c
    cx, cy = 34, 26
    parts.append(box(pl_x + 2 * rt, pl_y + 2 * rt, 4, cx - pl_x / 2 - rt, cy - pl_y / 2 - rt, t) - box(pl_x, pl_y, 5, cx - pl_x / 2, cy - pl_y / 2, t - 0.5))
    # OLED pocket + window
    ol_x, ol_y = P['oled_l'] + 2 * c, P['oled_w'] + 2 * c
    ox_, oy_ = 88, 33
    parts.append(box(ol_x + 2 * rt, ol_y + 2 * rt, 4, ox_ - ol_x / 2 - rt, oy_ - ol_y / 2 - rt, t) - box(ol_x, ol_y, 5, ox_ - ol_x / 2, oy_ - ol_y / 2, t - 0.5))
    # buzzer pocket
    bd = P['buz_d'] + 2 * c
    parts.append(cyl(bd + 2 * rt, 6, 108, 10, t) - cyl(bd, 7, 108, 10, t - 0.5))
    m = U(parts)
    m = m - box(P['oled_win_l'], P['oled_win_w'], t + 2, ox_ - P['oled_win_l'] / 2, oy_ - P['oled_win_w'] / 2, -1)
    m = m - cyl(2.4, t + 2, 108, 10, -1, 24)
    m = m - box(pl_x - 8, pl_y - 8, t + 2, cx - pl_x / 2 + 4, cy - pl_y / 2 + 4, -1)   # save plastic
    return m

def make_corner_test(P, clr_lips=(0.25, 0.4, 0.6)):
    """one short strip of base wall + three lid-lip strips (tight / normal / loose) to test the lid fit"""
    w = P['wall']
    base = box(60, 26, 10, 0, 0, 0) - box(60 - 2 * w, 26 - 2 * w, 10, w, w, 1.2)
    out = [base]
    for i, cl in enumerate(clr_lips):
        lo_x, lo_y = 60 - 2 * w - 2 * cl, 26 - 2 * w - 2 * cl
        y0 = 32 + i * 30
        plate = box(60, 26, 1.6, 0, y0, 0)
        lip = box(lo_x, lo_y, 4, w + cl, y0 + w + cl, 1.6) - box(lo_x - 2 * P['lip_t'], lo_y - 2 * P['lip_t'], 5, w + cl + P['lip_t'], y0 + w + cl + P['lip_t'], 1.0)
        # engrave the clearance as 1/2/3 notches on the plate edge
        tag = plate + lip
        for k in range(i + 1):
            tag = tag - box(2, 3, 2, 4 + k * 4, y0 - 0.5, -0.1)
        out.append(tag)
    return U(out)

# ------------------------------------------------------------------ EXPORT + CHECKS
def to_trimesh(m):
    mesh = m.to_mesh()
    return trimesh.Trimesh(vertices=np.array(mesh.vert_properties)[:, :3], faces=np.array(mesh.tri_verts), process=False)

def main(outdir):
    base, D = make_base(P)
    files = {}
    files['SmartLab_Box_Base.stl'] = base
    files['SmartLab_Box_Lid_normal_0.40.stl'] = make_lid(P, 0.40)
    files['SmartLab_Box_Lid_tight_0.25.stl'] = make_lid(P, 0.25)
    files['SmartLab_Box_Lid_loose_0.60.stl'] = make_lid(P, 0.60)
    files['FitTest_1_modules.stl'] = make_fit_test(P)
    files['FitTest_2_lid_corner.stl'] = make_corner_test(P)
    report = {'derived': D}
    for name, m in files.items():
        tm = to_trimesh(m)
        tm.export(f'{outdir}/{name}')
        ext = (tm.bounds[1] - tm.bounds[0]).round(1).tolist()
        report[name] = dict(size_mm=ext, watertight=bool(tm.is_watertight), volume_cm3=round(tm.volume / 1000, 1),
                            components=len(tm.split(only_watertight=False)))
    print(json.dumps(report, indent=1))

if __name__ == '__main__':
    main(sys.argv[1])
