"""Print Manny's reference pose bone positions (component space) to calibrate the arm material mask."""
import unreal
mesh = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0,0,0), unreal.Rotator(0,0,0))
comp = actor.skeletal_mesh_component
comp.set_skeletal_mesh_asset(mesh)
for b in ["pelvis","spine_01","spine_03","spine_05","neck_01","head","clavicle_l","upperarm_l","lowerarm_l","hand_l","middle_01_l","hand_r","upperarm_r","clavicle_r"]:
    t = comp.get_socket_transform(b, unreal.RelativeTransformSpace.RTS_COMPONENT)
    unreal.log(f"[probe] {b}: {t.translation}")
bb = mesh.get_bounds()
unreal.log(f"[probe] bounds {bb.origin} {bb.box_extent}")
unreal.log(f"[probe] sections/materials {[str(x.material_slot_name) for x in mesh.materials]}")
