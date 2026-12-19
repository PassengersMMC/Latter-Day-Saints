"""PIE check for P3c: forge level-ups raise damage, finishes show on the gun, drops and the gavel nuke work.
Run with the full editor: UnrealEditor.exe <uproject> "-ExecCmds=py <this>" -nosplash -unattended -log=P3c.txt"""
import math
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
st = {"f": 0, "started": False, "t0": None, "quit": None, "h": None}
ENEMY = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")
FORGE = unreal.load_class(None, "/Script/LatterDaySaints.LDSForge")
DROP = unreal.load_class(None, "/Script/LatterDaySaints.LDSDrop")


def L(m):
    unreal.log(f"[p3c] {m}")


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
    pawn = pc.get_controlled_pawn() if pc else None
    if not pawn:
        return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    ps = pc.player_state
    shop = ps.get_component_by_class(unreal.LDSShopComponent) if ps else None
    forges = unreal.GameplayStatics.get_all_actors_of_class(world, FORGE)

    def face(target_loc):
        p = pawn.get_actor_location()
        d = target_loc - p
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))

    if k == 100:
        cmd("LDSWaves start")
        cmd("LDSPoints 50000")
        L(f"forges={len(forges)}")
    if k == 140 and forges:
        fg = forges[0]
        loc = fg.get_actor_location()
        fwd = fg.get_actor_forward_vector()
        L(f"forge at {loc} fwd {fwd}")
        pawn.set_actor_location(loc + fwd * 130 + unreal.Vector(0, 0, 100), False, True)
        face(loc + unreal.Vector(0, 0, 90))
    if forges and k in (141, 200, 260, 320, 380, 440):
        face(forges[0].get_actor_location() + unreal.Vector(0, 0, 90))
    if k == 200:
        cmd("shot showui filename=p3c_prompt")
    if k == 240 or k in (300, 360):
        key = "carbine"
        before = shop.get_forge_damage_multiplier(key) if shop else None
        cmd("LDSUse")
        L(f"use: dmgmult before={before} points={ps.get_points()}")
    if k in (250, 310, 370):
        L(f"forge level={shop.get_forge_level('carbine')} dmg={shop.get_forge_damage_multiplier('carbine')} mag={shop.get_forge_magazine_multiplier('carbine')} points={ps.get_points()}")
    if k == 270:
        cmd("shot showui filename=p3c_forge1")
    if k == 400:
        cmd("LDSFinish 7")
    if k == 430:
        cmd("shot showui filename=p3c_finish7")
    if k == 440:
        cmd("LDSFinish 10")
    if k == 470:
        cmd("shot showui filename=p3c_finish10")
    if k == 480:
        cmd("LDSFinish -1")
    # drops
    if k == 490:
        pawn.set_actor_location(unreal.Vector(42000, 1200, forges[0].get_actor_location().z + 100), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-8, yaw=0))
    if k == 500:
        cmd("LDSDrop double")
        cmd("LDSDrop honey")
    if k == 540:
        cmd("shot showui filename=p3c_drops")
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-8, yaw=0))
        cmd("LDSDrop relic 3")
    if k == 580:
        cmd("shot showui filename=p3c_relic")
    if k == 600:
        cmd("LDSSpawn zouave 5 10")
        cmd("LDSDrop nuke")
    if k == 700:
        drops = unreal.GameplayStatics.get_all_actors_of_class(world, DROP)
        enemies = [e for e in unreal.GameplayStatics.get_all_actors_of_class(world, ENEMY) if not e.is_dead()]
        L(f"drops={len(drops)} live enemies before nuke={len(enemies)} points={ps.get_points()}")
        for d in drops:
            if d.kind == unreal.LDSDropKind.GAVEL:
                pawn.set_actor_location(d.get_actor_location(), False, True)
    if k == 760:
        enemies = [e for e in unreal.GameplayStatics.get_all_actors_of_class(world, ENEMY) if not e.is_dead()]
        L(f"live enemies after nuke={len(enemies)} points={ps.get_points()}")
        cmd("shot showui filename=p3c_nuke")
    if k == 800:
        level_editor.editor_request_end_play()
        st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
