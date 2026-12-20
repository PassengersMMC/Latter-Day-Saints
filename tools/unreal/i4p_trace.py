"""PIE probe: from several town points, trace along rays and log the hit actor, mesh and materials ([i4trace]). Quits when done."""
import math, unreal
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "phase": "load", "k": 0, "h": None}
import math as _m
def _rays(pos, yaw, pts):
    out = []
    for (x, y) in pts:
        az = yaw - _m.degrees(_m.atan((x - 640) / 640.0))
        pit = _m.degrees(_m.atan((360 - y) / 640.0))
        out.append((az, pit))
    return pos, out
VIEWS = [_rays((37800, 1200, -2756), 90, [(50, 300), (150, 300), (250, 300), (350, 300), (200, 400), (100, 200)]),
         _rays((37800, 1200, -2756), 0, [(1000, 300), (1100, 300), (1200, 350), (1000, 200)]),
         _rays((39500, 1500, -2756), 0, [(1000, 300), (1100, 400), (1200, 300), (900, 250)])]
def tick(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            le.editor_request_begin_play(); S["phase"] = "pie"
        return
    w = ed.get_game_world()
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
    if pawn is None:
        return
    S["k"] += 1
    if S["k"] < 200:
        return
    if S["phase"] == "pie":
        for pos, rays in VIEWS:
            for az, pit in rays:
                yaw, off = az, 0
                a = math.radians(az)
                p0 = unreal.Vector(*pos)
                p1 = unreal.Vector(pos[0] + math.cos(a) * 4000, pos[1] + math.sin(a) * 4000, pos[2] + math.tan(math.radians(pit)) * 4000)
                hit = unreal.SystemLibrary.line_trace_single(w, p0, p1, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
                if isinstance(hit, tuple):
                    ok, hit = hit[0], hit[1]
                else:
                    ok = hit is not None
                if ok:
                    try:
                        tp = hit.to_tuple(); comp = [x for x in tp if isinstance(x, unreal.PrimitiveComponent)][0]; loc = tp[5]
                        mats = [m.get_name() if m else None for m in comp.get_materials()]
                        unreal.log(f"[i4trace] from {pos} yaw {yaw+off}: {comp.get_owner().get_name()} mesh {comp.static_mesh.get_name() if hasattr(comp,'static_mesh') and comp.static_mesh else None} mats {mats} at {loc.x:.0f},{loc.y:.0f},{loc.z:.0f}")
                    except Exception as e:
                        unreal.log(f"[i4trace] hit but {e}")
                else:
                    unreal.log(f"[i4trace] from {pos} yaw {yaw+off}: nothing")
        S["phase"] = "quit"; S["k"] = 0
    else:
        le.editor_request_end_play()
        if S["k"] > 100:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
S["h"] = unreal.register_slate_post_tick_callback(tick)
