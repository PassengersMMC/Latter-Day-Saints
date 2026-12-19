"""PIE HUD check: start survival, show prompt/boss/caption, fire at enemies, take damage, 'shot showui' at set frames.
Env: LDS_MAP (default /Game/Maps/L_Sandbox), LDS_W, LDS_H (PIE window), LDS_TAG."""
import math
import os
import unreal

MAP = os.environ.get("LDS_MAP", "/Game/Maps/L_Sandbox")
RW, RH = int(os.environ.get("LDS_W", "1920")), int(os.environ.get("LDS_H", "1080"))
TAG = os.environ.get("LDS_TAG", "hud")
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(MAP)
ps = unreal.get_default_object(unreal.LevelEditorPlaySettings)
ps.set_editor_property("new_window_width", RW)
ps.set_editor_property("new_window_height", RH)
st = {"f": 0, "started": False, "t0": None, "quit": None, "h": None}
SHOTS = [150, 215, 330, 440, 470, 520, 700, 900, 1100, 1300, 1500]
ENEMY = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")
HUD = unreal.LDSHUDSubsystem


def aim(pc, pawn, e, dz=40):
    p = pawn.get_actor_location()
    d = e.get_actor_location() + unreal.Vector(0, 0, dz) - (p + unreal.Vector(0, 0, 60))
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))


def tick(_dt):
    st["f"] += 1
    f = st["f"]
    if not st["started"]:
        if f == 30:
            level_editor.editor_request_begin_play()
            st["started"] = True
        return
    if st["quit"] is not None:
        if f >= st["quit"]:
            unreal.unregister_slate_post_tick_callback(st["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    if st["t0"] is None:
        st["t0"] = f
    k = f - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    pawn = pc.get_controlled_pawn() if pc else None
    if k == 60:
        cmd("LDSWeapon give carbine")
        cmd("LDSWaves start")
    if k == 100:
        cmd("LDSWaves skip")
    if k == 300:
        cmd("LDSSpawn shambler 4 14")
        HUD.set_prompt(pc, "[F]  Open the door   400")
        HUD.set_boss_bar(pc, "The Rig", 0.72)
        HUD.show_caption(pc, "The Euclid Lodge", "Square and compass lie on the table", 6.0, False)
    if k == 460:
        HUD.set_boss_bar(pc, "The Rig", 0.55)
    if k == 1400:
        HUD.set_prompt(pc, "")
    enemies = [e for e in unreal.GameplayStatics.get_all_actors_of_class(world, ENEMY)]
    if 340 < k < 1300 and pawn and enemies and k % 8 == 0:
        live = enemies
        if live:
            p = pawn.get_actor_location()
            e = min(live, key=lambda e: (e.get_actor_location() - p).length())
            aim(pc, pawn, e)
            cmd("LDSWeapon fire")
    if k in SHOTS:
        cmd("shot showui")
        unreal.log(f"[hud] shot {k} enemies={len(enemies)}")
    if k == 1600:
        level_editor.editor_request_end_play()
        st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
