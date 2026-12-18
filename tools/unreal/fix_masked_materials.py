"""Put alpha-cutout (glTF alphaMode MASK) materials back on a masked parent after Interchange import.

Interchange in 5.9 parents MASK materials that also carry KHR_materials_specular to MI_Transmission, which has no
Mask variant, so they import as BLEND_TranslucentColoredTransmittance: Nanite can't draw that and foliage and fur
come out blotchy. Flipping the blend mode alone leaves square opaque cards (that parent feeds no opacity mask), so
this reparents them to MI_Default_Mask_DS (every one of them is doubleSided in the source) and keeps their textures.
The list comes from scanning SourceArt/BrowserGame/**/*.glb for alphaMode MASK. Run headless:
  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script="<abs>/tools/unreal/fix_masked_materials.py"
"""
import unreal

B = "/Game/Imported/BrowserGame"
MASK_PARENT = "/Interchange/gltf/MaterialInstances/MI_Default_Mask_DS"
# (folder, glb stem, material name as Interchange names it: '.' becomes '_')
MASKED = [
    ("Characters", "wolf", "wolf_fur_002"),
    ("Vegetation", "bush", "laurel_leaves"),
    ("Vegetation", "fern", "fern"),
    ("Vegetation", "grass_clump", "grass"),
    ("Vegetation", "tree_hickory", "hickory_leaves"),
    ("Vegetation", "tree_oak", "oak_leaves"),
    ("Vegetation", "tree_sycamore", "sycamore_leaves"),
    ("Vegetation", "weeds", "weeds"),
]

MEL = unreal.MaterialEditingLibrary
parent = unreal.load_asset(MASK_PARENT)
if parent is None:
    raise RuntimeError(f"missing {MASK_PARENT}")
parent_textures = set(str(n) for n in MEL.get_texture_parameter_names(parent))

failed = 0
for folder, stem, name in MASKED:
    path = f"{B}/{folder}/{stem}/{stem}/Materials/{name}"
    mat = unreal.load_asset(path)
    if not isinstance(mat, unreal.MaterialInstanceConstant):
        unreal.log_error(f"[masked] {path}: expected a MaterialInstanceConstant, got {type(mat).__name__}")
        failed += 1
        continue

    # remember the texture and scalar/vector values before the parent changes
    textures = {str(n): MEL.get_material_instance_texture_parameter_value(mat, n) for n in MEL.get_texture_parameter_names(mat)}
    scalars = {str(n): MEL.get_material_instance_scalar_parameter_value(mat, n) for n in MEL.get_scalar_parameter_names(mat)}
    vectors = {str(n): MEL.get_material_instance_vector_parameter_value(mat, n) for n in MEL.get_vector_parameter_names(mat)}
    old_parent = mat.get_editor_property("parent")

    # undo any blend-mode override from the first version of this script
    ov = mat.get_editor_property("base_property_overrides")
    ov.set_editor_property("override_blend_mode", False)
    ov.set_editor_property("override_opacity_mask_clip_value", False)
    mat.set_editor_property("base_property_overrides", ov)

    MEL.set_material_instance_parent(mat, parent)
    for n, v in textures.items():
        if v is not None:
            MEL.set_material_instance_texture_parameter_value(mat, n, v)
    for n, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mat, n, v)
    for n, v in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mat, n, v)
    MEL.update_material_instance(mat)

    dropped = sorted(n for n, v in textures.items() if v is not None and n not in parent_textures)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat, only_if_is_dirty=False):
        unreal.log_error(f"[masked] could not save {path} (read-only file?)")
        failed += 1
        continue
    unreal.log(f"[masked] {path}: {old_parent.get_name() if old_parent else None} -> {parent.get_name()}; "
               f"textures {sorted(n for n, v in textures.items() if v is not None)}; not on new parent: {dropped}")

if failed:
    raise RuntimeError(f"{failed} material(s) missing or unsaved")
