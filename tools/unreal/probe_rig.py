import unreal
m = unreal.load_asset("/Game/Imported/BrowserGame/Scan/rig/rig/StaticMeshes/rig")
b = m.get_bounds()
unreal.log(f"[rig] origin={b.origin} ext={b.box_extent} mats={m.static_materials} collision={m.get_editor_property('body_setup')}")
unreal.SystemLibrary.quit_editor()
