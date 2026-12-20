"""L_Town: lift the door trim mesh (N089_part060) 0.4 cm. Its sills lie exactly on the porch/floor meshes (part061, part086, part087...),
which z-fought at every door. Headless: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<abs>. Idempotent (tag LDS_TrimLift)."""
import unreal
LIFT = 0.4
unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/L_Town")
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
n = 0
worlds = set()
for a in sub.get_all_level_actors():
    if not isinstance(a, unreal.StaticMeshActor):
        continue
    m = a.static_mesh_component.static_mesh
    if not m or m.get_name() != "N089_part060":
        continue
    if "LDS_TrimLift" in [str(t) for t in a.tags]:
        unreal.log_warning(f"[trim] {a.get_actor_label()} already lifted")
        continue
    a.modify()
    a.add_actor_world_offset(unreal.Vector(0, 0, LIFT), False, False)
    a.tags = list(a.tags) + ["LDS_TrimLift"]
    n += 1
    worlds.add(a.get_outer().get_outer().get_path_name().split(".")[0])
    unreal.log_warning(f"[trim] lifted {a.get_actor_label()} in {a.get_outer().get_path_name()}")
for w in worlds:
    ok = unreal.EditorAssetLibrary.save_asset(w, only_if_is_dirty=False)
    unreal.log_warning(f"[trim] saved {w}: {ok}")
unreal.log_warning(f"[trim] done {n}")
