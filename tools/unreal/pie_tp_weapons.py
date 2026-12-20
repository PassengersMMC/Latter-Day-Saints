"""Third-person survey: every weapon held in the body's hands, from the player's right side and from behind, in daylight.
Shots LDS_tw_<weapon>_{side,back}. Env LDS_TW_ONLY = comma list of weapon keys. Run like pie_thirdperson.py (editor lock!)."""
import csv
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
with open(os.path.join(ROOT, "Data", "weapons.csv"), newline="", encoding="utf-8") as f:
    KEYS = [r["Name"] for r in csv.DictReader(f)]
only = [k for k in os.environ.get("LDS_TW_ONLY", "").split(",") if k]
KEYS = [k for k in KEYS if not only or k in only]
S = {"f": 0, "step": 0, "wait": 60, "h": None, "quit": None, "started": False}
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
STEPS = [("LDSMode explore", 60), ("tele", None), ("LDSAtmos Afternoon 0", 200), ("LDSThirdPerson on 190", 30), ("lds.body.CamUp 35", 5)]
for k in KEYS:
    STEPS += [(f"LDSWeapon give {k}", 40), ("lds.body.CamYaw -90", 30), (f"HighResShot 960x540 filename=LDS_tw_{k}_side", 15),
              ("lds.body.CamYaw 0", 30), (f"HighResShot 960x540 filename=LDS_tw_{k}_back", 15)]


def tick(_dt):
    S["f"] += 1
    if not S["started"]:
        if S["f"] == 30:
            le.editor_request_begin_play(); S["started"] = True
        return
    if S["quit"] is not None:
        if S["f"] >= S["quit"]:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
        return
    w = editor.get_game_world()
    pc = unreal.GameplayStatics.get_player_controller(w, 0) if w else None
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    S["wait"] -= 1
    if S["wait"] > 0:
        return
    if S["step"] >= len(STEPS):
        le.editor_request_end_play(); S["quit"] = S["f"] + 60
        return
    c, nxt = STEPS[S["step"]]
    if c == "tele":
        pawn.set_actor_location(unreal.Vector(8000, 1500, 3000), False, True)
        nxt = 300
    else:
        unreal.SystemLibrary.execute_console_command(w, c, pc)
    S["step"] += 1
    S["wait"] = nxt or 5


S["h"] = unreal.register_slate_post_tick_callback(tick)
