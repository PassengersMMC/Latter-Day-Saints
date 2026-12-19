"""Nav diagnosis: landscape nav properties, traces, rebuild experiment."""
import unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
les.load_level("/Game/Maps/L_Valley")
V = unreal.Vector
st = {"f": 0, "k": 0, "h": None, "q": None}
def probe(w, tag):
    for (x, y, z) in ((260, -1350, -300), (2500, 2500, -300), (38000, 1200, -2900), (45000, -2000, -2900), (41000, 3000, -2900)):
        r = unreal.NavigationSystemV1.project_point_to_navigation(w, V(x, y, z), None, None, V(300, 300, 4000))
        unreal.log(f"[nav] {tag} project ({x},{y}): {r}")
def tick(_):
    try:
        tick2(_)
    except Exception as e:
        unreal.log_error(f"[nav] probe error {e}")
        unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
def tick2(_):
    st["f"] += 1
    if st["f"] == 30:
        les.editor_request_begin_play()
    if st["q"] is not None:
        if st["f"] >= st["q"]:
            unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
        return
    w = ues.get_game_world()
    if not w:
        return
    st["k"] += 1; k = st["k"]
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    if k == 300:
        for L in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.LandscapeProxy):
            props = {}
            for n in ("can_ever_affect_navigation", "collision_mip_level", "simple_collision_mip_level", "navigation_geometry_gathering_mode", "use_landscape_for_nav", "collision_thickness", "has_navigation_relevant_data"):
                try: props[n] = L.get_editor_property(n)
                except Exception as e: props[n] = "n/a"
            unreal.log(f"[nav] landscape {L.get_name()} level={L.get_level().get_outermost().get_name()} loc={L.get_actor_location()} {props}")
            comps = L.get_components_by_class(unreal.LandscapeHeightfieldCollisionComponent) if hasattr(unreal, "LandscapeHeightfieldCollisionComponent") else []
            unreal.log(f"[nav] heightfield comps {len(comps)}")
            if comps:
                c = comps[0]
                for n in ("can_ever_affect_navigation", "collision_enabled", "navigation_relevant", "dynamic_obstacle"):
                    try: unreal.log(f"[nav]   comp.{n} = {c.get_editor_property(n)}")
                    except Exception: pass
        for nv in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.NavMeshBoundsVolume):
            unreal.log(f"[nav] volume {nv.get_actor_label()} lvl={nv.get_level().get_outermost().get_name()} loc={nv.get_actor_location()} bounds={nv.get_actor_bounds(False)}")
        for nd in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.load_class(None, "/Script/NavigationSystem.RecastNavMesh")):
            unreal.log(f"[nav] recast {nd.get_name()} lvl={nd.get_level().get_outermost().get_name()} loc={nd.get_actor_location()}")
            for n in ("runtime_generation", "tile_size_uu", "cell_size", "cell_height", "agent_radius", "agent_height", "agent_max_step_height", "agent_max_slope", "max_simultaneous_tile_generation_jobs_count", "tile_pool_size", "heuristic_scale", "default_draw_distance", "force_rebuild_on_load", "use_voxel_cache"):
                try: unreal.log(f"[nav]   {n} = {nd.get_editor_property(n)}")
                except Exception: pass
        probe(w, "k300")
        # trace down at a woods point for what is there
        for (x, y) in ((260, -1350), (2500, 2500)):
            hit = unreal.SystemLibrary.line_trace_single(w, V(x, y, 3000), V(x, y, -9000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            unreal.log(f"[nav] trace ({x},{y}) -> {hit}")
    if k == 320:
        unreal.SystemLibrary.execute_console_command(w, "RebuildNavigation", pc)
    if k in (340, 500, 800):
        probe(w, f"k{k}")
    if k == 801:
        unreal.SystemLibrary.execute_console_command(w, "RebuildNavigation", pc)
    if k in (1000, 1400):
        probe(w, f"k{k}")
    if k == 1401:
        les.editor_request_end_play(); st["q"] = st["f"] + 60
st["h"] = unreal.register_slate_post_tick_callback(tick)
