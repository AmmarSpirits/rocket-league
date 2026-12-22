"""Small modelling kit for Blender scripts: lofts, lathes, bevelled boxes, booleans, export, previews.
Metres in Blender become centimetres x100 in Unreal. +X is forward, Z up, z=0 is the ground."""
import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

# name: (colour, metallic, roughness, emission strength). Only used for previews; Unreal assigns its own by slot name.
LOOK = {
    "Paint": ((0.02, 0.16, 0.85), 0.55, 0.24, 0), "Accent": ((0.85, 0.87, 0.9), 0.3, 0.3, 0), "Trim": ((0.018, 0.02, 0.024), 0.2, 0.5, 0),
    "Glass": ((0.008, 0.012, 0.02), 0.0, 0.05, 0), "Metal": ((0.55, 0.56, 0.58), 1.0, 0.28, 0), "Rubber": ((0.012, 0.012, 0.013), 0.0, 0.85, 0),
    "Lamp": ((0.75, 0.9, 1.0), 0, 0.3, 9), "Glow": ((0.1, 0.55, 1.0), 0, 0.3, 7), "Tail": ((1.0, 0.05, 0.03), 0, 0.3, 6),
}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    col, metal, rough, glow = LOOK.get(name, ((0.5, 0.5, 0.5), 0, 0.5, 0))
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if name == "Paint":
        b.inputs["Coat Weight"].default_value = 1.0
        b.inputs["Coat Roughness"].default_value = 0.05
    if glow:
        b.inputs["Emission Color"].default_value = (*col, 1)
        b.inputs["Emission Strength"].default_value = glow
    return m


def obj(name, bm, *mats):
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    for m in mats:
        me.materials.append(mat(m))
    return o


def bake(o):
    """Apply all modifiers."""
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
    o.modifiers.clear()
    o.data = me
    return o


def loft(name, rings, mats=("Paint",), face_mat=None, crease=None, levels=2):
    """Skin closed rings (same point count) and smooth them. face_mat(ring, segment) -> slot; crease: {point index: sharpness}."""
    bm = bmesh.new()
    layer = bm.edges.layers.float.new("crease_edge")
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0])
    for i in range(len(vs) - 1):
        for k in range(n):
            f = bm.faces.new((vs[i][k], vs[i][(k + 1) % n], vs[i + 1][(k + 1) % n], vs[i + 1][k]))
            f.material_index = face_mat(i, k) if face_mat else 0
        for k, c in (crease or {}).items():
            e = bm.edges.get((vs[i][k], vs[i + 1][k]))
            e[layer] = c
    for ring in (vs[0], vs[-1]):
        bm.faces.new(ring)
        for k in range(n):
            bm.edges.get((ring[k], ring[(k + 1) % n]))[layer] = 0.55
    o = obj(name, bm, *mats)
    s = o.modifiers.new("s", "SUBSURF")
    s.levels = s.render_levels = levels
    return bake(o)


def box(name, size, at, m, rot=(0, 0, 0), bevel=0.006, taper=None, seg=2):
    """Bevelled box. taper: (x scale, y scale) of the top face."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        if taper and v.co.z > 0:
            v.co.x *= taper[0]
            v.co.y *= taper[1]
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
    o = obj(name, bm, m)
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method = min(bevel, min(size) * 0.45), seg, "NONE"
        bake(o)
    o.data.transform(Matrix.Translation(at) @ Matrix.Rotation(rot[2], 4, "Z") @ Matrix.Rotation(rot[1], 4, "Y") @ Matrix.Rotation(rot[0], 4, "X"))
    return o


def plate(name, outline, thick, m, at=(0, 0, 0), axis="Z", bevel=0.004):
    """Extrude a 2D outline symmetrically along an axis."""
    bm = bmesh.new()
    place = {"Z": lambda a, b, h: (a, b, h), "Y": lambda a, b, h: (a, h, b), "X": lambda a, b, h: (h, a, b)}[axis]
    lo = [bm.verts.new(place(a, b, -thick / 2)) for a, b in outline]
    hi = [bm.verts.new(place(a, b, thick / 2)) for a, b in outline]
    bm.faces.new(lo)
    bm.faces.new(hi)
    for i in range(len(lo)):
        bm.faces.new((lo[i], lo[(i + 1) % len(lo)], hi[(i + 1) % len(lo)], hi[i]))
    o = obj(name, bm, m)
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method, b.angle_limit = min(bevel, thick * 0.45), 2, "ANGLE", math.radians(30)
        bake(o)
    o.data.transform(Matrix.Translation(at))
    return o


def along(points, n):
    """n points evenly spaced on a polyline."""
    pts = [Vector(p) for p in points]
    run = [0.0]
    for a, b in zip(pts, pts[1:]):
        run.append(run[-1] + (b - a).length)
    out, k = [], 0
    for i in range(n):
        d = run[-1] * i / (n - 1)
        while k < len(pts) - 2 and run[k + 1] < d:
            k += 1
        out.append(pts[k].lerp(pts[k + 1], (d - run[k]) / max(run[k + 1] - run[k], 1e-9)))
    return out


def inlay(name, upper, lower, m, shell, side="top", lift=.002, nu=24, nv=5):
    """Patch between two polylines draped over a shell, so lights, vents and stripes follow the bodywork.
    side: top (x, y), front or rear (y, z), left (x, z). The patch is raised by lift and has closed edges."""
    tree = BVHTree.FromPolygons([v.co for v in shell.data.vertices], [p.vertices for p in shell.data.polygons])
    start, way = {"top": (lambda a, b: (a, b, 3), (0, 0, -1)), "front": (lambda a, b: (3, a, b), (-1, 0, 0)), "rear": (lambda a, b: (-3, a, b), (1, 0, 0)), "left": (lambda a, b: (a, 3, b), (0, -1, 0))}[side]
    up, lo = along(upper, nu), along(lower, nu)
    bm = bmesh.new()
    grid, last = [], None
    for u, l in zip(up, lo):
        row = []
        for j in range(nv):
            q = u.lerp(l, j / (nv - 1))
            at, normal, _, _ = tree.ray_cast(Vector(start(*q)), Vector(way))
            if at is None:  # just off the edge of the body: keep the previous depth
                at, normal = last
            last = (at, normal)
            row.append((bm.verts.new(at + normal * lift), bm.verts.new(at - normal * .003)))
        grid.append(row)
    for i in range(nu - 1):
        for j in range(nv - 1):
            bm.faces.new((grid[i][j][0], grid[i + 1][j][0], grid[i + 1][j + 1][0], grid[i][j + 1][0]))
    rim = [grid[i][0] for i in range(nu)] + [grid[-1][j] for j in range(1, nv)] + [grid[i][-1] for i in range(nu - 2, -1, -1)] + [grid[0][j] for j in range(nv - 2, 0, -1)]
    for a, b in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((a[0], b[0], b[1], a[1]))
    return obj(name, bm, m)


def lathe(name, profile, m, at=(0, 0, 0), axis="X", seg=48, slots=None):
    """Spin (along, radius) points round an axis. slots gives a material name per profile segment."""
    names = list(dict.fromkeys(slots)) if slots else [m]
    bm = bmesh.new()
    rings = []
    for a, r in profile:
        rings.append([bm.verts.new((a, r * math.cos(t * 2 * math.pi / seg), r * math.sin(t * 2 * math.pi / seg))) for t in range(seg)] if r > 1e-6 else [bm.verts.new((a, 0, 0))])
    for i in range(len(rings) - 1):
        p, q = rings[i], rings[i + 1]
        for t in range(seg):
            u = (t + 1) % seg
            pts = [p[t % len(p)], p[u % len(p)], q[u % len(q)], q[t % len(q)]]
            f = bm.faces.new(list(dict.fromkeys(pts)))
            f.material_index = names.index(slots[i]) if slots else 0
    o = obj(name, bm, *names)
    turn = {"X": Matrix(), "Y": Matrix.Rotation(math.pi / 2, 4, "Z"), "Z": Matrix.Rotation(-math.pi / 2, 4, "Y")}[axis]
    o.data.transform(Matrix.Translation(at) @ turn)
    return o


def cut(o, tool):
    """Boolean difference; cut faces keep the tool's material."""
    b = o.modifiers.new("cut", "BOOLEAN")
    b.operation, b.solver, b.object, b.material_mode = "DIFFERENCE", "EXACT", tool, "TRANSFER"
    bake(o)
    bpy.data.objects.remove(tool)
    return o


def mirrored(o):
    """Add a copy on the other side (y -> -y)."""
    me = o.data.copy()
    me.transform(Matrix.Scale(-1, 4, (0, 1, 0)))
    me.flip_normals()
    c = bpy.data.objects.new(o.name + "_m", me)
    bpy.context.collection.objects.link(c)
    return [o, c]


def seat(o, shell, x, y, lift=0.0):
    """Lay a small part flat on the surface of a shell, looking down from above at (x, y)."""
    from mathutils.bvhtree import BVHTree
    me = shell.data
    tree = BVHTree.FromPolygons([v.co for v in me.vertices], [p.vertices for p in me.polygons])
    hit, n, _, _ = tree.ray_cast(Vector((x, y, 2)), Vector((0, 0, -1)))
    if n.z < 0:
        n = -n
    f = (Vector((1, 0, 0)) - n * n.x).normalized()
    m = Matrix((f, n.cross(f), n)).transposed().to_4x4()
    o.data.transform(Matrix.Translation(hit + n * lift) @ m)
    return o


def join(name, parts, smooth=32):
    flat = []
    for p in parts:
        flat += p if isinstance(p, list) else [p]
    names = []
    bm = bmesh.new()
    for o in flat:
        remap = {}
        for i, m in enumerate(o.data.materials):
            if m.name not in names:
                names.append(m.name)
            remap[i] = names.index(m.name)
        start = len(bm.faces)
        bm.from_mesh(o.data)
        bm.faces.ensure_lookup_table()
        for f in bm.faces[start:]:
            f.material_index = remap.get(f.material_index, 0)
        bpy.data.objects.remove(o)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for n in names:
        me.materials.append(mat(n))
    out = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(out)
    for p in me.polygons:
        p.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(smooth))
    uv = me.uv_layers.new(name="UV")
    for p in me.polygons:  # box projection, one unit per metre
        a = max(range(3), key=lambda i: abs(p.normal[i]))
        for l in p.loop_indices:
            c = me.vertices[me.loops[l].vertex_index].co
            uv.data[l].uv = ((c.y, c.z), (c.x, c.z), (c.x, c.y))[a]
    return out


def tris(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def export(o, folder):
    os.makedirs(folder, exist_ok=True)
    for x in bpy.data.objects:
        x.select_set(x == o)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(filepath=os.path.join(folder, o.name + ".fbx"), use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", use_tspace=False, add_leaf_bones=False, bake_anim=False)
    print(f"exported {o.name}: {tris(o)} triangles, {len(o.data.materials)} materials")


def studio(size=(1600, 900), samples=48):
    """Neutral lighting for previews."""
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising = samples, True
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == "OPTIX"
        sc.cycles.device = "GPU"
    except Exception as e:
        print("GPU preview unavailable:", e)
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.view_settings.view_transform = "AgX"
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.06, 0.08, 1)
    for at, power, s in (((2.5, -3, 3.2), 160, 2.5), ((-3, 2.5, 2.8), 120, 2), ((0, 0, 4.5), 130, 3.5)):
        l = bpy.data.lights.new("a", "AREA")
        l.energy, l.size = power, s
        o = bpy.data.objects.new("a", l)
        o.location = at
        o.rotation_euler = (-Vector(at)).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(o)
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=30)
    obj("floor", bm, "Trim")


def shoot(path, eye, look, lens=50):
    sc = bpy.context.scene
    c = bpy.data.cameras.new("c")
    c.lens = lens
    o = bpy.data.objects.new("c", c)
    bpy.context.collection.objects.link(o)
    o.location = eye
    o.rotation_euler = (Vector(look) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    sc.camera = o
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
