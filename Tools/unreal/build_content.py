"""Builds /Game from the files in Assets/: static meshes, sounds, textures, materials and the map.
Run through Tools/ue.sh content [step ...]. Steps: textures, materials, meshes, shapes, sounds, fonts, effects, blueprints, map (default: all).
Patterns are written in HLSL, so there are no bitmap textures to license."""
import glob
import os
import traceback

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SRC = os.path.join(ROOT, "Assets")
EAL, MEL, MP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
problems = []
_, _, only = unreal.SystemLibrary.get_command_line().partition("-SlipSteps=")
STEPS = only.split()[0].strip('"').split(",") if only else []


def wanted(step):
    return not STEPS or step in STEPS


def say(*a):
    unreal.log("SLIP " + " ".join(str(x) for x in a))


def bring_in(files, dest, options=None):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.automated, t.replace_existing, t.save = f, dest, True, True, False
        if options:
            t.options = options
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    for f in files:
        path = f"{dest}/{os.path.splitext(os.path.basename(f))[0]}"
        if not EAL.does_asset_exist(path):
            problems.append("import failed: " + f)


# --- Materials --------------------------------------------------------------------------------------
HEX = """
struct Lib {
  float edge(float2 p) { // 0 on the border of a hexagon, 0.5 in its middle
    const float2 s = float2(1, 1.7320508); float4 c = floor(float4(p, p - float2(.5, 1)) / s.xyxy) + .5;
    float4 h = float4(p - c.xy * s, p - (c.zw + .5) * s); float2 g = abs(dot(h.xy, h.xy) < dot(h.zw, h.zw) ? h.xy : h.zw);
    return .5 - max(dot(g, s * .5), g.x); }
  float band(float d, float w, float aa) { return 1 - smoothstep(w, w + aa, abs(d)); }
  float3 team(float x) { return x < 0 ? float3(.02, .22, 1) : float3(1, .17, .010); }
} L;
"""


class Mat:
    def __init__(self, name, blend=None, shading=None, two_sided=False, ism=False, nanite=False):
        path = "/Game/Materials/" + name
        if EAL.does_asset_exist(path):  # rebuild in place so meshes keep their references
            self.m = unreal.load_asset(path)
            MEL.delete_all_material_expressions(self.m)
        else:
            self.m = TOOLS.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
        self.y = 0
        for k, v in (("blend_mode", blend), ("shading_model", shading), ("two_sided", two_sided or None), ("used_with_instanced_static_meshes", ism or None), ("used_with_nanite", nanite or None)):
            if v is not None:
                self.m.set_editor_property(k, v)

    def node(self, cls, **props):
        self.y += 140
        n = MEL.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), -900, self.y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def colour(self, name, r, g, b, a=1.0):
        return self.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(r, g, b, a))

    def number(self, name, v):
        return self.node("ScalarParameter", parameter_name=name, default_value=v)

    def hlsl(self, code, size, **inputs):
        """Custom node. size 1..4 floats; inputs are nodes or (node, output name)."""
        n = self.node("Custom", code=code, output_type=getattr(unreal.CustomMaterialOutputType, f"CMOT_FLOAT{size}"))
        pins = []
        for k in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", k)
            pins.append(pin)
        n.set_editor_property("inputs", pins)
        for k, src in inputs.items():
            src, out = src if isinstance(src, tuple) else (src, "")
            if not MEL.connect_material_expressions(src, out, n, k):
                problems.append(f"{self.m.get_name()}: could not connect {k}")
        return n

    def mask(self, src, ch):
        n = self.node("ComponentMask", **{c: c in ch for c in "rgba"})
        MEL.connect_material_expressions(src, "", n, "")
        return n

    def out(self, prop, src, output=""):
        if not MEL.connect_material_property(src, output, prop):
            problems.append(f"{self.m.get_name()}: could not connect {prop}")

    def done(self):
        MEL.layout_material_expressions(self.m)
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)
        return self.m


def instance(name, parent, **params):
    path = "/Game/Materials/" + name
    if EAL.does_asset_exist(path):
        i = unreal.load_asset(path)
        MEL.clear_all_material_instance_parameters(i)
    else:
        i = TOOLS.create_asset(name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, parent)
    for k, v in params.items():
        if isinstance(v, tuple):
            MEL.set_material_instance_vector_parameter_value(i, k, unreal.LinearColor(*v, 1.0) if len(v) == 3 else unreal.LinearColor(*v))
        else:
            MEL.set_material_instance_scalar_parameter_value(i, k, v)
    EAL.save_loaded_asset(i)
    return i


def materials(brand):
    B, S = unreal.BlendMode, unreal.MaterialShadingModel
    out = {}

    m = Mat("M_Solid", ism=True, nanite=True)
    m.out(MP.MP_BASE_COLOR, m.colour("Color", .1, .1, .1))
    m.out(MP.MP_METALLIC, m.number("Metallic", 0))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .5))
    solid = m.done()
    for n, c, me, r in (("Trim", (.012, .013, .016), .2, .45), ("Glass", (.004, .006, .010), .0, .04), ("Metal", (.52, .54, .57), 1.0, .25), ("Rubber", (.010, .010, .011), .0, .82), ("Accent", (.72, .74, .78), .2, .3), ("Frame", (.055, .062, .078), .85, .36)):
        out[n] = instance("MI_" + n, solid, Color=c, Metallic=me, Roughness=r)

    m = Mat("M_Paint", shading=S.MSM_CLEAR_COAT)
    m.out(MP.MP_BASE_COLOR, m.colour("Color", .02, .16, .85))
    m.out(MP.MP_METALLIC, m.number("Metallic", .55))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .32))
    m.out(MP.MP_CUSTOM_DATA0, m.number("Coat", 1))
    m.out(MP.MP_CUSTOM_DATA1, m.number("CoatRoughness", .05))
    out["Paint"] = m.done()

    m = Mat("M_Glow", shading=S.MSM_UNLIT, ism=True)
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return C.rgb * I * (1 - P * (.5 + .5 * sin(T * 4)));", 3, C=m.colour("Color", .1, .55, 1), I=m.number("Intensity", 8), P=m.number("Pulse", 0), T=m.node("Time")))
    glow = m.done()
    out["Glow"] = glow
    out["Lamp"] = instance("MI_Lamp", glow, Color=(.75, .88, 1), Intensity=14.0)
    out["Tail"] = instance("MI_Tail", glow, Color=(1, .02, .01), Intensity=9.0)
    out["Flood"] = instance("MI_Flood", glow, Color=(1, .96, .88), Intensity=45.0)

    m = Mat("M_Strip", shading=S.MSM_UNLIT)
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl(HEX + "float3 c = ByPosition > .5 ? lerp(L.team(P.x), float3(.8, .9, 1), exp(-P.x * P.x / 250000)) : C.rgb; return c * I;", 3, P=m.node("LocalPosition"), C=m.colour("Color", .02, .22, 1), ByPosition=m.number("ByPosition", 1), I=m.number("Intensity", 9)))
    out["Strip"] = m.done()

    # Pitch: mown bands, faint hexagons, team tint towards each goal, painted lines and a centre hexagon.
    m = Mat("M_Turf")
    turf = m.hlsl(HEX + """
float2 p = P.xy, a = abs(p); float aa = max(length(fwidth(p)), .5);
float mow = smoothstep(-.06, .06, sin(p.x / 675 * 3.14159265)); float3 c = lerp(float3(.010, .046, .040), float3(.015, .068, .055), mow);
float e = L.edge(p / 260); c *= 1 - .30 * (1 - smoothstep(.012, .012 + aa / 260, e)) * saturate(1 - aa / 40);
float t = smoothstep(1800, 5400, a.x); c = lerp(c, L.team(p.x) * .075, t * .55);
float2 q = a - float2(5400 - 1500, 3900 - 1500); float edge = length(max(q, 0)) + min(max(q.x, q.y), 0) - (1500 - 420);
float hexa = max(a.x * .8660254 + a.y * .5, a.y) - 1180; float w = 9;
float l = L.band(edge, w, aa) * step(980, a.y + 5400 * step(a.x, 4700)); l = max(l, L.band(p.x, w, aa) * step(1180, a.y) * step(edge, 0)); l = max(l, L.band(hexa, w, aa));
float spot = max(a.x * .8660254 + a.y * .5, a.y); l = max(l, max(L.band(spot - 62, 5, aa), 1 - smoothstep(16, 16 + aa, spot)));
float2 b = a - float2(5400, 0); float box = max(-b.x - 1250 + max(a.y - 1150, 0) * .8, a.y - 1650); l = max(l, L.band(box, w, aa) * step(a.x, 5400));
l = max(l, L.band(a.x - 5400, w * 1.6, aa) * step(a.y, 930));
return float4(lerp(c, float3(.62, .72, .78), l * .85), l);""", 4, P=m.node("LocalPosition"))
    m.out(MP.MP_BASE_COLOR, m.mask(turf, "rgb"))
    m.out(MP.MP_ROUGHNESS, m.hlsl("return lerp(.62, .35, M);", 1, M=m.mask(turf, "a")))
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return float3(.55, .75, 1) * M * G;", 3, M=m.mask(turf, "a"), G=m.number("LineGlow", .35)))
    out["Turf"] = m.done()

    # Lower wall: metal panels, light slits and a colour wash from the strip above. UV is in metres.
    m = Mat("M_Wall", two_sided=True)
    wall = m.hlsl(HEX + """
float2 aa = max(fwidth(UV), .002); float2 cell = float2(4, 1.35); float2 f = abs(frac(UV / cell) - .5) * cell; float2 s = cell * .5 - f;
float seam = 1 - smoothstep(.018, .018 + max(aa.x, aa.y), min(s.x, s.y)); float id = frac(sin(dot(floor(UV / cell), float2(12.99, 78.23))) * 43758.5);
float3 c = float3(.030, .036, .050) * (.8 + .45 * id); c = lerp(c, float3(.006, .007, .010), seam);
float slit = (1 - smoothstep(.05, .05 + aa.x, abs(frac(UV.x / 12) - .5) * 12)) * smoothstep(1.6, 1.8, UV.y) * (1 - smoothstep(4.2, 4.4, UV.y));
c += L.team(P.x) * .05 * smoothstep(2.0, 5.6, UV.y); return float4(c, slit);""", 4, UV=m.node("TextureCoordinate"), P=m.node("LocalPosition"))
    m.out(MP.MP_BASE_COLOR, m.mask(wall, "rgb"))
    m.out(MP.MP_METALLIC, m.number("Metallic", .75))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .38))
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl(HEX + "return L.team(P.x) * M * 5;", 3, P=m.node("LocalPosition"), M=m.mask(wall, "a")))
    out["Wall"] = m.done()

    # Barrier: nearly invisible, lighting up in hexagons around the ball and the player's car.
    m = Mat("M_Barrier", blend=B.BLEND_TRANSLUCENT, shading=S.MSM_UNLIT, two_sided=True)
    bar = m.hlsl(HEX + """
float aa = max(length(fwidth(UV)), .001) / 1.5; float e = L.edge(UV / 1.5), line_ = 1 - smoothstep(.018, .018 + aa, e);
float near = saturate(1 - distance(P, Ball.xyz) / 1100), me = saturate(1 - distance(P, Car.xyz) / 800) * .6; float hot = max(near * near, me * me);
float3 c = lerp(float3(.35, .6, .9), L.team(P.x) * 1.4, .55); return float4(c * (1 + hot * 5), .012 + line_ * (.035 + .55 * hot) + hot * .06);""", 4, UV=m.node("TextureCoordinate"), P=m.node("LocalPosition"), Ball=m.colour("BallPos", 0, 0, -9999), Car=m.colour("CarPos", 0, 0, -9999))
    m.out(MP.MP_EMISSIVE_COLOR, m.mask(bar, "rgb"))
    m.out(MP.MP_OPACITY, m.mask(bar, "a"))
    out["Barrier"] = m.done()

    m = Mat("M_Net", blend=B.BLEND_TRANSLUCENT, shading=S.MSM_UNLIT, two_sided=True)
    net = m.hlsl(HEX + "float aa = max(length(fwidth(UV)), .001) / .6; float l = 1 - smoothstep(.05, .05 + aa, L.edge(UV / .6)); return float4(C.rgb * (1 + l * 1.6 + F * 3.5), .07 + .45 * l + F * .25);", 4, UV=m.node("TextureCoordinate"), C=m.colour("Color", .02, .22, 1), F=m.number("Flash", 0))
    m.out(MP.MP_EMISSIVE_COLOR, m.mask(net, "rgb"))
    m.out(MP.MP_OPACITY, m.mask(net, "a"))
    out["Net"] = m.done()

    # Ball: eight dark triangles and six pale squares divided by glowing seams.
    m = Mat("M_Ball")
    ball = m.hlsl("""
float3 n = normalize(P), a = abs(n); float s = .57735027; float4 d = abs(float4(dot(n, float3(s, s, s)), dot(n, float3(-s, s, s)), dot(n, float3(s, -s, s)), dot(n, float3(s, s, -s))));
float g = min(min(d.x, d.y), min(d.z, d.w)), aa = max(fwidth(g), .001); float big = max(max(d.x, d.y), max(d.z, d.w)), axis = max(a.x, max(a.y, a.z));
float seam = 1 - smoothstep(.022, .022 + aa, g), rim = 1 - smoothstep(.055, .055 + aa, g); float square = step(big, axis);
float3 c = lerp(float3(.045, .052, .068), float3(.62, .65, .70), square); float ring = abs(axis - .955); c = lerp(c, float3(.10, .11, .14), square * (1 - smoothstep(.006, .006 + aa, ring)));
return float4(lerp(c, float3(.02, .022, .03), rim), seam);""", 4, P=m.node("LocalPosition"))
    m.out(MP.MP_BASE_COLOR, m.mask(ball, "rgb"))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .34))
    m.out(MP.MP_METALLIC, m.number("Metallic", .15))
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return C.rgb * M * I;", 3, C=m.colour("Color", .55, .85, 1), M=m.mask(ball, "a"), I=m.number("Intensity", 6)))
    out["Ball"] = m.done()

    # Garage turntable: dark, polished, with hexagons that light up towards the rim.
    m = Mat("M_Stage")
    st = m.hlsl(HEX + "float r = length(P.xy), aa = max(length(fwidth(P.xy)), .05) / 44; float l = 1 - smoothstep(.022, .022 + aa, L.edge(P.xy / 44)); float rim = smoothstep(120, 300, r); return float4(lerp(float3(.012, .015, .022), float3(.05, .06, .08), l), l * rim);", 4, P=m.node("LocalPosition"))
    m.out(MP.MP_BASE_COLOR, m.mask(st, "rgb"))
    m.out(MP.MP_METALLIC, m.number("Metallic", .6))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .22))
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return float3(.05, .38, 1) * M * 1.6;", 3, M=m.mask(st, "a")))
    out["Stage"] = m.done()

    m = Mat("M_Stand", two_sided=True)
    m.out(MP.MP_BASE_COLOR, m.hlsl("float s = abs(frac(UV.x / .8) - .5) * .8; float seat = smoothstep(.05, .09, s); return lerp(float3(.012, .014, .020), P.x < 0 ? float3(.014, .030, .075) : float3(.070, .026, .012), seat * .8);", 3, UV=m.node("TextureCoordinate"), P=m.node("LocalPosition")))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .7))
    out["Stand"] = m.done()

    # Crowd: shirt colour and bounce differ per person; Excite is driven by the match.
    m = Mat("M_Crowd", ism=True, nanite=True)
    r = m.node("PerInstanceRandom")
    m.out(MP.MP_BASE_COLOR, m.hlsl("float k = frac(R * 7.31); float3 c = k < .42 ? H.rgb : k < .60 ? float3(.55, .56, .58) : k < .74 ? float3(.03, .035, .045) : k < .87 ? float3(.30, .05, .06) : float3(.07, .20, .12); return c * (.6 + .6 * frac(R * 31.7));", 3, R=r, H=m.colour("Home", .03, .14, .60)))
    m.out(MP.MP_ROUGHNESS, m.number("Roughness", .8))
    m.out(MP.MP_WORLD_POSITION_OFFSET, m.hlsl("float on = step(1 - E, frac(R * 13.7)); return float3(0, 0, on * E * 34 * abs(sin(T * (5 + 3 * frac(R * 3.3)) + R * 40)));", 3, R=r, E=m.number("Excite", .15), T=m.node("Time")))
    out["Body"] = m.done()

    # Particles: colour and brightness come from Niagara.
    soft = "pow(saturate(1 - length(UV * 2 - 1)), 1.6)"
    puff = """float2 p = UV * 3.2 + 7.3; float n = 0, a = .55; for (int i = 0; i < 3; i++) { float2 c = floor(p), f = frac(p); f = f * f * (3 - 2 * f); float4 h = frac(sin(float4(dot(c, float2(127.1, 311.7)), dot(c + float2(1, 0), float2(127.1, 311.7)), dot(c + float2(0, 1), float2(127.1, 311.7)), dot(c + 1, float2(127.1, 311.7)))) * 43758.5453);
n += a * lerp(lerp(h.x, h.y, f.x), lerp(h.z, h.w, f.x), f.y); p = p * 2.03 + 11.7; a *= .5; } float r = length(UV * 2 - 1); return saturate(A * saturate((1 - r) * 1.7) * smoothstep(.12, .75, n + .35 * (1 - r)) * 1.5);"""
    ring = "float r = length(UV * 2 - 1); return C * A * (smoothstep(.70, .90, r) * (1 - smoothstep(.93, 1, r)) + .10 * r * r * (1 - smoothstep(.90, .96, r)));"
    for name, glow, usage in (("M_FxGlow", f"return C * A * {soft};", "sprites"), ("M_FxRing", ring, "sprites"), ("M_FxLine", "return C * A * pow(saturate(1 - abs(UV.y * 2 - 1)), 1.4);", "ribbons"), ("M_FxSmoke", None, "sprites")):
        m = Mat(name, blend=B.BLEND_ADDITIVE if glow else B.BLEND_TRANSLUCENT, shading=S.MSM_UNLIT, two_sided=True)
        m.m.set_editor_property("used_with_niagara_" + usage, True)
        c, uv = m.node("ParticleColor"), m.node("TextureCoordinate")
        if glow:
            m.out(MP.MP_EMISSIVE_COLOR, m.hlsl(glow, 3, C=c, A=(c, "A"), UV=uv))
        else:  # fades out where it touches the floor instead of being cut off
            fade = m.node("DepthFade", fade_distance_default=45.0)
            if not MEL.connect_material_expressions(m.hlsl(puff, 1, A=(c, "A"), UV=uv), "", fade, "Opacity"):
                problems.append(name + ": could not connect the depth fade")
            m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return C;", 3, C=c))
            m.out(MP.MP_OPACITY, fade)
        out[name] = m.done()

    # Night sky with a city glow on the horizon and a few stars.
    m = Mat("M_Sky", shading=S.MSM_UNLIT, two_sided=True)
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("""
float3 n = normalize(P); float up = saturate(n.z); float3 c = lerp(float3(.030, .050, .110), float3(.0025, .0045, .014), pow(up, .45));
float2 g = float2(atan2(n.y, n.x) * 90, n.z * 140); float2 id = floor(g); float r = frac(sin(dot(id, float2(127.1, 311.7))) * 43758.5453);
float star = step(.985, r) * (1 - smoothstep(.06, .16, length(frac(g) - .5 - .3 * (frac(r * float2(91.7, 57.3)) - .5)))); return c * I + star * up * frac(r * 977) * .6;""", 3, P=m.node("LocalPosition"), I=m.number("Intensity", 1)))
    out["Sky"] = m.done()

    # Visible shaft of a moving light: bright at the lamp, soft at the edges and towards the pitch.
    m = Mat("M_Beam", blend=B.BLEND_ADDITIVE, shading=S.MSM_UNLIT, two_sided=True)
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("float h = saturate((P.z + 50) / 100); float face = abs(dot(normalize(N), normalize(V))); return C.rgb * K * pow(h, 2.2) * pow(face, 2.5) * 30;", 3, P=m.node("LocalPosition"), N=m.node("VertexNormalWS"), V=m.node("CameraVectorWS"), C=m.colour("Color", .1, .4, 1), K=m.number("Strength", .05)))
    m.out(MP.MP_OPACITY, m.number("Opacity", 1))
    out["Beam"] = m.done()

    # Advertising boards and the big screen.
    m = Mat("M_Boards", shading=S.MSM_UNLIT)
    uv = m.hlsl(f"return float2(T * .012 - UV.x / {16.0 * 1.15}, saturate(UV.y / 1.15));", 2, UV=m.node("TextureCoordinate"), T=m.node("Time"))
    tex = m.node("TextureSampleParameter2D", parameter_name="Brand", texture=brand)
    MEL.connect_material_expressions(uv, "", tex, "UVs")
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl(HEX + "float3 c = L.team(P.x); return lerp(c * .10, c * 1.2 + .5, X.r) * I;", 3, X=tex, P=m.node("LocalPosition"), I=m.number("Intensity", 2.2)))
    out["Boards"] = m.done()
    m = Mat("M_Screen", shading=S.MSM_UNLIT)
    tex = m.node("TextureSampleParameter2D", parameter_name="Screen", texture=brand)
    m.out(MP.MP_EMISSIVE_COLOR, m.hlsl("return pow(abs(X.rgb), 2.2) * I;", 3, X=(tex, "RGB"), I=m.number("Intensity", 2.6)))
    out["Screen"] = m.done()
    return out


def textures():
    bring_in(glob.glob(SRC + "/Textures/*.png"), "/Game/Textures")
    brand = unreal.load_asset("/Game/Textures/T_Brand")
    brand.set_editor_property("srgb", False)
    EAL.save_loaded_asset(brand)


def meshes():
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    d = ui.static_mesh_import_data
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        d.set_editor_property(k, v)
    files = glob.glob(SRC + "/Models/*.fbx")
    bring_in(files, "/Game/Meshes", ui)
    nanite = ("Stands_Lower", "Stands_Upper", "Stands_Floods", "Fan_Sit", "Fan_Cheer", "Arena_Ribs")
    special = {"Stands_Parapet": "M_Boards", "Stands_Parapet2": "M_Boards", "Ball": "M_Ball", "Scoreboard_Screen": "M_Screen"}
    names = {"Paint": "M_Paint", "Glow": "M_Glow", "Strip": "M_Strip", "Turf": "M_Turf", "Wall": "M_Wall", "Barrier": "M_Barrier", "Net": "M_Net", "Stand": "M_Stand", "Seat": "M_Stand", "Body": "M_Crowd", "Screen": "M_Screen", "Stage": "M_Stage"}
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        mesh = unreal.load_asset("/Game/Meshes/" + name)
        if not isinstance(mesh, unreal.StaticMesh):
            problems.append("not a static mesh: " + name)
            continue
        slots = []
        for i, s in enumerate(mesh.static_materials):
            slot = str(s.material_slot_name)
            use = "/Game/Materials/" + special.get(name, names.get(slot, "MI_" + slot))
            if EAL.does_asset_exist(use):
                mesh.set_material(i, unreal.load_asset(use))
            else:
                problems.append(f"{name}: no material for slot {slot}")
            slots.append(slot)
        if name in nanite:
            n = mesh.get_editor_property("nanite_settings")
            n.enabled = True
            mesh.set_editor_property("nanite_settings", n)
        EAL.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        say(f"mesh {name} {tuple(round(v) for v in b.min.to_tuple())}..{tuple(round(v) for v in b.max.to_tuple())} slots {','.join(slots)}")


def sounds():
    files = glob.glob(SRC + "/Audio/*.wav")
    bring_in(files, "/Game/Audio")
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        w = unreal.load_asset("/Game/Audio/" + name)
        loop = name.endswith("_loop") or name.startswith("music")
        w.set_editor_property("looping", loop)
        # The default codec fades in the first milliseconds of a file, which ticks every time a loop starts over.
        w.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM if loop else unreal.SoundAssetCompressionType.BINK_AUDIO)
        EAL.save_loaded_asset(w)
    say("sounds", len(files))


def fonts():
    make = unreal.FontFileImportFactory()
    make.set_editor_property("batch_create_font_asset", unreal.BatchCreateFontAsset.NO)
    tasks = []
    for f in glob.glob(SRC + "/Fonts/*.ttf"):
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.automated, t.replace_existing, t.save, t.factory = f, "/Game/Fonts", True, True, True, make
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    say("fonts", [a.split(".")[-1] for a in EAL.list_assets("/Game/Fonts")])


def shapes():
    """Simple engine shapes, copied into the project so a packaged build always contains them."""
    for src, dst, mat in (("/Engine/BasicShapes/Cone", "/Game/Meshes/Fx_Cone", "M_Beam"), ("/Engine/BasicShapes/Sphere", "/Game/Meshes/Fx_Dome", "M_Sky"), ("/Engine/EngineResources/GrayLightTextureCube", "/Game/Textures/T_SkyCube", None)):
        # Loaded first: a few engine assets are missing from the asset registry, so copying by path fails.
        if not EAL.does_asset_exist(dst) and not EAL.duplicate_loaded_asset(unreal.load_asset(src), dst):
            problems.append("could not copy " + src)
            continue
        a = unreal.load_asset(dst)
        if mat:
            a.set_material(0, unreal.load_asset("/Game/Materials/" + mat))
        EAL.save_loaded_asset(a)


def particles():
    import sys
    sys.path.append(os.path.join(ROOT, "Tools", "unreal"))
    import effects
    say("effects", effects.build([s for s in STEPS if s.startswith("NS_")]))


def blueprints():
    """Data-only Blueprints over the C++ classes, for changing the look without touching code."""
    for name, parent in (("BP_Arena", unreal.SlipArena), ("BP_Car", unreal.SlipCar), ("BP_Ball", unreal.SlipBall)):
        path = "/Game/Blueprints/" + name
        if EAL.does_asset_exist(path):
            continue
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", parent)
        bp = TOOLS.create_asset(name, "/Game/Blueprints", unreal.Blueprint, f)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        EAL.save_loaded_asset(bp)
    say("blueprints", EAL.list_assets("/Game/Blueprints"))


def arena_map():
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    if not unreal.EditorLoadingAndSavingUtils.save_map(world, "/Game/Maps/Arena"):
        problems.append("map not saved")


def main():
    # The classic importer gives full control over slots and normals.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for step, run in (("textures", textures), ("materials", lambda: say("materials", len(materials(unreal.load_asset("/Game/Textures/T_Brand"))))), ("meshes", meshes), ("shapes", shapes), ("sounds", sounds), ("fonts", fonts), ("effects", particles), ("blueprints", blueprints), ("map", arena_map)):
        if wanted(step):
            try:
                run()
            except Exception:
                problems.append(step + ": " + traceback.format_exc())
    EAL.save_directory("/Game", only_if_is_dirty=True, recursive=True)


try:
    main()
except Exception:
    problems.append(traceback.format_exc())
for p in problems:
    unreal.log_error("SLIP PROBLEM " + p)
say("finished with", len(problems), "problems")
