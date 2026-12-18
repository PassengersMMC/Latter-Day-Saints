"""Visual check of the imported browser-game art: lines models up in L_Sandbox and saves screenshots.

Run with the full editor (it needs to render), e.g.
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/asset_lineup.py"
Not -ExecutePythonScript: in 5.9 that closes the editor as soon as the script returns, before the tick callback fires.
Shots land in Saved/Screenshots/LDS_*.png; the editor quits when done. Nothing is saved to the map.
"""
import unreal

B = "/Game/Imported/BrowserGame"
SHOTS = []

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Sandbox")


def place(path, loc, yaw=0.0, scale=1.0, anim=None):
    asset = unreal.load_asset(path)
    if asset is None:
        unreal.log_warning(f"[lineup] missing {path}")
        return None
    if isinstance(asset, unreal.SkeletalMesh):
        actor = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), unreal.Rotator(0, 0, yaw))
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(asset)
        if anim:
            seq = unreal.load_asset(anim)
            if seq:
                comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
                comp.set_animation(seq)
                comp.play(True)
    else:
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(0, 0, yaw))
        actor.static_mesh_component.set_static_mesh(asset)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    return actor


# --- characters, facing the camera (camera looks along +X from x = -900) -----------------------
Z = f"{B}/Characters/zouave/zouave/SkeletalMeshes"
place(f"{Z}/zouave", (0, -450, 0), 180, anim=f"{Z}/zouaveidle")
place(f"{Z}/fez", (0, -450, 0), 180, anim=f"{Z}/zouaveidle")
C = f"{B}/Characters/craftsman/craftsman/SkeletalMeshes"
place(f"{C}/craftsman", (100, -150, 0), 180, scale=1.414)
place(f"{B}/Characters/ruffian/ruffian/SkeletalMeshes/ruffian", (0, 150, 0), 180)
place(f"{B}/Characters/wolf/wolf/SkeletalMeshes/wolf", (-150, 380, 0), 180)
place(f"{B}/PlayerBody/m_anims/m_anims/SkeletalMeshes/m_anims", (0, -700, 0), 180)
place(f"{B}/Scan/rig/rig/StaticMeshes/rig", (500, 600, 0), 180, scale=40)

# --- props and a tree behind them --------------------------------------------------------------
place(f"{B}/Props/barrel/barrel/StaticMeshes/barrel", (-300, -250, 0))
place(f"{B}/Props/lamppost/lamppost/StaticMeshes/lamppost", (200, -900, 0))
for part in ("body", "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"):
    place(f"{B}/Props/wagon/wagon/StaticMeshes/{part}", (600, -350, 0))
for part in ("oak_wood", "oak_leaves"):
    place(f"{B}/Vegetation/tree_oak/tree_oak/StaticMeshes/{part}", (1400, 0, 0))

# --- the M4 view model in front of a second camera --------------------------------------------
V = f"{B}/Viewmodels/m4/m4/SkeletalMeshes"
for mesh in ("arms", "m4"):
    place(f"{V}/{mesh}", (-2000, 0, 150), 0, anim=f"{V}/m4idle")

cam_wide = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-900, 0, 180), unreal.Rotator(0, -4, 0))
cam_vm = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-2000, 0, 150), unreal.Rotator(0, 0, 0))
cam_vm_side = actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-1960, -120, 150), unreal.Rotator(0, 0, 90))
SHOTS = [("LDS_lineup", cam_wide), ("LDS_m4_fp", cam_vm), ("LDS_m4_side", cam_vm_side)]

frames = {"n": 0}
handle = None


def tick(_dt):
    frames["n"] += 1
    n = frames["n"]
    # let shaders, streaming and Lumen settle, then take one shot every 60 frames
    start = 240
    idx = (n - start) // 60
    if n >= start and (n - start) % 60 == 0 and idx < len(SHOTS):
        name, cam = SHOTS[idx]
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, f"{name}.png", cam)
        unreal.log(f"[lineup] shot {name}")
    if n > start + 60 * len(SHOTS) + 120:
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.log("[lineup] done")
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
