"""Original Slipstrike arena, ball and pickups. blender -b -P make_arena.py -- <model folder> [preview folder]
Shape comes straight from Source/SlipCore/Public/Slip/Arena.h, so what you see is what you drive on."""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy
import kit
from kit import *

D = {k: float(v) / 100 for k, v in re.findall(r"Real (\w+) = ([\d.]+);", open(os.path.join(HERE, "..", "..", "Source", "SlipCore", "Public", "Slip", "Arena.h")).read())}
L, W, H, C = D["halfLength"], D["halfWidth"], D["height"], D["cornerRadius"]
GW, GH, GD = D["goalHalfWidth"], D["goalHeight"], D["goalDepth"]
BAND = 5.2  # top of the solid lower wall

kit.LOOK.update({
    "Turf": ((0.02, 0.09, 0.06), 0, 0.8, 0), "Wall": ((0.05, 0.06, 0.08), 0.6, 0.4, 0), "Barrier": ((0.25, 0.45, 0.6), 0, 0.1, 0), "Frame": ((0.10, 0.11, 0.13), 0.9, 0.35, 0),
    "Strip": ((0.2, 0.7, 1.0), 0, 0.3, 5), "Net": ((0.1, 0.4, 0.9), 0, 0.4, 0.4), "Stand": ((0.045, 0.05, 0.065), 0.1, 0.7, 0), "Seat": ((0.03, 0.10, 0.22), 0, 0.6, 0),
    "Screen": ((0.05, 0.35, 0.8), 0, 0.3, 2), "Flood": ((1, 0.97, 0.9), 0, 0.3, 14), "Body": ((0.4, 0.4, 0.42), 0, 0.7, 0),
})


def lerp_range(a, b, step):
    n = max(1, round(abs(b - a) / step))
    return [a + (b - a) * i / n for i in range(n)]


def perimeter(step=2.0, seg=20):
    """Points round the field as (x, y, nx, ny), n pointing out of the arena."""
    t = D["rampTaper"]
    end = lerp_range(-(W - C), -(GW + t), step) + lerp_range(-(GW + t), -GW, 0.5) + lerp_range(-GW, GW, 1.2) + lerp_range(GW, GW + t, 0.5) + lerp_range(GW + t, W - C, step)
    side = lerp_range(-(L - C), L - C, step)
    out = []
    for q in range(4):
        a0 = q * math.pi / 2
        nx, ny = round(math.cos(a0)), round(math.sin(a0))
        for s in (end if q % 2 == 0 else side):
            out.append((nx * L - ny * s, ny * W + nx * s, nx, ny))
        cx, cy = (L - C) * (1 if q in (0, 3) else -1), (W - C) * (1 if q in (0, 1) else -1)
        for k in range(seg):
            a = a0 + (k / seg) * math.pi / 2
            out.append((cx + C * math.cos(a), cy + C * math.sin(a), math.cos(a), math.sin(a)))
    return out


def ramp(x, y):
    t = max(0.0, min(1.0, (abs(y) - GW) / D["rampTaper"]))
    return D["floorRamp"] * t * t * (3 - 2 * t)


def in_mouth(p, q):
    return abs(p[2]) == 1 and abs(q[2]) == 1 and abs(p[1]) <= GW + 1e-4 and abs(q[1]) <= GW + 1e-4


def sweep(name, cols, profile, m, skip=None, inward=True, smooth=30):
    """Skin a (outward offset, height) profile round the field. UV: metres along, metres up."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UV")
    grid, us, vs = [], [0.0], []
    for i, c in enumerate(cols):
        prof = profile(c)
        grid.append([bm.verts.new((c[0] + c[2] * o, c[1] + c[3] * o, z)) for o, z in prof])
        v = [0.0]
        for (o0, z0), (o1, z1) in zip(prof, prof[1:]):
            v.append(v[-1] + math.hypot(o1 - o0, z1 - z0))
        vs.append(v)
        n = cols[(i + 1) % len(cols)]
        us.append(us[-1] + math.hypot(n[0] - c[0], n[1] - c[1]))
    n = len(cols)
    for i in range(n):
        j = (i + 1) % n
        for k in range(len(grid[i]) - 1):
            if skip and skip(cols[i], cols[j], k):
                continue
            idx = [(i, k, us[i]), (j, k, us[i + 1]), (j, k + 1, us[i + 1]), (i, k + 1, us[i])]
            if inward:
                idx.reverse()
            f = bm.faces.new([grid[a][b] for a, b, _ in idx])
            for l, (a, b, u) in zip(f.loops, idx):
                l[uv].uv = (u, vs[a][b])
    bmesh.ops.dissolve_degenerate(bm, dist=1e-4, edges=bm.edges)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat(m))
    for p in me.polygons:
        p.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(smooth))
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    return o


def upper_profile(extra=0.0):
    r = D["ceilingRamp"]
    pts = [(extra, z) for z in (BAND, GH, 9.0, 11.6, H - r)]
    for k in range(1, 11):
        a = k / 10 * math.pi / 2
        pts.append((extra - r * (1 - math.cos(a)) - extra * (1 - math.cos(a)), H - r + (r + extra) * math.sin(a)))
    return pts


def arena():
    cols = perimeter()

    def low(c):
        r = ramp(c[0], c[1]) if abs(c[2]) == 1 else D["floorRamp"]
        return [(-r * (1 - math.sin(a)), r * (1 - math.cos(a))) for a in (k / 12 * math.pi / 2 for k in range(13))] + [(0, max(r, 4.0)), (0, BAND)]
    out = [sweep("Arena_Wall", cols, low, "Wall", lambda a, b, k: in_mouth(a, b))]
    out.append(sweep("Arena_Barrier", cols, lambda c: upper_profile(), "Barrier", lambda a, b, k: k == 0 and in_mouth(a, b)))
    out.append(sweep("Arena_Strip", cols, lambda c: [(-.02, BAND - .16), (-.07, BAND - .12), (-.07, BAND + .02), (-.02, BAND + .06)], "Strip", lambda a, b, k: in_mouth(a, b)))

    # Floor and ceiling as fans of quads from the centre line; UV in metres.
    for name, z, off, m, up in (("Arena_Floor", 0.0, 0.05, "Turf", True), ("Arena_Ceiling", H, -D["ceilingRamp"], "Barrier", False)):
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UV")
        ring = [bm.verts.new((c[0] + c[2] * off, c[1] + c[3] * off, z)) for c in cols]
        mid = bm.verts.new((0, 0, z))
        for i in range(len(ring)):
            tri = [mid, ring[i], ring[(i + 1) % len(ring)]]
            bm.faces.new(tri if up else tri[::-1])
        if up:  # goal floors
            for s in (1, -1):
                q = [bm.verts.new((s * x, y, 0)) for x, y in ((L, -GW), (L + GD, -GW), (L + GD, GW), (L, GW))]
                bm.faces.new(q if s > 0 else q[::-1])
        for f in bm.faces:
            for l in f.loops:
                l[uv].uv = (l.vert.co.x, l.vert.co.y)
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me)
        bm.free()
        me.materials.append(mat(m))
        o = bpy.data.objects.new(name, me)
        bpy.context.collection.objects.link(o)
        out.append(o)

    # Curved ribs outside the barrier.
    parts, run = [], 0.0
    for i, c in enumerate(cols):
        n = cols[(i + 1) % len(cols)]
        run += math.hypot(n[0] - c[0], n[1] - c[1])
        if run < 11.5:
            continue
        run = 0.0
        prof = [(o, z) for o, z in upper_profile(.12)]
        prof = [(.12, .3)] + prof if not (abs(c[2]) == 1 and abs(c[1]) < GW + 1.0) else [(.12, GH + .3)] + prof[2:]
        bm = bmesh.new()
        tx, ty = -c[3], c[2]
        rows = []
        for k, (o, z) in enumerate(prof):
            a, b = prof[max(0, k - 1)], prof[min(len(prof) - 1, k + 1)]
            dx, dz = b[0] - a[0], b[1] - a[1]
            q = math.hypot(dx, dz)
            nx, nz = dz / q, -dx / q
            rows.append([bm.verts.new((c[0] + c[2] * (o + nx * d) + tx * w, c[1] + c[3] * (o + nx * d) + ty * w, z + nz * d)) for w, d in ((-.16, 0), (.16, 0), (.10, .55), (-.10, .55))])
        for p, q in zip(rows, rows[1:]):
            for k in range(4):
                bm.faces.new((p[k], p[(k + 1) % 4], q[(k + 1) % 4], q[k]))
        bm.faces.new(rows[0])
        bm.faces.new(rows[-1])
        parts.append(obj("rib", bm, "Frame"))
    out.append(join("Arena_Ribs", parts))
    return out


def goal():
    """One goal, opening towards -X, placed at x = +halfLength. Angular posts with a chevron crossbar."""
    p = []
    for s in (1, -1):
        p += [box("post", (.34, .30, GH + .5), (.19, (GW + .17) * s, (GH + .5) / 2), "Frame", bevel=.06), box("glow", (.05, .07, GH - .5), (.0, (GW + .09) * s, GH / 2), "Strip", bevel=.015)]
        p += [plate("foot", [(-.02, 0), (1.5, 0), (1.5, .35), (.4, 1.7), (-.02, 1.7)], .16, "Frame", (.05, (GW + .40) * s, 0), "Y", .03)]
        p += [box("chev", (.10, 2.3, .22), (.06, 1.02 * s, GH + .78 - .18), "Strip", (.19 * -s, 0, 0), .03)]
    p += [box("bar", (.34, GW * 2 + .9, .30), (.19, 0, GH + .17), "Frame", bevel=.06), box("barglow", (.05, GW * 2 - .3, .07), (0, 0, GH + .09), "Strip", bevel=.015)]
    p += [box("backrail", (.18, GW * 2 + .4, .18), (GD + .1, 0, GH), "Frame", bevel=.04)]
    for s in (1, -1):
        p += [box("siderail", (GD, .18, .18), (GD / 2 + .1, (GW + .1) * s, GH), "Frame", bevel=.04), box("backpost", (.18, .18, GH), (GD + .1, (GW + .1) * s, GH / 2), "Frame", bevel=.04)]
    frame = join("Goal_Frame", p)

    bm = bmesh.new()
    r, prof = D["goalRamp"], []
    prof = [(GD - r + r * math.sin(a), r - r * math.cos(a)) for a in (k / 8 * math.pi / 2 for k in range(9))] + [(GD, GH), (0, GH)]
    a = [bm.verts.new((x, -GW, z)) for x, z in prof]
    b = [bm.verts.new((x, GW, z)) for x, z in prof]
    for i in range(len(prof) - 1):
        bm.faces.new((a[i], b[i], b[i + 1], a[i + 1]))
    for ring, y in ((a, -GW), (b, GW)):
        base = bm.verts.new((0, y, 0))
        bm.faces.new([base] + ring)
    net = join("Goal_Net", [obj("net", bm, "Net")])
    return [frame, net]


def stands():
    """Two tiers of seating outside the barrier, a lit parapet and a roof ring with floodlights."""
    cols = perimeter(4.0, 14)
    lower, upper = [(10.6, .4), (10.6, 2.2)], [(31.5, 15.5), (31.5, 18.2)]
    for k in range(17):
        lower += [(10.8 + k * 1.05, 2.0 + k * .62), (10.8 + (k + 1) * 1.05, 2.0 + k * .62)]
    for k in range(15):
        upper += [(31.8 + k * 1.05, 18.0 + k * .85), (31.8 + (k + 1) * 1.05, 18.0 + k * .85)]
    under = [(48.0, 30.0), (48.0, -1), (29, -1)]
    out = [sweep("Stands_Lower", cols, lambda c: lower + [(29.0, 14.0)], "Stand", smooth=20), sweep("Stands_Upper", cols, lambda c: [(30.2, 14.6)] + upper + under[:2], "Stand", smooth=20)]
    out.append(sweep("Stands_Parapet", cols, lambda c: [(10.45, 1.2), (10.45, 2.3), (10.6, 2.35)], "Screen"))
    out.append(sweep("Stands_Parapet2", cols, lambda c: [(30.1, 14.4), (30.1, 16.4), (30.3, 16.5)], "Screen"))
    out.append(sweep("Stands_Apron", cols, lambda c: [(0.0, -.05), (10.6, -.05)], "Stand"))
    out.append(sweep("Stands_Roof", cols, lambda c: [(48.0, 38.0), (26.0, 41.0), (12.0, 39.0), (12.0, 40.0), (26.0, 42.4), (48.0, 39.5)], "Frame", smooth=25))
    p, run = [], 0.0
    for i, c in enumerate(cols):
        n = cols[(i + 1) % len(cols)]
        run += math.hypot(n[0] - c[0], n[1] - c[1])
        if run < 17:
            continue
        run = 0.0
        a = math.atan2(c[3], c[2])
        base = (c[0] + c[2] * 12.4, c[1] + c[3] * 12.4, 37.6)
        p.append(box("rig", (.8, 7.2, 2.6), base, "Frame", (0, -.62, a), .1))
        for r in range(2):
            for k in range(5):
                y, z = (k - 2) * 1.35, (r - .5) * 1.15
                off = Matrix.Rotation(a, 4, "Z") @ Matrix.Rotation(-.62, 4, "Y") @ Vector((-.46, y, z))
                p.append(box("flood", (.12, 1.05, .85), (base[0] + off.x, base[1] + off.y, base[2] + off.z), "Flood", (0, -.62, a), .05))
        p.append(box("mast", (.5, .5, 4), (c[0] + c[2] * 12.8, c[1] + c[3] * 12.8, 39.5), "Frame", (0, 0, a), .05))
    out.append(join("Stands_Floods", p))
    return out


def scoreboard():
    """Four-sided screen block that hangs above the ceiling. Screens are a separate slot, 14 x 5 m on the long sides."""
    p = [box("core", (7.4, 14.6, 6.2), (0, 0, 0), "Frame", bevel=.5, seg=3), box("ring", (9.6, 17.2, .45), (0, 0, 3.6), "Strip", bevel=.2), box("ring2", (8.6, 16.0, .5), (0, 0, 3.0), "Frame", bevel=.2), box("ring3", (8.4, 15.6, .3), (0, 0, -3.3), "Strip", bevel=.12), box("base", (8.1, 15.3, .3), (0, 0, -3.36), "Frame", bevel=.05)]
    for x in (-2.6, 2.6):
        for y in (-5.5, 5.5):
            p.append(box("cable", (.12, .12, 16), (x, y, 11.5), "Frame", bevel=0))
    board = join("Scoreboard", p)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UV")
    for a, dist, w in ((0, 3.78, 13.4), (math.pi, 3.78, 13.4), (math.pi / 2, 7.38, 6.4), (-math.pi / 2, 7.38, 6.4)):
        m = Matrix.Rotation(a, 4, "Z")
        f = bm.faces.new([bm.verts.new(m @ Vector((dist, y * w / 2, z * 2.55))) for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        for l, t in zip(f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
            l[uv].uv = t
    me = bpy.data.meshes.new("Scoreboard_Screen")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat("Screen"))
    o = bpy.data.objects.new("Scoreboard_Screen", me)
    bpy.context.collection.objects.link(o)
    return [board, o]


def end_screen():
    """Big screen for the stand above a goal. Faces +X, tilted down towards the pitch."""
    w, h = 21.0, 8.0
    p = [box("back", (.7, w + 1.0, h + 1.0), (-.45, 0, 0), "Frame", bevel=.18, seg=3), box("lip", (.22, w + .5, .16), (0, 0, h / 2 + .22), "Strip", bevel=.04), box("lip", (.22, w + .5, .16), (0, 0, -h / 2 - .22), "Strip", bevel=.04)]
    for y in (-w * .36, w * .36):
        p += [box("post", (.6, .6, 9), (-1.0, y, -4.5), "Frame", bevel=.08), box("arm", (2.6, .35, .35), (-1.9, y, 2.2), "Frame", bevel=.05)]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UV")
    f = bm.faces.new([bm.verts.new((0, y * w / 2, z * h / 2)) for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    for l, t in zip(f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
        l[uv].uv = t
    p.append(obj("face", bm, "Screen"))
    for o in p:
        o.data.transform(Matrix.Rotation(math.radians(9), 4, "Y"))
    return join("Screen_End", p)


def stage():
    """Turntable for the garage. The top sits just above the pitch, so the car stands on it without moving."""
    p = [lathe("disc", [(-.02, 3.05), (.006, 3.05), (.006, 0)], "Stage", (0, 0, 0), "Z", 96), lathe("ring", [(-.02, 3.02), (.045, 3.02), (.06, 3.05), (.06, 3.16), (.045, 3.19), (-.02, 3.19)], "", (0, 0, 0), "Z", 96, ["Frame", "Strip", "Frame", "Frame", "Frame"])]
    return join("Garage_Stage", p)


def props():
    out = [end_screen(), stage()]
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=5, radius=.96)
    out.append(join("Ball", [obj("b", bm, "Accent")], 180))
    hexa = lambda r, rot=0: [(r * math.cos(k * math.pi / 3 + rot), r * math.sin(k * math.pi / 3 + rot)) for k in range(6)]
    out.append(join("Pad_Small", [plate("a", hexa(.62), .05, "Frame", (0, 0, .025), bevel=.02), plate("b", hexa(.44), .03, "Glow", (0, 0, .055), bevel=.01), plate("c", hexa(.33), .04, "Frame", (0, 0, .06), bevel=.01)]))
    big = [plate("a", hexa(1.35), .10, "Frame", (0, 0, .05), bevel=.04), plate("b", hexa(1.08), .05, "Glow", (0, 0, .105), bevel=.015), plate("c", hexa(.90), .06, "Frame", (0, 0, .11), bevel=.02)]
    for k in range(6):
        a = k * math.pi / 3
        big.append(box("claw", (.34, .20, .30), (1.18 * math.cos(a), 1.18 * math.sin(a), .16), "Frame", (0, -.35, a), .04))
    out.append(join("Pad_Big", big))
    out.append(join("Pickup_Small", [lathe("s", [(-.16, 0), (-.05, .13), (.05, .13), (.16, 0)], "Glow", (0, 0, 0), "Z", 6)], 10))
    cell = [lathe("core", [(-.42, 0), (-.30, .24), (.30, .24), (.42, 0)], "Glow", (0, 0, 0), "Z", 6)]
    for z in (-.33, .33):
        cell.append(lathe("cap", [(z - .05, .20), (z - .05, .33), (z + .05, .33), (z + .05, .20), (z - .05, .20)], "Frame", (0, 0, 0), "Z", 6))
    for k in range(3):
        a = k * 2 * math.pi / 3 + math.pi / 6
        cell.append(box("strut", (.05, .07, .66), (.29 * math.cos(a), .29 * math.sin(a), 0), "Frame", (0, 0, a), .015))
    out.append(join("Pickup_Big", cell, 10))
    fan = [box("torso", (.24, .42, .50), (0, 0, .95), "Body", bevel=.09, taper=(.85, 1.1)), box("legs", (.46, .36, .22), (.14, 0, .62), "Trim", bevel=.06), box("shin", (.14, .32, .50), (.32, 0, .27), "Trim", bevel=.05)]
    fan += [lathe("head", [(-.14, 0), (-.10, .09), (0, .125), (.10, .095), (.14, 0)], "Accent", (.02, 0, 1.40), "Z", 10)]
    out.append(join("Fan_Sit", fan))
    up = [box("torso", (.24, .42, .56), (0, 0, 1.18), "Body", bevel=.09, taper=(.85, 1.1)), box("legs", (.20, .34, .90), (0, 0, .46), "Trim", bevel=.06), lathe("head", [(-.14, 0), (-.10, .09), (0, .125), (.10, .095), (.14, 0)], "Accent", (.02, 0, 1.66), "Z", 10)]
    for s in (1, -1):
        up.append(box("arm", (.11, .11, .62), (.02, .33 * s, 1.68), "Body", (-.30 * s, 0, 0), .04))
    out.append(join("Fan_Cheer", up))
    return out


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    reset()
    built = arena() + goal() + stands() + scoreboard() + props()
    for o in built:
        export(o, args[0])
    print("total triangles", sum(tris(o) for o in built))
    if len(args) < 2:
        return
    by = {o.name: o for o in built}
    for n in ("Goal_Frame", "Goal_Net"):
        by[n].location = (L, 0, 0)
        c = bpy.data.objects.new(n + "2", by[n].data)
        c.location, c.rotation_euler = (-L, 0, 0), (0, 0, math.pi)
        bpy.context.collection.objects.link(c)
    for n in ("Scoreboard", "Scoreboard_Screen"):
        by[n].location = (0, 0, H + 7)
    for i, n in enumerate(("Pad_Small", "Pickup_Small", "Pad_Big", "Pickup_Big", "Fan_Sit", "Fan_Cheer")):
        by[n].location = (-20 + (i // 2) * 3.4, -5, (.9 if n == "Pickup_Big" else .6 if n == "Pickup_Small" else 0)) if i < 4 else (-12.5 + (i - 4) * 1.4, -5, 0)
        by[n].rotation_euler = (0, 0, math.pi)
    by["Ball"].location = (0, 0, .96)
    for n in ("Barrier", "Net"):
        b = mat(n).node_tree.nodes["Principled BSDF"]
        b.inputs["Alpha"].default_value = .10 if n == "Barrier" else .35
    studio((1600, 900), 40)
    bpy.data.objects.remove(bpy.data.objects["floor"])
    for o in [x for x in bpy.data.objects if x.type == "LIGHT"]:
        bpy.data.objects.remove(o)
    for x in (-32, 0, 32):
        l = bpy.data.lights.new("a", "AREA")
        l.energy, l.size = 60000, 40
        o = bpy.data.objects.new("a", l)
        o.location = (x, 0, 34)
        bpy.context.collection.objects.link(o)
    shoot(os.path.join(args[1], "arena_play.png"), (-30, -6, 4.5), (30, 3, 3.0), 24)
    shoot(os.path.join(args[1], "arena_wide.png"), (-70, -62, 58), (0, 0, 2), 26)
    shoot(os.path.join(args[1], "props.png"), (-23.5, -5, 2.2), (-15.5, -5, .75), 34)


main()
