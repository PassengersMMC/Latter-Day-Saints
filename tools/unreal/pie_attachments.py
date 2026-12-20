"""Play in editor: put attachments on guns and screenshot them, then the gunsmith UI.

  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_attachments.py" -nosplash -unattended -log=Att.txt
Shots: Saved/Screenshots/WindowsEditor/LDS_att_*.png. Picks are written to Saved/LDS/Attachments.txt first (the editor is closed
when this starts, so nothing else holds it). LDS_ATT_SET overrides the plan: "weapon:slot=id,slot=id;weapon2:..."
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
PLAN = [
    ("carbine", "muzzle=brake,barrel=long,under=fore,optic=reflex,mag=ext,stock=pad,ammo=silver"),
    ("battle", "muzzle=comp,barrel=heavy,under=laser,optic=scope,mag=drum,stock=mark,ammo=gold"),
    ("smg", "muzzle=comp,barrel=long,under=bipod,optic=match,mag=pair,stock=pad,ammo=hollow"),
    ("pistol", "muzzle=comp,barrel=long,under=laser,optic=reflex,mag=ext,stock=brace,ammo=hollow"),
    ("pump", "muzzle=choke,barrel=heavy,under=fore,optic=reflex,stock=mark,ammo=silver"),
    ("sword", "edge=serr,hilt=weight,metal=goldm"),
    ("claw", "edge=honed,hilt=wrap,metal=silvm"),
]
os.makedirs(os.path.join(ROOT, "Saved", "LDS"), exist_ok=True)
lines = []
seen = set()
for key, picks in PLAN:
    if key in seen:
        continue
    seen.add(key)
    for pair in picks.split(","):
        slot, ident = pair.split("=")
        lines.append(f"{key} {slot} {ident}")
with open(os.path.join(ROOT, "Saved", "LDS", "Attachments.txt"), "w") as f:
    f.write("\n".join(lines) + "\n")

STEPS = [(420, None, None)]
for key, picks in PLAN:
    STEPS += [(5, f"LDSWeapon give {key}", None), (60, "LDSGunsmith forge 10", None), (90, None, f"LDS_att_{key}_hip"),
              (5, "LDSWeapon aim", None), (60, None, f"LDS_att_{key}_ads"), (5, "LDSWeapon unaim", None)]
# the gunsmith
STEPS += [(5, "LDSWeapon give carbine", None), (60, "LDSGunsmith forge 4", None), (30, "LDSGunsmith open", None), (40, None, "LDS_att_ui_slots"),
          (5, "LDSGunsmith slot optic", None), (40, None, "LDS_att_ui_optic"), (5, "LDSGunsmith pick scope", None), (40, None, "LDS_att_ui_scope"),
          (5, "LDSGunsmith back", None), (5, "LDSGunsmith kit 1", None), (40, None, "LDS_att_ui_pistol"), (5, "LDSGunsmith close", None), (40, None, None)]

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Sandbox")
state = {"started": False, "frame": 0, "step": 0, "wait": STEPS[0][0], "handle": None, "quit_at": None}
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def tick(_dt):
    state["frame"] += 1
    if not state["started"]:
        if state["frame"] == 30:
            level_editor.editor_request_begin_play()
            state["started"] = True
        return
    if state["quit_at"] is not None:
        if state["frame"] >= state["quit_at"]:
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    state["wait"] -= 1
    if state["wait"] > 0:
        return
    _, command, shot = STEPS[state["step"]]
    if command:
        unreal.SystemLibrary.execute_console_command(world, command, pc)
    if shot:
        unreal.SystemLibrary.execute_console_command(world, f"HighResShot 1280x720 filename={shot}", pc)
        unreal.log(f"[att] {shot}")
    state["step"] += 1
    if state["step"] >= len(STEPS):
        level_editor.editor_request_end_play()
        unreal.log("[att] done")
        state["quit_at"] = state["frame"] + 60
    else:
        state["wait"] = STEPS[state["step"]][0]


state["handle"] = unreal.register_slate_post_tick_callback(tick)
