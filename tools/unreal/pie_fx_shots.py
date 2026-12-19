"""Play in editor and shoot weapon-FX scenarios (bullet holes, scorch, blood, rocket, flame, grenade, bolt ...).

  set LDS_FX=<abs path to a JSON list>   [LDS_FX_MAP=L_Sandbox|L_Valley]
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_fx_shots.py"
Each step is a dict; every key is optional and they run in this order:
  "move": [forward, right, up] cm from where the player started (rotated by the start yaw); "yaw": degrees from the start yaw;
  "pitch": absolute pitch; "cmds": [console commands]; "hold": {"cmd": "LDSWeapon fire", "every": 3, "frames": 60} repeats a command;
  "wait": frames to wait before the shot (default 20); "shot": name  -> Saved/Screenshots/WindowsEditor/LDS_fx_<name>.png
  "res": [w, h]
"""
import json
import math
import os
import unreal

SPEC = json.load(open(os.environ["LDS_FX"], encoding="utf-8"))
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/" + os.environ.get("LDS_FX_MAP", "L_Sandbox"))
S = {"started": False, "frame": 0, "gen": None, "handle": None, "quit_at": None, "start": None}


def run(world, pc, cmd):
    unreal.SystemLibrary.execute_console_command(world, cmd, pc)


def script(world, pc):
    pawn = pc.get_controlled_pawn()
    loc0 = pawn.get_actor_location()
    yaw0 = pc.get_control_rotation().yaw
    for _ in range(300):
        yield
    for st in SPEC:
        if "move" in st or "yaw" in st or "pitch" in st:
            f, r, z = st.get("move", [0, 0, 0])
            a = math.radians(yaw0)
            fx, fy = math.cos(a), math.sin(a)
            rx, ry = -fy, fx
            if "move" in st:
                pawn.set_actor_location(unreal.Vector(loc0.x + fx * f + rx * r, loc0.y + fy * f + ry * r, loc0.z + z), False, False)
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=st.get("pitch", 0), yaw=yaw0 + st.get("yaw", 0)))
            yield
            yield
        if st.get("audit"):
            bad, total = {}, 0
            for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
                for comp in a.get_components_by_class(unreal.PrimitiveComponent):
                    if isinstance(comp, unreal.StaticMeshComponent) or "Landscape" in comp.get_class().get_name():
                        total += 1
                        try:
                            if not comp.get_editor_property("receives_decals"):
                                bad.setdefault(comp.get_class().get_name(), []).append(a.get_name())
                        except Exception as e:   # noqa
                            bad.setdefault("ERR " + str(e)[:60], []).append(a.get_name())
            unreal.log(f"[fxaudit] {total} components; no-decals: " + "; ".join(f"{k}: {len(v)} e.g. {v[:4]}" for k, v in bad.items()))
        for c in st.get("cmds", []):
            run(world, pc, c)
            yield
        h = st.get("hold")
        if h:
            n = 0
            while n < h["frames"]:
                if n % h.get("every", 3) == 0:
                    run(world, pc, h["cmd"])
                yield
                n += 1
        for _ in range(st.get("wait", 20)):
            yield
        if "shot" in st:
            w, hh = st.get("res", [1280, 720])
            run(world, pc, f"HighResShot {w}x{hh} filename=LDS_fx_{st['shot']}")
            unreal.log(f"[fxshot] {st['shot']} t={unreal.GameplayStatics.get_time_seconds(world):.2f}")
            for _ in range(st.get("gap", 50)):
                yield
    unreal.log("[fxshot] done")


def tick(_dt):
    S["frame"] += 1
    if not S["started"]:
        if S["frame"] == 30:
            level_editor.editor_request_begin_play()
            S["started"] = True
        return
    if S["quit_at"] is not None:
        if S["frame"] >= S["quit_at"]:
            unreal.unregister_slate_post_tick_callback(S["handle"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    if pc is None or pc.get_controlled_pawn() is None:
        return
    if S["gen"] is None:
        S["gen"] = script(world, pc)
    try:
        next(S["gen"])
    except StopIteration:
        level_editor.editor_request_end_play()
        S["quit_at"] = S["frame"] + 60


S["handle"] = unreal.register_slate_post_tick_callback(tick)
