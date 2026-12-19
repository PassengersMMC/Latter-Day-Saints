"""Checks the real ?mode= URL path: run standalone with the map URL on the command line (NOT unattended, so rig/monsters start themselves).
Driven by tools/unreal/run_url_modes.sh. Env LDS_URL_TAG = shot name prefix. Logs [urlcheck] lines, shots Saved/Screenshots/**/urlcheck_<tag>_*.png."""
import os, time
import unreal

TAG = os.environ.get("LDS_URL_TAG", "x")
EXTRA = os.environ.get("LDS_URL_CMDS", "")   # ';'-separated console commands run before the second shot
try:
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
except Exception:
    editor = None
def game_world():
    if editor is not None:
        try:
            w = editor.get_game_world()
            if w is not None:
                return w
        except Exception:
            pass
    for fn in (lambda: unreal.EditorLevelLibrary.get_game_world(), lambda: unreal.load_object(None, "/Game/Maps/L_Valley.L_Valley")):
        try:
            w = fn()
            if w is not None:
                return w
        except Exception:
            pass
    return None
S = {"gen": None, "wait": None, "h": None, "quit": False, "t": 0.0}

def say(m):
    unreal.log(f"[urlcheck] {m}")

def script(world, pc, pawn):
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    say(f"{TAG}: game mode {unreal.GameplayStatics.get_game_mode(world).get_class().get_name()} map {world.get_name()}")
    wc = pawn.get_component_by_class(unreal.LDSWeaponComponent)
    yield 3.0
    cmd("LDSMode status"); say(f"{TAG}: weapons safe = {wc.are_weapons_safe() if wc else None}")
    cmd(f"shot showui filename=urlcheck_{TAG}_a"); yield 2.0
    tp = os.environ.get("LDS_URL_TP")
    if tp:
        x, y, z = [float(v) for v in tp.split(",")]
        pawn.set_actor_location(unreal.Vector(x, y, z), False, True); say(f"{TAG}: teleported to {tp}"); yield 2.0
    for c in [c for c in EXTRA.split(";") if c]:
        cmd(c); yield 0.5
    yield 5.0
    cmd("LDSMode status"); say(f"{TAG}: weapons safe = {wc.are_weapons_safe() if wc else None}")
    cmd(f"shot showui filename=urlcheck_{TAG}_b"); yield 2.0

def tick(_):
    world = game_world()
    if world is None or S["quit"]:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pc is None or pawn is None:
        return
    if S["gen"] is None:
        S["gen"] = script(world, pc, pawn); S["t"] = time.time() + 4.0
        S["wait"] = lambda: time.time() > S["t"]
    if not S["wait"]():
        return
    try:
        nxt = next(S["gen"])
    except StopIteration:
        S["quit"] = True
        unreal.SystemLibrary.execute_console_command(world, "quit")
        return
    except Exception as e:
        say(f"!! {e!r}"); S["quit"] = True; unreal.SystemLibrary.execute_console_command(world, "quit"); return
    end = time.time() + nxt
    S["wait"] = lambda: time.time() > end

S["h"] = unreal.register_slate_post_tick_callback(tick)
