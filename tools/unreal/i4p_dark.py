"""I4 dark faces probe (full editor, quits): per town mesh, fraction of triangles whose geometric normal opposes the vertex-instance normal
(flipped winding), and per material: type, two-sided, parameter values, textures. Output Saved/i4p/dark.txt"""
import unreal, os
out = []
def P(*a):
    s = " ".join(str(x) for x in a); out.append(s); unreal.log("[i4p] " + s)
D = "/Game/Imported/BrowserGame/Town/chapmanville"
reg = unreal.AssetRegistryHelpers.get_asset_registry()
mats = {}
bad = []
for ad in reg.get_assets_by_path(D + "/StaticMeshes", recursive=False):
    m = ad.get_asset()
    md = m.get_static_mesh_description(0)
    if md is None:
        continue
    n = md.get_triangle_count(); flip = 0; tot = 0
    for t in range(0, n):
        tid = unreal.TriangleID(t)
        try:
            vis = md.get_triangle_vertex_instances(tid)
            ps = [md.get_vertex_position(md.get_vertex_instance_vertex(v)) for v in vis]
            ns = [md.get_vertex_instance_normal(v) for v in vis]
        except Exception:
            continue
        a = ps[1] - ps[0]; b = ps[2] - ps[0]
        g = unreal.Vector(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x)
        nn = unreal.Vector((ns[0].x+ns[1].x+ns[2].x), (ns[0].y+ns[1].y+ns[2].y), (ns[0].z+ns[1].z+ns[2].z))
        d = g.x*nn.x + g.y*nn.y + g.z*nn.z
        tot += 1
        if d < 0: flip += 1
    if tot and flip / tot > 0.05:
        bad.append((ad.asset_name, tot, flip))
    for sm in m.static_materials:
        mi = sm.material_interface
        if mi: mats.setdefault(mi.get_path_name(), []).append(str(ad.asset_name))
P("meshes with >5% flipped", len(bad))
for b in bad[:60]: P("FLIP", b)
for path, users in sorted(mats.items()):
    mi = unreal.load_asset(path.split(".")[0])
    info = [path.split("/")[-1], "users", len(users), users[0]]
    try: info += ["two_sided", mi.get_editor_property("two_sided")] if isinstance(mi, unreal.Material) else ["parent", mi.get_editor_property("parent").get_name()]
    except Exception as e: pass
    if isinstance(mi, unreal.MaterialInstanceConstant):
        info += ["V", [(p.parameter_info.name, (round(p.parameter_value.r,2), round(p.parameter_value.g,2), round(p.parameter_value.b,2))) for p in mi.vector_parameter_values]]
        info += ["S", [(p.parameter_info.name, round(p.parameter_value,2)) for p in mi.scalar_parameter_values]]
        info += ["T", [(p.parameter_info.name, p.parameter_value.get_name()) for p in mi.texture_parameter_values]]
    P(*info)
open(os.path.join(unreal.SystemLibrary.get_project_directory(), "Saved", "i4p", "dark.txt"), "w").write("\n".join(out))
unreal.SystemLibrary.quit_editor()
