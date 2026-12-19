"""PIE enemy check: spawn one type in front of the player (LDSSpawn), film it from the side while it rises, closes in,
attacks, flinches and dies (LDSSpawn hurt).

Run through tools/unreal/run_pie_enemies.sh (it holds Saved/.editor_lock), or by hand:
  LDS_ENEMY=hound LDS_COUNT=3 LDS_TAG=hound  UnrealEditor.exe <uproject> "-ExecCmds=py <this file>" -nosplash -unattended -log=Name.txt
Env: LDS_ENEMY type, LDS_COUNT (1), LDS_DIST metres (14), LDS_MAP (/Game/Maps/L_Sandbox), LDS_TAG (screenshot prefix),
     LDS_FOV (60), LDS_TIMES "0.5,1.5,3,..." game seconds after the spawn for screenshots, LDS_HURT_AT / LDS_KILL_AT (seconds),
     LDS_POSE=<n> to hold lds.enemy.Pose n instead of fighting (1 aim, 2 idle, 3 attack, 4 run, 5 walk), LDS_ORIGIN "x,y,z" to move the player first.
Screenshots land in Saved/Screenshots/WindowsEditor/<tag>_<seconds>.png.
"""
import math
import os
import unreal

ENEMY = os.environ.get("LDS_ENEMY", "hound")
COUNT = os.environ.get("LDS_COUNT", "1")
DIST = float(os.environ.get("LDS_DIST", "14"))
MAP = os.environ.get("LDS_MAP", "/Game/Maps/L_Sandbox")
TAG = os.environ.get("LDS_TAG", ENEMY)
FOV = os.environ.get("LDS_FOV", "60")
TIMES = [float(x) for x in os.environ.get("LDS_TIMES", "0.5,1.5,3,5,7,9").split(",")]
HURT_AT = float(os.environ.get("LDS_HURT_AT", "10.5"))
KILL_AT = float(os.environ.get("LDS_KILL_AT", "11.5"))
END_AT = float(os.environ.get("LDS_END_AT", "16"))
POSE = os.environ.get("LDS_POSE", "")
ORIGIN = os.environ.get("LDS_ORIGIN", "")

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(MAP)
st = {"f": 0, "started": False, "f0": None, "quit": None, "h": None, "t_spawn": None, "cam": None, "done": set(), "lastlog": -9}
BASE = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")


def observe(pc, pawn, enemies, world):
    """Park a camera beside the action, looking at the middle between the player and the nearest enemy."""
    if st["cam"] is None:
        cams = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)
        if not cams:
            return
        st["cam"] = cams[0]
        pc.set_view_target_with_blend(st["cam"], 0.0)
    if not enemies or not pawn:
        return
    p = pawn.get_actor_location()
    e = min(enemies, key=lambda e: (e.get_actor_location() - p).length())
    el = e.get_actor_location()
    d = unreal.Vector(el.x - p.x, el.y - p.y, 0)
    n = max(d.length(), 1.0)
    d = unreal.Vector(d.x / n, d.y / n, 0)
    side = unreal.Vector(-d.y, d.x, 0)
    mid = unreal.Vector((p.x + el.x) / 2, (p.y + el.y) / 2, p.z + 30)
    dist = max(550.0, n * 0.55 + 250)
    cam = unreal.Vector(mid.x + side.x * dist, mid.y + side.y * dist, mid.z + 110)
    v = mid - cam
    yaw = math.degrees(math.atan2(v.y, v.x))
    pitch = math.degrees(math.atan2(v.z, math.hypot(v.x, v.y)))
    st["cam"].set_actor_location_and_rotation(cam, unreal.Rotator(roll=0, pitch=pitch, yaw=yaw), False, False)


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
    if st["f0"] is None:
        st["f0"] = f
    k = f - st["f0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    pawn = pc.get_controlled_pawn() if pc else None
    now = unreal.GameplayStatics.get_time_seconds(world)

    if k == 20:
        cmd("fov " + FOV)
        cmd("summon CameraActor")
        if ORIGIN and pawn:
            x, y, z = [float(v) for v in ORIGIN.split(",")]
            pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0))
    if k == 30:
        cmd(f"LDSSpawn {ENEMY} {COUNT} {DIST}")
        st["t_spawn"] = now
        if POSE:
            cmd("lds.enemy.Pose " + POSE)
    if st["t_spawn"] is None:
        return
    t = now - st["t_spawn"]
    enemies = [e for e in unreal.GameplayStatics.get_all_actors_of_class(world, BASE)]
    observe(pc, pawn, enemies, world)
    if t - st["lastlog"] >= 1.0 and pawn:
        st["lastlog"] = t
        p = pawn.get_actor_location()
        ds = sorted((e.get_actor_location() - p).length() / 100 for e in enemies)
        unreal.log(f"[enemies] t={t:.1f} n={len(enemies)} near={[round(x, 1) for x in ds[:4]]}")
    for ts in TIMES:
        if t >= ts and ts not in st["done"]:
            st["done"].add(ts)
            cmd(f"HighResShot 1280x720 filename={TAG}_t{int(ts*10):03d}")
            unreal.log(f"[enemies] shot {TAG}_t{int(ts*10):03d}")
    if not POSE:
        if t >= HURT_AT and "hurt" not in st["done"]:
            st["done"].add("hurt")
            cmd("LDSSpawn hurt 12")
            unreal.log("[enemies] hurt 12")
        if t >= KILL_AT and "kill" not in st["done"]:
            st["done"].add("kill")
            cmd("LDSSpawn hurt 99999")
            unreal.log("[enemies] hurt 99999")
    if t >= END_AT:
        level_editor.editor_request_end_play()
        st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
