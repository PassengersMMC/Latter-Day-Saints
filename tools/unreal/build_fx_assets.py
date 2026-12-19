"""Build the weapon effect materials under /Game/FX (used by Weapons/LDSWeaponFX and LDSProjectile). Full editor (needs the GPU), not a commandlet:

  "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py <abs>\\tools\\unreal\\build_fx_assets.py" -nosplash -unattended -log=FxAssets.txt

M_FX_Add    unlit additive sprite for instanced particles. Per-instance custom data: 0-2 colour, 3 alpha, 4 hardness, 5 shape
            (0 soft dot, 1 line (long axis = U), 2 four-point star, 3 ring). Fire, sparks, flashes, tracers, beams.
M_FX_Alpha  the same, unlit translucent (smoke, dust, blood, debris).
M_FX_Lit    opaque lit. Params Color, Emissive, Roughness, Metallic; custom data 0-2 multiply Color (default 1). Rockets, bolts, casings.
M_FX_Decal  deferred decal. Params Color, Opacity, Soft, Pow, Halo, Wobble, Seed. Bullet holes, scorch, blood.
"""
import math
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
FOLDER = "/Game/FX"
if not assets.does_directory_exist(FOLDER):
    assets.make_directory(FOLDER)


def new_mat(name, shading, blend, two_sided=True):
    path = f"{FOLDER}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", shading)
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("two_sided", two_sided)
    try:
        mat.set_editor_property("used_with_instanced_static_meshes", True)
    except Exception as e:   # noqa
        unreal.log_warning(f"[fxassets] usage flag: {e}")
    return mat


class G:
    def __init__(self, mat):
        self.mat = mat
        self.y = 0

    def n(self, cls, x=-900):
        self.y += 110
        return mel.create_material_expression(self.mat, cls, x, self.y)

    def sp(self, name, v):
        e = self.n(unreal.MaterialExpressionScalarParameter)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", v)
        return e

    def vp(self, name, c):
        e = self.n(unreal.MaterialExpressionVectorParameter)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", unreal.LinearColor(*c))
        return e

    def c(self, v):
        e = self.n(unreal.MaterialExpressionConstant)
        e.set_editor_property("r", v)
        return e

    def cd(self, i, default):
        e = self.n(unreal.MaterialExpressionPerInstanceCustomData)
        e.set_editor_property("data_index", i)
        e.set_editor_property("const_default_value", default)
        return e

    def bin(self, cls, a, b, an="A", bn="B"):
        e = self.n(cls, -600)
        mel.connect_material_expressions(a, "", e, an)
        mel.connect_material_expressions(b, "", e, bn)
        return e

    def un(self, cls, a, pin=""):
        e = self.n(cls, -600)
        mel.connect_material_expressions(a, "", e, pin)
        return e

    def mul(self, a, b):
        return self.bin(unreal.MaterialExpressionMultiply, a, b)

    def add(self, a, b):
        return self.bin(unreal.MaterialExpressionAdd, a, b)

    def sub(self, a, b):
        return self.bin(unreal.MaterialExpressionSubtract, a, b)

    def pw(self, a, b):
        return self.bin(unreal.MaterialExpressionPower, a, b, "Base", "Exponent")

    def sat(self, a):
        return self.un(unreal.MaterialExpressionSaturate, a)

    def abs(self, a):
        return self.un(unreal.MaterialExpressionAbs, a)

    def inv(self, a):
        return self.un(unreal.MaterialExpressionOneMinus, a)

    def mx(self, a, b):
        return self.bin(unreal.MaterialExpressionMax, a, b)

    def sin(self, a, period):
        e = self.un(unreal.MaterialExpressionSine, a)
        e.set_editor_property("period", period)
        return e

    def cos(self, a, period):
        e = self.un(unreal.MaterialExpressionCosine, a)
        e.set_editor_property("period", period)
        return e

    def comp(self, a, ch):
        e = self.n(unreal.MaterialExpressionComponentMask, -600)
        for k in "rgba":
            e.set_editor_property(k, k == ch)
        mel.connect_material_expressions(a, "", e, "")
        return e


def shape_masks(g, uv, hard, shape):
    """Returns the blended 0..1 sprite mask for the Shape and Hardness inputs."""
    half = g.c(0.5)
    ctr = g.n(unreal.MaterialExpressionConstant2Vector)
    ctr.set_editor_property("r", 0.5)
    ctr.set_editor_property("g", 0.5)
    p = g.mul(g.sub(uv, ctr), g.c(2.0))            # -1..1
    px, py = g.comp(p, "r"), g.comp(p, "g")
    r = g.mul(g.bin(unreal.MaterialExpressionDistance, uv, ctr), g.c(2.0))
    one_r = g.sat(g.inv(r))
    dot = g.pw(one_r, hard)
    line = g.mul(g.sat(g.mul(g.inv(g.abs(px)), g.c(5.0))), g.pw(g.sat(g.inv(g.abs(py))), hard))
    ang = g.bin(unreal.MaterialExpressionArctangent2, py, px, "Y", "X")
    spikes = g.pw(g.abs(g.cos(ang, math.pi)), g.c(10.0))
    star = g.sat(g.add(g.mul(g.pw(one_r, g.c(1.6)), g.c(0.9)), g.mul(spikes, g.pw(one_r, g.c(1.3)))))
    ring = g.pw(g.sat(g.inv(g.mul(g.abs(g.sub(r, g.c(0.8))), g.c(5.0)))), hard)
    out = None
    for i, m in enumerate((dot, line, star, ring)):
        w = g.sat(g.inv(g.abs(g.sub(shape, g.c(float(i))))))
        t = g.mul(m, w)
        out = t if out is None else g.add(out, t)
    return out


def sprite(name, additive):
    mat = new_mat(name, unreal.MaterialShadingModel.MSM_UNLIT,
                  unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
    g = G(mat)
    rgb = g.n(unreal.MaterialExpressionAppendVector)
    r, gg, b = g.cd(0, 1.0), g.cd(1, 1.0), g.cd(2, 1.0)
    rg = g.bin(unreal.MaterialExpressionAppendVector, r, gg, "A", "B")
    rgb = g.bin(unreal.MaterialExpressionAppendVector, rg, b, "A", "B")
    alpha, hard, shape = g.cd(3, 1.0), g.cd(4, 1.5), g.cd(5, 0.0)
    uv = g.n(unreal.MaterialExpressionTextureCoordinate)
    mask = shape_masks(g, uv, hard, shape)
    if additive:
        mel.connect_material_property(g.mul(rgb, g.mul(mask, alpha)), "", P.MP_EMISSIVE_COLOR)
    else:
        mel.connect_material_property(rgb, "", P.MP_EMISSIVE_COLOR)
        mel.connect_material_property(g.mul(mask, alpha), "", P.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[fxassets] {name}")


def lit():
    mat = new_mat("M_FX_Lit", unreal.MaterialShadingModel.MSM_DEFAULT_LIT, unreal.BlendMode.BLEND_OPAQUE)
    g = G(mat)
    col, emi = g.vp("Color", (0.5, 0.5, 0.5, 1)), g.vp("Emissive", (0, 0, 0, 1))
    rough, metal = g.sp("Roughness", 0.6), g.sp("Metallic", 0.0)
    r, gg, b = g.cd(0, 1.0), g.cd(1, 1.0), g.cd(2, 1.0)
    rg = g.bin(unreal.MaterialExpressionAppendVector, r, gg, "A", "B")
    tint = g.bin(unreal.MaterialExpressionAppendVector, rg, b, "A", "B")
    base = g.mul(col, tint)
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", P.MP_METALLIC)
    mel.connect_material_property(emi, "", P.MP_EMISSIVE_COLOR)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = g.n(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for src, names in ((base, ("BaseColor", "Base Color")), (rough, ("Roughness",)), (metal, ("Metallic",)),
                           (emi, ("EmissiveColor", "Emissive Color"))):
            if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
                unreal.log_warning(f"[fxassets] lit: no pin {names} on the shading models node")
        if not mel.connect_material_property(sm, "", front):
            unreal.log_warning("[fxassets] lit: could not connect the front material")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log("[fxassets] M_FX_Lit")


def decal():
    mat = new_mat("M_FX_Decal", unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=False)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:
        mat.set_editor_property("decal_blend_mode", unreal.DecalBlendMode.DBM_TRANSLUCENT)
    except Exception as e:   # noqa
        unreal.log_warning(f"[fxassets] decal blend mode: {e}")
    g = G(mat)
    col, opacity = g.vp("Color", (0.02, 0.02, 0.02, 1)), g.sp("Opacity", 1.0)
    soft, power, halo = g.sp("Soft", 3.0), g.sp("Pow", 0.8), g.sp("Halo", 0.35)
    wobble, seed = g.sp("Wobble", 0.1), g.sp("Seed", 0.0)
    uv = g.n(unreal.MaterialExpressionTextureCoordinate)
    ctr = g.n(unreal.MaterialExpressionConstant2Vector)
    ctr.set_editor_property("r", 0.5)
    ctr.set_editor_property("g", 0.5)
    pp = g.mul(g.sub(uv, ctr), g.c(2.0))
    px, py = g.comp(pp, "r"), g.comp(pp, "g")
    r0 = g.mul(g.bin(unreal.MaterialExpressionDistance, uv, ctr), g.c(2.0))
    ang = g.bin(unreal.MaterialExpressionArctangent2, py, px, "Y", "X")
    w1 = g.sin(g.add(g.mul(ang, g.c(5.0 / (2 * math.pi))), seed), 1.0)
    w2 = g.sin(g.add(g.mul(ang, g.c(9.0 / (2 * math.pi))), g.mul(seed, g.c(2.3))), 1.0)
    wob = g.mul(g.add(g.mul(w1, g.c(1.0)), g.mul(w2, g.c(0.6))), wobble)
    r = g.mul(r0, g.add(g.c(1.0), wob))
    core = g.pw(g.sat(g.mul(g.inv(r), soft)), power)
    ring = g.mul(g.pw(g.sat(g.inv(r)), g.c(1.5)), halo)
    a = g.mul(g.sat(g.mx(core, ring)), opacity)
    mel.connect_material_property(col, "", P.MP_EMISSIVE_COLOR)
    mel.connect_material_property(a, "", P.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log("[fxassets] M_FX_Decal")


sprite("M_FX_Add", True)
sprite("M_FX_Alpha", False)
lit()
decal()
unreal.log("[fxassets] done")
unreal.SystemLibrary.quit_editor()
