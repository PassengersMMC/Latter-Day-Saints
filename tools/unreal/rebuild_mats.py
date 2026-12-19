"""Rebuild single materials in place (no level rebuild), then quit. Run in the full editor (see tools/unreal/run_i4.sh for the pattern):
    LDS_REBUILD=ground,town,fort,forge   (comma list; default all)
  ground  /Game/Materials/Landscape/M_ValleyGround   (create_valley_map.build_material, with MPC Wetness)
  town    /Game/Materials/Town/M_TownGround          (build_town_level.build_ground_material, with MPC Wetness)
  fort    every M_Fort* material (build_fort_level.make_materials)
  forge   /Game/World/Forge/M_Forge and /Game/World/Drops/M_DropGlow (build_forge_assets.py)
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
WANT = os.environ.get("LDS_REBUILD", "ground,town,fort,forge").split(",")


def load_part(fname, cut, name):
    src = os.path.join(HERE, fname)
    code = open(src, encoding="utf-8").read()
    code = code[: code.index(cut)]
    g = {"__file__": src, "__name__": name}
    exec(compile(code, src, "exec"), g)
    return g


def run():
    if "ground" in WANT:
        g = load_part("create_valley_map.py", "# ---------------------------------------------------------------- map", "valley_mats")
        g["build_material"]()
    if "town" in WANT:
        g = load_part("build_town_level.py", "def main():", "town_mats")
        g["build_ground_material"]()
    if "fort" in WANT:
        # every M_Fort* material, in place (the levels keep their references); the generated meshes are not touched
        src = os.path.join(HERE, "build_fort_level.py")
        code = open(src, encoding="utf-8").read()
        code = code[: code.index("# ---------------------------------------------------------------- generated meshes")]
        g = {"__file__": src, "__name__": "fort_mats"}
        exec(compile(code, src, "exec"), g)
        g["make_materials"]()
    if "forge" in WANT:
        src = os.path.join(HERE, "build_forge_assets.py")
        exec(compile(open(src, encoding="utf-8").read(), src, "exec"), {"__file__": src, "__name__": "forge_assets"})
    unreal.log("[rebuild_mats] done: " + ",".join(WANT))


S = {"f": 0, "h": None}


def tick(dt):
    S["f"] += 1
    if S["f"] == 30:
        try:
            run()
        except Exception as e:  # noqa: BLE001
            import traceback
            unreal.log_error("[rebuild_mats] FAILED: " + traceback.format_exc())
    if S["f"] == 90:
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.quit_editor()


S["h"] = unreal.register_slate_post_tick_callback(tick)
