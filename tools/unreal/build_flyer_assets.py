"""Build /Game/Enemies/Flyers/M_FlyerLit, M_FlyerGlow, M_FlyerWing (used by ALDSWisp, ALDSBee, ALDSWispBolt). Full editor.

M_FlyerLit:  opaque lit. Params Color, Emissive, Roughness.
M_FlyerGlow: additive unlit. Params Color, Intensity, FresnelAmount (0 flat, 1 rim only).
M_FlyerWing: translucent unlit film. Params Color, Opacity.
"""
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/Enemies/Flyers"
if not assets.does_directory_exist(FOLDER):
    assets.make_directory(FOLDER)


def new_mat(name, shading, blend):
    path = f"{FOLDER}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", shading)
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("two_sided", True)
    return mat


class G:
    def __init__(self, mat):
        self.mat = mat
        self.y = 0

    def n(self, cls, x=-800):
        self.y += 150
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

    def mul(self, a, b):
        e = self.n(unreal.MaterialExpressionMultiply, -500)
        mel.connect_material_expressions(a, "", e, "A")
        mel.connect_material_expressions(b, "", e, "B")
        return e


P = unreal.MaterialProperty
M = unreal

# ---- lit
mat = new_mat("M_FlyerLit", unreal.MaterialShadingModel.MSM_DEFAULT_LIT, unreal.BlendMode.BLEND_OPAQUE)
g = G(mat)
col, emi, rough = g.vp("Color", (0.5, 0.5, 0.5, 1)), g.vp("Emissive", (0, 0, 0, 1)), g.sp("Roughness", 0.6)
zero = g.c(0.0)
mel.connect_material_property(col, "", P.MP_BASE_COLOR)
mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
mel.connect_material_property(zero, "", P.MP_METALLIC)
mel.connect_material_property(emi, "", P.MP_EMISSIVE_COLOR)
front = getattr(P, "MP_FRONT_MATERIAL", None)
if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
    sm = g.n(unreal.MaterialExpressionSubstrateShadingModels, -300)
    for src, names in ((col, ("BaseColor", "Base Color")), (rough, ("Roughness",)), (zero, ("Metallic",)),
                       (emi, ("EmissiveColor", "Emissive Color"))):
        if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
            unreal.log_warning(f"[flyers] lit: no pin {names} on the shading models node")
    if not mel.connect_material_property(sm, "", front):
        unreal.log_warning("[flyers] lit: could not connect the front material")
mel.recompile_material(mat)
assets.save_loaded_asset(mat)

# ---- glow (additive, with an optional fresnel rim)
mat = new_mat("M_FlyerGlow", unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_ADDITIVE)
g = G(mat)
col, inten, fa = g.vp("Color", (0.3, 1, 0.78, 1)), g.sp("Intensity", 2.0), g.sp("FresnelAmount", 0.0)
fres = g.n(unreal.MaterialExpressionFresnel)
fres.set_editor_property("exponent", 2.5)
lerp = g.n(unreal.MaterialExpressionLinearInterpolate, -300)
mel.connect_material_expressions(g.c(1.0), "", lerp, "A")
mel.connect_material_expressions(fres, "", lerp, "B")
mel.connect_material_expressions(fa, "", lerp, "Alpha")
e = g.mul(g.mul(col, inten), lerp)
mel.connect_material_property(e, "", P.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
assets.save_loaded_asset(mat)

# ---- wing film
mat = new_mat("M_FlyerWing", unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_TRANSLUCENT)
g = G(mat)
col, op = g.vp("Color", (0.75, 0.85, 1, 1)), g.sp("Opacity", 0.35)
mel.connect_material_property(col, "", P.MP_EMISSIVE_COLOR)
mel.connect_material_property(op, "", P.MP_OPACITY)
mel.recompile_material(mat)
assets.save_loaded_asset(mat)
unreal.log("[flyers] materials done")
unreal.SystemLibrary.quit_editor()
