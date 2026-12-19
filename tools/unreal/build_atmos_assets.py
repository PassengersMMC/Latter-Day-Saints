"""Build /Game/Atmosphere: MPC_Atmosphere, M_RainStreak (instanced rain, positions computed in the vertex shader), M_Stars (additive star dome).
Headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<abs> -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
MPC_Atmosphere (written by ALDSAtmosphereDirector every frame; read it from any material):
  scalars Rain 0..1, Wetness 0..1 (fills while it rains), Storm 0..1, Gust ~0..1.5, RainBright, Night 0..1; vectors CameraPos (xyz), WindDir (xy cm/s scale).
"""
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/Atmosphere"
if not assets.does_directory_exist(FOLDER):
    assets.make_directory(FOLDER)


def fresh(name, cls, factory):
    p = f"{FOLDER}/{name}"
    if assets.does_asset_exist(p):
        a = assets.load_asset(p)   # reuse: deleting then re-creating in one session fails ("already exists")
        if isinstance(a, unreal.Material):
            mel.delete_all_material_expressions(a)
        return a
    return tools.create_asset(name, FOLDER, cls, factory)


# ---------------------------------------------------------------- MPC
mpc = fresh("MPC_Atmosphere", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
sc = []
for n, v in (("Rain", 0.0), ("Wetness", 0.0), ("Storm", 0.0), ("Gust", 0.5), ("RainBright", 1.0), ("Night", 0.0), ("Mist", 0.0)):
    p = unreal.CollectionScalarParameter()
    p.set_editor_property("parameter_name", n)
    p.set_editor_property("default_value", v)
    sc.append(p)
vc = []
for n, v in (("CameraPos", (0, 0, 0, 0)), ("WindDir", (0.3, 0.1, 0, 0))):
    p = unreal.CollectionVectorParameter()
    p.set_editor_property("parameter_name", n)
    p.set_editor_property("default_value", unreal.LinearColor(*v))
    vc.append(p)
mpc.set_editor_property("scalar_parameters", sc)
mpc.set_editor_property("vector_parameters", vc)
assets.save_loaded_asset(mpc)
unreal.log("[atmos] MPC ok")


class G:
    def __init__(self, mat):
        self.mat, self.y = mat, 0

    def n(self, cls, x=-800):
        self.y += 140
        return mel.create_material_expression(self.mat, cls, x, self.y)

    def sp(self, name, v):
        e = self.n(unreal.MaterialExpressionScalarParameter)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", v)
        return e

    def cp(self, name):
        e = self.n(unreal.MaterialExpressionCollectionParameter)
        e.set_editor_property("collection", mpc)
        e.set_editor_property("parameter_name", name)
        return e

    def custom(self, code, out, ins):
        """ins: list of (name, expression, output_name)"""
        e = self.n(unreal.MaterialExpressionCustom, -300)
        e.set_editor_property("code", code)
        e.set_editor_property("output_type", out)
        arr = []
        for name, _, _ in ins:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", name)
            arr.append(ci)
        e.set_editor_property("inputs", arr)
        for name, src, outn in ins:
            mel.connect_material_expressions(src, outn, e, name)
        return e


def base(name, additive):
    m = fresh(name, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided", True)
    return m


# ---------------------------------------------------------------- rain
m = base("M_RainStreak", additive=False)
g = G(m)
uv = g.n(unreal.MaterialExpressionTextureCoordinate)
wp = g.n(unreal.MaterialExpressionAbsoluteWorldPosition) if hasattr(unreal, "MaterialExpressionAbsoluteWorldPosition") else g.n(unreal.MaterialExpressionWorldPosition)
t = g.n(unreal.MaterialExpressionTime)
cam, wind, rain = g.cp("CameraPos"), g.cp("WindDir"), g.cp("Rain")
seeds = [g.n(unreal.MaterialExpressionPerInstanceCustomData) for _ in range(4)]
for i, s in enumerate(seeds):
    s.set_editor_property("data_index", i)
a1 = g.n(unreal.MaterialExpressionAppendVector, -600)
mel.connect_material_expressions(seeds[0], "", a1, "A")
mel.connect_material_expressions(seeds[1], "", a1, "B")
a2 = g.n(unreal.MaterialExpressionAppendVector, -600)
mel.connect_material_expressions(a1, "", a2, "A")
mel.connect_material_expressions(seeds[2], "", a2, "B")
a3 = g.n(unreal.MaterialExpressionAppendVector, -600)
mel.connect_material_expressions(a2, "", a3, "A")
mel.connect_material_expressions(seeds[3], "", a3, "B")

WPO = """
float3 box = float3(3400, 3400, 3000);
float3 sd = Seed.xyz;
float vis = step(Seed.w, Rain);
float speed = 1500 + 900 * frac(Seed.w * 91.7);
float3 vel = float3(Wind.x * 700, Wind.y * 700, -speed);
float3 p = (sd - 0.5) * box + vel * Time;
float3 rel = p - Cam;
rel = (frac(rel / box + 0.5) - 0.5) * box;
float3 pos = Cam + rel;
float3 toCam = Cam - pos;
float3 up = normalize(-vel);
float3 right = cross(up, normalize(toCam) + float3(0.0001, 0.0002, 0));
right = normalize(right);
float len = (32 + 38 * frac(Seed.w * 17.3)) * lerp(0.35, 1, saturate(length(rel) / 800));
float wid = 1.3;
pos += right * (UV.x - 0.5) * wid + up * (UV.y - 0.5) * len;
float3 outp = lerp(Cam, pos, vis);
return outp - WP;
"""
w = g.custom(WPO, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
             [("UV", uv, ""), ("WP", wp, ""), ("Time", t, ""), ("Cam", cam, ""), ("Wind", wind, ""), ("Rain", rain, ""), ("Seed", a3, "")])
mel.connect_material_property(w, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
m.set_editor_property("used_with_instanced_static_meshes", True)
try:
    m.set_editor_property("max_world_position_offset_displacement", 8000.0)   # the streaks are placed around the camera in the shader; keep culling from using the instance's own bounds
except Exception as e:  # noqa: BLE001
    unreal.log_warning(f"[atmos] max wpo displacement: {e}")

OP = """
float u = abs(UV.x - 0.5) * 2;
float prof = saturate(1 - u * u) * sin(3.14159 * saturate(UV.y));
return prof * Opacity;
"""
opa = g.sp("Opacity", 0.32)
o = g.custom(OP, unreal.CustomMaterialOutputType.CMOT_FLOAT1, [("UV", uv, ""), ("Opacity", opa, "")])
mel.connect_material_property(o, "", unreal.MaterialProperty.MP_OPACITY)
bright, night = g.cp("RainBright"), g.cp("Night")
EM = """
float3 day = float3(0.85, 0.92, 1.0) * 1.1;
float3 nt = float3(0.5, 0.6, 0.9) * 0.28;
return lerp(day, nt, Night) * Bright;
"""
em = g.custom(EM, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("Bright", bright, ""), ("Night", night, "")])
mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
assets.save_loaded_asset(m)
unreal.log("[atmos] M_RainStreak ok")

# ---------------------------------------------------------------- stars
m = base("M_Stars", additive=True)
try:
    m.set_editor_property("apply_fogging", False)
except Exception as e:  # noqa: BLE001
    unreal.log_warning(f"[atmos] apply_fogging: {e}")
g = G(m)
wp = g.n(unreal.MaterialExpressionAbsoluteWorldPosition) if hasattr(unreal, "MaterialExpressionAbsoluteWorldPosition") else g.n(unreal.MaterialExpressionWorldPosition)
cp = g.n(unreal.MaterialExpressionCameraPositionWS)
t = g.n(unreal.MaterialExpressionTime)
al = g.sp("Alpha", 0.0)
STARS = """
float3 d = normalize(WP - Cam);
float3 g = d * 80.0;
float3 id = floor(g);
float3 f = frac(g) - 0.5;
float h  = frac(sin(dot(id, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h2 = frac(sin(dot(id, float3(39.346, 11.135, 83.155))) * 24634.6345);
float3 off = (float3(h, h2, frac(h * 13.7 + h2 * 5.3)) - 0.5) * 0.5;
float dist = length(f - off);
float on = step(0.78, h2);
float size = lerp(0.07, 0.2, h * h);
float star = on * saturate(1 - dist / size);
star *= star;
float tw = 0.8 + 0.2 * sin(Time * (2 + h * 5) + h * 40);
float3 tint = lerp(float3(1, 0.85, 0.7), float3(0.7, 0.82, 1), frac(h * 7.7));
float3 col = tint * star * tw * (0.8 + 3 * h * h2);
float3 axis = normalize(float3(0.3, 0.5, 0.8));
float band = exp(-pow(dot(d, axis) / 0.2, 2));
float n = 0.5 + 0.5 * sin(d.x * 31 + 2 * sin(d.y * 19)) * sin(d.z * 27 + 1.7 * sin(d.x * 13));
col += float3(0.45, 0.5, 0.75) * band * (0.04 + 0.1 * n * n);
col *= saturate(d.z * 5 + 0.25);
return col * Alpha * 4;
"""
s = g.custom(STARS, unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("WP", wp, ""), ("Cam", cp, ""), ("Time", t, ""), ("Alpha", al, "")])
mel.connect_material_property(s, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
assets.save_loaded_asset(m)
unreal.log("[atmos] M_Stars ok")

