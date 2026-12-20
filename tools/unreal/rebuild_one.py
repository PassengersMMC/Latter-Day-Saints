"""Rebuild ONE material (or one group) in a headless editor session, then exit. One per session: rebuilding several existing materials in
one session has crashed the editor (DeleteAllMaterialExpressions asserts !IsRooted).

  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<abs>/tools/unreal/rebuild_one.py -AllowCommandletRendering -unattended -nop4 -nosplash -stdout
  LDS_ONE=fort:grave | fort:plank | ... (a make_materials key) | forge:glow | forge:stone | forge:forge | ground | town
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ONE = os.environ["LDS_ONE"]


def part(fname, cut, name):
    src = os.path.join(HERE, fname)
    code = open(src, encoding="utf-8").read()
    code = code[: code.index(cut)]
    g = {"__file__": src, "__name__": name}
    exec(compile(code, src, "exec"), g)
    return g


kind, _, key = ONE.partition(":")
if kind == "fort":
    part("build_fort_level.py", "# ---------------------------------------------------------------- generated meshes", "fort_mats")["make_materials"]({key})
elif kind == "forge":
    os.environ["LDS_FORGE_ONLY"] = key
    src = os.path.join(HERE, "build_forge_assets.py")
    exec(compile(open(src, encoding="utf-8").read(), src, "exec"), {"__file__": src, "__name__": "forge_assets"})
elif kind == "ground":
    part("create_valley_map.py", "# ---------------------------------------------------------------- map", "valley_mats")["build_material"]()
elif kind == "town":
    part("build_town_level.py", "def main():", "town_mats")["build_ground_material"]()
unreal.log(f"[rebuild_one] done {ONE}")
