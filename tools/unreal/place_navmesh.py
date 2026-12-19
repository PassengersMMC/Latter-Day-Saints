"""Put NavMeshBoundsVolumes over the two places enemies hunt: the Bentley Branch field and Chapmanville.

Headless: UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/place_navmesh.py
The navmesh itself is built at runtime (Config/DefaultEngine.ini: RecastNavMesh RuntimeGeneration=Dynamic), so nothing
has to be baked after the levels change. Re-running replaces the volumes.
"""
import unreal

MAP = "/Game/Maps/L_Valley"
# label: (centre X, Y, Z cm, half extents X, Y, Z cm). The woods field (the browser's x +-33, z +-41 m round (4, 2) m,
# with room to rise outside it) and the town (164 x 148 m round X = +420 m).
VOLUMES = {
    # Covers the whole fort (wire at X +-5000, Y +-5600 round the origin, hills up to Z +4400) and 8 m beyond, where the dead rise.
    "Nav_Woods": (0.0, 0.0, 1000.0, 6000.0, 6800.0, 5200.0),
    "Nav_Town": (42000.0, 0.0, -2800.0, 6800.0, 6400.0, 2500.0),
}

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(MAP)
for a in eas.get_all_level_actors():
    if a.get_actor_label() in VOLUMES:
        eas.destroy_actor(a)
for label, (x, y, z, hx, hy, hz) in VOLUMES.items():
    v = eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(x, y, z))
    v.set_actor_label(label)
    # The default brush is a 200 cm cube, so scale = half extent / 100.
    v.set_actor_scale3d(unreal.Vector(hx / 100.0, hy / 100.0, hz / 100.0))
    unreal.log(f"[nav] {label} at ({x}, {y}, {z}) half ({hx}, {hy}, {hz})")
les.save_current_level()
