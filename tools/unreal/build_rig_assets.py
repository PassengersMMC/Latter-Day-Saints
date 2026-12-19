"""Build /Game/Enemies/Rig/M_RigGlow and M_RigRing (additive unlit materials used by ALDSRigBoss). Full editor, not a commandlet.

M_RigGlow: params Color, Intensity, FresnelAmount (0 = flat, 1 = rim only).
M_RigRing: for the engine plane. Params Color, Intensity, RingRadius (uv, 0.5 = edge), Width (uv), Fill (0..1 disc fill).
"""
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/Enemies/Rig"
if not assets.does_directory_exist(FOLDER):
    assets.make_directory(FOLDER)


def new_mat(name):
    path = f"{FOLDER}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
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

    def op(self, cls, a, b, an="A", bn="B"):
        e = self.n(cls, -500)
        mel.connect_material_expressions(a, "", e, an)
        mel.connect_material_expressions(b, "", e, bn)
        return e

    def un(self, cls, a, x=-500):
        e = self.n(cls, x)
        mel.connect_material_expressions(a, "", e, "")
        return e


M = unreal.MaterialExpressionMultiply
# ---- glow
mat = new_mat("M_RigGlow")
g = G(mat)
col, inten, fa = g.vp("Color", (1, 0.2, 0.08, 1)), g.sp("Intensity", 4.0), g.sp("FresnelAmount", 0.0)
fres = g.n(unreal.MaterialExpressionFresnel)
fres.set_editor_property("exponent", 2.5)
lerp = g.n(unreal.MaterialExpressionLinearInterpolate, -300)
mel.connect_material_expressions(g.c(1.0), "", lerp, "A")
mel.connect_material_expressions(fres, "", lerp, "B")
mel.connect_material_expressions(fa, "", lerp, "Alpha")
e = g.op(M, g.op(M, col, inten), lerp)
mel.connect_material_property(e, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
assets.save_loaded_asset(mat)

# ---- ring / disc on a plane (uv 0..1)
mat = new_mat("M_RigRing")
g = G(mat)
col, inten = g.vp("Color", (0.5, 0.83, 1, 1)), g.sp("Intensity", 5.0)
rr, wd, fill = g.sp("RingRadius", 0.46), g.sp("Width", 0.03), g.sp("Fill", 0.0)
uv = g.n(unreal.MaterialExpressionTextureCoordinate)
ctr = g.n(unreal.MaterialExpressionConstant2Vector)
ctr.set_editor_property("r", 0.5)
ctr.set_editor_property("g", 0.5)
d = g.op(unreal.MaterialExpressionDistance, uv, ctr)
ring = g.un(unreal.MaterialExpressionSaturate,
            g.un(unreal.MaterialExpressionOneMinus,
                 g.op(unreal.MaterialExpressionDivide,
                      g.un(unreal.MaterialExpressionAbs, g.op(unreal.MaterialExpressionSubtract, d, rr)), wd)))
ring = g.op(unreal.MaterialExpressionPower, ring, g.c(1.6), "Base", "Exponent")
disc = g.un(unreal.MaterialExpressionSaturate,
            g.un(unreal.MaterialExpressionOneMinus,
                 g.op(unreal.MaterialExpressionDivide, g.op(unreal.MaterialExpressionSubtract, d, rr), wd)))
mask = g.op(unreal.MaterialExpressionMax, ring, g.op(M, disc, fill))
e = g.op(M, g.op(M, col, inten), mask)
mel.connect_material_property(e, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
assets.save_loaded_asset(mat)
unreal.log("[rigassets] done")
unreal.SystemLibrary.quit_editor()
