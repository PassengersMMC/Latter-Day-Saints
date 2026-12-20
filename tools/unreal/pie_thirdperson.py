"""Play in editor on L_Valley in daylight and screenshot the third-person body.

  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_thirdperson.py"
Shots: Saved/Screenshots/WindowsEditor/LDS_tp_<name>.png. LDS_TP_WEAPONS (comma list of weapon keys) overrides the default set.
Moves the pawn with add_movement_input; the editor quits when done."""
import os
import unreal

WEAPONS = [k for k in os.environ.get("LDS_TP_WEAPONS", "carbine,pistol,pump,claw").split(",") if k]
S = {"f": 0, "step": 0, "wait": 0, "h": None, "move": 0.0, "quit": None, "started": False}
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Valley")


def cmd(c):
    return lambda w, pc, pawn: unreal.SystemLibrary.execute_console_command(w, c, pc)


def shot(name):
    return lambda w, pc, pawn: (unreal.SystemLibrary.execute_console_command(w, f"HighResShot 1280x720 filename=LDS_tp_{name}", pc), unreal.log(f"[tp] {name}"))


def move(v):
    def f(w, pc, pawn):
        S["move"] = v
    return f


def look(pitch):
    return lambda w, pc, pawn: pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=pitch, yaw=pc.get_control_rotation().yaw))


STEPS = [(100, cmd("LDSMode explore")), (100, lambda w, pc, pawn: pawn.set_actor_location(unreal.Vector(8000, 1500, 3000), False, True)), (400, cmd("LDSAtmos Afternoon")), (300, cmd("LDSThirdPerson on 280"))]
for k in WEAPONS:
    STEPS += [(30, cmd(f"LDSWeapon give {k}")), (120, shot(f"{k}_idle_back")),
              (5, cmd("lds.body.CamYaw 150")), (60, shot(f"{k}_idle_front")), (5, cmd("lds.body.CamYaw 90")), (60, shot(f"{k}_idle_side")),
              (5, cmd("lds.body.CamYaw 0")), (5, move(1.0)), (90, shot(f"{k}_walk")), (5, move(0.0))]
STEPS += [(30, cmd("LDSWeapon give carbine")), (5, look(50.0)), (60, shot("carbine_lookup")), (5, look(-50.0)), (60, shot("carbine_lookdown")), (5, look(0.0)),
          (5, lambda w, pc, pawn: pawn.crouch(False)), (90, shot("carbine_crouch")), (5, lambda w, pc, pawn: pawn.un_crouch(False)),
          (5, cmd("lds.body.CamYaw 90")), (5, cmd("LDSThirdPerson off")), (60, shot("firstperson_check")), (5, None)]
S["wait"] = 60


def tick(_dt):
    S["f"] += 1
    if not S["started"]:
        if S["f"] == 30:
            level_editor.editor_request_begin_play()
            S["started"] = True
        return
    if S["quit"] is not None:
        if S["f"] >= S["quit"]:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    w = editor.get_game_world()
    if w is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    if S["move"]:
        pawn.add_movement_input(pawn.get_actor_forward_vector(), S["move"])
    S["wait"] -= 1
    if S["wait"] > 0:
        return
    if S["step"] >= len(STEPS):
        level_editor.editor_request_end_play()
        S["quit"] = S["f"] + 60
        return
    wait, action = STEPS[S["step"]]
    unreal.log(f"[tp] step {S['step']}/{len(STEPS)} frame {S['f']}")
    if action:
        try:
            action(w, pc, pawn)
        except Exception as e:  # noqa: BLE001
            unreal.log_warning(f"[tp] step failed: {e}")
    S["step"] += 1
    S["wait"] = STEPS[S["step"]][0] if S["step"] < len(STEPS) else 1


S["h"] = unreal.register_slate_post_tick_callback(tick)
