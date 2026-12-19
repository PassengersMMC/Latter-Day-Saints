"""PIE navmesh probe: coverage screenshots (show Navigation from above), project/path tests. LDS_NAV_OUT = output dir.
Run: UnrealEditor.exe uproject "-ExecCmds=py <abs>/tools/unreal/pie_nav.py" -nosplash -unattended -log=Nav.txt (inside the editor lock)."""
import os, unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
les.load_level("/Game/Maps/L_Valley")
V = unreal.Vector
st = {"f": 0, "k": 0, "h": None, "q": None, "shot": 0}
SPAWN = (260, -1350)
WOODS = [(300, -6300), (5800, 0), (2500, 2500), (-2500, -3000), (1500, -1500), (-1000, 1500), (3000, -2500), (700, 3500)]
TOWN = [(38000, 1200), (45000, -2000), (41000, 3000), (46000, 3000), (36500, -3000), (43000, 0)]
SHOTS = [("woods", (400, 200, 6500)), ("town", (42000, 0, 5500))]  # camera Z from the pawn; first shot hides meshes to see the navmesh
def z_probe(w, x, y):
    r = unreal.NavigationSystemV1.project_point_to_navigation(w, V(x, y, -300 if x < 20000 else -2900), None, None, V(300, 300, 4000))
    return r
def tick(_):
    try:
        tick2(_)
    except Exception as e:
        unreal.log_error(f'[nav] probe error {e}')
        unreal.unregister_slate_post_tick_callback(st['h']); unreal.SystemLibrary.quit_editor()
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
    pawn = pc.get_controlled_pawn() if pc else None
    if k == 2:
        unreal.SystemLibrary.execute_console_command(w, "stat none", pc)
    if k == int(os.environ.get("LDS_NAV_WAIT", "500")):
        navs = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.load_class(None, "/Script/NavigationSystem.RecastNavMesh"))
        ns = unreal.NavigationSystemV1.get_navigation_system(w)
        unreal.log(f"[nav] recast={len(navs)} building={ns.is_navigation_being_built(w)}")
        for name, pts in (("woods", WOODS), ("town", TOWN)):
            for (x, y) in pts:
                unreal.log(f"[nav] project {name} ({x},{y}): {z_probe(w, x, y)}")
        for name, a, bs in (("woods", SPAWN, WOODS), ("town", TOWN[0], TOWN[1:])):
            za = z_probe(w, *a)
            for b in bs:
                zb = z_probe(w, *b)
                if za is None or zb is None:
                    unreal.log(f"[nav] path {name} {a}->{b}: endpoint off navmesh"); continue
                p = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, za, zb)
                pts = p.path_points if p else []
                straight = ((a[0]-b[0])**2 + (a[1]-b[1])**2) ** 0.5
                unreal.log(f"[nav] path {name} {a}->{b}: valid={bool(p and p.is_valid())} partial={p.is_partial() if p else None} pts={len(pts)} len={p.get_path_length() if p else 0:.0f} straight={straight:.0f}")
    if k >= 520 and st["shot"] < len(SHOTS) * 3:
        i = st["shot"] // 3; sub = st["shot"] % 3; name, loc = SHOTS[i]
        if sub == 0 and pawn:
            pawn.set_actor_location(V(*loc), False, False)
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-89.9, yaw=0))
            if i == 0:
                for c in ("show Navigation", "show SkeletalMeshes", "show Foliage", "show StaticMeshes", "LDSBreach list"):
                    unreal.SystemLibrary.execute_console_command(w, c, pc)
            elif i == 1:
                unreal.SystemLibrary.execute_console_command(w, "show StaticMeshes", pc)
            st["wait"] = k + 60
        elif sub == 1 and k >= st["wait"]:
            unreal.SystemLibrary.execute_console_command(w, f"HighResShot 1600x1000 filename=nav_{name}", pc)
            st["wait"] = k + 60
        elif sub == 2 and k >= st["wait"]:
            pass
        else:
            return
        st["shot"] += 1
    elif st["shot"] >= len(SHOTS) * 3 and k > 900:
        les.editor_request_end_play(); st["q"] = st["f"] + 60
st["h"] = unreal.register_slate_post_tick_callback(tick)
