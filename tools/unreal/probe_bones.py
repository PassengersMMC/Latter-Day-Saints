"""Print component-space reference-pose transforms of named bones on imported skeletal meshes.

Used to line view models up with the camera: Interchange's glTF axis conversion is easier to measure than to derive.
  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script="<abs>/tools/unreal/probe_bones.py"
"""
import unreal

B = "/Game/Imported/BrowserGame"
PROBES = {
    f"{B}/Viewmodels/m4/m4/SkeletalMeshes/m4": ["root", "camera", "weapon", "muzzle", "sight", "ejection", "magazine", "hand_R", "hand_L"],
    f"{B}/Characters/zouave/zouave/SkeletalMeshes/zouave": [],
}

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
for path, bones in PROBES.items():
    mesh = unreal.load_asset(path)
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    comp = actor.skeletal_mesh_component
    comp.set_skeletal_mesh_asset(mesh)
    names = [str(n) for n in comp.get_all_socket_names()]
    b = mesh.get_bounds()
    unreal.log(f"[probe] {path}: bounds origin {b.origin} extent {b.box_extent}")
    if not bones:
        bones = names[:3]
    for bone in bones:
        if bone not in names:
            unreal.log(f"[probe]   {bone}: missing")
            continue
        t = comp.get_socket_transform(bone, unreal.RelativeTransformSpace.RTS_COMPONENT)
        r = t.rotation.rotator()
        fwd = r.get_forward_vector()
        up = r.get_up_vector()
        unreal.log(f"[probe]   {bone}: loc ({t.translation.x:.1f}, {t.translation.y:.1f}, {t.translation.z:.1f}) "
                   f"rot (p {r.pitch:.1f}, y {r.yaw:.1f}, r {r.roll:.1f}) fwd ({fwd.x:.2f}, {fwd.y:.2f}, {fwd.z:.2f}) up ({up.x:.2f}, {up.y:.2f}, {up.z:.2f})")
    actor.destroy_actor()
