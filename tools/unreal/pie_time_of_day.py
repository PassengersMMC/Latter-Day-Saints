"""PIE on L_Valley: drive survival waves 1-5 and watch the time-of-day cycle (docs/time_of_day.md).
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_time_of_day.py" -nosplash -unattended -log=TimeOfDay.txt
Logs "[LDSDay]" lines (phase changes, spawns per phase) and "Hook:" lines from LogLDSAtmos. Shots: tod_day_*, tod_afternoon_*, tod_night_*, tod_redsun_*
(each looking at the sun and away from it). Enemies are destroyed every few seconds so waves drain, except in the windows around a shot."""
import time
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "phase": "load", "h": None, "t0": None, "last_state": None, "seen": set(), "hold_until": 0, "last_kill": 0,
     "jobs": [], "wave_t": {}, "quit_at": None, "sunset_sent": set(), "skipped": set(), "lull_t": None}
SUN_YAW, AWAY_YAW = 20.0, 200.0


def log(msg):
    unreal.log("[TOD] " + msg)


def tick(_dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            level_editor.editor_request_begin_play()
            S["phase"] = "pie"
        return
    if S["phase"] == "quit":
        if S["f"] > S["qf"] + 60:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0) if world else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    now = time.time()
    if S["t0"] is None:
        S["t0"] = now
        S["setup"] = False
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    el = now - S["t0"]
    if not S["setup"] and el > 6:
        S["setup"] = True
        for c in ("god", "lds.Day.Log 1", "LDSAtmos auto", "LDSWaves start"):
            cmd(c)
        log("setup done")
    if not S["setup"]:
        return
    # run due jobs (time, fn)
    for j in list(S["jobs"]):
        if now >= j[0]:
            S["jobs"].remove(j)
            j[1]()
    dirs = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSWaveDirector)
    if not dirs:
        return
    d = dirs[0]
    wave, lull, phase = d.get_wave(), d.is_lull(), str(d.get_day_phase())
    st = (wave, lull, phase)
    if st != S["last_state"]:
        S["last_state"] = st
        log("t=%.0f wave=%d lull=%s phase=%s remaining=%d" % (el, wave, lull, phase, d.get_remaining()))
        S["wave_t"][st] = now

    def look(yaw):
        pc.set_control_rotation(unreal.Rotator(0.0, 3.0, yaw))   # roll, pitch, yaw

    def shot(tag):
        def run():
            cmd("HighResShot 1280x720 filename=tod_" + tag)
            log("shot " + tag + " (wave %d phase %s)" % (wave, phase))
        return run

    def shots(name, delay):
        if name in S["seen"]:
            return
        S["seen"].add(name)
        S["hold_until"] = max(S["hold_until"], now + delay + 12)
        S["jobs"].append((now + delay, lambda: look(SUN_YAW)))
        S["jobs"].append((now + delay + 1.5, shot(name + "_sun")))
        S["jobs"].append((now + delay + 4, lambda: look(AWAY_YAW)))
        S["jobs"].append((now + delay + 5.5, shot(name + "_away")))

    if lull:
        if wave == 0:
            shots("day", 9.0)
        if wave not in S["skipped"] and now > S["hold_until"] and (wave > 0 or "day" in S["seen"]):
            S["skipped"].add(wave)
            cmd("LDSWaves skip")
            log("skip lull after wave %d" % wave)
        if wave == 5 and now > S["hold_until"]:
            S["quit_at"] = S["quit_at"] or now + 6
    else:
        if wave == 1 and "AFTERNOON" in phase:
            shots("afternoon", 8.0)
        if wave == 2 and "AFTERNOON" in phase and 2 not in S["sunset_sent"] and now - S["wave_t"][st] > 5:
            S["sunset_sent"].add(2)
            S["hold_until"] = max(S["hold_until"], now + 30)
            cmd("LDSWaves sunset")
            S["jobs"].append((now + 17, lambda: None))
        if wave == 2 and "NIGHT" in phase:
            shots("night", 14.0)
        if wave == 5 and "RED_SUN" in phase:
            shots("redsun", 16.0)
        # drain the wave: destroy what is up every 4 s outside the shot windows
        if now > S["hold_until"] and now - S["last_kill"] > 4:
            S["last_kill"] = now
            n = 0
            for e in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSEnemy):
                e.destroy_actor()
                n += 1
            if n:
                log("destroyed %d enemies" % n)
    if S["quit_at"] and now > S["quit_at"] or el > 1100:
        log("done; quitting")
        level_editor.editor_request_end_play()
        S["phase"], S["qf"] = "quit", S["f"]


S["h"] = unreal.register_slate_post_tick_callback(tick)
