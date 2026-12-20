"""Town dark faces (I4): lift the near-black paint on the town's dark-sided buildings. Full editor or commandlet; re-runnable; quits when done in the editor.

Cause (not flipped normals: tools/unreal/i4p_dark.py found 0 of 304 town meshes with winding opposite their normals): the browser's
M33_MeshStandard_proc, shared by 33 building meshes, has BaseColorFactor (0.02, 0.02, 0.01), and no base colour texture. In the browser a procedural
node adds the weathering and the colour; the glb export only kept the near-black factor. With SSGI and no bounce light the sun-shadowed
sides of those buildings have only sky light on a 2% albedo, so they render pure black. Same for M53 (0.04, 0.03, 0.02) under
the same treatment, so those get a smaller lift.  tools/unreal/build_town_level.py re-imports the glb, so re-run this after a town rebuild.
"""
import unreal

D = "/Game/Imported/BrowserGame/Town/chapmanville/Materials/"
LIFT = {
    "M33_MeshStandard_proc": (0.075, 0.055, 0.040),   # weathered dark board: sRGB about (0.31, 0.26, 0.22)
    "M53_MeshStandard": (0.07, 0.055, 0.040),
}
mel = unreal.MaterialEditingLibrary
for name, rgb in LIFT.items():
    mi = unreal.load_asset(D + name)
    if mi is None:
        unreal.log_warning(f"[towndark] missing {name}")
        continue
    mel.set_material_instance_vector_parameter_value(mi, "BaseColorFactor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    unreal.log(f"[towndark] {name} BaseColorFactor -> {rgb}")
try:
    unreal.SystemLibrary.quit_editor()
except Exception:
    pass
