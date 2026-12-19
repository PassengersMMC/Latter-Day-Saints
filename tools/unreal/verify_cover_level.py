"""Screenshot the ground cover and river water together with L_Valley, in memory only (nothing is saved).

    UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/verify_cover_level.py" -nosplash -unattended

Loads /Game/Maps/L_Valley, adds /Game/Maps/Valley/L_Valley_Cover as an always-loaded sub-level (never saved), then visits a
few vantage points: HighResShot at each (Saved/Screenshots/WindowsEditor/LDS_cover_<name>.png) and the average frame time
over 90 frames with the cover shown and then hidden (log lines "[cover-verify]"). Optional env LDS_COVER_ONLY=a,b limits the views.
"""
import os

import unreal

level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

# name -> (x_m, y_m, eye height above ground m, yaw, pitch); ground height comes from the landscape
VIEWS = {
    "spawn": (0, 0, 1.7, 0, -8),
    "spawn_down": (0, 0, 1.7, 0, -55),
    "hollow": (110, -10, 1.7, 0, -6),
    "meadow_town": (270, 12, 1.7, 0, -5),
    "river_bank": (330, -45, 1.7, -90, -8),
    "river_aerial": (330, -10, 55, -90, -35),
    "river_far": (520, -40, 25, 180, -20),
    "slope_rocks": (-45, -30, 1.7, 200, -5),
    "town_edge": (305, 40, 1.7, 0, -4),
}
only = [v for v in os.environ.get("LDS_COVER_ONLY", "").split(",") if v]
views = [(k, v) for k, v in VIEWS.items() if not only or k in only]

level_sub.load_level("/Game/Maps/L_Valley")
world = ed.get_editor_world()
state = {"frame": 0, "step": 0, "wait": 0, "phase": "load", "t": 0.0, "n": 0, "handle": None, "ls": None, "cover": []}


def ground(x, y):
    r = unreal.LDSWorldLibrary.get_landscape_height(state["ls"], unreal.Vector(x * 100, y * 100, 0))
    if isinstance(r, tuple):
        r = r[1] if r[0] else None
    return r if isinstance(r, float) else 0.0


def set_cover_hidden(h):
    for a in state["cover"]:
        a.set_is_temporarily_hidden_in_editor(h)


def tick(dt):
    s = state
    s["frame"] += 1
    f = s["frame"]
    try:
        if s["phase"] == "load":
            if f == 20:
                streaming = unreal.EditorLevelUtils.add_level_to_world(world, "/Game/Maps/Valley/L_Valley_Cover", unreal.LevelStreamingAlwaysLoaded)
                unreal.log(f"[cover-verify] added sub-level: {streaming}")
                s["ls"] = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Landscape)[0]
                s["cover"] = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                              if a.get_actor_label().startswith("Cover_") or a.get_actor_label() == "RiverWater"]
                unreal.log(f"[cover-verify] {len(s['cover'])} cover actors")
                unreal.SystemLibrary.execute_console_command(world, "r.VSync 0", None)
                unreal.SystemLibrary.execute_console_command(world, "t.MaxFPS 0", None)
                s["phase"], s["wait"] = "settle", 400   # landscape heights merge, shaders compile
            return
        s["wait"] -= 1
        if s["wait"] > 0:
            return
        if s["step"] >= len(views):
            unreal.unregister_slate_post_tick_callback(s["handle"])
            unreal.SystemLibrary.quit_editor()
            return
        name, (x, y, eye, yaw, pitch) = views[s["step"]]
        ph = s["phase"]
        if ph == "settle":
            ed.set_level_viewport_camera_info(unreal.Vector(x * 100, y * 100, ground(x, y) + eye * 100), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
            set_cover_hidden(False)
            s["phase"], s["wait"] = "shot", 90
        elif ph == "shot":
            unreal.SystemLibrary.execute_console_command(world, f"HighResShot 1600x900 filename=LDS_cover_{name}", None)
            s["phase"], s["wait"], s["t"], s["n"] = "time_on", 60, 0.0, 0
        elif ph == "time_on":      # 60 frames of settling after the shot, then 90 timed
            s["phase"], s["wait"], s["t"], s["n"] = "time_on2", 1, 0.0, 0
        elif ph == "time_on2":
            s["t"] += dt
            s["n"] += 1
            if s["n"] >= 90:
                s["on_ms"] = 1000 * s["t"] / s["n"]
                set_cover_hidden(True)
                s["phase"], s["wait"] = "time_off", 30
        elif ph == "time_off":
            s["phase"], s["wait"], s["t"], s["n"] = "time_off2", 1, 0.0, 0
        elif ph == "time_off2":
            s["t"] += dt
            s["n"] += 1
            if s["n"] >= 90:
                unreal.log(f"[cover-verify] {name}: frame {s['on_ms']:.1f} ms with cover, {1000 * s['t'] / s['n']:.1f} ms without")
                set_cover_hidden(False)
                s["step"] += 1
                s["phase"], s["wait"] = "settle", 30
    except Exception as e:  # noqa: BLE001
        unreal.log_error(f"[cover-verify] failed: {e}")
        unreal.unregister_slate_post_tick_callback(s["handle"])
        unreal.SystemLibrary.quit_editor()


state["handle"] = unreal.register_slate_post_tick_callback(tick)
