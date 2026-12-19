"""Play in editor and shoot weapon-FX scenarios (bullet holes, scorch, blood, rocket, flame, grenade, bolt ...).

  set LDS_FX=<abs path to a JSON list>   [LDS_FX_MAP=L_Sandbox|L_Valley]
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_fx_shots.py"
Each step is a dict; every key is optional and they run in this order:
  "tp": [x, y, z, yaw] teleports the player to a world position and makes it the new origin for "move"/"yaw" (L_Valley: woods (260,-1350,3000), meadow (8000,1500,3000), town (37800,1200,-2830, yaw 0));
  "move": [forward, right, up] cm from where the player started (rotated by the start yaw); "yaw": degrees from the start yaw;
  "pitch": absolute pitch; "cmds": [console commands]; "hold": {"cmd": "LDSWeapon fire", "every": 0.05, "seconds": 1.5} repeats a command;
  "wait": game seconds to wait before the shot (default 0.3); "gap": seconds after the shot; "shot": name  -> Saved/Screenshots/WindowsEditor/LDS_fx_<name>.png
  "res": [w, h]
"""
import json
import math
import os
import unreal

try:
    SPEC = json.load(open(os.environ["LDS_FX"], encoding="utf-8"))
except Exception as e:   # noqa
    unreal.log_error(f"[fxshot] cannot read the spec: {e}")
    unreal.SystemLibrary.quit_editor()
    raise
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/" + os.environ.get("LDS_FX_MAP", "L_Sandbox"))
S = {"started": False, "frame": 0, "gen": None, "handle": None, "quit_at": None, "start": None}


def run(world, pc, cmd):
    unreal.SystemLibrary.execute_console_command(world, cmd, pc)


def now(world):
    return unreal.GameplayStatics.get_time_seconds(world)


def pause(world, seconds, min_frames=2):
    """Waits for game time (frames here can be a millisecond long after a screenshot)."""
    t_end = now(world) + seconds
    n = 0
    while n < min_frames or now(world) < t_end:
        n += 1
        yield


def script(world, pc):
    pawn = pc.get_controlled_pawn()
    loc0 = pawn.get_actor_location()
    yaw0 = pc.get_control_rotation().yaw
    yield from pause(world, 4.0, 200)
    for st in SPEC:
        if "tp" in st:
            x, y, z, yw = (list(st["tp"]) + [0])[:4]
            pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
            loc0, yaw0 = unreal.Vector(x, y, z), yw
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yw))
            yield from pause(world, 1.0, 30)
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
            mats = {}
            for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
                if "Landscape" not in a.get_class().get_name() and "StaticMeshActor" not in a.get_class().get_name():
                    continue
                for comp in a.get_components_by_class(unreal.PrimitiveComponent):
                    for m in [comp.get_material(i) for i in range(min(comp.get_num_materials(), 4))]:
                        if m is None:
                            continue
                        base = m.get_base_material() if hasattr(m, "get_base_material") else m
                        key = m.get_name()
                        if key in mats or len(mats) > 40:
                            continue
                        try:
                            mats[key] = f"{a.get_class().get_name()} domain={base.get_editor_property('material_domain').name} blend={base.get_editor_property('blend_mode').name} response={base.get_editor_property('material_decal_response').name}"
                        except Exception as e:   # noqa
                            mats[key] = f"{a.get_class().get_name()} ERR {str(e)[:50]}"
            for k, v in mats.items():
                unreal.log(f"[fxaudit] material {k}: {v}")
            unreal.log(f"[fxaudit] {total} components; no-decals: " + "; ".join(f"{k}: {len(v)} e.g. {v[:4]}" for k, v in bad.items()))
        for c in st.get("cmds", []):
            run(world, pc, c)
            yield
        h = st.get("hold")
        if h:
            t_end = now(world) + h["seconds"]
            t_next = 0.0
            while now(world) < t_end:
                if now(world) >= t_next:
                    run(world, pc, h["cmd"])
                    t_next = now(world) + h.get("every", 0.05)
                yield
        yield from pause(world, st.get("wait", 0.3))
        if "shot" in st:
            w, hh = st.get("res", [1280, 720])
            run(world, pc, f"HighResShot {w}x{hh} filename=LDS_fx_{st['shot']}")
            unreal.log(f"[fxshot] {st['shot']} t={now(world):.2f}")
            yield from pause(world, st.get("gap", 0.0), min_frames=6)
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
    except Exception as e:   # noqa
        import traceback
        unreal.log_error("[fxshot] script error: " + traceback.format_exc())
        level_editor.editor_request_end_play()
        S["quit_at"] = S["frame"] + 60


S["handle"] = unreal.register_slate_post_tick_callback(tick)
