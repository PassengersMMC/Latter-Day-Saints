"""Build the materials the forge, relics and drops use (headless, safe to re-run):
  /Game/World/Forge/M_Forge     Tint, Accent, AccentAmount, Metallic, Roughness, GlowColour, Glow (skeletal + static)
  /Game/World/Drops/M_DropGlow  additive unlit glow: Tint, Intensity, Opacity
"""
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
        assets.delete_asset(f"{folder}/{name}")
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


def glow():
    m = fresh("M_DropGlow", "/Game/World/Drops")
    tint = vec(m, "Tint", (1, 0.8, 0.4), -700, 0)
    inten = sca(m, "Intensity", 1.0, -700, 150)
    op = sca(m, "Opacity", 0.2, -700, 300)
    mul = X(m, unreal.MaterialExpressionMultiply, -400, 50)
    mel.connect_material_expressions(tint, "", mul, "A")
    mel.connect_material_expressions(inten, "", mul, "B")
    # additive blending ignores opacity, so the opacity scales the emissive itself
    mul2 = X(m, unreal.MaterialExpressionMultiply, -250, 120)
    mel.connect_material_expressions(mul, "", mul2, "A")
    mel.connect_material_expressions(op, "", mul2, "B")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    mel.connect_material_property(mul2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assets.save_loaded_asset(m)


forge()
glow()
unreal.log("[forge_assets] done")
