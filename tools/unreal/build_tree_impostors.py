"""Tree impostors, step 3 of 3: import the atlases, make one camera-facing card per species and the impostor material.

    python tools/art/impostor_atlas.py      # step 2 first
    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_tree_impostors.py" -nosplash -unattended -log=ImpBuild.txt

Full editor (it compiles a material). Makes, under /Game/World/Impostors:
  * T_Imp_<sp>_C (base colour + coverage) and T_Imp_<sp>_N (tree-space normal), from Saved/Impostors;
  * SM_Imp_<sp>: a quad in the tree mesh's own space (the capture frame: size_cm wide, from bottom_cm up), so an impostor instance takes
    exactly the real tree's transform;
  * M_TreeImpostor (+ MI_Imp_<sp>): in the vertex shader the quad turns about the instance's vertical axis to face the camera, and the
    atlas frame is picked from the camera's azimuth in the instance's own space (FRAMES views, COLS x ROWS); the normal is read in tree
    space and turned to world, so the sun lights it. It fades in with distance (a per-instance random threshold, as the real trees fade
    out) and casts no shadow.
build_hills_level.py places them (LDS_HILLS_IMPOSTORS=1) in place of the lumpy far crowns.
"""
import json
import os
import sys

import unreal

sys.path.append(os.path.dirname(__file__))
from lds_glb import import_glb, write_glb  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "Saved", "Impostors")
DEST = "/Game/World/Impostors"
SPECIES = ("oak", "hickory", "sycamore")
COLS, ROWS, FRAMES = 8, 1, 8
FADE = (9000.0, 13000.0)   # cm: impostors appear between these (the real trees go at 11000-13000)

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty


def log(m):
    unreal.log_warning(f"[impb] {m}")


def import_texture(png, name, srgb):
    target = f"{DEST}/{name}"
    t = unreal.AssetImportTask()
    t.filename = png
    t.destination_path = DEST
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = False
    tools.import_asset_tasks([t])
    tex = unreal.load_asset(target)
    tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    if not srgb:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    assets.save_loaded_asset(tex)
    return tex


def custom(mat, code, out_type, inputs, x, y, desc):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    c.set_editor_property("description", desc)
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    for n, src in inputs:
        mel.connect_material_expressions(src, "", c, n)
    return c


def material():
    name = "M_TreeImpostor"
    path = f"{DEST}/{name}"
    if assets.does_asset_exist(path):
        mat = unreal.load_asset(path)          # kept in place: the hills levels reference its instances
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    for prop in ("num_customized_u_vs", "num_customized_uvs"):
        try:
            mat.set_editor_property(prop, 1)
            break
        except Exception:  # noqa: BLE001
            pass

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    wp = node(unreal.MaterialExpressionWorldPosition, -1800, 0)
    cp = node(unreal.MaterialExpressionCameraPositionWS, -1800, 200)
    lp = node(unreal.MaterialExpressionLocalPosition, -1800, 300)
    # The instance's pivot, from the vertex itself (ObjectPositionWS is the component's origin for instanced meshes): WP - local offset in world
    lw = node(unreal.MaterialExpressionTransform, -1600, 300)
    lw.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    lw.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    mel.connect_material_expressions(lp, "", lw, "")
    op = custom(mat, "return WP - LW;", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("WP", wp), ("LW", lw)], -1400, 100, "pivot")
    # instance scale: horizontal and vertical (the trees are scaled non-uniformly: girth)
    def axis_len(v, y):
        k = node(unreal.MaterialExpressionConstant3Vector, -1800, y)
        k.set_editor_property("constant", unreal.LinearColor(*v, 1))
        t = node(unreal.MaterialExpressionTransform, -1600, y)
        t.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
        t.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        mel.connect_material_expressions(k, "", t, "")
        ln = node(unreal.MaterialExpressionLength, -1400, y)
        mel.connect_material_expressions(t, "", ln, "")
        return ln
    sx = axis_len((1, 0, 0), 400)
    sz = axis_len((0, 0, 1), 500)
    wpo = custom(mat, """
float2 f = (CP - OP).xy;
f = f / max(length(f), 1e-3);
float3 r = float3(f.y, -f.x, 0);
float3 np = OP + r * (LP.y * SX) + float3(0, 0, LP.z * SZ);
return np - WP;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("WP", wp), ("OP", op), ("CP", cp), ("LP", lp), ("SX", sx), ("SZ", sz)], -1000, 0, "billboard")
    mel.connect_material_property(wpo, "", P.MP_WORLD_POSITION_OFFSET)

    # frame from the camera's azimuth in the instance's own space (vertex shader, through customised UV 0)
    sub = node(unreal.MaterialExpressionSubtract, -1600, 650)
    mel.connect_material_expressions(cp, "", sub, "A")
    mel.connect_material_expressions(op, "", sub, "B")
    tl = node(unreal.MaterialExpressionTransform, -1400, 650)
    tl.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    tl.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    mel.connect_material_expressions(sub, "", tl, "")
    tc = node(unreal.MaterialExpressionTextureCoordinate, -1400, 750)
    uv = custom(mat, f"""
float az = atan2(LD.y, LD.x);
if (az < 0) az += 6.2831853;
float k = fmod(floor(az / (6.2831853 / {FRAMES}.0) + 0.5), {FRAMES}.0);
float col = fmod(k, {COLS}.0);
float row = floor(k / {COLS}.0);
return float2((col + UV.x) / {COLS}.0, (row + UV.y) / {ROWS}.0);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT2, [("LD", tl), ("UV", tc)], -1000, 650, "frame uv")
    cuv = next((getattr(P, n) for n in dir(P) if "CUSTOMIZED" in n and n.endswith("0")), None)
    mel.connect_material_property(uv, "", cuv)

    tc_ps = node(unreal.MaterialExpressionTextureCoordinate, -900, 900)
    col = node(unreal.MaterialExpressionTextureSampleParameter2D, -700, 900)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("texture", unreal.load_asset(f"{DEST}/T_Imp_oak_C"))
    mel.connect_material_expressions(tc_ps, "", col, "UVs")
    nrm = node(unreal.MaterialExpressionTextureSampleParameter2D, -700, 1200)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    nrm.set_editor_property("texture", unreal.load_asset(f"{DEST}/T_Imp_oak_N"))
    mel.connect_material_expressions(tc_ps, "", nrm, "UVs")
    tint = node(unreal.MaterialExpressionScalarParameter, -700, 800)
    tint.set_editor_property("parameter_name", "Brightness")
    tint.set_editor_property("default_value", 0.8)
    pir = node(unreal.MaterialExpressionPerInstanceRandom, -900, 1500)
    base = custom(mat, "return C * B * lerp(0.82, 1.12, R);", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  [("C", col), ("B", tint), ("R", pir)], -300, 850, "tint")
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    nw = custom(mat, "return N * 2 - 1;", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("N", nrm)], -400, 1200, "unpack")
    tw = node(unreal.MaterialExpressionTransform, -200, 1200)
    tw.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    tw.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    mel.connect_material_expressions(nw, "", tw, "")
    nn = node(unreal.MaterialExpressionNormalize, 0, 1200)
    mel.connect_material_expressions(tw, "", nn, "")
    mel.connect_material_property(nn, "", P.MP_NORMAL)
    rough = node(unreal.MaterialExpressionConstant, -200, 1400)
    rough.set_editor_property("r", 0.85)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    spec = node(unreal.MaterialExpressionConstant, -200, 1480)
    spec.set_editor_property("r", 0.25)
    mel.connect_material_property(spec, "", P.MP_SPECULAR)
    mask = custom(mat, f"""
float d = length(CP - WP);
float fade = saturate((d - {FADE[0]}) / {FADE[1] - FADE[0]});
return min(A, fade - R + 0.5);
""", unreal.CustomMaterialOutputType.CMOT_FLOAT1, [("A", col), ("CP", cp), ("WP", wp), ("R", pir)], -300, 1600, "coverage + fade")
    # the coverage is the colour sample's alpha
    mel.connect_material_expressions(col, "A", mask, "A")
    mel.connect_material_property(mask, "", P.MP_OPACITY_MASK)
    for prop in ("num_customized_u_vs", "num_customized_uvs"):
        try:
            log(f"{prop} = {mat.get_editor_property(prop)}")
            break
        except Exception:  # noqa: BLE001
            pass
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


def instance(mat, sp):
    name = f"MI_Imp_{sp}"
    path = f"{DEST}/{name}"
    if assets.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = tools.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    mel.set_material_instance_texture_parameter_value(mi, "Color", unreal.load_asset(f"{DEST}/T_Imp_{sp}_C"))
    mel.set_material_instance_texture_parameter_value(mi, "Normal", unreal.load_asset(f"{DEST}/T_Imp_{sp}_N"))
    assets.save_loaded_asset(mi)
    return mi


def card(sp, mi):
    if assets.does_asset_exist(f"{DEST}/SM_Imp_{sp}"):
        mesh = unreal.load_asset(f"{DEST}/SM_Imp_{sp}")   # kept: the hills levels reference it
        mesh.set_material(0, mi)
        assets.save_loaded_asset(mesh)
        return mesh
    meta = json.load(open(os.path.join(SRC, f"{sp}.json")))
    s, b = meta["size_cm"], meta["bottom_cm"]
    m = 0.01
    verts = [(0, -s / 2 * m, b * m), (0, s / 2 * m, b * m), (0, s / 2 * m, (b + s) * m), (0, -s / 2 * m, (b + s) * m)]
    norms = [(1, 0, 0)] * 4
    uvs = [(0, 1), (1, 1), (1, 0), (0, 0)]
    p = os.path.join(SRC, f"SM_Imp_{sp}.glb")
    write_glb(p, verts, norms, uvs, [(0, 1, 2), (0, 2, 3)])
    mesh = import_glb(p, DEST, f"SM_Imp_{sp}")
    mesh.set_material(0, mi)
    # the card turns in the vertex shader: grow its bounds to the frame's reach round the trunk
    mesh.set_editor_property("positive_bounds_extension", unreal.Vector(s / 2, 0, 0))
    mesh.set_editor_property("negative_bounds_extension", unreal.Vector(s / 2, 0, 0))
    assets.save_loaded_asset(mesh)
    return mesh


def run():
    for sp in SPECIES:
        import_texture(os.path.join(SRC, f"T_Imp_{sp}_C.png"), f"T_Imp_{sp}_C", True)
        import_texture(os.path.join(SRC, f"T_Imp_{sp}_N.png"), f"T_Imp_{sp}_N", False)
    mat = material()
    for sp in SPECIES:
        card(sp, instance(mat, sp))
        log(f"{sp} done")
    log("done")


st = {"f": 0}


def tick(_):
    st["f"] += 1
    if st["f"] < 10:
        return
    unreal.unregister_slate_post_tick_callback(st["h"])
    try:
        run()
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[impb] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


st["h"] = unreal.register_slate_post_tick_callback(tick)
