"""Headless: set the Nanite / InstancedStaticMeshes usage flags on the materials MapCheck lists, and turn Nanite off on the static
meshes whose materials are translucent (the engine ignores Nanite for them and warns). Re-runnable. Run:
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<abs>/tools/unreal/fix_material_flags.py -unattended -nop4 -nosplash -AllowCommandletRendering -stdout -FullStdOutLogOutput
"""
import unreal

MATS = ["/Game/Materials/Cover/M_CoverRock", "/Game/Materials/Water/M_River", "/Game/Materials/Hills/M_HillsFarTree",
        "/Game/Materials/Town/M_TownGlass"]
VEG = "/Game/Imported/BrowserGame/Vegetation"
GLASS_MESHES = ["N048_mesh", "N055_mesh", "N108_part079"] + [f"N{n}_part{n - 29:03d}" for n in range(119, 127)]
ea = unreal.EditorAssetLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()


def fix_mat(path):
    m = ea.load_asset(path)
    while m is not None and isinstance(m, unreal.MaterialInstance):   # instances use their base material's flags
        m = m.get_editor_property("parent")
    if not m or not isinstance(m, unreal.Material):
        unreal.log_warning(f"[matfix] skip {path}")
        return
    changed = False
    for prop in ("used_with_nanite", "used_with_instanced_static_meshes"):
        if not m.get_editor_property(prop):
            m.set_editor_property(prop, True)
            changed = True
    if changed:
        try:
            unreal.MaterialEditingLibrary.recompile_material(m)
        except RuntimeError as e:   # no renderer: the flags are saved anyway and the shaders compile on load
            unreal.log_warning(f"[matfix] no recompile: {e}")
        ea.save_loaded_asset(m)
        unreal.log(f"[matfix] flags set + saved {path}")


for p in MATS:
    fix_mat(p)
for path in ea.list_assets(VEG, recursive=True, include_folder=False):
    if "/Materials/" in path:
        fix_mat(path.split('.')[0])

# glass meshes: find by name anywhere under /Game/Imported
found = {}
for a in reg.get_assets_by_path("/Game", recursive=True):
    n = str(a.asset_name)
    if n in GLASS_MESHES and str(a.asset_class_path.asset_name) == "StaticMesh":
        found[n] = str(a.package_name)
unreal.log(f"[matfix] glass meshes found: {found}")
for n, pkg in found.items():
    sm = ea.load_asset(pkg)
    ns = sm.get_editor_property("nanite_settings")
    unreal.log(f"[matfix] {n} nanite={ns.enabled} slots={len(sm.static_materials)}")
    if ns.enabled:
        sm.modify()
        ns.enabled = False
        sm.set_editor_property("nanite_settings", ns)
        ok = ea.save_loaded_asset(sm, False)
        unreal.log(f"[matfix] Nanite off, saved={ok}: {n} now {sm.get_editor_property('nanite_settings').enabled}")
