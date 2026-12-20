"""Town dark faces (I4): lift the vertex colours of the town buildings. Full editor; re-runnable (a metadata tag marks lifted meshes).

Cause: the 31 building meshes on M01_Chapmanville_joinery (every *_exterior and *_interior shell, market square, roadside) take their paint from
glTF COLOR_0, multiplied with a neutral texture. The browser's colours are dark: median linear 0.07 to 0.13, so the walls are albedo ~0.08
(sRGB 30%). The browser lit them with a strong hemisphere/ambient term; here SSGI gives the sun-shadowed faces only sky light,
so they render almost black (the same albedo is fine in sun). Not flipped normals (tools/unreal/i4p_dark.py: 0 of 304 meshes have winding opposite
their normal). Fix at the asset: c' = c^GAMMA on the vertex colours of those meshes (darks rise most, light trims barely change).
Env LDS_VCOL_GAMMA (default 0.65). A rebuild of the town (build_town_level.py re-imports the glb) drops the tag and the lift; re-run this.
"""
import os
import unreal

DIR = "/Game/Imported/BrowserGame/Town/chapmanville/StaticMeshes"
GAMMA = float(os.environ.get("LDS_VCOL_GAMMA", "0.65"))
TAG = "LDS_VCOL_LIFT"
reg = unreal.AssetRegistryHelpers.get_asset_registry()
n_mesh = n_vert = 0
for ad in reg.get_assets_by_path(DIR, recursive=False):
    m = ad.get_asset()
    if not any(sm.material_interface and sm.material_interface.get_name().startswith("M01_") for sm in m.static_materials):
        continue
    if unreal.EditorAssetLibrary.get_metadata_tag(m, TAG):
        continue
    md = m.get_static_mesh_description(0)
    cnt = md.get_vertex_instance_count()
    for i in range(cnt):
        vid = unreal.VertexInstanceID(i)
        c = md.get_vertex_instance_color(vid)
        md.set_vertex_instance_color(vid, unreal.LinearColor(max(c.r, 0) ** GAMMA, max(c.g, 0) ** GAMMA, max(c.b, 0) ** GAMMA, c.a))
    m.build_from_static_mesh_descriptions([md])
    unreal.EditorAssetLibrary.set_metadata_tag(m, TAG, str(GAMMA))
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    n_mesh += 1; n_vert += cnt
unreal.log(f"[townvcol] lifted {n_mesh} meshes, {n_vert} vertex instances, gamma {GAMMA}")
