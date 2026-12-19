"""Rebuild only /Game/World/Fort/M_FortVeil (the portal veil), then take PIE shots of a town and a woods portal.

The browser's veil (main.js ~6385): an additive plane tinted 0x8fc8ff * 2.4 at opacity ~0.42, with a texture that fades to nothing at
both sides and has ~40 dark vertical streaks punched out of it, scrolling upward. The first port had no streaks and too much intensity,
so under auto exposure it read as a solid white slab.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "build_fort_level.py")
code = open(SRC, encoding="utf-8").read()
code = code[: code.index("def make_materials")]
G = {"__file__": SRC, "__name__": "fort_mats"}
exec(compile(code, SRC, "exec"), G)


def veil_builder(mat, h):
    uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
    u, v = h.mask(uv, "r"), h.mask(uv, "g")
    t = h.node(unreal.MaterialExpressionTime, -1800)
    # Soft at both sides and at top and bottom (the orientation of the plane's UVs doesn't matter then).
    su = h.un(unreal.MaterialExpressionSine, u); su.set_editor_property("period", 2.0)
    sv = h.un(unreal.MaterialExpressionSine, v); sv.set_editor_property("period", 2.0)
    edge = h.op(unreal.MaterialExpressionMultiply, h.op(unreal.MaterialExpressionMultiply, su, su), sv)
    # Streaks: two incommensurate stripe patterns across, broken up along the length and scrolling.
    s1 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionMultiply, u, h.const(23.0)))
    s2 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionMultiply, u, h.const(9.7)))
    scroll = h.op(unreal.MaterialExpressionSubtract, h.op(unreal.MaterialExpressionMultiply, v, h.const(5.0)),
                  h.op(unreal.MaterialExpressionMultiply, t, h.const(0.35)))
    s3 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionAdd, scroll, h.op(unreal.MaterialExpressionMultiply, s2, h.const(2.0))))
    streak = h.op(unreal.MaterialExpressionMultiply, s1, s3)
    streak = h.op(unreal.MaterialExpressionAdd, h.const(0.6), h.op(unreal.MaterialExpressionMultiply, streak, h.const(0.4)))
    col = h.op(unreal.MaterialExpressionMultiply, h.vparam("Color", (0.56, 0.78, 1.0, 1.0)), h.param("Intensity", 1.1))
    return h.op(unreal.MaterialExpressionMultiply, h.op(unreal.MaterialExpressionMultiply, col, h.param("Open", 0.5)),
                h.op(unreal.MaterialExpressionMultiply, edge, streak))


mat = G["build_material"]("M_FortVeil", veil_builder, unlit=True, additive=True)
unreal.EditorAssetLibrary.save_asset("/Game/World/Fort/M_FortVeil", only_if_is_dirty=False)
unreal.log("[veil] rebuilt M_FortVeil")

le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
SHOTS = [("veil_town", (37800, 1200, -2600), None, (38050, 570)), ("veil_woods", (-3000, -1300, 600), None, (-3000, -2200))]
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
    name, (x, y, z), _, (tx, ty) = SHOTS[S["i"]]
    if S["phase"] == "pie":
        pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        import math
        yaw = math.degrees(math.atan2(ty - y, tx - x))
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        S["phase"], S["w"] = "settle", 0
    elif S["phase"] == "settle":
        S["w"] += 1
        if S["w"] == 400:
            unreal.SystemLibrary.execute_console_command(w, f"HighResShot 1280x720 filename={name}", pc)
            unreal.log(f"[veil] {name} at {pawn.get_actor_location()}")
        if S["w"] == 460:
            S["i"] += 1
            if S["i"] >= len(SHOTS):
                le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
            else:
                S["phase"] = "pie"


S["h"] = unreal.register_slate_post_tick_callback(tick)
