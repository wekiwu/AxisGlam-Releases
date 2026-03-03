#!/usr/bin/env python3
"""Generate a high-poly parametric dragon mesh (~200K triangles) for AxisGlam hero shot.

Creates a .axisglam file with a detailed dragon built from:
- Spline-swept body, neck, and tail
- Membrane wing surfaces with finger bones
- Four articulated legs with claws
- Curved horns, spine ridges, jaw, eyes, teeth
- Display base pedestal
"""

import json, math, os, sys

# ============================================================================
# Vector Math
# ============================================================================

def v_add(a, b):
    return [a[0]+b[0], a[1]+b[1], a[2]+b[2]]

def v_sub(a, b):
    return [a[0]-b[0], a[1]-b[1], a[2]-b[2]]

def v_scale(v, s):
    return [v[0]*s, v[1]*s, v[2]*s]

def v_dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]

def v_cross(a, b):
    return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]

def v_len(v):
    return math.sqrt(v[0]**2 + v[1]**2 + v[2]**2)

def v_norm(v):
    l = v_len(v)
    return [v[0]/l, v[1]/l, v[2]/l] if l > 1e-10 else [0.0, 0.0, 1.0]

def v_lerp(a, b, t):
    return [a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t, a[2]+(b[2]-a[2])*t]

def rodrigues(v, axis, angle):
    c, s = math.cos(angle), math.sin(angle)
    k = axis
    return v_add(v_add(v_scale(v, c), v_scale(v_cross(k, v), s)),
                 v_scale(k, v_dot(k, v) * (1 - c)))

# ============================================================================
# Catmull-Rom Spline
# ============================================================================

def catmull_rom(p0, p1, p2, p3, t):
    t2, t3 = t * t, t * t * t
    return [0.5 * ((2*p1[i]) + (-p0[i]+p2[i])*t +
            (2*p0[i]-5*p1[i]+4*p2[i]-p3[i])*t2 +
            (-p0[i]+3*p1[i]-3*p2[i]+p3[i])*t3) for i in range(3)]

def eval_spline(ctrl, num_out):
    """Catmull-Rom spline through control points, returning exactly num_out points."""
    n = len(ctrl)
    if n < 2:
        return list(ctrl)
    if n == 2:
        return [v_lerp(ctrl[0], ctrl[1], i / max(1, num_out - 1)) for i in range(num_out)]

    # Phantom endpoints
    all_pts = [v_sub(v_scale(ctrl[0], 2), ctrl[1])] + list(ctrl) + \
              [v_sub(v_scale(ctrl[-1], 2), ctrl[-2])]
    segs = n - 1

    result = []
    for i in range(num_out):
        t = i / max(1, num_out - 1)
        t_scaled = t * segs
        seg = min(int(t_scaled), segs - 1)
        t_local = t_scaled - seg
        result.append(catmull_rom(all_pts[seg], all_pts[seg+1],
                                  all_pts[seg+2], all_pts[seg+3], t_local))
    return result

# ============================================================================
# Parallel Transport Frames
# ============================================================================

def compute_frames(path):
    """Rotation-minimizing frames along a path: [(tangent, normal, binormal)]."""
    n = len(path)
    if n < 2:
        return [([1,0,0], [0,1,0], [0,0,1])]

    tangents = []
    for i in range(n):
        if i == 0:
            t = v_norm(v_sub(path[1], path[0]))
        elif i == n - 1:
            t = v_norm(v_sub(path[-1], path[-2]))
        else:
            t = v_norm(v_sub(path[i+1], path[i-1]))
        tangents.append(t)

    # Initial frame
    t0 = tangents[0]
    up = [0.0, 0.0, 1.0] if abs(t0[2]) < 0.9 else [0.0, 1.0, 0.0]
    n0 = v_norm(v_cross(t0, up))
    b0 = v_norm(v_cross(t0, n0))
    frames = [(t0, n0, b0)]

    for i in range(1, n):
        tp, tc = tangents[i-1], tangents[i]
        np = frames[-1][1]

        axis = v_cross(tp, tc)
        al = v_len(axis)
        if al < 1e-10:
            nc = np
        else:
            axis = v_scale(axis, 1.0 / al)
            angle = math.acos(max(-1.0, min(1.0, v_dot(tp, tc))))
            nc = rodrigues(np, axis, angle)

        nc = v_norm(nc)
        bc = v_norm(v_cross(tc, nc))
        frames.append((tc, nc, bc))

    return frames

# ============================================================================
# Mesh Class
# ============================================================================

class Mesh:
    __slots__ = ('verts', 'indices')

    def __init__(self):
        self.verts = []
        self.indices = []

    def v(self, pos):
        idx = len(self.verts)
        self.verts.append([round(pos[0], 3), round(pos[1], 3), round(pos[2], 3)])
        return idx

    def tri(self, a, b, c):
        self.indices.extend((a, b, c))

    def merge(self, other):
        off = len(self.verts)
        self.verts.extend(other.verts)
        self.indices.extend(i + off for i in other.indices)

    def tri_count(self):
        return len(self.indices) // 3

    def to_json(self):
        return [self.verts, self.indices]

# ============================================================================
# Mesh Primitives
# ============================================================================

def make_tube(path, frames, radius_fn, circ, ellipse_fn=None,
              close_start=True, close_end=True):
    """Sweep elliptical cross-section along path."""
    m = Mesh()
    n = len(path)
    for i in range(n):
        t = i / max(1, n - 1)
        pos = path[i]
        _, normal, binormal = frames[i]
        r = radius_fn(t)
        ey = ellipse_fn(t) if ellipse_fn else 1.0
        for j in range(circ):
            a = 2 * math.pi * j / circ
            offset = v_add(v_scale(normal, r * math.cos(a)),
                           v_scale(binormal, r * ey * math.sin(a)))
            m.v(v_add(pos, offset))

    for i in range(n - 1):
        for j in range(circ):
            jn = (j + 1) % circ
            a, b = i * circ + j, i * circ + jn
            c, d = (i+1) * circ + j, (i+1) * circ + jn
            m.tri(a, c, b); m.tri(b, c, d)

    if close_start:
        ci = m.v(path[0])
        for j in range(circ):
            m.tri(ci, (j+1) % circ, j)
    if close_end:
        ci = m.v(path[-1])
        base = (n-1) * circ
        for j in range(circ):
            m.tri(ci, base + j, base + (j+1) % circ)
    return m


def make_cone(base, tip, radius, segs):
    m = Mesh()
    d = v_norm(v_sub(tip, base))
    up = [0,0,1] if abs(d[2]) < 0.9 else [0,1,0]
    r = v_norm(v_cross(d, up))
    f = v_norm(v_cross(r, d))

    for i in range(segs):
        a = 2 * math.pi * i / segs
        m.v(v_add(base, v_add(v_scale(r, radius * math.cos(a)),
                               v_scale(f, radius * math.sin(a)))))
    ti = m.v(tip)
    ci = m.v(base)
    for i in range(segs):
        ni = (i + 1) % segs
        m.tri(i, ti, ni)
        m.tri(ci, ni, i)
    return m


def make_sphere(center, radius, segs, rings=None):
    if rings is None:
        rings = segs // 2
    m = Mesh()
    m.v(v_add(center, [0, 0, radius]))  # top pole = 0
    for ri in range(1, rings):
        phi = math.pi * ri / rings
        z = radius * math.cos(phi)
        rr = radius * math.sin(phi)
        for si in range(segs):
            th = 2 * math.pi * si / segs
            m.v(v_add(center, [rr * math.cos(th), rr * math.sin(th), z]))
    bp = m.v(v_add(center, [0, 0, -radius]))  # bottom pole

    # top cap
    for j in range(segs):
        m.tri(0, 1 + j, 1 + (j+1) % segs)
    # middle
    for ri in range(rings - 2):
        rs = 1 + ri * segs
        rn = rs + segs
        for j in range(segs):
            jn = (j+1) % segs
            m.tri(rs+j, rn+j, rn+jn)
            m.tri(rs+j, rn+jn, rs+jn)
    # bottom cap
    lr = 1 + (rings - 2) * segs
    for j in range(segs):
        m.tri(bp, lr + (j+1) % segs, lr + j)
    return m


def make_wing(leading_ctrl, trailing_ctrl, u_divs, v_divs, flip_normals=False):
    """Membrane surface between leading and trailing edge splines."""
    m = Mesh()
    leading = eval_spline(leading_ctrl, u_divs + 1)
    trailing = eval_spline(trailing_ctrl, u_divs + 1)

    for i in range(u_divs + 1):
        u = i / u_divs
        for j in range(v_divs + 1):
            v_ = j / v_divs
            pos = v_lerp(leading[i], trailing[i], v_)
            # Arch and wave for organic feel
            arch = math.sin(u * math.pi) * math.sin(v_ * math.pi) * 6.0
            pos[2] += arch
            if v_ > 0.5:
                wave = math.sin(u * math.pi * 3.5) * 2.0 * (v_ - 0.5) * (1.0 - u * 0.3)
                pos[2] += wave
            m.v(pos)

    cols = v_divs + 1
    for i in range(u_divs):
        for j in range(v_divs):
            a = i * cols + j
            b, c, d = a + 1, a + cols, a + cols + 1
            if flip_normals:
                m.tri(a, b, c); m.tri(b, d, c)
            else:
                m.tri(a, c, b); m.tri(b, c, d)
    return m

# ============================================================================
# Interpolation helpers
# ============================================================================

def lerp_array(arr, t):
    """Linearly interpolate in an array by parameter t in [0,1]."""
    n = len(arr)
    idx = t * (n - 1)
    i = min(int(idx), n - 2)
    f = idx - i
    return arr[i] + (arr[i+1] - arr[i]) * f

# ============================================================================
# Dragon Generator
# ============================================================================

def generate_dragon():
    print("Building dragon mesh...")
    dragon = Mesh()

    # ----------------------------------------------------------------
    # BODY SPINE — continuous tube from tail tip to snout
    # ----------------------------------------------------------------
    body_ctrl = [
        [-130, 0, 25],    # tail tip (curled up)
        [-115, 10, 14],   # tail S-curve
        [-95, 15, 8],     # tail low point
        [-70, 10, 12],    # tail mid
        [-45, 0, 18],     # hip region
        [-15, 0, 24],     # body mid
        [12, 0, 28],      # body front
        [32, 0, 30],      # shoulder
        [48, 2, 38],      # neck base
        [56, 3, 52],      # neck mid
        [61, 4, 65],      # neck upper
        [66, 5, 76],      # head base
        [76, 5, 82],      # head mid
        [88, 5, 84],      # snout
    ]

    # Radii and cross-section ellipse ratios at each control point
    radii   = [1.5, 3.0, 4.5, 6.0, 10.5, 13.5, 12.0, 11.0, 7.5, 5.5, 4.5, 6.5, 5.0, 2.0]
    ell_rat = [1.0, 0.8, 0.7, 0.8, 0.75, 0.68, 0.70, 0.75, 0.9, 1.0, 1.0, 0.60, 0.65, 0.8]

    BODY_CIRC = 96
    BODY_LEN  = 400

    body_path = eval_spline(body_ctrl, BODY_LEN)
    body_frames = compute_frames(body_path)

    body_mesh = make_tube(body_path, body_frames,
                          lambda t: lerp_array(radii, t), BODY_CIRC,
                          ellipse_fn=lambda t: lerp_array(ell_rat, t))
    dragon.merge(body_mesh)
    print(f"  Body:        {body_mesh.tri_count():>7,} tris")

    # ----------------------------------------------------------------
    # SPINE RIDGES — small spikes along dorsal surface
    # ----------------------------------------------------------------
    spike_count = 55
    spike_tris = 0
    for si in range(spike_count):
        t = 0.12 + 0.68 * (si / (spike_count - 1))
        pi = int(t * (len(body_path) - 1))
        pos = body_path[pi]
        tang = body_frames[pi][0]
        # Compute dorsal direction (roughly +Z for horizontal body, adapts for neck)
        side = v_norm(v_cross(tang, [0, 1, 0]))
        dorsal = v_norm(v_cross(side, tang))

        r = lerp_array(radii, t)
        base = v_add(pos, v_scale(dorsal, r * 0.88))
        h = 3.0 + 5.0 * math.sin(t * math.pi)
        if t < 0.25:
            h *= 0.5
        tip = v_add(base, v_scale(dorsal, h))
        sr = 1.0 + 2.0 * math.sin(t * math.pi)
        spike = make_cone(base, tip, sr, 14)
        spike_tris += spike.tri_count()
        dragon.merge(spike)
    print(f"  Spikes({spike_count}): {spike_tris:>7,} tris")

    # ----------------------------------------------------------------
    # WINGS — membrane surfaces with bone armatures
    # ----------------------------------------------------------------
    WING_U, WING_V = 180, 120  # u=along span, v=chord

    # Left wing (negative Y)
    shoulder_l = [30, -11, 32]
    wl_lead = [shoulder_l, [18, -45, 55], [-5, -85, 75], [-25, -125, 82]]
    wl_trail = [[-25, -8, 18], [-35, -40, 25], [-50, -80, 35], [-55, -105, 45]]

    wing_l = make_wing(wl_lead, wl_trail, WING_U, WING_V)
    dragon.merge(wing_l)
    print(f"  Wing L:      {wing_l.tri_count():>7,} tris")

    # Right wing (positive Y, mirror)
    shoulder_r = [30, 11, 32]
    wr_lead = [shoulder_r, [18, 45, 55], [-5, 85, 75], [-25, 125, 82]]
    wr_trail = [[-25, 8, 18], [-35, 40, 25], [-50, 80, 35], [-55, 105, 45]]

    wing_r = make_wing(wr_lead, wr_trail, WING_U, WING_V, flip_normals=True)
    dragon.merge(wing_r)
    print(f"  Wing R:      {wing_r.tri_count():>7,} tris")

    # Wing arm bones (leading-edge structural tubes)
    WBONE_CIRC = 28
    for ctrl, name in [(wl_lead, "L"), (wr_lead, "R")]:
        arm_path = eval_spline(ctrl, 45)
        arm_frames = compute_frames(arm_path)
        arm = make_tube(arm_path, arm_frames, lambda t: 2.8 - 2.0 * t, WBONE_CIRC)
        dragon.merge(arm)

    # Wing finger bones (3 per wing)
    for side_sign, lead_ctrl in [(-1, wl_lead), (1, wr_lead)]:
        arm_path = eval_spline(lead_ctrl, 45)
        for fi in range(3):
            arm_t = 0.3 + 0.25 * fi
            si_idx = int(arm_t * (len(arm_path) - 1))
            start = arm_path[si_idx]
            flen = 35 - 8 * fi
            end = [start[0] - flen * 0.6,
                   start[1] + side_sign * flen * 0.15,
                   start[2] - flen * 0.35]
            fp = eval_spline([start, end], 22)
            ff = compute_frames(fp)
            fb = make_tube(fp, ff, lambda t: 1.6 - 1.1 * t, 16)
            dragon.merge(fb)
    print(f"  Wing bones:  {dragon.tri_count() - wing_l.tri_count() - wing_r.tri_count() - body_mesh.tri_count() - spike_tris:>7,} tris (cumulative delta)")

    # ----------------------------------------------------------------
    # LEGS — four swept tubes with claws
    # ----------------------------------------------------------------
    leg_configs = [
        # (hip, knee, ankle, toe)
        ([26, -11, 20], [28, -15, 8], [26, -14, 2], [31, -14, 0]),   # front L
        ([26,  11, 20], [28,  15, 8], [26,  14, 2], [31,  14, 0]),   # front R
        ([-18, -13, 18], [-21, -16, 8], [-18, -15, 2], [-13, -15, 0]),  # back L
        ([-18,  13, 18], [-21,  16, 8], [-18,  15, 2], [-13,  15, 0]),  # back R
    ]
    LEG_CIRC = 40

    leg_tris_before = dragon.tri_count()
    for hip, knee, ankle, toe in leg_configs:
        lp = eval_spline([hip, knee, ankle, toe], 50)
        lf = compute_frames(lp)
        def lr(t):
            if t < 0.6: return 4.2 - 1.8 * t
            elif t < 0.85: return 3.12 - 0.8 * (t - 0.6)
            else: return 2.92 + 0.6 * (t - 0.85)
        leg = make_tube(lp, lf, lr, LEG_CIRC)
        dragon.merge(leg)

        # Claws
        toe_dir = v_norm(v_sub(toe, ankle))
        for ci in range(3):
            offset_y = (ci - 1) * 2.0
            cb = v_add(toe, [0, offset_y, 0])
            ct = v_add(cb, v_add(v_scale(toe_dir, 5.5), [0, 0, -2.5]))
            claw = make_cone(cb, ct, 0.9, 10)
            dragon.merge(claw)
    print(f"  Legs+claws:  {dragon.tri_count() - leg_tris_before:>7,} tris")

    # ----------------------------------------------------------------
    # HORNS — two curved cones on the head
    # ----------------------------------------------------------------
    horn_before = dragon.tri_count()
    head_pos = body_ctrl[-3]  # head base approx

    for side in [-1, 1]:
        hb = v_add(head_pos, [0, side * 5, 5])
        horn_ctrl = [
            hb,
            v_add(hb, [-6, side * 3, 13]),
            v_add(hb, [-14, side * 2, 22]),
            v_add(hb, [-18, side * 1, 28]),
        ]
        hp = eval_spline(horn_ctrl, 45)
        hf = compute_frames(hp)
        horn = make_tube(hp, hf, lambda t: 2.2 * (1 - 0.88 * t), 26)
        dragon.merge(horn)

    # Smaller ear/frill horns
    for side in [-1, 1]:
        ehb = v_add(head_pos, [3, side * 6, 3])
        ear_ctrl = [
            ehb,
            v_add(ehb, [-2, side * 4, 8]),
            v_add(ehb, [-5, side * 5, 14]),
        ]
        ep = eval_spline(ear_ctrl, 20)
        ef = compute_frames(ep)
        ear = make_tube(ep, ef, lambda t: 1.5 * (1 - 0.85 * t), 16)
        dragon.merge(ear)
    print(f"  Horns:       {dragon.tri_count() - horn_before:>7,} tris")

    # ----------------------------------------------------------------
    # JAW — lower jaw shape
    # ----------------------------------------------------------------
    jaw_before = dragon.tri_count()
    head_start_idx = int(0.82 * (len(body_path) - 1))

    jaw_ctrl = [
        v_add(body_path[head_start_idx], [0, 0, -5]),
        v_add(body_path[int(0.88 * (len(body_path)-1))], [0, 0, -6]),
        v_add(body_path[int(0.94 * (len(body_path)-1))], [2, 0, -5]),
        v_add(body_path[-1], [3, 0, -2.5]),
    ]
    jp = eval_spline(jaw_ctrl, 35)
    jf = compute_frames(jp)
    jaw = make_tube(jp, jf, lambda t: 4.0 * (1 - 0.55 * t), 28,
                    close_start=False, close_end=True)
    dragon.merge(jaw)
    print(f"  Jaw:         {dragon.tri_count() - jaw_before:>7,} tris")

    # ----------------------------------------------------------------
    # EYES — spherical bumps
    # ----------------------------------------------------------------
    eye_before = dragon.tri_count()
    eye_t = 0.84
    eye_idx = int(eye_t * (len(body_path) - 1))
    eye_base = body_path[eye_idx]
    er = lerp_array(radii, eye_t)

    for side in [-1, 1]:
        ec = v_add(eye_base, [1.5, side * er * 0.72, 3.5])
        eye = make_sphere(ec, 2.0, 18)
        dragon.merge(eye)
        # Pupil (small dark sphere on top)
        pc = v_add(ec, [1.2, side * 0.8, 0.8])
        pupil = make_sphere(pc, 0.9, 12)
        dragon.merge(pupil)
    print(f"  Eyes:        {dragon.tri_count() - eye_before:>7,} tris")

    # ----------------------------------------------------------------
    # TEETH
    # ----------------------------------------------------------------
    teeth_before = dragon.tri_count()
    for side_sign in [-1, 1]:
        for ti in range(10):
            t = 0.08 + 0.85 * (ti / 9)
            ji = int(t * (len(jp) - 1))
            jpos = jp[ji]
            _, jn, jb = jf[ji]
            tr = 3.0 * (1 - 0.35 * t)
            tb = v_add(jpos, v_scale(jn, side_sign * tr))
            tt = v_add(tb, [0, 0, 4.0 - 1.2 * t])
            tooth = make_cone(tb, tt, 0.6, 8)
            dragon.merge(tooth)
    print(f"  Teeth:       {dragon.tri_count() - teeth_before:>7,} tris")

    # ----------------------------------------------------------------
    # TAIL FIN — diamond-shaped spade at tail tip
    # ----------------------------------------------------------------
    fin_before = dragon.tri_count()
    tail_tip = body_path[0]
    # Small diamond fin
    for y_off in [-0.4, 0.4]:
        fm = Mesh()
        v0 = fm.v(v_add(tail_tip, [2, y_off, 0]))
        v1 = fm.v(v_add(tail_tip, [-5, y_off, 7]))
        v2 = fm.v(v_add(tail_tip, [-12, y_off, 0]))
        v3 = fm.v(v_add(tail_tip, [-5, y_off, -5]))
        fm.tri(v0, v1, v2)
        fm.tri(v0, v2, v3)
        dragon.merge(fm)
    print(f"  Tail fin:    {dragon.tri_count() - fin_before:>7,} tris")

    # ----------------------------------------------------------------
    # BROW RIDGES — bony protrusions above eyes
    # ----------------------------------------------------------------
    brow_before = dragon.tri_count()
    for side in [-1, 1]:
        bc = v_add(eye_base, [-1, side * er * 0.8, 5.5])
        brow_ctrl = [
            bc,
            v_add(bc, [4, side * 2, 3]),
            v_add(bc, [8, side * 3, 1]),
        ]
        bp = eval_spline(brow_ctrl, 18)
        bf = compute_frames(bp)
        brow = make_tube(bp, bf, lambda t: 1.8 * (1 - 0.7 * t), 14)
        dragon.merge(brow)
    print(f"  Brow ridges: {dragon.tri_count() - brow_before:>7,} tris")

    # ----------------------------------------------------------------
    # NOSTRILS — small openings at snout
    # ----------------------------------------------------------------
    nostrils_before = dragon.tri_count()
    snout_pos = body_path[-1]
    for side in [-1, 1]:
        nc = v_add(snout_pos, [2, side * 1.5, 1])
        nostril = make_sphere(nc, 0.8, 10)
        dragon.merge(nostril)
    print(f"  Nostrils:    {dragon.tri_count() - nostrils_before:>7,} tris")

    # ----------------------------------------------------------------
    # DISPLAY BASE — circular pedestal
    # ----------------------------------------------------------------
    base_before = dragon.tri_count()
    base_center = [0, 0, -1]
    base_ctrl = [
        v_add(base_center, [0, 0, 0]),
        v_add(base_center, [0, 0, -2]),
        v_add(base_center, [0, 0, -4]),
    ]
    # Simple cylinder for base
    bp = eval_spline(base_ctrl, 8)
    bf = compute_frames(bp)
    base = make_tube(bp, bf, lambda t: 35 + 5 * t, 64)
    dragon.merge(base)
    print(f"  Base:        {dragon.tri_count() - base_before:>7,} tris")

    print(f"\n  TOTAL:       {dragon.tri_count():>7,} triangles")
    print(f"               {len(dragon.verts):>7,} vertices")

    return dragon

# ============================================================================
# Main — Assemble .axisglam file
# ============================================================================

def main():
    dragon = generate_dragon()

    tris = dragon.tri_count()
    verts = len(dragon.verts)

    # 3D scene
    scene3d = {
        "version": 5,
        "buildPlate": {"x": 400, "y": 400, "z": 0},
        "cameraDistance": 280,
        "cameraYaw": 40,
        "cameraPitch": 22,
        "cameraTarget": {"x": 10, "y": 0, "z": 35},
        "objects": [{
            "objectId": 1,
            "name": "Dragon",
            "type": "imported",
            "color": "#c44725",
            "visible": True,
            "locked": False,
            "position": {"x": 0, "y": 0, "z": 0},
            "rotation": {"x": 0, "y": 0, "z": 0},
            "scale": {"x": 1, "y": 1, "z": 1},
            "paramA": 0, "paramB": 0, "paramC": 0,
            "segments": 32,
            "stressPreset": 1,
            "infillPercent": 20,
            "infillPattern": 0,
            "mesh": dragon.to_json()
        }],
        "features": [{
            "featureId": 1,
            "kind": "create",
            "label": "Import Dragon",
            "objectId": 1,
            "dependsOnFeatureIds": [],
            "suppressed": False,
            "detailJson": ""
        }],
        "selected": [0],
        "sketches": {},
        "selectedSketchEntityId": -1
    }

    # Load 2D data from existing showcase
    src = r"d:\Share\AxisGlam\showcase_hero.laserapp"
    if os.path.exists(src):
        with open(src, 'r', encoding='utf-8') as f:
            project = json.load(f)
        project["format"] = "axisglam-project"
    else:
        project = {
            "format": "axisglam-project", "version": 1,
            "metadata": {
                "documentUnits": "mm",
                "viewportCenterX": 200, "viewportCenterY": 150,
                "viewportScale": 1.0, "activeLayerIndex": 0,
                "showPropertiesPanel": True
            },
            "document": {
                "width": 400, "height": 300,
                "viewBox": "0 0 400 300",
                "layers": [], "shapes": [], "svgContent": ""
            }
        }

    project["scene3d"] = json.dumps(scene3d, separators=(',', ':'))

    dst = r"d:\Share\AxisGlam\dragon_hero.axisglam"
    print(f"\nWriting {dst} ...")
    with open(dst, 'w', encoding='utf-8') as f:
        json.dump(project, f, separators=(',', ':'))

    sz = os.path.getsize(dst)
    print(f"Done!  {sz:,} bytes ({sz/1024/1024:.1f} MB)")
    print(f"       {verts:,} vertices, {tris:,} triangles")

if __name__ == "__main__":
    main()
