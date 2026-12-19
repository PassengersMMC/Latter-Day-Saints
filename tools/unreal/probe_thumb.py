"""Print the arms rig's hand and thumb bones (component-space ref pose) for the m4 view model.
  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script="<abs>/tools/unreal/probe_thumb.py"
"""
import unreal
mesh = unreal.load_asset("/Game/Imported/BrowserGame/Viewmodels/m4/m4/SkeletalMeshes/arms")
actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
    unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
comp = actor.skeletal_mesh_component
comp.set_skeletal_mesh_asset(mesh)
names = [str(n) for n in comp.get_all_socket_names()]
unreal.log(f"[probe] {len(names)} bones: {names}")
for n in names:
    if any(k in n for k in ("hand","thumb","index","middle","ring","pinky")) and n.endswith("_L"):
        t = comp.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT)
        r = t.rotation.rotator()
        unreal.log(f"[probe]   {n}: loc ({t.translation.x:.2f}, {t.translation.y:.2f}, {t.translation.z:.2f}) rot ({r.pitch:.0f},{r.yaw:.0f},{r.roll:.0f})")
actor.destroy_actor()
