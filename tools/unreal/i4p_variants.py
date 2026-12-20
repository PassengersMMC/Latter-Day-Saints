"""PIE: shoot the town view with one wall material's parameters varied (not saved). Shots: i4pv_<variant>. Quits when done."""
import math, unreal
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
mel = unreal.MaterialEditingLibrary
le.load_level("/Game/Maps/L_Valley")
MAT = "/Game/Imported/BrowserGame/Town/chapmanville/Materials/M30_MeshStandard_proc"
POS, YAW = (37800, 1200, -2820), 90
S = {"f": 0, "phase": "load", "k": 0, "i": 0, "w": 0, "h": None, "mi": None}
WHITE = "/Engine/EngineResources/WhiteSquareTexture"; FLAT = "/Engine/EngineMaterials/DefaultNormal"
def variants(mi):
    def tex(n, p): mel.set_material_instance_texture_parameter_value(mi, n, unreal.load_asset(p))
    return [("base", lambda: None), ("noocc", lambda: tex("OcclusionTexture", WHITE)), ("flatnormal", lambda: tex("NormalTexture", FLAT)),
            ("nomr", lambda: tex("MetallicRoughnessTexture", WHITE)), ("whitebase", lambda: tex("BaseColorTexture", WHITE))]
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
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
    if S["mi"] is None:
        S["mi"] = unreal.load_asset(MAT); S["vars"] = variants(S["mi"])
    if S["phase"] == "pie":
        pawn.set_actor_location(unreal.Vector(*POS), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-4, yaw=YAW))
        cmd("LDSAtmos Afternoon 0")
        S["vars"][S["i"]][1]()
        S["phase"], S["w"] = "settle", 0
    elif S["phase"] == "settle":
        S["w"] += 1
        if S["w"] == 150:
            cmd("HighResShot 1280x720 filename=i4pv_" + S["vars"][S["i"]][0])
        if S["w"] == 200:
            S["i"] += 1
            if S["i"] >= len(S["vars"]):
                le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
            else:
                S["phase"] = "pie"
S["h"] = unreal.register_slate_post_tick_callback(tick)
