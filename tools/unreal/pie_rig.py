"""PIE: spawn the Rig in front of the player, shoot its armour and its eyes, trigger each attack, frenzy, kill. Screenshots rig_*.
Usage: -ExecCmds="py <abs>/pie_rig.py"  (set RIG_MAP via the MAP env var: L_Sandbox default, or L_Valley)."""
import math
import os
import unreal

MAP = os.environ.get("RIG_MAP", "L_Sandbox")
TAG = os.environ.get("RIG_TAG", "sb")
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/" + MAP)
BOSS = unreal.load_class(None, "/Script/LatterDaySaints.LDSRigBoss")
st = {"f": 0, "started": False, "t0": None, "quit": None, "h": None, "aim": None, "fire": False, "done": set(), "nextfire": 0}


def boss_of(world):
    a = unreal.GameplayStatics.get_all_actors_of_class(world, BOSS)
    return a[0] if a else None


def eye(boss, name):
    for c in boss.get_components_by_class(unreal.SphereComponent):
        if c.get_name() == name:
            return c.get_world_location()
    return None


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
        st["t0"] = unreal.GameplayStatics.get_time_seconds(world)
    t = unreal.GameplayStatics.get_time_seconds(world) - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    boss = boss_of(world)

    def once(key, at, fn):
        if t >= at and key not in st["done"]:
            st["done"].add(key)
            unreal.log(f"[rigtest] t={t:.1f} {key}")
            fn()

    def shot(name):
        cmd(f"HighResShot 1280x720 filename=rig_{TAG}_{name}")

    def aim(target):
        st["aim"] = target

    # aiming
    if pawn and boss and st["aim"]:
        loc, rot = pc.get_actor_eyes_view_point()
        if st["aim"] == "body":
            p = boss.get_actor_location() + unreal.Vector(0, 0, 135)
        elif st["aim"] == "eye":
            p = eye(boss, "eye_l")
        else:
            p = boss.get_actor_location() + unreal.Vector(0, 0, 40)
        if st["aim"] == "down":
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-55, yaw=pc.get_control_rotation().yaw))
            p = None
        if p is not None:
            d = p - loc
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))
    if st["fire"] and t >= st["nextfire"]:
        st["nextfire"] = t + 0.25
        cmd("LDSWeapon fire")

    if int(t * 0.5) != st.get("lastheal") and t > 2:
        st["lastheal"] = int(t * 0.5)
        if "noheal" not in st:
            cmd("LDSRig heal")
    once("setup", 2, lambda: (cmd("LDSWeapon give carbine"), cmd("LDSRig spawn 2200"), cmd("show SkeletalMeshes"), cmd("fov 45")))
    once("look", 5, lambda: aim("look"))
    once("shot_front", 7, lambda: shot("front"))
    once("status0", 7.5, lambda: cmd("LDSRig status"))
    once("fire_body", 8, lambda: (aim("body"), st.update(fire=True)))
    once("status1", 13, lambda: (st.update(fire=False), cmd("LDSRig status")))
    once("fire_eye", 14, lambda: (aim("eye"), st.update(fire=True)))
    once("shot_eye", 15.5, lambda: shot("eyeaim"))
    once("status2", 20, lambda: (st.update(fire=False), cmd("LDSRig status")))
    once("shock", 21, lambda: (aim("look"), cmd("LDSRig attack shock")))
    once("shot_shock1", 21.5, lambda: shot("shock1"))
    once("shot_shock2", 22.0, lambda: shot("shock2"))
    once("strike", 24, lambda: cmd("LDSRig attack strike"))
    once("down", 24.5, lambda: aim("down"))
    once("shot_strike1", 25.0, lambda: shot("strike1"))
    once("shot_strike2", 26.0, lambda: shot("strike2"))
    once("shot_strike3", 26.2, lambda: shot("strike3"))
    once("up", 27, lambda: aim("look"))
    once("fireballs", 28, lambda: cmd("LDSRig attack fire"))
    once("shot_fb", 28.7, lambda: shot("fireballs"))
    once("status5", 31, lambda: cmd("LDSRig status"))
    once("frenzy", 32, lambda: cmd("LDSRig frenzy"))
    once("shot_frenzy", 34, lambda: shot("frenzy"))
    once("status6", 34.5, lambda: cmd("LDSRig status"))
    once("kill", 36, lambda: (cmd("LDSRig hp 0.004"), aim("eye"), st.update(fire=True), st.update(noheal=1)))
    once("shot_k1", 37.0, lambda: shot("death1"))
    once("shot_k2", 37.8, lambda: shot("death2"))
    once("shot_k3", 38.6, lambda: shot("death3"))
    once("shot_k4", 39.8, lambda: shot("death4"))
    once("status7", 42.5, lambda: cmd("LDSRig status"))
    if t > 44:
        level_editor.editor_request_end_play()
        st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
