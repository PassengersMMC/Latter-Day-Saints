"""B-024: replace the stale RecastNavMesh saved in L_Valley (made for the old default agent) with one that matches Config/DefaultEngine.ini's
+SupportedAgents (radius 42, height 184). Self-driving, in the full editor (inside the editor lock):
  UnrealEditor.exe uproject "-ExecCmds=py <abs>/tools/unreal/fix_navdata.py" -nosplash -unattended -log=FixNav.txt
Deletes every RecastNavMesh / NavigationData actor in the persistent level, lets the nav system make the new one (a few editor ticks), saves."""
import unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
st = {"f": 0, "h": None, "phase": 0}
def navs():
    return [a for a in eas.get_all_level_actors() if "NavMesh" in a.get_class().get_name() and "Volume" not in a.get_class().get_name()]
def report(tag):
    for a in navs():
        try:
            ag = a.get_editor_property("nav_data_config")
            unreal.log(f"[fixnav] {tag}: {a.get_name()} agent radius {ag.get_editor_property('agent_radius')} height {ag.get_editor_property('agent_height')}")
        except Exception as e:
            unreal.log(f"[fixnav] {tag}: {a.get_name()} (agent unreadable: {e})")
    unreal.log(f"[fixnav] {tag}: {len(navs())} nav data actors")
def tick(_):
    st["f"] += 1
    try:
        if st["f"] == 20:
            les.load_level("/Game/Maps/L_Valley"); report("before")
        elif st["f"] == 40:
            for a in navs():
                unreal.log(f"[fixnav] destroying {a.get_name()}"); eas.destroy_actor(a)
            report("after delete")
        elif st["f"] == 400:
            report("after wait")
            ns = unreal.NavigationSystemV1.get_navigation_system(unreal.EditorLevelLibrary.get_editor_world())
            if not navs():
                unreal.log("[fixnav] no nav data made by the editor: the game spawns it at load (bAutoCreateNavigationData)")
            les.save_current_level()
            unreal.log("[fixnav] saved")
        elif st["f"] == 460:
            unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
    except Exception as e:
        unreal.log_error(f"[fixnav] error {e}")
        unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
st["h"] = unreal.register_slate_post_tick_callback(tick)
