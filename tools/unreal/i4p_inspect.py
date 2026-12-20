"""I4 perf inspect (headless): town meshes (nanite, tris, LODs), scan ground spikes. Output Saved/i4p/inspect.txt"""
import unreal, os, json
out = []
def P(*a):
    s = " ".join(str(x) for x in a); out.append(s); unreal.log("[i4p] " + s)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
rows = []
for root in ("/Game/Imported/BrowserGame/Town", "/Game/Imported/BrowserGame/Props", "/Game/World", "/Game/Meshes", "/Game/Imported/BrowserGame/Vegetation"):
    for ad in reg.get_assets_by_path(root, recursive=True):
        if str(ad.asset_class_path.asset_name) != "StaticMesh":
            continue
        m = ad.get_asset()
        try:
            ns = m.get_editor_property("nanite_settings")
            nan = ns.get_editor_property("enabled")
        except Exception:
            nan = None
        try:
            tris = m.get_num_triangles(0) if hasattr(m, "get_num_triangles") else -1
        except Exception:
            tris = -1
        nl = sms.get_lod_count(m)
        b = m.get_bounds()
        rows.append((str(ad.package_name), nan, tris, nl, round(b.box_extent.length())))
rows.sort(key=lambda r: -r[2])
P("count", len(rows))
for r in rows[:60]:
    P(r)
tot = sum(r[2] for r in rows if r[0].startswith("/Game/Imported/BrowserGame/Town"))
P("town total tris", tot, "nanite", sum(1 for r in rows if r[1] and "Town" in r[0]), "of", sum(1 for r in rows if "Town" in r[0]))
open(os.path.join(os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..")), "Saved", "i4p", "inspect.txt"), "w").write("\n".join(out))

unreal.SystemLibrary.quit_editor()
