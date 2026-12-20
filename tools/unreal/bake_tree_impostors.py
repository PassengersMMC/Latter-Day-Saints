"""Capture the browser trees for far impostors (step 1 of 3).

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/bake_tree_impostors.py" -nosplash -unattended -log=Impostors.txt

Full editor (scene captures need the renderer). For each live species (oak, hickory, sycamore) it puts the wood and leaves meshes in a blank
map and shoots them with an orthographic SceneCapture2D from FRAMES azimuths round the trunk (frame k: camera at k * 360/FRAMES degrees,
looking at the trunk), level, base colour and world normal, RES px square. Frame size and placement go in Saved/Impostors/<sp>.json.
Step 2 (tools/art/impostor_atlas.py, system Python) packs the PNGs into atlases; step 3 (build_tree_impostors.py) imports them and makes
the impostor mesh and material.
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Saved", "Impostors")
VEG = "/Game/Imported/BrowserGame/Vegetation"
SPECIES = {
    "oak": (f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_wood", f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_leaves"),
    "hickory": (f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_wood", f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_leaves"),
    "sycamore": (f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_wood", f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_leaves"),
}
FRAMES = 8
RES = 1024          # captured per frame; the atlas step halves it (supersampled edges)


def log(m):
    unreal.log_warning(f"[imp] {m}")


def run():
    os.makedirs(OUT, exist_ok=True)
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    rl = unreal.RenderingLibrary
    rt_col = rl.create_render_target2d(world, RES, RES, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB, unreal.LinearColor(0, 0, 0, 0))
    rt_nrm = rl.create_render_target2d(world, RES, RES, unreal.TextureRenderTargetFormat.RTF_RGBA16F, unreal.LinearColor(0, 0, 0, 0))
    cap_actor = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 0))
    cap = cap_actor.capture_component2d
    cap.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    cap.set_editor_property("capture_every_frame", False)
    cap.set_editor_property("capture_on_movement", False)
    cap.set_editor_property("primitive_render_mode", unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    for sp, (wood_p, leaf_p) in SPECIES.items():
        parts = []
        for p in (wood_p, leaf_p):
            m = unreal.load_asset(p)
            a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
            a.static_mesh_component.set_static_mesh(m)
            parts.append(a)
        lo = [1e9] * 3
        hi = [-1e9] * 3
        for p in (wood_p, leaf_p):
            b = unreal.load_asset(p).get_bounds()
            for i, (o, e) in enumerate(zip((b.origin.x, b.origin.y, b.origin.z), (b.box_extent.x, b.box_extent.y, b.box_extent.z))):
                lo[i] = min(lo[i], o - e)
                hi[i] = max(hi[i], o + e)
        # horizontal reach from the trunk (the mesh pivot), whatever the azimuth; the frame is square, its bottom at the lowest point
        reach = max(math.hypot(x, y) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]))
        height = hi[2] - lo[2]
        size = max(2 * reach, height) * 1.02
        cz = lo[2] + size / 2
        cap.set_editor_property("ortho_width", size)
        cap.clear_show_only_components()
        for a in parts:
            cap.show_only_actor_components(a, False)
        for k in range(FRAMES):
            az = math.radians(k * 360.0 / FRAMES)
            pos = unreal.Vector(math.cos(az) * 5000, math.sin(az) * 5000, cz)
            cap_actor.set_actor_location(pos, False, False)
            cap_actor.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(az) + 180), False)
            for src, rt, tag in ((unreal.SceneCaptureSource.SCS_BASE_COLOR, rt_col, "c"), (unreal.SceneCaptureSource.SCS_NORMAL, rt_nrm, "n")):
                cap.set_editor_property("capture_source", src)
                cap.set_editor_property("texture_target", rt)
                cap.capture_scene()
                rl.export_render_target(world, rt, OUT, f"{sp}_{tag}{k}")
        json.dump({"size_cm": size, "bottom_cm": lo[2], "height_cm": height, "reach_cm": reach, "frames": FRAMES, "res": RES},
                  open(os.path.join(OUT, f"{sp}.json"), "w"), indent=1)
        log(f"{sp}: size {size:.0f} cm, height {height:.0f}, reach {reach:.0f}")
        for a in parts:
            a.destroy_actor()
    log("done")


st = {"f": 0}


def tick(_):
    st["f"] += 1
    if st["f"] < 30:
        return
    unreal.unregister_slate_post_tick_callback(st["h"])
    try:
        run()
    except Exception as e:  # noqa: BLE001 - always quit
        import traceback
        unreal.log_error(f"[imp] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


st["h"] = unreal.register_slate_post_tick_callback(tick)
