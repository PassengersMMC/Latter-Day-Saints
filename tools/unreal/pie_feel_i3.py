"""Phase I3 feel and balance check, in PIE on the sandbox map. Look for '[i3]' and '[ttk]' lines in the log.
  1. [ttk]    LDSTtk through the real damage pipeline (health scaled per wave) for every weapon vs the common enemies.
  2. [recoil] carbine burst held for 2.4 s: control pitch/yaw each 0.2 s, then 2 s of recovery.
  3. [bob]    walk forward 3 s: camera height range and the footfalls (needs lds.Audio.Verbose 1).
  4. [enemy]  a ruffian walks in from 16 m: the telegraph light intensity during its swing, approach cue plays.
  5. [thunder] LDSAtmos Storm, then LDSAtmos flash 1.5: the flash and the thunder log lines.
Run: UnrealEditor.exe <uproject> "-ExecCmds=py <abs>/tools/unreal/pie_feel_i3.py" -nosplash -unattended -log=I3.txt  (editor lock!)
"""
import os
import unreal

MAP = os.environ.get("LDS_MAP", "/Game/Maps/L_Sandbox")
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(MAP)
st = {"f": 0, "started": False, "f0": None, "quit": None, "h": None, "phase": 0, "t0": 0.0, "zs": [], "last": -9}
V = unreal.Vector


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
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    now = unreal.GameplayStatics.get_time_seconds(world)
    ph = st["phase"]

    if ph == 0:
        if k < 40:
            return
        cmd("LDSState")
        for wave in (1, 10, 20):
            for en in ("shambler", "hound", "wisp", "brute", "ruffian", "bee"):
                cmd(f"LDSTtk all {en} {wave}")
        cmd("LDSTtk all brute 10 head")
        cmd("LDSTtk all shambler 10 head")
        st["phase"] = 1
        st["t0"] = now
        return

    if ph == 1:   # recoil
        rel = now - st["t0"]
        if "gun" not in st:
            st["gun"] = True
            cmd("LDSWeapon give carbine")
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0))
            cmd("LDSFire start")
            st["t0"] = now
            return
        if rel - st["last"] >= 0.2:
            st["last"] = rel
            r = pc.get_control_rotation()
            pitch = r.pitch if r.pitch < 180 else r.pitch - 360
            yaw = r.yaw if r.yaw < 180 else r.yaw - 360
            unreal.log(f"[i3][recoil] t={rel:.1f} pitch={pitch:.2f} yaw={yaw:.2f} firing={rel < 2.4}")
        if rel >= 2.4 and "stopped" not in st:
            st["stopped"] = True
            cmd("LDSFire stop")
        if rel >= 5.0:
            st["phase"] = 2
            st["t0"] = now
            st["last"] = -9
            cmd("lds.Audio.Verbose 1")
        return

    if ph == 2:   # walk
        rel = now - st["t0"]
        cam = pawn.get_component_by_class(unreal.CameraComponent)
        fwd = pawn.get_actor_forward_vector()
        pawn.add_movement_input(fwd, 1.0, False)
        if cam is not None and rel > 0.8:
            st["zs"].append(cam.get_editor_property("relative_location").z)
        if rel >= 4.0:
            zs = st["zs"]
            if zs:
                unreal.log(f"[i3][bob] camera z min={min(zs):.2f} max={max(zs):.2f} range={max(zs) - min(zs):.2f} cm over {len(zs)} frames, speed={pawn.get_velocity().length():.0f}")
            st["phase"] = 3
            st["t0"] = now
            cmd("LDSSpawn clear")
            cmd("LDSSpawn ruffian 1 16")
        return

    if ph == 3:   # ruffian
        rel = now - st["t0"]
        lights = []
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
            if "Ruffian" in a.get_class().get_name():
                c = a.get_component_by_class(unreal.PointLightComponent)
                if c is not None:
                    lights.append((c.get_editor_property("intensity"), (a.get_actor_location() - pawn.get_actor_location()).length() / 100))
        if lights and now - st["last"] >= 0.1:
            st["last"] = now
            i, d = lights[0]
            if i > 0.5 or int(rel * 10) % 10 == 0:
                unreal.log(f"[i3][enemy] t={rel:.1f} telegraph intensity={i:.0f} dist={d:.1f} m")
        if rel >= 14:
            cmd("LDSSpawn clear")
            cmd("lds.Audio.Verbose 0")
            st["phase"] = 4
            st["t0"] = now
            cmd("LDSAtmos Storm 0")
        return

    if ph == 4:   # thunder
        rel = now - st["t0"]
        if rel > 1.5 and "flash" not in st:
            st["flash"] = True
            cmd("LDSAtmos flash 1.5")
            cmd("lds.Audio.Verbose 1")
            unreal.log("[i3][thunder] flash triggered, thunder due in 1.5 s")
        if rel >= 6:
            level_editor.editor_request_end_play()
            st["quit"] = f + 60
        return


st["h"] = unreal.register_slate_post_tick_callback(tick)
