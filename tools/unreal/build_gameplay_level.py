"""Create /Game/Maps/Valley/L_Valley_Gameplay: the town's buyables, as a sub-level of L_Valley.

    UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/build_gameplay_level.py -unattended -nop4 -nosplash -stdout

Needs the C++ module built (ALDSDoor and friends) and the town level's data (SourceArt/Town/chapmanville_data.json).
Placed (positions are the browser's, in town-local metres: x, z along the ground, y up; world = root + (x, z, y) * 100 cm, the
same mapping build_town_level.py uses for its meshes. NB the "local" field in the json has the town's world offset
subtracted twice; the raw x/y/z are the ones that match the glb):
  * 8 doors (ALDSDoor)               name, cost, width, height, facing
  * 9 chalk wall guns (ALDSWallBuy)  weapon key, cost
  * 6 drink machines (ALDSPerkMachine): the browser's four survival spots plus two more along the street
  * the serpent's egg (ALDSMysteryBox) with the browser's six spots (it starts at a random one)
  * the forge (ALDSForge) in the smithy; relics and drops are spawned at run time by ULDSDropSubsystem (no placement)
  * the muster bell (ALDSMusterBell) in the square
  * crates (static meshes) from the data's crates[]
Also builds two small materials under /Game/World: M_WorldTint (Tint, Emissive, Roughness) and M_Chalk.
LDS_TOWN_LIFT_CM must match the town's (default 6). Safe to re-run.
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "SourceArt", "Town", "chapmanville_data.json")
VALLEY = os.path.join(ROOT, "SourceArt", "Terrain", "bentley_valley.json")
MAP = "/Game/Maps/Valley/L_Valley_Gameplay"
LIFT_CM = float(os.environ.get("LDS_TOWN_LIFT_CM", "6"))
FLOOR_M = 0.42   # the street and porch floors in glb space

assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log(f"[gameplay] {msg}")


def yaw_for(ry):
    """browser rotation.y (a thing facing +z at 0) -> Unreal yaw (a thing facing +X at 0)"""
    return 90.0 - math.degrees(ry)


def make_materials():
    folder = "/Game/World"
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not assets.does_asset_exist(f"{folder}/M_WorldTint"):
        m = tools.create_asset("M_WorldTint", folder, unreal.Material, unreal.MaterialFactoryNew())
        tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, 0)
        tint.set_editor_property("parameter_name", "Tint")
        tint.set_editor_property("default_value", unreal.LinearColor(r=0.5, g=0.5, b=0.5, a=1.0))
        em = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 200)
        em.set_editor_property("parameter_name", "Emissive")
        em.set_editor_property("default_value", 0.0)
        ro = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 320)
        ro.set_editor_property("parameter_name", "Roughness")
        ro.set_editor_property("default_value", 0.6)
        mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 100)
        mel.connect_material_expressions(tint, "", mul, "A")
        mel.connect_material_expressions(em, "", mul, "B")
        mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.connect_material_property(ro, "", unreal.MaterialProperty.MP_ROUGHNESS)
        m.set_editor_property("used_with_skeletal_mesh", True)
        assets.save_loaded_asset(m)
        log("built M_WorldTint")
    if not assets.does_asset_exist(f"{folder}/M_Chalk"):
        m = tools.create_asset("M_Chalk", folder, unreal.Material, unreal.MaterialFactoryNew())
        c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -500, 0)
        c.set_editor_property("constant", unreal.LinearColor(r=0.78, g=0.76, b=0.68, a=1.0))
        e = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -500, 200)
        e.set_editor_property("constant", unreal.LinearColor(r=0.16, g=0.155, b=0.14, a=1.0))
        r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -500, 380)
        r.set_editor_property("r", 1.0)
        mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(e, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        m.set_editor_property("two_sided", True)
        m.set_editor_property("used_with_skeletal_mesh", True)
        assets.save_loaded_asset(m)
        log("built M_Chalk")


def spawn(cls, loc, yaw=0.0, label=None, folder=None, **props):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if a is None:
        raise RuntimeError(f"could not spawn {cls}")
    for k, v in props.items():
        a.set_editor_property(k, v)
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    make_materials()
    cx, cy, cz = json.load(open(VALLEY))["town_centre_world_cm"]
    rx, ry_, rz = cx, cy, cz + LIFT_CM
    data = json.load(open(DATA))

    def world(x, y, z):
        return (rx + x * 100.0, ry_ + z * 100.0, rz + y * 100.0)

    if assets.does_asset_exist(MAP) or os.path.exists(os.path.join(ROOT, "Content", "Maps", "Valley", "L_Valley_Gameplay.umap")):
        if not levels.load_level(MAP):
            raise RuntimeError(f"could not load {MAP}")
        for a in actors.get_all_level_actors():
            if not isinstance(a, (unreal.Brush, unreal.WorldSettings)):
                actors.destroy_actor(a)
    elif not levels.new_level(MAP):
        raise RuntimeError(f"could not create {MAP}")

    for i, d in enumerate(data["doors"]):
        spawn(unreal.LDSDoor, world(d["x"], d["y"], d["z"]), yaw_for(d["ry"]), f"Door_{i}", "Gameplay/Doors",
              door_name=d["name"],
              cost=d["cost"], width=d["w"] * 100.0, height=d["h"] * 100.0)
    log(f"{len(data['doors'])} doors")

    for i, c in enumerate(data["chalks"]):
        spawn(unreal.LDSWallBuy, world(c["x"], c["y"], c["z"]), yaw_for(c["ry"]), f"Chalk_{i}_{c['key']}", "Gameplay/WallBuys",
              weapon_key=c["key"], cost=c["cost"])
    log(f"{len(data['chalks'])} wall buys")

    # the browser's survival drink spots (main.js shopsPlace: tp), plus two more along the street for the other two drinks
    spots = [
        (unreal.LDSPerk.TONIC, -12.5, 9.0, 0.0), (unreal.LDSPerk.FIZZ, 21.0, 9.1, 0.0),
        (unreal.LDSPerk.PUNCH, 3.6, 16.3, math.pi), (unreal.LDSPerk.KOLA, 41.6, 7.6, 0.0),
        (unreal.LDSPerk.ALE, -27.0, 9.0, 0.0), (unreal.LDSPerk.LAGER, 33.0, 16.0, math.pi),
    ]
    for perk, x, z, ry in spots:
        spawn(unreal.LDSPerkMachine, world(x, FLOOR_M, z), yaw_for(ry), f"Perk_{perk.name}", "Gameplay/Perks", perk=perk)
    log(f"{len(spots)} drink machines")

    box_spots = [(-18, 10.5), (1, 14.5), (13, 9.5), (29, 12), (-33, 12.5), (40, 12)]
    box = spawn(unreal.LDSMysteryBox, world(*(box_spots[1][0], FLOOR_M, box_spots[1][1])), 90.0, "SerpentsEgg", "Gameplay")
    box.set_editor_property("spots", [unreal.Vector(*world(x, FLOOR_M, z)) for x, z in box_spots])
    box.set_editor_property("spot_yaws", [90.0] * len(box_spots))
    log("serpent's egg")

    # the forge (main.js shopsPlace, survival): the town smithy at local (-35.5, 16.2), facing rot PI
    spawn(unreal.LDSForge, world(-35.5, FLOOR_M, 16.2), yaw_for(math.pi), "Forge", "Gameplay")
    log("forge")

    bx, bz = data["bells"][0]
    spawn(unreal.LDSMusterBell, world(bx, FLOOR_M, bz), 0.0, "MusterBell", "Gameplay")
    log("muster bell")

    crate = unreal.load_asset("/Game/Imported/BrowserGame/Props/crate/crate/StaticMeshes/crate")
    n = 0
    if crate:
        for i, (x, y, z) in enumerate(data["crates"]):
            if abs(x) > 50 or y < -1:
                continue   # the crates out at the river and the pillars sit on the landscape; leave those to the landscape pass
            a = spawn(unreal.StaticMeshActor, world(x, FLOOR_M, z), (i * 37) % 90, f"Crate_{i}", "Gameplay/Crates")
            a.static_mesh_component.set_static_mesh(crate)
            a.static_mesh_component.set_collision_profile_name("BlockAll")
            n += 1
    log(f"{n} crates")

    levels.save_current_level()
    log(f"saved {MAP}")


main()
