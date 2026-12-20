"""Standalone `-game` run: attachments on guns (inspect view) and the gunsmith UI, with Slate on screen (`shot showui`).
  UnrealEditor.exe LatterDaySaints.uproject /Game/Maps/L_Sandbox -game -windowed -ResX=1600 -ResY=900 "-ExecCmds=py <abs>/tools/unreal/game_attachments.py"
Shots land in Saved/Screenshots/Windows(Editor)/LDS_attg_*.png. Picks are written to Saved/LDS/Attachments.txt first.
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
for key, picks in PLAN:
    for pair in picks.split(","):
        slot, ident = pair.split("=")
        lines.append(f"{key} {slot} {ident}")
with open(os.path.join(ROOT, "Saved", "LDS", "Attachments.txt"), "w") as f:
    f.write("\n".join(lines) + "\n")

STEPS = [(200, None, None), (2, "lds.vm.HipYaw 60", None), (2, "lds.vm.HipX 12", None), (2, "lds.vm.HipY -16", None), (2, "lds.vm.HipZ 0", None)]
for key, _ in PLAN:
    STEPS += [(5, f"LDSWeapon give {key}", None), (50, "LDSGunsmith forge 10", None), (60, None, f"LDS_attg_{key}_side")]
STEPS += [(2, "lds.vm.HipYaw 25", None), (2, "lds.vm.HipX 6", None), (2, "lds.vm.HipY -10", None), (2, "lds.vm.HipZ 3", None)]
for key, _ in PLAN:
    STEPS += [(5, f"LDSWeapon give {key}", None), (50, None, None), (50, None, f"LDS_attg_{key}_quarter")]
STEPS += [(5, "QUIT", None)]
S = {"step": 0, "wait": STEPS[0][0], "h": None, "f": 0}


def game_world():
    try:
        return unreal.load_object(None, "/Game/Maps/L_Sandbox.L_Sandbox")
    except Exception:
        return None


def tick(_dt):
    S["f"] += 1
    w = game_world()
    if w is None:
        return
    if S["f"] > 6000:
        unreal.SystemLibrary.execute_console_command(w, "quit")
    try:
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
    except Exception:
        pc = None
    if pc is None:
        return
    S["wait"] -= 1
    if S["wait"] > 0:
        return
    _, command, shot = STEPS[S["step"]]
    if command == "QUIT":
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.execute_console_command(w, "quit", pc)
        return
    if command:
        unreal.SystemLibrary.execute_console_command(w, command, pc)
    if shot:
        unreal.SystemLibrary.execute_console_command(w, f"shot showui filename={shot} nosuffix", pc)
        unreal.log(f"[attg] {shot}")
    S["step"] += 1
    S["wait"] = STEPS[S["step"]][0]


S["h"] = unreal.register_slate_post_tick_callback(tick)
