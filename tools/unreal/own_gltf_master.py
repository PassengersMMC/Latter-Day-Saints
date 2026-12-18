"""Give the imported glTF materials a project-owned master with the usage flags the game needs.

Interchange parents every imported glTF material to /InterchangeAssets/gltf/Substrate/M_GLTF, engine plugin content
that is not flagged for skeletal meshes. The editor patches that in memory, but in PIE and in packaged builds those
materials fall back to the default material ("missing usage flag SkeletalMesh"). Engine content shouldn't be edited,
so this copies the master to /Game/Materials/Masters/M_GLTF, sets the flags there and reparents the instances.
Parameter names are identical, so every texture and value carries over.

Run after tools/unreal/import_browser_art.py (a re-import resets the parents):
  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script="<abs>/tools/unreal/own_gltf_master.py"
"""
import unreal

SRC = "/InterchangeAssets/gltf/Substrate/M_GLTF"
DST = "/Game/Materials/Masters/M_GLTF"
SCAN = "/Game/Imported"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

# A commandlet starts with a partial asset registry: plugin content isn't in it until scanned.
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/InterchangeAssets/gltf", SCAN, "/Game/Materials"], True)

if not EAL.does_asset_exist(DST):
    if EAL.duplicate_asset(SRC, DST) is None:
        raise RuntimeError(f"could not copy {SRC} to {DST}")
master = unreal.load_asset(DST)
for flag in ("used_with_skeletal_mesh", "used_with_morph_targets"):
    master.set_editor_property(flag, True)
# no recompile here: a commandlet has no renderer; the editor compiles the shaders on next load
if not EAL.save_loaded_asset(master, only_if_is_dirty=False):
    raise RuntimeError(f"could not save {DST}")

src_path = unreal.load_asset(SRC).get_path_name()
moved, failed = 0, 0
for path in EAL.list_assets(SCAN, recursive=True, include_folder=False):
    data = EAL.find_asset_data(path)
    if str(data.asset_class_path.asset_name) != "MaterialInstanceConstant":
        continue
    mic = unreal.load_asset(path)
    parent = mic.get_editor_property("parent")
    if parent is None or parent.get_path_name() != src_path:
        continue
    before = {str(n): MEL.get_material_instance_texture_parameter_value(mic, n) for n in MEL.get_texture_parameter_names(mic)}
    MEL.set_material_instance_parent(mic, master)
    after = {str(n): MEL.get_material_instance_texture_parameter_value(mic, n) for n in MEL.get_texture_parameter_names(mic)}
    if before != after:
        unreal.log_error(f"[master] {path}: textures changed when reparenting")
        failed += 1
        continue
    if not EAL.save_loaded_asset(mic, only_if_is_dirty=False):
        unreal.log_error(f"[master] could not save {path}")
        failed += 1
        continue
    moved += 1

unreal.log(f"[master] reparented {moved} material instances to {DST}")
if failed:
    raise RuntimeError(f"{failed} material instance(s) failed")
