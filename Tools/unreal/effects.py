"""Builds the Niagara systems in /Game/Effects. Part of build_content.py (step "effects").

Every value is an HLSL expression, so an effect is a few readable lines. Short names available in them:
  Way, Tint, Hot, Strength, Carry   user parameters, set from C++ (direction, colours, 0..1, velocity of the emitting car)
  Ray                               random direction, fixed per particle
  A .. H                            random numbers 0..1, fixed per particle (Ray uses A and B)
  Age, Vel, Dt                      0..1 over the particle's life, its velocity, frame time
Colours are float4: the last number is brightness for glowing particles and opacity for smoke."""
import json
import re

import unreal

TOOLSET = "NiagaraToolsets.NiagaraToolset_System"
FX, TEMPLATES, MODULES = "/Game/Effects", "/Niagara/DefaultAssets/Templates", "/Niagara/Modules"
TYPES = {"float": "/Script/Niagara.NiagaraFloat", "position": "/Script/Niagara.NiagaraPosition", "colour": "/Script/CoreUObject.LinearColor",
         "vec2": "/Script/CoreUObject.Vector2f", "vec3": "/Script/CoreUObject.Vector3f", "vec4": "/Script/CoreUObject.Vector4f"}
WORDS = {**{k: "User." + k for k in ("Way", "Tint", "Hot", "Strength", "Carry")}, "Ray": "Particles.Ray", "Vel": "Particles.Velocity",
         "Age": "Particles.NormalizedAge", "Dt": "Engine.DeltaTime", **{k: f"Particles.{v}" for k, v in zip("ABCDEFGH", [a + "." + b for a in ("Dice", "Luck") for b in "xyzw"])}}
USERS = {"Way": ("vec3", {"x": 0, "y": 0, "z": 1}), "Carry": ("vec3", {"x": 0, "y": 0, "z": 0}), "Strength": ("float", {"value": 1}),
         "Tint": ("colour", {"r": .1, "g": .4, "b": 1, "a": 1}), "Hot": ("colour", {"r": .6, "g": .85, "b": 1, "a": 1})}


def ref(path):
    return {"refPath": path}


def tool(name, **args):
    r = unreal.ToolsetRegistry.execute_tool(TOOLSET, name, json.dumps(args))
    if r.error:
        raise RuntimeError(f"{name}: {r.error}")
    return json.loads(r.value).get("returnValue") if r.value else None


def code(expression):
    return re.sub(r"(?<![\w.])([A-Z][A-Za-z]*)(?![\w(])", lambda m: WORDS.get(m.group(1), m.group(1)), str(expression))


class System:
    """loop=True runs until stopped (flames, smoke, trails); otherwise it fires once and removes itself."""

    def __init__(self, name, loop):
        tool("CreateNiagaraSystem", assetName=name, assetPath=FX, templateSystem=ref(f"{TEMPLATES}/Systems/DirectionalBurst.DirectionalBurst"))
        self.name, self.path, self.ref = name, f"{FX}/{name}", ref(f"{FX}/{name}.{name}")
        self.old = [e["emitterName"] for e in tool("GetSystemSummary", system=self.ref)["emitters"]]
        state = dict(system=self.ref, scriptName="SystemUpdateScript", moduleName="SystemState")
        options = "/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions"
        self.put(state, "Loop Behavior", "Enum", {"enum": ref(options), "enumName": f"ENiagara_EmitterStateOptions::NewEnumerator{0 if loop else 1}"})
        tool("AddUserVariables", system=self.ref, variablesToAdd=[dict(self.variable("User." + k, t), defaultValue={"struct": ref(TYPES[t]), "value": v}) for k, (t, v) in USERS.items()])

    @staticmethod
    def variable(name, kind):
        return {"name": name, "type": {"classStructOrEnum": ref(TYPES[kind])}}

    @staticmethod
    def put(module, name, kind, value):
        tool("SetStackInputData", stackInputRef=dict(module, inputNameStack=[name]), inputData={"struct": ref("/Script/NiagaraEditor.NiagaraExt_StackInputData_" + kind), "value": value})

    def set(self, where, **values):
        """One "set parameters" module; reads happen before writes, so order between calls matters, order inside one does not."""
        names = {"Particles." + k: v for k, v in values.items()}
        made = tool("AddSetParametersModule", moduleLocationRef=where, parameters=[{"variable": self.variable(k, t)} for k, (t, _) in names.items()])
        for k, (_, expression) in names.items():
            self.put(dict(where, moduleName=made["moduleName"]), k, "HlslExpression", {"hlslExpression": code(expression)})

    def emitter(self, name, rate=None, burst=None, life="1", at="0", velocity="0", drag=0, gravity=0, bounce=False, size=("10", "10"), start="Tint", end="float4(Tint.rgb, 0)",
                fade="1 - Age * Age", stretch=0, spin=None, facing=None, material="M_FxGlow", ribbon=False):
        em = {"system": self.ref, "emitterName": name}
        tool("AddEmitter", system=self.ref, templateEmitter=ref(f"{TEMPLATES}/Emitters/Minimal.Minimal"), emitterName=name)
        update, born, live = (dict(em, scriptName=s) for s in ("EmitterUpdateScript", "ParticleSpawnScript", "ParticleUpdateScript"))
        module, field = ("SpawnRate", "SpawnRate") if rate else ("SpawnBurst_Instantaneous", "Spawn Count")
        made = tool("AddModule", moduleLocationRef=update, moduleAsset=ref(f"{MODULES}/Emitter/{module}.{module}"))
        self.put(dict(update, moduleName=made["moduleName"]), field, "HlslExpression", {"hlslExpression": code(rate or f"int({burst})")})

        dice = "float4(rand(1.0), rand(1.0), rand(1.0), rand(1.0))"
        self.set(born, Dice=("vec4", dice), Luck=("vec4", dice))
        self.set(born, Ray=("vec3", "float3(sqrt(1 - pow(2 * A - 1, 2)) * cos(6.2831853 * B), sqrt(1 - pow(2 * A - 1, 2)) * sin(6.2831853 * B), 2 * A - 1)"))
        first = dict(Lifetime=("float", life), Velocity=("vec3", f"float3(0, 0, 0) + {velocity}"), Position=("position", f"Particles.Position + float3(0, 0, 0) + {at}"),
                     Start=("colour", start), End=("colour", end), Grow=("vec2", f"float2({size[0]}, {size[1]})"))
        if facing:
            first["SpriteFacing"] = ("vec3", facing)
        if spin:
            first["SpriteRotation"] = ("float", "360 * H")
        self.set(born, **first)

        if bounce:  # off the floor
            self.set(live, Velocity=("vec3", "Vel * (Particles.Position.z < 3 && Vel.z < 0 ? float3(.6, .6, -.45) : float3(1, 1, 1))"))
        if drag or gravity:
            self.set(live, Velocity=("vec3", f"(Vel + float3(0, 0, {gravity}) * Dt) * exp({-drag} * Dt)"))
        wide = "lerp(Particles.Grow.x, Particles.Grow.y, Age)"
        last = dict(Position=("position", "Particles.Position + Vel * Dt"), Color=("colour", f"lerp(Particles.Start, Particles.End, Age) * float4(1, 1, 1, {fade})"))
        if ribbon:
            last["RibbonWidth"] = ("float", wide)
        else:
            last["SpriteSize"] = ("vec2", f"float2({wide}, {wide} * (1 + length(Vel) * {stretch}))")
        if spin:
            last["SpriteRotation"] = ("float", f"Particles.SpriteRotation + ({spin}) * Dt")
        self.set(live, **last)

        look = {"Material": ref(f"/Game/Materials/{material}.{material}"), "bCastShadows": False}
        if ribbon:
            tool("RemoveRenderer", rendererRef=dict(em, rendererIndex=0))
            tool("AddRenderer", newRendererLocation=em, rendererClass=ref("/Script/Niagara.NiagaraRibbonRendererProperties"))
        else:
            look.update(Alignment="VelocityAligned" if stretch else "Unaligned", FacingMode="CustomFacingVector" if facing else "FaceCamera", SortMode="ViewDistance" if "Smoke" in material else "None")
        tool("SetRendererData", rendererRef=dict(em, rendererIndex=0), rendererData={"propertyValues": json.dumps(look)})
        return self

    def done(self):
        for e in self.old:  # the template's own emitters
            tool("RemoveEmitter", emitterRef={"system": self.ref, "emitterName": e})
        wrong = unreal.SlipFx.problems(unreal.load_asset(self.path), True)
        if wrong:
            raise RuntimeError(f"{self.name}: {wrong}")
        if not unreal.EditorAssetLibrary.save_asset(self.path, only_if_is_dirty=False):
            raise RuntimeError("could not save " + self.path)


class Skipped:
    def emitter(self, *a, **k):
        return self

    def done(self):
        pass


def build(only=()):
    """only: names to rebuild, or empty for all of them."""
    for t in ("Emitters/Minimal", "Systems/DirectionalBurst"):
        unreal.load_asset(f"{TEMPLATES}/{t}")
    names = []

    def system(name, loop=False):
        if only and name not in only:
            return Skipped()
        names.append(name)
        return System(name, loop)

    # --- Running effects, attached to a car or the ball ---
    s = system("NS_Boost", loop=True)
    s.emitter("Flame", rate="170 * Strength", life="lerp(.07, .16, C)", velocity="Carry + Way * lerp(500, 900, D) + Ray * 45", size=("lerp(20, 28, E)", "7"), start="float4(Hot.rgb, 2.2)", end="float4(Tint.rgb, 1.2)", stretch=.0006)
    s.emitter("Wisps", rate="76 * Strength", life="lerp(.35, .7, C)", velocity="Carry * .12 + Way * lerp(40, 120, D) + Ray * 28", size=("22", "lerp(5, 40, E)"), start="float4(Tint.rgb, 1.5)")
    s.emitter("Embers", rate="30 * Strength", life="lerp(.3, .7, C)", velocity="Carry * .6 + Way * lerp(100, 400, D) + Ray * 170", gravity=-350, drag=.8, bounce=True, size=("lerp(3, 6, E)", "1"), start="float4(Hot.rgb, 6)", end="float4(Tint.rgb, 1)", stretch=.004)
    s.emitter("Halo", rate="40 * Strength", life=".06", velocity="Carry", size=("lerp(70, 95, E)", "60"), start="float4(Tint.rgb, .35)", end="float4(Tint.rgb, .2)")
    s.done()

    s = system("NS_TyreSmoke", loop=True)
    s.emitter("Smoke", rate="85 * Strength", life="lerp(.5, 1.1, C)", at="Ray * 12", velocity="Carry * .22 + Ray * 40 + float3(0, 0, lerp(25, 70, D))", drag=1.5, size=("lerp(26, 44, G)", "lerp(90, 170, E)"), start="float4(.42, .46, .52, .34)", end="float4(.50, .54, .60, 0)", spin="lerp(-70, 70, F)", material="M_FxSmoke")
    s.done()

    s = system("NS_SpeedTrail", loop=True)
    s.emitter("Line", rate="70 * Strength", life=".36", velocity="Carry * .03", size=("5", "1.5"), start="float4(Tint.rgb + .25, 1.4)", ribbon=True, material="M_FxLine")
    s.done()

    s = system("NS_BallTrail", loop=True)
    s.emitter("Trail", rate="60 * Strength", life=".5", velocity="Carry * .02", size=("120", "30"), start="float4(Tint.rgb + .10, 1.3 * Strength)", ribbon=True, material="M_FxLine")
    s.emitter("Motes", rate="45 * Strength", life="lerp(.3, .7, C)", at="Ray * 80", velocity="Carry * .12 + Ray * 40", drag=1, size=("lerp(5, 11, E)", "2"), start="float4(Tint.rgb + .15, 3)", stretch=.002)
    s.done()

    # --- One-shot effects ---
    sparks = dict(burst="6 + 26 * Strength", life="lerp(.2, .55, C)", velocity="(Way * lerp(.2, 1, D) + Ray * .8) * lerp(200, 500 + 900 * Strength, E)", gravity=-900, drag=1.2, bounce=True, size=("lerp(5, 9, F)", "2"), start="float4(Tint.rgb, 9)", end="float4(Tint.rgb * .6, 1)", stretch=.006)
    system("NS_Sparks").emitter("Sparks", **sparks).done()

    s = system("NS_BallHit").emitter("Sparks", **sparks)
    s.emitter("Flash", burst="1", life=".16", size=("60 + 160 * Strength", "120 + 340 * Strength"), start="float4(Tint.rgb + .4, 5 * Strength)")
    s.emitter("Wave", burst="1", life="lerp(.2, .32, Strength)", size=("50", "160 + 560 * Strength"), start="float4(Tint.rgb + .25, 3 * Strength)", facing="Way", material="M_FxRing")
    s.done()

    side = "normalize(Ray - Way * dot(Ray, Way) + .001)"  # random direction along the surface
    s = system("NS_Dust")
    s.emitter("Dust", burst="5 + 9 * Strength", life="lerp(.4, .8, C)", at=f"{side} * 25", velocity=f"{side} * lerp(90, 260, D) * (.5 + Strength) + Way * lerp(10, 60, E)", drag=3, size=("24", "lerp(70, 130, F)"), start="float4(.30, .34, .38, .24)", end="float4(.35, .38, .42, 0)", spin="lerp(-50, 50, G)", material="M_FxSmoke")
    s.done()

    around = "float3(cos(6.2831853 * C), sin(6.2831853 * C), 0)"
    s = system("NS_Pickup")
    s.emitter("Motes", burst="lerp(14, 46, Strength)", life="lerp(.3, .6, D)", at=f"{around} * lerp(40, 90, Strength)", velocity=f"{around} * 80 + float3(0, 0, lerp(150, lerp(330, 620, Strength), E))", drag=1.5, size=("lerp(11, 16, Strength)", "3"), start="float4(Tint.rgb, 5)", stretch=.002)
    s.emitter("Ring", burst="1", life=".4", at="float3(0, 0, 10)", size=("60", "lerp(230, 480, Strength)"), start="float4(Tint.rgb, 2.4)", facing="float3(0, 0, 1)", material="M_FxRing")
    s.emitter("Flash", burst="1", life=".16", at="float3(0, 0, 40)", size=("lerp(70, 150, Strength)", "lerp(120, 260, Strength)"), start="float4(Tint.rgb, 1.5)")
    s.done()

    s = system("NS_Goal")
    s.emitter("Flash", burst="3", life="lerp(.3, .85, C)", size=("300", "lerp(1700, 3400, C)"), start="float4(Tint.rgb + .35 * (1 - C), lerp(4, 1.6, C))")
    s.emitter("Waves", burst="3", life="lerp(.5, 1.0, C)", size=("200", "lerp(2600, 4600, D)"), start="float4(Tint.rgb + .2, 3)", facing="Way", material="M_FxRing")
    s.emitter("Ring", burst="260", life="lerp(.5, .8, C)", at="Ray * 60", velocity=f"{side} * 2400 + Way * lerp(-120, 120, D)", drag=1.8, size=("lerp(10, 34, E)", "4"), start="float4(Tint.rgb + .1, lerp(2.5, 5, F))", stretch=.0025)
    s.emitter("Shards", burst="640", life="lerp(.7, 2.1, C)", at="Ray * 60", velocity="Ray * lerp(300, 3000, D) + Way * 700 + float3(0, 0, 350)", gravity=-420, drag=1.5, bounce=True, size=("lerp(10, 34, E)", "4"), start="F < .2 ? float4(1, 1, 1, lerp(1.5, 3, G)) : float4(Tint.rgb + .1, lerp(2.5, 5, G))", stretch=.0025)
    s.emitter("Embers", burst="180", life="lerp(2, 4.2, C)", at="Ray * 200", velocity="Ray * lerp(200, 1500, D) + Way * 500 + float3(0, 0, 500)", gravity=-90, drag=1.4, bounce=True, size=("lerp(8, 15, E)", "3"), start="float4(lerp(Tint.rgb, float3(1, .9, .7), F * .6), 4)", fade="(1 - Age) * (.55 + .45 * sin(60 * Age + 6 * G))")
    s.emitter("Smoke", burst="60", life="lerp(1, 2.2, C)", at="Ray * 120", velocity="Ray * lerp(150, 900, D)", drag=2.2, size=("120", "lerp(420, 760, E)"), start="float4(Tint.rgb * .4 + .1, .35)", end="float4(.1, .1, .12, 0)", spin="lerp(-25, 25, F)", material="M_FxSmoke")
    s.done()
    return names
