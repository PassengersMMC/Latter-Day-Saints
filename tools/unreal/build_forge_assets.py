"""Build the materials the forge, relics and drops use (headless, safe to re-run):
  /Game/World/Forge/M_Forge     Tint, Accent, AccentAmount, Metallic, Roughness, GlowColour, Glow (skeletal + static)
  /Game/World/Forge/M_ForgeStone world-aligned (triplanar) brick: Tint, Tile (metres per texture repeat), Roughness (static meshes only)
  /Game/World/Drops/M_DropGlow  additive unlit glow: Tint, Intensity, Opacity
Existing assets are rebuilt in place (loaded levels and the C++ default objects keep their references).
"""
import os
import unreal

assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def X(m, cls, x, y):
    return mel.create_material_expression(m, cls, x, y)


def vec(m, name, val, x, y):
    e = X(m, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(r=val[0], g=val[1], b=val[2], a=1.0))
    return e


def sca(m, name, val, x, y):
    e = X(m, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", val)
    return e


def fresh(name, folder):
    if assets.does_asset_exist(f"{folder}/{name}"):
        m = unreal.load_asset(f"{folder}/{name}")
        mel.delete_all_material_expressions(m)
        return m
    return tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def forge():
    m = fresh("M_Forge", "/Game/World/Forge")
    tint = vec(m, "Tint", (0.5, 0.5, 0.5), -900, -200)
    acc = vec(m, "Accent", (0, 0, 0), -900, -50)
    amt = sca(m, "AccentAmount", 0.0, -900, 100)
    fres = X(m, unreal.MaterialExpressionFresnel, -900, 200)
    fres.set_editor_property("exponent", 2.5)
    k = X(m, unreal.MaterialExpressionMultiply, -650, 150)
    mel.connect_material_expressions(fres, "", k, "A")
    mel.connect_material_expressions(amt, "", k, "B")
    sat = X(m, unreal.MaterialExpressionSaturate, -500, 150)
    mel.connect_material_expressions(k, "", sat, "")
    lerp = X(m, unreal.MaterialExpressionLinearInterpolate, -300, -100)
    mel.connect_material_expressions(tint, "", lerp, "A")
    mel.connect_material_expressions(acc, "", lerp, "B")
    mel.connect_material_expressions(sat, "", lerp, "Alpha")
    met = sca(m, "Metallic", 1.0, -500, 300)
    ro = sca(m, "Roughness", 0.3, -500, 420)
    gc = vec(m, "GlowColour", (0, 0, 0), -700, 520)
    g = sca(m, "Glow", 0.0, -700, 680)
    gm = X(m, unreal.MaterialExpressionMultiply, -450, 560)
    mel.connect_material_expressions(gc, "", gm, "A")
    mel.connect_material_expressions(g, "", gm, "B")
    mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(met, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(ro, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(gm, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m.set_editor_property("used_with_skeletal_mesh", True)
    assets.save_loaded_asset(m)


def stone():
    """Brick/stone from a texture projected along the world axes (the hearth is made of scaled cubes whose own UVs would stretch)."""
    m = fresh("M_ForgeStone", "/Game/World/Forge")
    TEXP = "/Game/Imported/BrowserGame/Textures/Materials/brick_old"
    tint = vec(m, "Tint", (1, 1, 1), -1500, -300)
    tile = sca(m, "Tile", 0.9, -1500, -150)
    rough = sca(m, "Roughness", 0.9, -1500, 0)

    def mul(a, b, x, y, ap="", bp=""):
        n = X(m, unreal.MaterialExpressionMultiply, x, y)
        mel.connect_material_expressions(a, ap, n, "A")
        mel.connect_material_expressions(b, bp, n, "B")
        return n

    def mask(src, chans, x, y):
        n = X(m, unreal.MaterialExpressionComponentMask, x, y)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    wp = X(m, unreal.MaterialExpressionWorldPosition, -2200, 0)
    inv = X(m, unreal.MaterialExpressionDivide, -1900, 0)
    mel.connect_material_expressions(wp, "", inv, "A")
    mel.connect_material_expressions(tile, "", inv, "B")
    # (wp / Tile) / 100 : metres per repeat
    scaled = X(m, unreal.MaterialExpressionMultiply, -1700, 0)
    mel.connect_material_expressions(inv, "", scaled, "A")
    k = X(m, unreal.MaterialExpressionConstant, -1900, 100); k.set_editor_property("r", 0.01)
    mel.connect_material_expressions(k, "", scaled, "B")
    planes = {"xy": mask(scaled, "rg", -1500, 0), "xz": mask(scaled, "rb", -1500, 80), "yz": mask(scaled, "gb", -1500, 160)}

    tex = unreal.load_asset(f"{TEXP}/albedo")
    samples = {}
    for i, (k2, uv) in enumerate(planes.items()):
        t = X(m, unreal.MaterialExpressionTextureSample, -1250, 200 + i * 150)
        t.set_editor_property("texture", tex)
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        t.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(uv, "", t, "UVs")
        samples[k2] = t

    vn = X(m, unreal.MaterialExpressionVertexNormalWS, -1500, 500)
    ab = X(m, unreal.MaterialExpressionAbs, -1300, 500)
    mel.connect_material_expressions(vn, "", ab, "")
    pw = X(m, unreal.MaterialExpressionPower, -1100, 500)
    mel.connect_material_expressions(ab, "", pw, "Base")
    e4 = X(m, unreal.MaterialExpressionConstant, -1300, 580); e4.set_editor_property("r", 4.0)
    mel.connect_material_expressions(e4, "", pw, "Exp")
    wx, wy, wz = mask(pw, "r", -900, 450), mask(pw, "g", -900, 530), mask(pw, "b", -900, 610)
    s1 = X(m, unreal.MaterialExpressionAdd, -750, 480); mel.connect_material_expressions(wx, "", s1, "A"); mel.connect_material_expressions(wy, "", s1, "B")
    s2 = X(m, unreal.MaterialExpressionAdd, -650, 520); mel.connect_material_expressions(s1, "", s2, "A"); mel.connect_material_expressions(wz, "", s2, "B")

    def weighted(sample, w, x, y):
        d = X(m, unreal.MaterialExpressionDivide, x - 150, y)
        mel.connect_material_expressions(w, "", d, "A")
        mel.connect_material_expressions(s2, "", d, "B")
        return mul(sample, d, x, y)

    a = weighted(samples["xy"], wz, -450, 200)
    b = weighted(samples["xz"], wy, -450, 350)
    c = weighted(samples["yz"], wx, -450, 500)
    ab2 = X(m, unreal.MaterialExpressionAdd, -250, 250); mel.connect_material_expressions(a, "", ab2, "A"); mel.connect_material_expressions(b, "", ab2, "B")
    abc = X(m, unreal.MaterialExpressionAdd, -150, 300); mel.connect_material_expressions(ab2, "", abc, "A"); mel.connect_material_expressions(c, "", abc, "B")
    col = mul(abc, tint, -50, 300)
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    assets.save_loaded_asset(m)


def glow():
    """Additive unlit glow with a soft rim: the emissive is scaled by (1 - fresnel)^Softness, so a sphere is a ball of light that fades to
    nothing at its silhouette (a hard-edged white disc read as a cheap sprite), a cylinder a soft shaft, a flattened sphere a pool of light."""
    m = fresh("M_DropGlow", "/Game/World/Drops")
    tint = vec(m, "Tint", (1, 0.8, 0.4), -900, 0)
    inten = sca(m, "Intensity", 1.0, -900, 150)
    op = sca(m, "Opacity", 0.2, -900, 300)
    soft = sca(m, "Softness", 1.6, -900, 450)
    mul = X(m, unreal.MaterialExpressionMultiply, -600, 50)
    mel.connect_material_expressions(tint, "", mul, "A")
    mel.connect_material_expressions(inten, "", mul, "B")
    # additive blending ignores opacity, so the opacity scales the emissive itself
    mul2 = X(m, unreal.MaterialExpressionMultiply, -450, 120)
    mel.connect_material_expressions(mul, "", mul2, "A")
    mel.connect_material_expressions(op, "", mul2, "B")
    fres = X(m, unreal.MaterialExpressionFresnel, -900, 600)
    fres.set_editor_property("exponent", 1.5)
    facing = X(m, unreal.MaterialExpressionOneMinus, -700, 600)
    mel.connect_material_expressions(fres, "", facing, "")
    fall = X(m, unreal.MaterialExpressionPower, -520, 560)
    mel.connect_material_expressions(facing, "", fall, "Base")
    mel.connect_material_expressions(soft, "", fall, "Exp")
    mul3 = X(m, unreal.MaterialExpressionMultiply, -300, 150)
    mel.connect_material_expressions(mul2, "", mul3, "A")
    mel.connect_material_expressions(fall, "", mul3, "B")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    mel.connect_material_property(mul3, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    assets.save_loaded_asset(m)


# LDS_FORGE_ONLY=forge,stone,glow (comma list; default all). Rebuilding more than one existing material per editor session has crashed
# the editor (DeleteAllMaterialExpressions asserts !IsRooted), so run the existing ones in separate sessions.
_ONLY = os.environ.get("LDS_FORGE_ONLY", "forge,stone,glow").split(",")
if "forge" in _ONLY:
    forge()
if "stone" in _ONLY:
    stone()
if "glow" in _ONLY:
    glow()
unreal.log("[forge_assets] done")
