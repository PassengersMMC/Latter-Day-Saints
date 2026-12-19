"""PIE check that the ambience spawns and its audio components are playing, then fires a few one-shots through ULDSSound.
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/audio/pie_audio_check.py" -nosplash -unattended -log=AudioPie.txt
Look for '[audiocheck]' lines. The editor quits when done.
"""
import unreal

MAP = "/Game/Maps/L_Valley"
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
state = {"frame": 0, "started": False, "handle": None, "quit_at": None, "done": False}
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def tick(_dt):
    state["frame"] += 1
    if not state["started"]:
        if state["frame"] == 60:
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
    state.setdefault("t0", state["frame"])
    if state["frame"] - state["t0"] < 400 or state["done"]:
        return
    state["done"] = True
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSAmbienceActor)
    unreal.log("[audiocheck] ambience actors: %d" % len(actors))
    for a in actors:
        for nm in ("woods_loop", "town_loop"):
            c = a.get_editor_property(nm)
            unreal.log("[audiocheck] %s playing=%s volume_mult=%.3f sound=%s" % (nm, c.is_playing(), c.volume_multiplier, c.sound.get_name() if c.sound else None))
        unreal.log("[audiocheck] town_blend=%.3f" % a.get_editor_property("town_blend"))
    loc = unreal.Vector(0, 0, 200)
    for fam in (unreal.LDSGunFamily.PISTOL, unreal.LDSGunFamily.SHOTGUN, unreal.LDSGunFamily.ROCKET):
        unreal.LDSSound.play_gunshot(world, fam, loc, 1.0)
    unreal.LDSSound.play_enemy_sound(world, unreal.LDSEnemySound.ZOUAVE, unreal.LDSEnemyEvent.ALERT, loc, 1.0)
    unreal.LDSSound.play_ui(world, "hit", 1.0)
    unreal.LDSSound.play_footstep(world, unreal.LDSSurface.DIRT, loc, True)
    unreal.log("[audiocheck] one-shots dispatched")
    level_editor.editor_request_end_play()
    state["quit_at"] = state["frame"] + 90


state["handle"] = unreal.register_slate_post_tick_callback(tick)
