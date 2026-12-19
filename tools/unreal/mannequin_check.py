import unreal
base="/Game/Characters/Mannequins"
m=unreal.load_asset(base+"/Meshes/SKM_Manny_Simple")
print("MESH",m, m.get_class().get_name())
print("PHYS",m.get_editor_property("physics_asset"))
print("MATS",[ (str(x.material_slot_name), x.material_interface.get_path_name() if x.material_interface else None) for x in m.materials])
reg=unreal.AssetRegistryHelpers.get_asset_registry()
for a in reg.get_assets_by_path(base+"/Anims",recursive=True):
    s=a.get_asset()
    if isinstance(s,unreal.AnimSequence):
        print("ANIM",a.package_name,round(s.get_editor_property("sequence_length"),3), s.get_editor_property("rate_scale"), "ADD" if s.get_editor_property("additive_anim_type")!=unreal.AdditiveAnimationType.AAT_NONE else "", s.get_editor_property("skeleton").get_name())
    else:
        print("OTHER",a.package_name,a.asset_class_path.asset_name)
def dump(path, only=None):
    mesh = unreal.load_asset(path)
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0,0,0), unreal.Rotator(0,0,0))
    comp = actor.skeletal_mesh_component
    comp.set_skeletal_mesh_asset(mesh)
    b = mesh.get_bounds()
    print("BOUNDS",path,b.origin,b.box_extent)
    for n in comp.get_all_socket_names():
        n=str(n)
        if only and not any(o in n for o in only): continue
        t = comp.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT)
        r=t.rotation.rotator()
        print("BONE %s %s loc %.1f %.1f %.1f rot p%.0f y%.0f r%.0f"%(path.split('/')[-1],n,t.translation.x,t.translation.y,t.translation.z,r.pitch,r.yaw,r.roll))
    actor.destroy_actor()
dump(base+"/Meshes/SKM_Manny_Simple")
B="/Game/Imported/BrowserGame/Viewmodels"
for vm,mesh in [("service","service"),("m4","m4"),("pump","pump_add4ea1f095b2a2fc1dd651b5faa046b"),("service","arms")]:
    dump(f"{B}/{vm}/{vm}/SkeletalMeshes/{mesh}")
