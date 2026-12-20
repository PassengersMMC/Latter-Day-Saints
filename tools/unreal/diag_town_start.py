import unreal
st = {"f": 0, "ph": 0}
def tick(_dt):
    st["f"] += 1
    try:
        if st["ph"] == 0 and st["f"] >= 5:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Town"); st["ph"], st["at"] = 1, st["f"] + 240
        elif st["ph"] == 1 and st["f"] >= st["at"]:
            w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            for z in (-2950, -2850, -2700):
                for (dx, dy) in ((-1, 0), (1, 0), (0, 1), (0, -1)):
                    t = unreal.SystemLibrary.line_trace_multi(w, unreal.Vector(42000, 1150, z), unreal.Vector(42000 + dx * 1500, 1150 + dy * 1500, z), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
                    h = t[-1] if isinstance(t, tuple) else t
                    unreal.log(f"[diag] z={z} dir={(dx, dy)} hits " + str([(round(r.to_tuple()[5].x), round(r.to_tuple()[5].y), r.to_tuple()[9].get_name()) for r in (h or [])][:3]))
            unreal.log("[diag] done"); unreal.SystemLibrary.quit_editor()
    except Exception as e:
        unreal.log_error(f"[diag] {e}"); unreal.SystemLibrary.quit_editor()
unreal.register_slate_post_tick_callback(tick)
