"""/Game/World/Grass/M_Grass: the foliage material for the browser's grass and weed clumps (landscape grass, LGT_Meadow).

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_grass_material.py" -nosplash -unattended -log=GrassMat.txt

Full editor (compiles a material). Rebuilt in place (meshes reference it). It replaces the imported glb materials on the clump meshes:
  * base colour: the clump's own texture, each instance tinted somewhere between fresh green and late-summer straw (per-instance random);
  * two-sided foliage shading: the sun shows through the blades (subsurface colour from the tint);
  * wind: the engine's SimpleGrassWind, weighted by height in the clump so the roots stay put; MPC_Atmosphere.Storm and .Gust scale it;
  * fade: near the grass cull distance each clump shrinks into its root (by camera distance, 23-39 m; LGT_Meadow culls the clumps at 26-42 m), so the edge of the grass is a soft ring,
    not a line where it ends.
"""
import unreal

DEST = "/Game/World/Grass"
VEG = "/Game/Imported/BrowserGame/Vegetation"
MESHES = {
    "grass_clump": (f"{VEG}/grass_clump/grass_clump/StaticMeshes/grass_clump", f"{VEG}/grass_clump/grass_clump/Textures/grass_glb",
                    f"{VEG}/grass_clump/grass_clump/Textures/grass_glb_n"),
    "weeds": (f"{VEG}/weeds/weeds/StaticMeshes/weeds", f"{VEG}/weeds/weeds/Textures/grass_glb", f"{VEG}/weeds/weeds/Textures/grass_glb_n"),
}
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty


def log(m):
    unreal.log_warning(f"[grassmat] {m}")


def custom(mat, code, out_type, inputs, x, y, desc=""):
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
        if isinstance(src, tuple):
            mel.connect_material_expressions(src[0], src[1], c, n)
        else:
            mel.connect_material_expressions(src, "", c, n)
    return c


def material():
    path = f"{DEST}/M_Grass"
    if assets.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset("M_Grass", DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_nanite", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.4)

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    tex = node(unreal.MaterialExpressionTextureSampleParameter2D, -1200, 0)
    tex.set_editor_property("parameter_name", "Color")
    tex.set_editor_property("texture", unreal.load_asset(MESHES["grass_clump"][1]))
    nrm = node(unreal.MaterialExpressionTextureSampleParameter2D, -1200, 300)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    nrm.set_editor_property("texture", unreal.load_asset(MESHES["grass_clump"][2]))
    pir = node(unreal.MaterialExpressionPerInstanceRandom, -1200, 600)
    wp = node(unreal.MaterialExpressionWorldPosition, -1200, 700)
    green = node(unreal.MaterialExpressionVectorParameter, -1200, 800)
    green.set_editor_property("parameter_name", "Fresh")
    green.set_editor_property("default_value", unreal.LinearColor(0.55, 0.78, 0.38, 1))
    straw = node(unreal.MaterialExpressionVectorParameter, -1200, 950)
    straw.set_editor_property("parameter_name", "Straw")
    straw.set_editor_property("default_value", unreal.LinearColor(0.92, 0.8, 0.55, 1))
    # tint: per instance, and in broad ~40 m patches across the field so the colour changes in drifts rather than per clump
    base = custom(mat, """
float patch = sin(WP.x * 0.00016 + 1.3) * sin(WP.y * 0.00013 - 0.4) * 0.5 + 0.5;
float t = saturate(R * 0.55 + patch * 0.6 - 0.1);
return C * lerp(G, S, t) * 0.6;
""", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("C", tex), ("R", pir), ("WP", wp), ("G", green), ("S", straw)], -700, 0, "tint")
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    mel.connect_material_property(nrm, "", P.MP_NORMAL)
    mel.connect_material_property(tex, "A", P.MP_OPACITY_MASK)
    sss = custom(mat, "return B * float3(0.28, 0.36, 0.14);", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("B", base)], -400, 400, "subsurface")
    mel.connect_material_property(sss, "", P.MP_SUBSURFACE_COLOR)
    rough = node(unreal.MaterialExpressionConstant, -400, 500)
    rough.set_editor_property("r", 0.75)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    spec = node(unreal.MaterialExpressionConstant, -400, 560)
    spec.set_editor_property("r", 0.3)
    mel.connect_material_property(spec, "", P.MP_SPECULAR)

    # wind + fade, in world space
    lp = node(unreal.MaterialExpressionLocalPosition, -1200, 1100)
    lw = node(unreal.MaterialExpressionTransform, -1000, 1100)
    lw.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    lw.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    mel.connect_material_expressions(lp, "", lw, "")
    cam = node(unreal.MaterialExpressionCameraPositionWS, -1200, 1250)
    t = node(unreal.MaterialExpressionTime, -1200, 1320)
    wind_strength = None
    coll = unreal.load_asset("/Game/Atmosphere/MPC_Atmosphere")
    if coll:
        wind_strength = node(unreal.MaterialExpressionCollectionParameter, -1200, 1400)
        wind_strength.set_editor_property("collection", coll)
        wind_strength.set_editor_property("parameter_name", "Storm")
        gust = node(unreal.MaterialExpressionCollectionParameter, -1200, 1480)
        gust.set_editor_property("collection", coll)
        gust.set_editor_property("parameter_name", "Gust")
    inputs = [("LP", lp), ("LW", lw), ("CP", cam), ("T", t), ("WP", wp)]
    if wind_strength is not None:
        inputs.append(("WS", wind_strength))
        inputs.append(("GU", gust))
    code = """
float h = saturate(LP.z / 80.0);            // 0 at the roots, 1 at the tips of an 80 cm clump
float w = %s;
float ph = dot(WP.xy, float2(0.0031, 0.0023));
float gust = sin(T * 1.1 + ph * 0.6) * 0.5 + 0.5;
float sway = sin(T * 2.3 + ph) * (0.6 + gust) + sin(T * 5.1 + ph * 2.7) * 0.25;
float3 wind = float3(0.8, 0.45, 0) * sway * h * h * 9.0 * w;
float3 pivot = WP - LW;
float F = saturate((length(CP - pivot) - FADE0) / (FADE1 - FADE0));
float3 shrink = -LW * F;                     // fade: the clump folds into its root before the grass cull distance
return wind + shrink;
""".replace("FADE0", "2300.0").replace("FADE1", "3900.0") % ("lerp(0.7, 2.0, saturate(WS)) * clamp(GU, 0.5, 1.6)" if wind_strength is not None else "1.0")
    wpo = custom(mat, code, unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs, -700, 1100, "wind + fade")
    mel.connect_material_property(wpo, "", P.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


def run():
    mat = material()
    for name, (mesh_p, col_p, nrm_p) in MESHES.items():
        mi_path = f"{DEST}/MI_Grass_{name}"
        mi = unreal.load_asset(mi_path) if assets.does_asset_exist(mi_path) else tools.create_asset(
            f"MI_Grass_{name}", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", mat)
        mel.set_material_instance_texture_parameter_value(mi, "Color", unreal.load_asset(col_p))
        mel.set_material_instance_texture_parameter_value(mi, "Normal", unreal.load_asset(nrm_p))
        assets.save_loaded_asset(mi)
        mesh = unreal.load_asset(mesh_p)
        mesh.set_material(0, mi)
        assets.save_loaded_asset(mesh)
        log(f"{name}: {mi_path}")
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
        unreal.log_error(f"[grassmat] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


st["h"] = unreal.register_slate_post_tick_callback(tick)
