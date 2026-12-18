"""Create /Game/Maps/L_Sandbox: a lit test map for movement and look-dev.

Sun + sky atmosphere + volumetric clouds + real-time sky light + height fog (volumetric, the red mist
comes later) + unbound post-process volume + a 400 m floor + a player start. Safe to re-run: it
replaces the map.
"""
import unreal

MAP = "/Game/Maps/L_Sandbox"

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.EditorAssetLibrary.delete_asset(MAP)
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    raise RuntimeError(f"{MAP} exists and could not be deleted; delete Content/Maps/L_Sandbox.umap and re-run")
if not level_subsystem.new_level(MAP):
    raise RuntimeError(f"could not create {MAP}")


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    # rot is (roll, pitch, yaw), passed by keyword: Rotator's positional order is not (roll, pitch, yaw).
    actor = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if label:
        actor.set_actor_label(label)
    return actor


# Sun: late afternoon, low and warm, like the golden-hour scenic walk.
sun = spawn(unreal.DirectionalLight, (0, 0, 1000), (0, -18, -35), "Sun")
sun_comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
sun_comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
sun_comp.set_editor_property("intensity", 10.0)
sun_comp.set_editor_property("atmosphere_sun_light", True)

spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
spawn(unreal.VolumetricCloud, label="Clouds")

sky = spawn(unreal.SkyLight, (0, 0, 500), label="SkyLight")
sky_comp = sky.get_component_by_class(unreal.SkyLightComponent)
sky_comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
sky_comp.set_editor_property("real_time_capture", True)

fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), label="HeightFog")
fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
fog_comp.set_editor_property("enable_volumetric_fog", True)
fog_comp.set_editor_property("fog_density", 0.02)

ppv = spawn(unreal.PostProcessVolume, label="PostProcess")
ppv.set_editor_property("unbound", True)

floor = spawn(unreal.StaticMeshActor, (0, 0, 0), label="Floor")
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane.Plane"))
floor.set_actor_scale3d(unreal.Vector(400, 400, 1))  # 1 m plane -> 400 m

# A few cubes to judge speed, jump height and slide distance (1 m, 2 m and 4 m).
cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
for i, h in enumerate((0.5, 1.0, 2.0, 4.0)):
    block = spawn(unreal.StaticMeshActor, (800 + i * 400, 0, h * 50), label=f"Block_{h}m")
    block.static_mesh_component.set_static_mesh(cube)
    block.set_actor_scale3d(unreal.Vector(2, 2, h))

spawn(unreal.PlayerStart, (0, 0, 100), label="PlayerStart")

level_subsystem.save_current_level()
unreal.log(f"[sandbox] saved {MAP}")
