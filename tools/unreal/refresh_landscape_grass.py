"""Re-assign each map's landscape material (L_Woods, L_Town) so the landscape picks up the material's grass types, and save.
A landscape caches its grass types when its material is set; editing M_ValleyGround elsewhere doesn't refresh them.
Full editor: UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/refresh_landscape_grass.py" -nosplash -unattended"""
import unreal

MAPS = ("/Game/Maps/L_Woods", "/Game/Maps/L_Town")
st = {"f": 0, "i": 0}


def tick(_):
    st["f"] += 1
    if st["f"] % 20:
        return
    if st["i"] >= len(MAPS):
        unreal.unregister_slate_post_tick_callback(st["h"])
        unreal.SystemLibrary.quit_editor()
        return
    m = MAPS[st["i"]]
    st["i"] += 1
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(m)
        for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
            if isinstance(a, unreal.LandscapeProxy):
                mat = a.get_editor_property("landscape_material")
                a.modify()
                a.set_editor_property("landscape_material", None)
                a.set_editor_property("landscape_material", mat)
                unreal.log_warning(f"[lsg] {m}: {a.get_actor_label()} material re-set")
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    except Exception as e:  # noqa: BLE001
        unreal.log_error(f"[lsg] {m}: {e}")


st["h"] = unreal.register_slate_post_tick_callback(tick)
