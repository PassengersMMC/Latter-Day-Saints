"""PIE L_Town: every LDSDoor from 3 m on both sides, slightly off-axis, two shots ~0.3 s apart (static scene, viewmodel hidden) for a diff.
Shots Saved/Screenshots/WindowsEditor/flk_<door>_<side>_<a|b>.png."""
import math, os
import unreal
HIDE = [h for h in os.environ.get("LDS_HIDE", "").split(",") if h]
ONLY = [int(v) for v in os.environ.get("LDS_DOORS", "").split(",") if v]
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Town")
st = {"f": 0, "started": False, "i": 0, "w": 240, "k": 0, "doors": None}
def say(m): unreal.log_warning(f"[flk] {m}")
def tick(_):
    st["f"] += 1
    if not st["started"]:
        if st["f"] > 60:
            le.editor_request_begin_play(); st["started"] = True
        return
    world = ed.get_game_world()
    if world is None: return
    pc = unreal.GameplayStatics.get_player_controller(world, 0); pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pc is None or pawn is None: return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    st["w"] -= 1
    if st["w"] > 0: return
    if st["doors"] is None:
        cmd("LDSAtmos Afternoon")
        st["doors"] = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name() == "LDSDoor"]
        if ONLY: st["doors"] = [st["doors"][i] for i in ONLY]
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor):
            m = a.static_mesh_component.static_mesh
            if m and m.get_name() in HIDE: a.set_actor_hidden_in_game(True)
        if os.environ.get("LDS_HIDE_DOORS"):
            for d in st["doors"]: d.set_actor_hidden_in_game(True)
        for c in [c for c in os.environ.get("LDS_CVARS", "").split(";") if c]: cmd(c)
        say(f"doors {len(st['doors'])}"); st["w"] = 60; return
    if st["i"] >= len(st["doors"]) * 2:
        say("done"); unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor(); return
    d = st["doors"][st["i"] // 2]; side = 1 if st["i"] % 2 == 0 else -1
    name = f"flk{os.environ.get('LDS_TAG', '')}_{st['i'] // 2}_{'out' if side > 0 else 'in'}"
    if st["k"] == 0:
        loc = d.get_actor_location(); fwd = d.get_actor_forward_vector(); rgt = d.get_actor_right_vector()
        eye = loc + fwd * (300 * side) + rgt * 90 + unreal.Vector(0, 0, 160)
        pawn.set_actor_location(eye - unreal.Vector(0, 0, 70), False, True)
        dd = loc + unreal.Vector(0, 0, 120) - eye
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(dd.z, math.hypot(dd.x, dd.y))), yaw=math.degrees(math.atan2(dd.y, dd.x))))
        st["k"] = 1; st["w"] = 90; return
    if st["k"] == 1:
        cmd(f"HighResShot 1600x900 filename={name}_a"); st["k"] = 2; st["w"] = 9; return
    cmd(f"HighResShot 1600x900 filename={name}_b"); st["k"] = 0; st["i"] += 1; st["w"] = 30
st["h"] = unreal.register_slate_post_tick_callback(tick)
