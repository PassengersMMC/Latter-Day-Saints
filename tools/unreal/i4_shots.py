"""Generic PIE shot runner for the I4 visual pass. Spec JSON path in env LDS_I4_SPEC:
  [{"name": "forge_a", "pos": [x,y,z], "look": [x,y] | "yaw": deg, "pitch": deg, "pre": ["LDSAtmos Afternoon 0", ...], "post": [...], "wait": 400}, ...]
Shots land in Saved/Screenshots/WindowsEditor/<name>.png. Logs [i4shot] lines. Quits when done."""
import json, math, os
import unreal

SPEC = json.load(open(os.environ["LDS_I4_SPEC"]))
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "k": 0, "phase": "load", "i": 0, "w": 0, "h": None}


def tick(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            le.editor_request_begin_play(); S["phase"] = "pie"
        return
    w = ed.get_game_world()
    if S["phase"] == "quit":
        S["k"] += 1
        if S["k"] > 120:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
        return
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    S["k"] += 1
    if S["k"] < 150:
        return
    sh = SPEC[S["i"]]
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
    if S["phase"] == "pie":
        for c in sh.get("early", []):
            cmd(c)
        if sh.get("nopos"):
            for c in sh.get("pre", []):
                cmd(c)
            S["phase"], S["w"] = "settle", 0
            return
        if "hism" in sh:
            # {"hism": "SM_FortMound0", "idx": 40, "yaw": deg, "dist": cm, "up": cm}: stand dist away from instance idx, looking at it
            tgt = None
            for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
                for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                    m = c.get_editor_property("static_mesh")
                    if m is not None and m.get_name() == sh["hism"] and c.get_instance_count() > sh.get("idx", 0):
                        tgt = c.get_instance_transform(sh.get("idx", 0), True).translation
                        break
                if tgt is not None:
                    break
            if tgt is None:
                unreal.log_warning(f"[i4shot] no hism {sh['hism']}")
                tgt = unreal.Vector(0, -7000, 0)
            yw = math.radians(sh.get("yaw", 0)); d = sh.get("dist", 250)
            sh["pos"] = [tgt.x - math.cos(yw) * d, tgt.y - math.sin(yw) * d, tgt.z + sh.get("up", 120)]
            sh["look3"] = (tgt.x, tgt.y, tgt.z + 20)
            unreal.log(f"[i4shot] hism {sh['hism']} idx {sh.get('idx', 0)} at {tgt}")
        if "actor" in sh:
            # {"actor": "LDSForge", "n": 0, "off": [fwd, right, up] in the actor's frame, "aim": [fwd, right, up]}
            acts = [a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor) if a.get_class().get_name() == sh["actor"]]
            if "num" in sh:
                acts = [a for a in acts if a.get_number() == sh["num"]]
            if not acts:
                unreal.log_warning(f"[i4shot] no actor {sh['actor']}")
                S["i"] += 1
                if S["i"] >= len(SPEC):
                    le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
                return
            a = acts[sh.get("n", 0)]
            loc, f, r = a.get_actor_location(), a.get_actor_forward_vector(), a.get_actor_right_vector()
            unreal.log(f"[i4shot] {sh['actor']} at {loc} fwd {f}")
            def at(o):
                return (loc.x + f.x * o[0] + r.x * o[1], loc.y + f.y * o[0] + r.y * o[1], loc.z + o[2])
            sh["pos"] = list(at(sh["off"]))
            sh["look3"] = at(sh.get("aim", [0, 0, 60]))
        x, y, z = sh["pos"]
        pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        if "look3" in sh:
            lx, ly, lz = sh["look3"]
            d = math.hypot(lx - x, ly - y)
            yaw = math.degrees(math.atan2(ly - y, lx - x))
            sh["pitch"] = math.degrees(math.atan2(lz - (z + 64), d))
        elif "look" in sh:
            yaw = math.degrees(math.atan2(sh["look"][1] - y, sh["look"][0] - x))
        else:
            yaw = sh.get("yaw", 0)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=sh.get("pitch", -3), yaw=yaw))
        for c in sh.get("pre", []):
            cmd(c)
        S["phase"], S["w"] = "settle", 0
    elif S["phase"] == "settle":
        S["w"] += 1
        n = sh.get("wait", 400)
        if sh.get("face") and S["w"] == 150:
            f = sh["face"]   # {"actor": "LDSDegreeStone", "num": 5, "up": 90}
            acts = [a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor) if a.get_class().get_name() == f["actor"]]
            if "num" in f:
                acts = [a for a in acts if a.get_number() == f["num"]]
            if acts and f.get("dist"):
                a0 = acts[0]; fw = a0.get_actor_forward_vector(); l0 = a0.get_actor_location(); p1 = pawn.get_actor_location()
                pawn.set_actor_location(unreal.Vector(l0.x + fw.x * f["dist"], l0.y + fw.y * f["dist"], p1.z + 40), False, True)
            if acts:
                t, p0 = acts[0].get_actor_location(), pawn.get_actor_location()
                yaw = math.degrees(math.atan2(t.y - p0.y, t.x - p0.x))
                pit = math.degrees(math.atan2(t.z + f.get("up", 90) - (p0.z + 64), math.hypot(t.x - p0.x, t.y - p0.y)))
                pc.set_control_rotation(unreal.Rotator(roll=0, pitch=pit, yaw=yaw))
                unreal.log(f"[i4shot] face {f['actor']} dist {math.hypot(t.x - p0.x, t.y - p0.y):.0f} pawn {p0}")
        if sh.get("turn") and S["w"] == n - 30:
            r0 = pc.get_control_rotation()
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=sh["turn"][0], yaw=r0.yaw + sh["turn"][1]))
        if S["w"] == n - 60:
            for c in sh.get("post", []):
                cmd(c)
        if S["w"] == n:
            cmd(f"HighResShot 1280x720 filename={sh['name']}")
            unreal.log(f"[i4shot] {sh['name']} at {pawn.get_actor_location()}")
        if S["w"] == n + 60:
            S["i"] += 1
            if S["i"] >= len(SPEC):
                le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
            else:
                S["phase"] = "pie"


S["h"] = unreal.register_slate_post_tick_callback(tick)
