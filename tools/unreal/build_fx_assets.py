"""Build the weapon effect materials under /Game/FX (used by Weapons/LDSWeaponFX and LDSProjectile). Full editor (needs the GPU), not a commandlet:

  "$E/UnrealEditor.exe" "$W\\LatterDaySaints.uproject" "-ExecCmds=py <abs>\\tools\\unreal\\build_fx_assets.py" -nosplash -unattended -log=FxAssets.txt

M_FX_Add    unlit additive sprite for instanced particles. Per-instance custom data: 0-2 colour, 3 alpha, 4 hardness, 5 shape
            (0 soft dot, 1 line (long axis = U), 2 four-point star, 3 ring, 4.x lick of flame with seed x). Fire, sparks, flashes, tracers, beams.
M_FX_Alpha  the same, unlit translucent (smoke, dust, blood, debris).
M_FX_Lit    opaque lit. Params Color, Emissive, Roughness, Metallic; custom data 0-2 multiply Color (default 1). Rockets, bolts, casings.
M_FX_FB_Fireball / _Lick   unlit AlphaComposite (premultiplied) flipbook sprites: emission glows AND the dark soot occludes. Sheets T_FX_Fireball_8x8 / T_FX_Lick_8x8.
M_FX_FB_Smoke / _Dust      translucent flipbook smoke lit from the sun: the sheet's normal gradient against the sprite-space sun (custom data 7-9),
            sun colour / ambient from MPC_FX, night from MPC_Atmosphere, shaded where the sun is blocked (custom data 10), DepthFade soft edges.
            Per-instance custom data for all four: 0-2 tint/albedo, 3 alpha, 6 frame (0..63, two frames are blended).
            Sheets come from tools/fx/gen_flipbooks.py (tools/fx/out/*.png) and are imported to /Game/FX/Flipbooks.
M_FX_Decal  deferred decal. Params Color, Opacity, Soft, Pow, Halo, Wobble, Seed, Roughness, NormalStrength (DBuffer colour+normal+roughness). Bullet holes, scorch, blood.
"""
import math
import os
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
    # shape 4.x = a lick of flame: a lumpy, tongue-edged blob; the fraction is a per-sprite seed
    seed = g.un(unreal.MaterialExpressionFrac, shape)
    s40, s90, s13 = g.mul(seed, g.c(40.0)), g.mul(seed, g.c(91.0)), g.mul(seed, g.c(13.0))
    tau = 2.0 * math.pi
    l1 = g.sin(g.add(g.mul(ang, g.c(5.0)), s40), tau)
    l2 = g.sin(g.add(g.mul(ang, g.c(9.0)), s90), tau)
    l3 = g.sin(g.add(g.mul(ang, g.c(3.0)), s13), tau)
    edge = g.add(g.c(0.9), g.add(g.mul(l1, g.c(0.07)), g.add(g.mul(l2, g.c(0.04)), g.mul(l3, g.c(0.06)))))
    rr = g.sat(g.inv(g.bin(unreal.MaterialExpressionDivide, r, edge)))
    inner = g.add(g.c(0.68), g.mul(g.mul(g.sin(g.add(g.mul(px, g.c(3.1)), s40), tau), g.sin(g.add(g.mul(py, g.c(2.7)), s90), tau)), g.c(0.32)))
    lick = g.mul(g.pw(rr, g.mul(hard, g.c(1.1))), inner)
    wl = g.sat(g.mul(g.sub(shape, g.c(3.5)), g.c(4.0)))
    out = None
    for i, m in enumerate((dot, line, star, ring)):
        w = g.sat(g.inv(g.abs(g.sub(shape, g.c(float(i))))))
        t = g.mul(m, w)
        out = t if out is None else g.add(out, t)
    return g.add(out, g.mul(lick, wl))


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
        # a lick of flame is hotter in the middle: add a yellow-white core on top of the tint
        wl = g.sat(g.mul(g.sub(shape, g.c(3.5)), g.c(4.0)))
        hot = g.n(unreal.MaterialExpressionConstant3Vector)
        hot.set_editor_property("constant", unreal.LinearColor(1.0, 0.8, 0.4, 1.0))
        core = g.mul(hot, g.mul(g.pw(g.sat(mask), g.c(3.0)), g.mul(wl, g.mul(alpha, g.c(0.6)))))
        mel.connect_material_property(g.add(g.mul(rgb, g.mul(mask, alpha)), core), "", P.MP_EMISSIVE_COLOR)
    else:
        # fire drawn as a solid body (bright tint): lighter in the middle of each lump; dark smoke gets none of it
        wl = g.sat(g.mul(g.sub(shape, g.c(3.5)), g.c(4.0)))
        glow = g.sat(g.sub(r, g.c(0.5)))
        hot = g.n(unreal.MaterialExpressionConstant3Vector)
        hot.set_editor_property("constant", unreal.LinearColor(1.2, 1.0, 0.55, 1.0))
        core = g.mul(hot, g.mul(g.pw(g.sat(mask), g.c(2.0)), g.mul(wl, g.mul(glow, g.c(1.4)))))
        mel.connect_material_property(g.add(rgb, core), "", P.MP_EMISSIVE_COLOR)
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
    """Deferred DBuffer decal (colour + normal + roughness) with Substrate's legacy conversion: it darkens and dents the
    surface under it instead of drawing an unlit layer over it. Opacity is a procedural wobbly blot."""
    mat = new_mat("M_FX_Decal", unreal.MaterialShadingModel.MSM_DEFAULT_LIT, unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=False)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    # (5.9: the decal blend mode is derived from the connected pins; BaseColor + Normal + Roughness + Opacity = a DBuffer colour/normal/roughness decal)
    g = G(mat)
    col, opacity = g.vp("Color", (0.02, 0.02, 0.02, 1)), g.sp("Opacity", 1.0)
    soft, power, halo = g.sp("Soft", 3.0), g.sp("Pow", 0.8), g.sp("Halo", 0.35)
    wobble, seed = g.sp("Wobble", 0.1), g.sp("Seed", 0.0)
    rough, nstr = g.sp("Roughness", 0.9), g.sp("NormalStrength", 0.0)
    uv = g.n(unreal.MaterialExpressionTextureCoordinate)
    ctr = g.n(unreal.MaterialExpressionConstant2Vector)
    ctr.set_editor_property("r", 0.5)
    ctr.set_editor_property("g", 0.5)
    pp = g.mul(g.sub(uv, ctr), g.c(2.0))
    px, py = g.comp(pp, "r"), g.comp(pp, "g")
    r0 = g.mul(g.bin(unreal.MaterialExpressionDistance, uv, ctr), g.c(2.0))
    ang = g.bin(unreal.MaterialExpressionArctangent2, py, px, "Y", "X")
    tau = 2.0 * math.pi
    w1 = g.sin(g.add(g.mul(ang, g.c(5.0)), seed), tau)
    w2 = g.sin(g.add(g.mul(ang, g.c(9.0)), g.mul(seed, g.c(2.3))), tau)
    w3 = g.sin(g.add(g.mul(ang, g.c(13.0)), g.mul(seed, g.c(4.1))), tau)
    wob = g.mul(g.add(w1, g.add(g.mul(w2, g.c(0.6)), g.mul(w3, g.c(0.35)))), wobble)
    r = g.mul(r0, g.add(g.c(1.0), wob))
    core = g.pw(g.sat(g.mul(g.inv(r), soft)), power)
    ringm = g.mul(g.pw(g.sat(g.inv(r)), g.c(1.5)), halo)
    a = g.mul(g.sat(g.mx(core, ringm)), opacity)
    # the dent: the surface tilts away from the middle inside the blot
    dent = g.mul(g.mul(core, g.sat(g.inv(r))), nstr)
    nxy = g.bin(unreal.MaterialExpressionAppendVector, g.mul(px, dent), g.mul(g.mul(py, dent), g.c(-1.0)), "A", "B")
    nrm = g.bin(unreal.MaterialExpressionAppendVector, nxy, g.c(1.0), "A", "B")
    mel.connect_material_property(col, "", P.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    mel.connect_material_property(g.un(unreal.MaterialExpressionNormalize, nrm), "", P.MP_NORMAL)
    mel.connect_material_property(a, "", P.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log("[fxassets] M_FX_Decal")


# ---------------------------------------------------------------------------------------------------------- flipbooks
FLIP_FOLDER = FOLDER + "/Flipbooks"
FLIP_SRC = os.path.join(unreal.Paths.project_dir(), "tools", "fx", "out")
# how the plane mesh's UV maps onto the sprite's local axes. The code assumes texture right = local +Y and texture up = local +X;
# (swap, flip_u, flip_v) turns the plane's own UV into that. Set from the plane UV dump logged below.
PLANE_ORIENT = (True, False, True)


def import_flipbook(name, srgb):
    src = os.path.join(FLIP_SRC, name + ".png")
    path = f"{FLIP_FOLDER}/{name}"
    if os.path.exists(src):
        if not assets.does_directory_exist(FLIP_FOLDER):
            assets.make_directory(FLIP_FOLDER)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", src)
        task.set_editor_property("destination_path", FLIP_FOLDER)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("replace_existing_settings", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
    else:
        unreal.log_warning(f"[fxassets] {src} missing: run python tools/fx/gen_flipbooks.py")
    tex = assets.load_asset(path)
    if tex is None:
        return None
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_DEFAULT)
    assets.save_loaded_asset(tex)
    unreal.log(f"[fxassets] texture {path}")
    return tex


def build_mpc():
    path = FOLDER + "/MPC_FX"
    mpc = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset("MPC_FX", FOLDER, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    vc = []
    for n, v in (("SunColor", (1.0, 0.93, 0.82, 1)), ("AmbColor", (0.23, 0.27, 0.33, 1))):
        p = unreal.CollectionVectorParameter()
        p.set_editor_property("parameter_name", n)
        p.set_editor_property("default_value", unreal.LinearColor(*v))
        vc.append(p)
    mpc.set_editor_property("vector_parameters", vc)
    assets.save_loaded_asset(mpc)
    return mpc


class FG(G):
    def mask(self, a, chans):
        e = self.n(unreal.MaterialExpressionComponentMask, -600)
        for k in "rgba":
            e.set_editor_property(k, k in chans)
        mel.connect_material_expressions(a, "", e, "")
        return e

    def floor(self, a):
        return self.un(unreal.MaterialExpressionFloor, a)

    def frac(self, a):
        return self.un(unreal.MaterialExpressionFrac, a)

    def mn(self, a, b):
        return self.bin(unreal.MaterialExpressionMin, a, b)

    def fmod(self, a, b):
        return self.bin(unreal.MaterialExpressionFmod, a, b)

    def app(self, a, b):
        return self.bin(unreal.MaterialExpressionAppendVector, a, b, "A", "B")

    def lerp(self, a, b, w, a_out="", b_out=""):
        e = self.n(unreal.MaterialExpressionLinearInterpolate, -600)
        mel.connect_material_expressions(a, a_out, e, "A")
        mel.connect_material_expressions(b, b_out, e, "B")
        mel.connect_material_expressions(w, "", e, "Alpha")
        return e

    def sqrt(self, a):
        return self.un(unreal.MaterialExpressionSquareRoot, a)

    def cp(self, mpc, name):
        e = self.n(unreal.MaterialExpressionCollectionParameter)
        e.set_editor_property("collection", mpc)
        e.set_editor_property("parameter_name", name)
        return e

    def tex(self, texture, uv, srgb):
        e = self.n(unreal.MaterialExpressionTextureSample, -400)
        e.set_editor_property("texture", texture)
        e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        mel.connect_material_expressions(uv, "", e, "Coordinates")
        return e

    def depth_fade(self, dist):
        e = self.n(unreal.MaterialExpressionDepthFade, -500)
        mel.connect_material_expressions(dist, "", e, "FadeDistance")
        return e


def flip_samples(g, texture, srgb):
    """Two samples of the sheet (the frame and the next one) and the blend weight, from per-instance custom data 6."""
    swap, fu, fv = PLANE_ORIENT
    uv = g.n(unreal.MaterialExpressionTextureCoordinate)
    u, v = g.mask(uv, "r"), g.mask(uv, "g")
    if swap:
        u, v = v, u
    if fu:
        u = g.inv(u)
    if fv:
        v = g.inv(v)
    uvo = g.app(u, v)
    frame = g.sat(g.mul(g.cd(6, 0.0), g.c(1.0 / 63.0)))   # 0..1 ...
    frame = g.mul(frame, g.c(63.0))                          # ... clamped back to 0..63
    f0 = g.floor(frame)
    w = g.sub(frame, f0)
    f1 = g.mn(g.add(f0, g.c(1.0)), g.c(63.0))

    def cell(f):
        col = g.fmod(f, g.c(8.0))
        row = g.floor(g.mul(g.sub(f, col), g.c(0.125)))
        return g.mul(g.add(uvo, g.app(col, row)), g.c(0.125))

    return g.tex(texture, cell(f0), srgb), g.tex(texture, cell(f1), srgb), w


def flip_fire(name, texture, fade_dist):
    mat = new_mat(name, unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    g = FG(mat)
    t0, t1, w = flip_samples(g, texture, True)
    rgb = g.lerp(t0, t1, w, "RGB", "RGB")
    a = g.lerp(t0, t1, w, "A", "A")
    r, gg, b = g.cd(0, 1.0), g.cd(1, 1.0), g.cd(2, 1.0)
    tint = g.app(g.app(r, gg), b)
    fade = g.mul(g.cd(3, 1.0), g.depth_fade(g.sp("FadeDistance", fade_dist)))
    mel.connect_material_property(g.mul(g.mul(rgb, tint), fade), "", P.MP_EMISSIVE_COLOR)
    mel.connect_material_property(g.sat(g.mul(a, fade)), "", P.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[fxassets] {name}")


def flip_smoke(name, texture, mpc, fade_dist):
    mat = new_mat(name, unreal.MaterialShadingModel.MSM_UNLIT, unreal.BlendMode.BLEND_TRANSLUCENT)
    g = FG(mat)
    t0, t1, w = flip_samples(g, texture, False)
    s = g.lerp(t0, t1, w, "RGB", "RGB")
    a = g.lerp(t0, t1, w, "A", "A")
    nx = g.sub(g.mul(g.mask(s, "r"), g.c(2.0)), g.c(1.0))
    ny = g.sub(g.mul(g.mask(s, "g"), g.c(2.0)), g.c(1.0))
    thick = g.mask(s, "b")
    nz = g.sqrt(g.sat(g.sub(g.sub(g.c(1.0), g.mul(nx, nx)), g.mul(ny, ny))))
    ndl = g.add(g.add(g.mul(nx, g.cd(7, 0.0)), g.mul(ny, g.cd(8, 0.0))), g.mul(nz, g.cd(9, 1.0)))
    wrap = g.sat(g.mul(g.add(ndl, g.c(0.35)), g.c(0.74)))
    sun = g.mul(g.mul(g.mask(g.cp(mpc, "SunColor"), "rgb"), g.mul(wrap, g.cd(10, 1.0))), g.sp("SunGain", 0.55))
    amb = g.mul(g.mask(g.cp(mpc, "AmbColor"), "rgb"), g.add(g.c(0.7), g.mul(g.add(g.mul(ny, g.c(0.5)), g.c(0.5)), g.c(0.3))))
    light = g.mul(g.add(sun, amb), g.sub(g.c(1.0), g.mul(thick, g.c(0.45))))
    atmos = assets.load_asset("/Game/Atmosphere/MPC_Atmosphere")
    night = g.cp(atmos, "Night") if atmos else g.c(0.0)
    dim = g.sub(g.c(1.0), g.mul(night, g.c(0.88)))
    r, gg, b = g.cd(0, 1.0), g.cd(1, 1.0), g.cd(2, 1.0)
    tint = g.app(g.app(r, gg), b)
    fade = g.mul(g.cd(3, 1.0), g.depth_fade(g.sp("FadeDistance", fade_dist)))
    mel.connect_material_property(g.mul(g.mul(tint, light), dim), "", P.MP_EMISSIVE_COLOR)
    mel.connect_material_property(g.sat(g.mul(a, fade)), "", P.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[fxassets] {name}")


def dump_plane_uv():
    """Logs the plane mesh's vertex positions with their UVs (for PLANE_ORIENT)."""
    try:
        pl = assets.load_asset("/Engine/BasicShapes/Plane")
        desc = pl.get_static_mesh_description(0) if hasattr(pl, "get_static_mesh_description") else None
        if desc is None:
            desc = unreal.StaticMeshDescription()
            unreal.StaticMeshEditorSubsystem  # noqa
        n = desc.get_vertex_instance_count()
        for i in range(n):
            vi = unreal.VertexInstanceID(i)
            vid = desc.get_vertex_instance_vertex(vi)
            unreal.log(f"[fxassets] plane vertex {i}: pos {desc.get_vertex_position(vid)} uv {desc.get_vertex_instance_uv(vi, 0)}")
    except Exception as e:   # noqa
        unreal.log_warning(f"[fxassets] plane uv dump failed: {e}")


dump_plane_uv()
mpc_fx = build_mpc()
tex_fire = import_flipbook("T_FX_Fireball_8x8", True)
tex_lick = import_flipbook("T_FX_Lick_8x8", True)
tex_smoke = import_flipbook("T_FX_Smoke_8x8", False)
tex_dust = import_flipbook("T_FX_Dust_8x8", False)
if tex_fire:
    flip_fire("M_FX_FB_Fireball", tex_fire, 90.0)
if tex_lick:
    flip_fire("M_FX_FB_Lick", tex_lick, 40.0)
if tex_smoke:
    flip_smoke("M_FX_FB_Smoke", tex_smoke, mpc_fx, 90.0)
if tex_dust:
    flip_smoke("M_FX_FB_Dust", tex_dust, mpc_fx, 60.0)


if not os.environ.get("LDS_FX_FLIPBOOKS_ONLY"):
    sprite("M_FX_Add", True)
    sprite("M_FX_Alpha", False)
    lit()
    decal()
unreal.log("[fxassets] done")
unreal.SystemLibrary.quit_editor()
