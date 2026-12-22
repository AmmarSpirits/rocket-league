"""Original Slipstrike cars and wheels. blender -b -P make_cars.py -- <model folder> [preview folder]
Every body fits the same physics hull: x -0.53..0.69, y +-0.43, top 0.565 m, wheels at x 0.50 / -0.44."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from kit import *
from mathutils.bvhtree import BVHTree

FRONT, REAR, SIDE, R = 0.50, -0.44, 0.37, 0.15


def body(stations, crease):
    """stations: (x, half width, floor z, shoulder z, deck z, tuck) -> smooth painted shell with a dark underside."""
    rings = []
    for x, w, zb, zs, zd, tuck in stations:
        half = [(0, zb), (w * 0.78, zb), (w * (1 - tuck), zb + 0.025), (w, zb + (zs - zb) * 0.52), (w * 0.97, zs), (w * 0.72, zd), (0, zd + 0.012)]
        rings.append([(x, y, z) for y, z in half] + [(x, -y, z) for y, z in half[-2:0:-1]])
    n = len(rings[0])
    return loft("shell", rings, ("Paint", "Trim"), lambda i, k: 1 if k in (0, 1, n - 1, n - 2) else 0, {2: crease[0], n - 2: crease[0], 4: crease[1], n - 4: crease[1], 5: crease[2], n - 5: crease[2]})


def cabin(stations, roof=(2, 3), pillars=()):
    rings = []
    for x, bw, bz, rw, rz in stations:
        half = [(0, bz - 0.06), (bw, bz - 0.05), (bw, bz), (rw, rz - 0.012), (rw * 0.72, rz), (0, rz + 0.004)]
        rings.append([(x, y, z) for y, z in half] + [(x, -y, z) for y, z in half[-2:0:-1]])
    n = len(rings[0])
    top = {4, 5, n - 6, n - 5}
    return loft("cabin", rings, ("Glass", "Paint"), lambda i, k: 1 if (i in range(roof[0], roof[1]) and k in top) or i in pillars else 0, {3: 0.55, n - 3: 0.55, 2: 0.6, n - 2: 0.6})


def hug(flare, shell, x, r, n=61):
    """Move a flare onto the side of the body, following its curve round the wheel."""
    tree = BVHTree.FromPolygons([v.co for v in shell.data.vertices], [p.vertices for p in shell.data.polygons])
    depth = []
    for k in range(n):
        a = math.radians(-8 + 196 * k / (n - 1))
        at = tree.ray_cast(Vector((x + math.cos(a) * r, 3, R + 0.004 + math.sin(a) * r)), Vector((0, -1, 0)))[0]
        depth.append(at.y if at else None)
    known = [k for k in range(n) if depth[k] is not None]
    depth = [depth[min(known, key=lambda q: abs(q - k))] for k in range(n)]
    depth = [max(d, .396) for d in depth]  # where the nose tapers away the flare stays proud, like a bolted-on fender
    for _ in range(14):
        depth = [(depth[max(k - 1, 0)] + 2 * depth[k] + depth[min(k + 1, n - 1)]) / 4 for k in range(n)]
    for v in flare.data.vertices:
        a = math.degrees(math.atan2(v.co.z, v.co.x))
        k = max(0.0, min(n - 1.001, ((a if a > -90 else a + 360) + 8) / 196 * (n - 1)))
        v.co = (v.co.x + x, v.co.y + depth[int(k)] + (depth[int(k) + 1] - depth[int(k)]) * (k % 1), v.co.z + R + 0.004)


def arches(shell, r=0.178, flare=True, m="Trim"):
    parts = []
    for x in (FRONT, REAR):
        for a, b in ((.306, 1), (-1, -.306)):  # wheel wells only, never through the middle of the car
            cut(shell, lathe("t", [(a, 0), (a, r), (b, r), (b, 0)], "Trim", (x, 0, R + 0.004), "Y", 56))
        if flare:
            ring = [(0.0, r - 0.004), (0.012, r + 0.004), (0.016, r + 0.016), (0.004, r + 0.024), (-0.03, r + 0.022), (-0.085, r + 0.014), (-0.085, r - 0.004), (0.0, r - 0.004)]
            o = lathe("flare", ring, m, (0, 0, 0), "Y", 64)
            bm = bmesh.new()
            bm.from_mesh(o.data)
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -0.02], context="VERTS")
            bm.to_mesh(o.data)
            bm.free()
            hug(o, shell, x, r + 0.024)
            parts += mirrored(o)
    return parts


def nozzle(at, r, length=0.1):
    prof = [(0.02, r * 0.55), (0.0, r * 0.8), (-length * 0.55, r * 0.98), (-length, r * 1.06), (-length - 0.006, r * 1.02), (-length, r * 0.94), (-length * 0.45, r * 0.8), (-length * 0.25, r * 0.55), (-length * 0.25, 0)]
    o = [lathe("nozzle", prof, "", at, "X", 40, ["Trim", "Metal", "Metal", "Metal", "Metal", "Trim", "Glow", "Glow"])]
    for k in range(3):
        o.append(lathe("band", [(0, r * (0.86 + 0.07 * k)), (-0.004, r * (0.93 + 0.07 * k)), (-0.012, r * (0.93 + 0.07 * k)), (-0.016, r * (0.88 + 0.07 * k))], "Trim", (at[0] - 0.02 - 0.022 * k, at[1], at[2]), "X", 40))
    return o


def vanta():
    """Low, sharp wedge with a full-width wing."""
    shell = body([(-0.565, .345, .19, .355, .395, .1), (-0.53, .40, .135, .375, .418, .08), (-0.42, .428, .10, .375, .425, .05), (-0.20, .425, .085, .345, .40, .07), (0.02, .408, .08, .312, .365, .1), (0.24, .412, .08, .322, .338, .08), (0.38, .428, .085, .362, .352, .05), (0.52, .432, .085, .366, .350, .04), (0.63, .418, .09, .300, .278, .05), (0.70, .37, .10, .205, .20, .08), (0.73, .30, .115, .165, .165, .1)], (0.7, 0.85, 0.35))
    parts = [shell, cabin([(-0.47, .25, .40, .19, .412), (-0.33, .305, .39, .20, .48), (-0.15, .325, .37, .215, .545), (0.03, .325, .35, .22, .55), (0.17, .315, .335, .225, .485), (0.35, .275, .325, .22, .335)], (1, 3))]
    parts += arches(shell)
    # Front: swept lamps in gloss black housings, a wide mouth, corner ducts and a splitter.
    parts += [inlay("mouth", [(-.25, .176), (0, .182), (.25, .176)], [(-.26, .120), (0, .119), (.26, .120)], "Trim", shell, "front", .005, 44, 9)]
    parts += [plate("splitter", [(0.48, .41), (0.66, .405), (0.735, .30), (0.755, 0), (0.735, -.30), (0.66, -.405), (0.48, -.41)], .016, "Trim", (0, 0, .083)), box("lip", (.012, .50, .008), (.748, 0, .098), "Accent", bevel=.002)]
    lamps = [inlay("housing", [(.120, .236), (.21, .266), (.30, .300), (.372, .334)], [(.145, .206), (.23, .216), (.30, .240), (.372, .306)], "Glass", shell, "front", .002, 30, 7),
             inlay("brow", [(.135, .235), (.21, .260), (.30, .294), (.366, .326)], [(.138, .228), (.21, .251), (.30, .283), (.366, .314)], "Lamp", shell, "front", .005, 30, 3),
             inlay("bead", [(.180, .230), (.218, .241)], [(.185, .217), (.223, .224)], "Lamp", shell, "front", .005, 6, 3), inlay("bead", [(.238, .247), (.276, .260)], [(.243, .230), (.281, .240)], "Lamp", shell, "front", .005, 6, 3),
             inlay("duct", [(.292, .192), (.325, .198), (.352, .202)], [(.282, .140), (.318, .138), (.346, .144)], "Trim", shell, "front", .003, 14, 7),
             inlay("vent", [(.30, .075), (.40, .100), (.52, .150)], [(.33, .150), (.42, .185), (.50, .205)], "Trim", shell, "top", .002, 18, 5),
             inlay("stripe", [(.29, .016), (.70, .016)], [(.29, .048), (.70, .040)], "Accent", shell, "top", .0015, 40, 3),
             inlay("scoop", [(-.262, .325), (-.17, .318), (-.03, .262)], [(-.255, .165), (-.17, .190), (-.03, .250)], "Trim", shell, "left", .002, 22, 6),
             inlay("blade", [(-.262, .262), (-.02, .232)], [(-.262, .250), (-.02, .224)], "Accent", shell, "left", .006, 22, 3)]
    # Rear, which the player sees most: one black band holding the lights, a dark lower half and a finned diffuser.
    parts += [inlay("band", [(-.345, .392), (0, .398), (.345, .392)], [(-.352, .336), (0, .326), (.352, .336)], "Glass", shell, "rear", .002, 44, 5), inlay("under", [(-.35, .232), (0, .236), (.35, .232)], [(-.35, .16), (0, .15), (.35, .16)], "Trim", shell, "rear", .002, 44, 5)]
    parts += [inlay("tail", [(-.325, .372), (0, .374), (.325, .372)], [(-.325, .364), (0, .366), (.325, .364)], "Tail", shell, "rear", .005, 44, 3)]
    lamps += [inlay("tail", [(.235, .384), (.330, .381)], [(.255, .346), (.334, .348)], "Tail", shell, "rear", .006, 10, 4)]
    for o in lamps:
        parts += mirrored(o)
    parts += [lathe("collar", [(.03, .100), (-.030, .108), (-.036, .102), (-.030, .096), (.03, .094)], "Metal", (-.545, 0, .262), "X", 44), box("spine", (.36, .03, .02), (-.30, 0, .50), "Trim", (0, -.32, 0), .008)]
    parts += [plate("diffuser", [(-.40, .36), (-.625, .30), (-.625, -.30), (-.40, -.36)], .014, "Trim", (0, 0, .105)), plate("wing", [(-0.60, .055), (-0.45, .035), (-0.44, .03), (-0.45, .022), (-0.59, .038)], .80, "Paint", (0, 0, .485), "Y", .003), box("flap", (.022, .79, .010), (-.603, 0, .546), "Accent", (0, .35, 0), .003)]
    for y in (-.27, -.16, .16, .27):
        parts += [plate("fin", [(-.42, .095), (-.63, .095), (-.62, .165), (-.50, .15)], .010, "Trim", (0, y, 0), "Y", .002)]
    for s in (1, -1):
        parts += [plate("end", [(-0.625, .455), (-0.60, .565), (-0.50, .555), (-0.43, .505), (-0.45, .47)], .012, "Trim", (0, .402 * s, 0), "Y"), box("stay", (.05, .014, .10), (-.50, .20 * s, .465), "Trim", (0, .25, 0))]
        parts += [box("skirt", (.60, .03, .04), (.03, .405 * s, .092), "Trim", bevel=.01), box("mirror", (.050, .062, .034), (.215, .372 * s, .402), "Paint", (0, 0, -.18 * s), .015, (.8, .9), 4), box("stalk", (.022, .075, .010), (.205, .325 * s, .388), "Trim", (.25 * s, 0, -.1 * s), .003)]
    return join("Car_Vanta", parts + nozzle((-.545, 0, .262), .085))


def brute():
    """Upright, square-shouldered desert truck."""
    shell = body([(-0.56, .385, .17, .37, .395, .04), (-0.53, .41, .135, .385, .405, .03), (-0.30, .42, .115, .385, .405, .03), (-0.05, .418, .11, .385, .405, .03), (0.20, .418, .11, .382, .405, .03), (0.44, .42, .115, .375, .40, .03), (0.62, .415, .13, .355, .382, .03), (0.685, .40, .14, .33, .352, .04), (0.705, .37, .16, .30, .315, .05)], (0.8, 0.95, 0.8))
    parts = [shell, cabin([(-0.13, .36, .40, .325, .41), (-0.11, .365, .40, .315, .545), (0.02, .368, .40, .315, .560), (0.17, .368, .40, .312, .556), (0.215, .365, .40, .315, .52), (0.325, .355, .395, .32, .405)], (0, 3), (0,))]
    parts += arches(shell, .19)
    parts += [box("bed", (.33, .64, .05), (-.345, 0, .402), "Trim", bevel=.012), box("bull", (.05, .74, .075), (.70, 0, .165), "Trim", (0, .12, 0), .018), box("grille", (.016, .48, .075), (.703, 0, .268), "Trim", (0, -.1, 0), .008)]
    parts += [box("scoop", (.20, .19, .05), (.48, 0, .425), "Trim", (0, .06, 0), .014, (.8, .75)), box("skid", (.24, .36, .012), (.62, 0, .115), "Metal", (0, -.32, 0), .004)]
    for k in range(4):
        parts += [box("slat", (.008, .11, .056), (.712, -.18 + .12 * k, .268), "Metal", (0, -.1, 0), .003)]
        parts += [lathe("spot", [(-.012, 0), (-.012, .021), (.012, .024), (.016, .021), (.013, 0)], "", (.135, -.18 + .12 * k, .585), "X", 20, ["Trim", "Trim", "Trim", "Lamp"])]
    parts += [box("rail", (.022, .50, .014), (.125, 0, .562), "Trim", bevel=.004)]
    for s in (1, -1):
        parts += [box("lamp", (.018, .075, .045), (.700, .315 * s, .272), "Lamp", (0, -.1, 0), .007), box("step", (.50, .05, .022), (.03, .425 * s, .105), "Trim", bevel=.008), box("tail", (.014, .04, .10), (-.562, .345 * s, .315), "Tail", bevel=.005)]
        parts += [box("hoop", (.022, .022, .17), (-.20, .30 * s, .475), "Trim", (0, .28, 0), .008), box("brace", (.25, .02, .02), (-.315, .30 * s, .465), "Trim", (0, -.42, 0), .008), box("stripe", (.27, .05, .006), (.46, .20 * s, .409), "Accent", (0, .05, 0), .002)]
        parts += [box("mirror", (.035, .05, .055), (.215, .405 * s, .445), "Trim", bevel=.01)] + nozzle((-.555, .17 * s, .235), .062, .09)
    parts += [box("hoop_top", (.022, .62, .022), (-.177, 0, .555), "Trim", bevel=.008)]
    return join("Car_Brute", parts)


def comet():
    """Rounded teardrop racer with separate fenders and twin tail fins."""
    shell = body([(-0.57, .15, .20, .31, .345, .12), (-0.50, .27, .14, .345, .39, .12), (-0.34, .335, .105, .36, .42, .1), (-0.12, .345, .09, .345, .405, .1), (0.10, .33, .085, .325, .38, .1), (0.32, .31, .085, .305, .355, .1), (0.52, .28, .09, .27, .315, .1), (0.66, .215, .105, .225, .262, .1), (0.725, .11, .135, .19, .212, .1)], (0.3, 0.25, 0.1))
    parts = [shell, cabin([(-0.42, .13, .42, .08, .435), (-0.28, .20, .405, .13, .50), (-0.10, .235, .39, .16, .555), (0.06, .24, .375, .165, .55), (0.21, .215, .36, .15, .475), (0.36, .155, .345, .11, .37)], (1, 1))]
    for x, l in ((FRONT, .235), (REAR, .245)):
        rings = []
        for k in range(9):
            a = math.pi * (0.04 + 0.92 * k / 8)
            px, pz, half = math.cos(a) * l, math.sin(a) * .215, .068 + .012 * math.sin(a)
            nx, nz = math.cos(a), math.sin(a)
            rings.append([(x + px + nx * d, .366 + y, R - .012 + pz + nz * d) for y, d in ((-half, -.012), (-half, .004), (-half * .55, .022), (half * .55, .022), (half, .004), (half, -.022), (0, -.016))])
        f = loft("fender", rings, ("Paint", "Trim"), lambda i, k: 1 if k in (5, 6) else 0, {1: .4, 4: .5}, 2)
        parts += mirrored(f)
        parts += mirrored(box("arm", (.10, .16, .022), (x, .27, R + .02), "Trim", bevel=.008))
    for s in (1, -1):
        parts += [plate("fin", [(-0.60, .40), (-0.585, .56), (-0.52, .56), (-0.36, .40)], .014, "Paint", (0, .215 * s, 0), "Y", .005), box("pod", (.42, .075, .10), (.03, .355 * s, .165), "Paint", bevel=.034, seg=4), box("podstripe", (.30, .006, .012), (.03, .394 * s, .175), "Glow", bevel=.002)]
        parts += [lathe("lamp", [(-.03, .036), (.0, .038), (.014, .032), (.022, .018), (.026, 0)], "", (.60, .165 * s, .262), "X", 28, ["Trim", "Trim", "Lamp", "Lamp"]), box("tail", (.012, .012, .13), (-.603, .215 * s, .49), "Tail", (0, .09, 0), .004)]
        parts += [box("canard", (.09, .13, .010), (.665, .25 * s, .15), "Accent", (.12 * s, .16, 0), .003)]
    parts += [box("bridge", (.075, .43, .012), (-.555, 0, .553), "Accent", (0, .1, 0), .004), box("stripe", (.26, .05, .006), (.49, 0, .322), "Accent", (0, .21, 0), .002)]
    return join("Car_Comet", parts + nozzle((-.535, 0, .262), .10, .12))


def wheel(name, rim):
    """Wheel centred on the origin, axle along Y, outer face at +Y."""
    w = .058
    tyre = [(-w * .8, .098), (-w, .108), (-w, .130), (-w * .82, .145), (-w * .55, .15), (-w * .40, .15), (-w * .36, .1455), (-w * .26, .1455), (-w * .22, .15), (w * .22, .15), (w * .26, .1455), (w * .36, .1455), (w * .40, .15), (w * .55, .15), (w * .82, .145), (w, .130), (w, .108), (w * .8, .098)]
    parts = [lathe("tyre", tyre, "Rubber", (0, 0, 0), "Y", 64), lathe("barrel", [(-w * .8, .099), (w * .72, .099), (w * .84, .103), (w * .84, .096), (w * .6, .090), (-w * .7, .088), (-w * .7, 0)], "", (0, 0, 0), "Y", 64, ["Trim", "Metal", "Metal", "Metal", "Trim", "Trim"])]
    parts += [lathe("hub", [(w * .1, .030), (w * .62, .026), (w * .74, .018), (w * .74, 0)], "", (0, 0, 0), "Y", 32, ["Trim", "Metal", "Glow"])]

    def spokes(count, make):
        for k in range(count):
            for o in make():
                o.data.transform(Matrix.Rotation(k * 2 * math.pi / count, 4, "Y"))
                parts.append(o)
    if rim == "blade":
        spokes(5, lambda: [plate("s", [(-.016, .015), (.016, .015), (.013, .094), (-.026, .094)], .018, "Metal", (0, w * .56, 0), "Y", .004)])
    elif rim == "turbine":
        spokes(14, lambda: [box("s", (.012, .026, .07), (0, w * .46, .06), "Metal", (0, 0, .55), .003)])
        parts.append(lathe("ring", [(w * .55, .062), (w * .66, .064), (w * .66, .070), (w * .55, .072)], "Glow", (0, 0, 0), "Y", 48))
    elif rim == "dish":
        parts.append(lathe("dish", [(w * .80, .094), (w * .62, .082), (w * .40, .055), (w * .46, .034), (w * .62, .026)], "", (0, 0, 0), "Y", 64, ["Accent", "Metal", "Metal", "Accent"]))
        spokes(8, lambda: [lathe("bolt", [(0, .006), (.008, .006), (.010, .004), (.010, 0)], "Trim", (0, w * .56, .070), "Y", 10)])
    else:
        spokes(10, lambda: [plate("a", [(-.004, .018), (.004, .018), (.034, .094), (.024, .094)], .013, "Metal", (0, w * .58, 0), "Y", .003), plate("b", [(-.004, .018), (.004, .018), (-.024, .094), (-.034, .094)], .013, "Metal", (0, w * .56, 0), "Y", .003)])
    return join(name, parts, 28)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    reset()
    cars = [vanta(), brute(), comet()]
    wheels = [wheel("Wheel_Blade", "blade"), wheel("Wheel_Turbine", "turbine"), wheel("Wheel_Dish", "dish"), wheel("Wheel_Lattice", "lattice")]
    for o in cars + wheels:
        lo = [min(v.co[i] for v in o.data.vertices) for i in range(3)]
        hi = [max(v.co[i] for v in o.data.vertices) for i in range(3)]
        print(o.name, "size", " ".join(f"{a:+.3f}..{b:+.3f}" for a, b in zip(lo, hi)))
        export(o, args[0])
    if len(args) < 2:
        return
    studio()
    for i, car in enumerate(cars):  # show every car on a different wheel
        car.location = (0, (i - 1) * 1.25, 0)
        for x in (FRONT, REAR):
            for s in (1, -1):
                c = bpy.data.objects.new("w", wheels[i].data)
                c.location = (x, (i - 1) * 1.25 + SIDE * s, R)
                c.rotation_euler = (0, 0, 0 if s > 0 else math.pi)
                bpy.context.collection.objects.link(c)
    for i, w in enumerate(wheels):
        w.location = (2.2, (i - 1.5) * .36, R)
        w.rotation_euler = (0, 0, math.radians(-90))
    if os.environ.get("QUICK"):
        return shoot(os.path.join(args[1], "vanta_nose.png"), (2.1, -1.75, .62), (0.30, -1.25, 0.24), 60)
    shoot(os.path.join(args[1], "cars_front.png"), (3.7, -3.0, 1.75), (0.05, 0.0, 0.2), 50)
    shoot(os.path.join(args[1], "cars_rear.png"), (-3.5, -3.0, 1.8), (-0.05, 0.0, 0.22), 50)
    shoot(os.path.join(args[1], "vanta.png"), (1.75, -2.75, .75), (0.05, -1.25, 0.24), 50)
    shoot(os.path.join(args[1], "vanta_nose.png"), (2.1, -1.75, .62), (0.30, -1.25, 0.24), 60)
    shoot(os.path.join(args[1], "vanta_rear.png"), (-2.0, -1.75, .80), (-0.25, -1.25, 0.26), 55)


main()
