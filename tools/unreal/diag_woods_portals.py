import unreal
st = {"f": 0, "ph": 0}
def tick(_dt):
    st["f"] += 1
    try:
        if st["ph"] == 0 and st["f"] >= 5:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Woods"); st["ph"], st["at"] = 1, st["f"] + 240
        elif st["ph"] == 1 and st["f"] >= st["at"]:
            w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LDSPortal):
                l = a.get_actor_location()
                unreal.log(f"[diag] portal {a.get_actor_label()} id={a.get_editor_property('portal_id')} dest={a.get_editor_property('dest_map')} at {l.x:.0f},{l.y:.0f},{l.z:.0f} yaw {a.get_actor_rotation().yaw:.0f}")
            for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PlayerStart):
                l = a.get_actor_location(); unreal.log(f"[diag] start {l.x:.0f},{l.y:.0f},{l.z:.0f}")
            unreal.log("[diag] done"); unreal.SystemLibrary.quit_editor()
    except Exception as e:
        unreal.log_error(f"[diag] {e}"); unreal.SystemLibrary.quit_editor()
unreal.register_slate_post_tick_callback(tick)
