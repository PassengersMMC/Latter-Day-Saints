"""Standalone `-game` check of the menus. Driven by tools/unreal/run_menu_check.sh.

  LDS_MENU_MODE=main   L_MainMenu: title screen, navigation, settings page.
  LDS_MENU_MODE=pause  L_Valley?nowaves: Esc (sent to the window by run_menu_check.sh) or `LDSMenu pause`, pause menu, settings, resume.
  LDS_MENU_TAG         screenshot prefix; shots land in Saved/Screenshots/WindowsEditor (the shell wrapper copies them to Saved/Screenshots/Menu).
"""
import os

import unreal

MODE = os.environ.get("LDS_MENU_MODE", "main")
TAG = os.environ.get("LDS_MENU_TAG", "menu")
S = {"f": 0, "t0": None, "h": None}


MAPNAME = "L_MainMenu" if MODE == "main" else "L_Valley"


def game_world():
    # No editor in a `-game` process: the loaded map's UWorld is a fine world-context object.
    name = "L_MainMenu" if (MODE == "main" or (MODE == "quit" and S["t0"] is not None and S["f"] - S["t0"] > 1000)) else "L_Valley"
    try:
        return unreal.load_object(None, f"/Game/Maps/{name}.{name}")
    except Exception:
        return None


# (frame offset after the world appears, console command or None, screenshot name or None)
MAIN = [
    (240, None, "main"),
    (260, "LDSMenu nav down", None), (265, "LDSMenu nav down", None),
    (300, None, "main_sel"),
    (320, "LDSMenu select 0", None),
    (330, "LDSMenu nav down", None), (332, "LDSMenu nav down", None),
    (340, "LDSMenu open settings", None),
    (420, None, "settings"),
    (430, "LDSMenu nav down", None), (432, "LDSMenu nav down", None), (434, "LDSMenu nav down", None), (436, "LDSMenu nav down", None),
    (438, "LDSMenu nav right", None), (440, "LDSMenu nav right", None),
    (480, None, "settings_sel"),
    (490, "LDSMenu nav back", None),
    (540, None, "main_back"),
    (560, "QUIT", None),
]
PAUSE = [
    (400, "LDSMenu pause", None),
    (480, None, "pause"),
    (490, "LDSMenu nav down", None),
    (520, None, "pause_sel"),
    (530, "LDSMenu nav confirm", None),
    (600, None, "pause_settings"),
    (610, "LDSMenu nav back", None),
    (640, "LDSMenu nav up", None),
    (650, "LDSMenu nav confirm", None),     # Resume
    (700, "LOG", None),
    (720, "QUIT", None),
]
# Esc through the real input path: run_menu_check.sh watches the log for ESCNOW and sends the key to the window.
ESC = [
    (300, "ESC", None),
    (560, "LOG", None),
    (570, None, "esc_paused"),
    (580, "ESC", None),
    (860, "LOG", None),
    (880, "QUIT", None),
]
# Restart, then Quit to menu, through the pause menu.
QUIT = [
    (300, "LDSMenu pause", None),
    (310, "LDSMenu nav down", None), (312, "LDSMenu nav down", None), (320, "LDSMenu nav confirm", None),   # Restart
    (800, "LDSMenu pause", None),
    (860, None, "after_restart_pause"),
    (870, "LDSMenu nav down", None), (872, "LDSMenu nav down", None), (874, "LDSMenu nav down", None),
    (880, "LDSMenu nav confirm", None),                                                                     # Quit to menu
    (1400, "LDSMenu status", None),
    (1410, None, "quit_to_menu"),
    (1440, "QUIT", None),
]
PLAN = {"main": MAIN, "pause": PAUSE, "esc": ESC, "quit": QUIT}[MODE]


def tick(_dt):
    S["f"] += 1
    if S["f"] > 3000:   # never hang the editor lock
        unreal.SystemLibrary.execute_console_command(game_world(), "quit")
    w = game_world()
    if w is None:
        return
    if S["t0"] is None:
        S["t0"] = S["f"]
    k = S["f"] - S["t0"]
    try:
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
    except Exception:
        pc = None
    for at, cmd, shot in PLAN:
        if k != at:
            continue
        if cmd == "QUIT":
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.execute_console_command(w, "quit", pc)
        elif cmd == "ESC":
            unreal.log("[menucheck] ESCNOW")
        elif cmd == "LOG":
            unreal.log(f"[menucheck] paused={unreal.GameplayStatics.is_game_paused(w)} cursor={pc.show_mouse_cursor if pc else None}")
        elif cmd:
            unreal.SystemLibrary.execute_console_command(w, cmd, pc)
            unreal.log(f"[menucheck] k={k} {cmd} paused={unreal.GameplayStatics.is_game_paused(w)}")
        if shot:
            unreal.SystemLibrary.execute_console_command(w, f"shot showui filename={TAG}_{shot}", pc)
            unreal.log(f"[menucheck] shot {TAG}_{shot}")


S["h"] = unreal.register_slate_post_tick_callback(tick)
