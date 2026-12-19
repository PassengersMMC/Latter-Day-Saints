"""Build /Game/Materials/Landscape/M_ScanGround_0/1: matte ground materials for the photogrammetry scan in L_Valley_Woods.

Full editor (materials can't compile in a commandlet):

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_scan_material.py" -nosplash -unattended

build_woods_level.py (headless) puts these on its SM_ScanGround_n copies if they exist, so run this first.

The glTF import left the scan with a metallic-factor-1 / low-roughness PBR material, which reflected the sky in rainbow
flat-shaded facets. These keep only the scan's colour texture (graded towards the valley's forest-floor tones, with the scan's own
brightness range compressed so it doesn't flicker against the landscape), and are fully rough and non-metallic, with a world-aligned
forest-floor normal and a faint albedo detail layer that break the large flat triangles up.
"""
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SCAN_MAT = "/Game/Imported/BrowserGame/Scan/scan/scan/Materials/scan_material_%d"
TEX = "/Game/Imported/BrowserGame/Textures/Materials/ground_forest"
FOLDER = "/Game/Materials/Landscape"


def build(idx):
    src = unreal.load_asset(SCAN_MAT % idx)
    if src is None:
        raise RuntimeError("missing " + SCAN_MAT % idx)
    # A MaterialInstance of the glTF master: read its base-colour texture parameter.
    base_tex = None
    for pname in mel.get_texture_parameter_names(src):
        t = mel.get_material_instance_texture_parameter_value(src, pname)
        unreal.log(f"[scanmat] scan_material_{idx} {pname} = {t.get_name() if t else None}")
        if t is not None and base_tex is None and "base" in str(pname).lower():
            base_tex = t
    name = f"M_ScanGround_{idx}"
    if assets.does_asset_exist(f"{FOLDER}/{name}"):
        assets.delete_asset(f"{FOLDER}/{name}")
    mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    y = [0]

    def node(cls, x=-900):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -1500)
        n.set_editor_property("r", v)
        return n

    def vec3(r, g, b):
        n = node(unreal.MaterialExpressionConstant3Vector, -1500)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    def op(cls, a, b):
        n = node(cls, -1100)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def lerp(a, b, alpha):
        n = node(unreal.MaterialExpressionLinearInterpolate, -700)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        mel.connect_material_expressions(alpha, "", n, "Alpha")
        return n

    def mask(src, chans):
        n = node(unreal.MaterialExpressionComponentMask, -1300)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def tex(texture, kind, uv):
        n = node(unreal.MaterialExpressionTextureSample, -1300)
        n.set_editor_property("texture", texture)
        n.set_editor_property("sampler_type", {"c": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                                               "n": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind])
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(uv, "", n, "UVs")
        return n

    # World-aligned top-down UVs (metres): the scan's UVs are unrelated to the detail layer.
    wp = node(unreal.MaterialExpressionWorldPosition, -2400)
    uv_detail = op(unreal.MaterialExpressionMultiply, mask(wp, "rg"), const(0.01 / 1.6))
    detail_n = tex(unreal.load_asset(f"{TEX}/normal"), "n", uv_detail)
    detail_a = tex(unreal.load_asset(f"{TEX}/albedo"), "c", uv_detail)

    uv0 = node(unreal.MaterialExpressionTextureCoordinate, -1700)
    if base_tex is not None:
        scan = node(unreal.MaterialExpressionTextureSample, -1300)
        scan.set_editor_property("texture", base_tex)
        scan.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        mel.connect_material_expressions(uv0, "", scan, "UVs")
        # Desaturate 60% towards luminance, then tint warm like the forest floor.
        ds = node(unreal.MaterialExpressionDesaturation, -1100)
        mel.connect_material_expressions(scan, "", ds, "Input")
        mel.connect_material_expressions(const(0.6), "", ds, "Fraction")
        desat = op(unreal.MaterialExpressionMultiply, ds, vec3(1.08, 0.95, 0.75))
        # Photogrammetry textures are baked in sun and shade: pull the extremes in (x0.8 then a 0.6-1.0 detail multiply).
        col = op(unreal.MaterialExpressionMultiply, desat, const(0.8))
        col = op(unreal.MaterialExpressionMultiply, col, lerp(const(0.7), const(1.25), mask(detail_a, "r")))
    else:
        col = detail_a

    rough = const(0.95)
    P = unreal.MaterialProperty
    mel.connect_material_property(col, "", P.MP_BASE_COLOR)
    mel.connect_material_property(detail_n, "", P.MP_NORMAL)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    mel.connect_material_property(const(0.0), "", P.MP_METALLIC)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for s, names in ((col, ("BaseColor", "Base Color")), (detail_n, ("Normal",)), (rough, ("Roughness",)),
                         (const(0.0), ("Metallic",)), (const(0.25), ("Specular",))):
            if not any(mel.connect_material_expressions(s, "", sm, nm) for nm in names):
                unreal.log_warning(f"[scanmat] no pin {names} on the shading models node")
        if not mel.connect_material_property(sm, "", front):
            unreal.log_warning("[scanmat] could not connect the front material")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[scanmat] {FOLDER}/{name}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


state = {"f": 0}


def tick(_dt):
    state["f"] += 1
    if state["f"] < 5:
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        for i in (0, 1):
            build(i)
    except Exception as e:  # noqa: BLE001 - always quit
        import traceback
        unreal.log_error(f"[scanmat] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
