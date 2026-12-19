"""PIE gate + town chase test. Phase A: survival from the fort centre, log breach planks and enemy distances every 5 s.
Phase B: pawn to the town street, LDSSpawn zouave 5 30, log distances. Logs lines tagged [gate]."""
import unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
les.load_level("/Game/Maps/L_Valley")
V = unreal.Vector
st = {"f": 0, "k": 0, "h": None, "q": None}
def cmd(w, pc, c): unreal.SystemLibrary.execute_console_command(w, c, pc)
def report(w, pawn, tag):
    ps = pawn.get_actor_location()
    es = [e for e in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LDSEnemy) if not e.is_dead()]
    ds = sorted(round((e.get_actor_location() - ps).length() / 100) for e in es)
    unreal.log(f"[gate] {tag} enemies={len(es)} dist_m={ds}")
def tick(_):
    try: tick2(_)
    except Exception as e:
        unreal.log_error(f"[gate] error {e}"); unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
def tick2(_):
    st["f"] += 1
    if st["f"] == 30: les.editor_request_begin_play()
    if st["q"] is not None:
        if st["f"] >= st["q"]: unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
        return
    w = ues.get_game_world()
    if not w: return
    pc = unreal.GameplayStatics.get_player_controller(w, 0); pawn = pc.get_controlled_pawn() if pc else None
    if not pawn: return
    st["k"] += 1; k = st["k"]
    if k == 200:
        cmd(w, pc, "LDSWaves start"); cmd(w, pc, "LDSWaves skip"); unreal.log("[gate] waves started")
    if 200 < k < 1500 and k % 300 == 0:
        report(w, pawn, f"A k={k}")
        if k % 900 == 0: cmd(w, pc, "LDSBreach list")
    if k == 1500:
        for e in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LDSEnemy): e.destroy_actor()
        cmd(w, pc, "LDSBreach list")
        pawn.set_actor_location(V(37800, 1200, -2830), False, False); unreal.log("[gate] to town")
    if k == 1560: cmd(w, pc, "LDSSpawn zouave 5 30")
    if 1560 < k < 2600 and k % 240 == 0: report(w, pawn, f"B k={k}")
    if k == 2600: les.editor_request_end_play(); st["q"] = st["f"] + 60
st["h"] = unreal.register_slate_post_tick_callback(tick)
