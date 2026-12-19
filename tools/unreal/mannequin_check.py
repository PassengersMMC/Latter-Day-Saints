import unreal
base="/Game/Characters/Mannequins"
m=unreal.load_asset(base+"/Meshes/SKM_Manny_Simple")
print("MESH",m, m.get_class().get_name())
sk=m.skeleton
print("SKEL",sk)
print("PHYS",m.get_editor_property("physics_asset"))
print("MATS",[ (x.material_slot_name, x.material_interface.get_path_name() if x.material_interface else None) for x in m.materials])
bn=unreal.Array(str)
reg=unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets_by_path(base+"/Anims",recursive=True):
    s=a.get_asset()
    if isinstance(s,unreal.AnimSequence):
        print("ANIM",a.package_name,round(s.get_editor_property("sequence_length"),3), s.get_editor_property("rate_scale"), "addl" if s.get_editor_property("additive_anim_type")!=unreal.AdditiveAnimationType.AAT_NONE else "")
    else:
        print("OTHER",a.package_name,a.asset_class_path.asset_name)
print("SOCKETS",[s.socket_name for s in m.get_editor_property("skeleton").get_editor_property("sockets")] if hasattr(sk,"sockets") else "")
