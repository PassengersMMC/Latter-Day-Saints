"""Period arms for Epic's mannequin as the first-person arms: Content/Characters/Mannequins/Materials/VmArms.
  M_VmArm  linen shirt sleeves to the wrist and bare, subsurface-lit skin hands, in one material (see arm()).
SetupManny assigns it to every Manny section.
Full editor (shader compile), e.g.  UnrealEditor.exe <uproject> "-ExecCmds=py <abs>/build_vm_arm_materials.py" -nosplash -unattended
"""
import math
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
FOLDER = "/Game/Characters/Mannequins/Materials/VmArms"
if not assets.does_directory_exist(FOLDER):
    assets.make_directory(FOLDER)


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

    def bin(self, cls, a, b, an="A", bn="B"):
        e = self.n(cls, -600)
        mel.connect_material_expressions(a, "", e, an)
        mel.connect_material_expressions(b, "", e, bn)
        return e

    def un(self, cls, a, pin=""):
        e = self.n(cls, -600)
        mel.connect_material_expressions(a, "", e, pin)
        return e

    def mul(self, a, b): return self.bin(unreal.MaterialExpressionMultiply, a, b)
    def add(self, a, b): return self.bin(unreal.MaterialExpressionAdd, a, b)
    def sub(self, a, b): return self.bin(unreal.MaterialExpressionSubtract, a, b)
    def lerp(self, a, b, t):
        e = self.n(unreal.MaterialExpressionLinearInterpolate, -600)
        mel.connect_material_expressions(a, "", e, "A")
        mel.connect_material_expressions(b, "", e, "B")
        mel.connect_material_expressions(t, "", e, "Alpha")
        return e
    def sat(self, a): return self.un(unreal.MaterialExpressionSaturate, a)
    def abs_(self, a): return self.un(unreal.MaterialExpressionAbs, a)
    def inv(self, a): return self.un(unreal.MaterialExpressionOneMinus, a)
    def pw(self, a, b): return self.bin(unreal.MaterialExpressionPower, a, b, "Base", "Exponent")
    def sin(self, a, period=2 * math.pi):
        e = self.un(unreal.MaterialExpressionSine, a)
        e.set_editor_property("period", period)
        return e
    def comp(self, a, ch):
        e = self.n(unreal.MaterialExpressionComponentMask, -600)
        for k in "rgba":
            e.set_editor_property(k, k == ch)
        mel.connect_material_expressions(a, "", e, "")
        return e


def new_mat(name, shading):
    path = f"{FOLDER}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", shading)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    return mat


def fresnel(g, power=3.0, base=0.04):
    f = g.n(unreal.MaterialExpressionFresnel)
    f.set_editor_property("exponent", power)
    f.set_editor_property("base_reflect_fraction", base)
    return f


def vec3(g, x, y, z):
    e = g.n(unreal.MaterialExpressionConstant3Vector)
    e.set_editor_property("constant", unreal.LinearColor(x, y, z, 1.0))
    return e


def arm(name="M_VmArm", wpo=True, shading=None):
    """One material for every Manny section. Skin or cloth is decided per pixel from the vertex's REFERENCE-pose position
    (Pre-Skinned Local Position): past the wrist plane of either hand it is skin, everything else (forearms, upper arms, the
    torso that shows when looking down) is shirt. The cloth is also puffed out a little along the normal, with a flared cuff."""
    mat = new_mat(name, shading or unreal.MaterialShadingModel.MSM_SUBSURFACE)
    g = G(mat)
    skin_col = g.vp("SkinColor", (0.62, 0.36, 0.26, 1))
    deep = g.vp("SubsurfaceColor", (0.55, 0.08, 0.04, 1))
    cloth_col = g.vp("ClothColor", (0.55, 0.47, 0.34, 1))
    dirt = g.vp("DirtColor", (0.09, 0.07, 0.05, 1))
    wrist_off = g.sp("WristOffset", -1.2)    # cm along the forearm from the hand bone: skin begins past it
    puff = g.sp("Puff", 0.7)                 # cm the sleeve stands off the arm
    # --- the mask, from the reference pose
    pre = g.n(unreal.MaterialExpressionPreSkinnedPosition)
    px, py, pz = g.comp(pre, "r"), g.comp(pre, "g"), g.comp(pre, "b")
    ax = g.un(unreal.MaterialExpressionAbs, px)                       # mirrored arms: one formula
    p = g.bin(unreal.MaterialExpressionAppendVector, g.bin(unreal.MaterialExpressionAppendVector, ax, py, "A", "B"), pz, "A", "B")
    hand_ref = vec3(g, 47.8, 15.7, 104.5)
    axis = vec3(g, 0.47, 0.65, -0.60)
    rel = g.sub(p, hand_ref)
    d = g.bin(unreal.MaterialExpressionDotProduct, rel, axis)                       # + toward the fingers
    dist = g.un(unreal.MaterialExpressionLength, rel)
    past = g.sat(g.mul(g.sub(d, wrist_off), g.c(2.5)))                # ~0.4 cm soft edge
    near = g.sat(g.sub(g.c(1.0), g.mul(g.sub(dist, g.c(24.0)), g.c(0.5))))   # only within 24 cm of the wrist
    skin_mask = g.mul(past, near)
    # keep only the arms: drop the torso, neck, head and legs by where the vertex sits in the reference pose (no stretched neck, no chest when looking down)
    keep = g.mul(g.sat(g.mul(g.sub(ax, g.c(13.0)), g.c(5.0))), g.sat(g.mul(g.sub(pz, g.c(85.0)), g.c(5.0))))
    mel.connect_material_property(keep, "", P.MP_OPACITY_MASK)
    # --- the cloth bulges along its normal; ramps in over 3 cm so the cuff flares and the sleeve billows above the elbow
    ramp = g.sat(g.mul(g.sub(g.sub(wrist_off, d), g.c(-0.6)), g.c(0.45)))
    nrm = g.n(unreal.MaterialExpressionVertexNormalWS)
    if wpo:
        mel.connect_material_property(g.mul(nrm, g.mul(g.mul(puff, ramp), g.sub(g.c(1.0), skin_mask))), "", P.MP_WORLD_POSITION_OFFSET)
    # --- surfaces
    uv = g.n(unreal.MaterialExpressionTextureCoordinate)
    u, v = g.comp(uv, "r"), g.comp(uv, "g")
    grain = g.mul(g.sin(g.add(g.mul(u, g.c(260.0)), g.mul(g.sin(g.mul(v, g.c(130.0))), g.c(2.0)))), g.sin(g.add(g.mul(v, g.c(310.0)), g.mul(g.sin(g.mul(u, g.c(170.0))), g.c(2.0)))))
    mottle = g.mul(g.sin(g.mul(u, g.c(37.0))), g.sin(g.mul(v, g.c(29.0))))
    tone = g.add(g.c(1.0), g.add(g.mul(grain, g.c(0.05)), g.mul(mottle, g.c(0.08))))
    f = fresnel(g, 2.5, 0.0)
    skin_base = g.lerp(g.mul(skin_col, tone), g.mul(skin_col, vec3(g, 1.7, 0.8, 0.7)), g.mul(f, g.c(0.6)))
    # linen: plain weave and slubs; the cuff and shoulder pick up dirt and sweat
    weave = g.mul(g.sin(g.mul(u, g.c(900.0))), g.sin(g.mul(v, g.c(900.0))))
    slub = g.mul(g.sin(g.mul(u, g.c(53.0))), g.sin(g.mul(v, g.c(61.0))))
    shade = g.add(g.c(1.0), g.add(g.mul(weave, g.c(0.07)), g.mul(slub, g.c(0.10))))
    cuff = g.sat(g.sub(g.c(1.0), g.mul(g.abs_(g.sub(g.sub(d, wrist_off), g.c(-3.0))), g.c(0.5))))
    cloth_base = g.lerp(g.mul(cloth_col, shade), dirt, g.sat(g.add(g.mul(g.add(slub, g.c(0.2)), g.c(0.25)), g.mul(cuff, g.c(0.35)))))
    base = g.lerp(cloth_base, skin_base, skin_mask)
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    mel.connect_material_property(g.lerp(g.c(0.92), g.add(g.sp("SkinRoughness", 0.5), g.mul(grain, g.c(0.05))), skin_mask), "", P.MP_ROUGHNESS)
    mel.connect_material_property(deep, "", P.MP_SUBSURFACE_COLOR)
    mel.connect_material_property(g.mul(skin_mask, g.sp("Subsurface", 0.5)), "", P.MP_OPACITY)
    mel.connect_material_property(g.lerp(g.c(0.15), g.c(0.4), skin_mask), "", P.MP_SPECULAR)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[vmarms] {name}")
    return mat


arm("M_VmArm", True)
arm("M_VmArmFlat", False)
arm("M_VmArmLit", False, unreal.MaterialShadingModel.MSM_DEFAULT_LIT)

state = {"n": 0, "h": None}


def _quit(_dt):
    state["n"] += 1
    if state["n"] > 30:
        unreal.unregister_slate_post_tick_callback(state["h"])
        unreal.SystemLibrary.quit_editor()


state["h"] = unreal.register_slate_post_tick_callback(_quit)
