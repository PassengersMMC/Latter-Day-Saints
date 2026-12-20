"""Create /Game/Maps/Valley/L_Valley_Campaign: the Bentley Branch survey of "The gold of Bentley Branch", as a sub-level of L_Valley.

    UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/build_campaign_level.py -unattended -nop4 -nosplash -stdout

Needs the C++ module built (ALDSCampaignDigSpot) and Data/woods_layout.json (the woods' ground height).
Ports the browser's SITE (main.js ~7341): a datum in the north cluster of oaks, (7.1, -5.9) m, and a line pulled west-south-west
(-0.772, 0.635) past the acacia. Browser (x, y-up, z) m -> Unreal (X, Y, Z) = (x*100, z*100, y*100).
Placed:
  * 8 ALDSCampaignDigSpot (node 0 ft, chain 8, ouro 27, cap 33, pocket 36, wall 43.5, cross 27 ft + 6 ft south, gold: under the cross)
  * the tape: a stake at 0, 8, 27, 33, 36 and 45 feet, and the taut string between 0 and 45
  * the false wall: a dry-stone stack of 35 stones across the line at 42 to 45 feet (tag LDSCampaignWall)
Everything here sleeps until a campaign runs (the spots hide themselves; the props are hidden in game and ALDSCampaignDirector shows
them). Props are tagged LDSCampaign. The level is attached to /Game/Maps/L_Valley by attach_valley_sublevels.py. Safe to re-run.
"""
import json
import math
import os
import random

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# LDS_WOODS_STANDALONE=1: the survey in the separate map L_Woods (/Game/Maps/Woods/L_Woods_Campaign), on the browser's own ground
STANDALONE = os.environ.get("LDS_WOODS_STANDALONE") == "1"
LAYOUT = os.path.join(ROOT, "Data", "woods_layout_flat.json" if STANDALONE else "woods_layout.json")
MAP = "/Game/Maps/Woods/L_Woods_Campaign" if STANDALONE else "/Game/Maps/Valley/L_Valley_Campaign"
MAP_FILE = os.path.join("Maps", "Woods", "L_Woods_Campaign.umap") if STANDALONE else os.path.join("Maps", "Valley", "L_Valley_Campaign.umap")
MI_DIR = "/Game/World/Campaign"

# SITE (main.js 7344)
D = (7.1, -5.9)
U = (-0.772, 0.635)
FT = 0.3048
# key, feet along, feet south, name, verb, seconds  (the browser's SITE.spots)
SPOTS = [
    ("node", 0, 0, "the oak node", "Sight the baseline", 1.4),
    ("chain", 8, 0, "the iron line at 8 feet", "Dig", 2.2),
    ("ouro", 27, 0, "the acacia pit at 27 feet", "Dig", 3.0),
    ("cap", 33, 0, "the capstones at 33 feet", "Dig", 2.4),
    ("pocket", 36, 0, "the pocket at 36 feet", "Dig", 3.0),
    ("wall", 43.5, 0, "the side of the stone stack at 45 feet", "Dig into", 3.0),
    ("cross", 27, 6, "the loose ground 6 feet south of the serpent stone", "Dig", 3.2),
    ("gold", 27, 6, "straight down under the cross", "Dig", 4.0),
]

assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log(f"[campaign-level] {msg}")


def at(f, south=0.0):
    """world cm (X, Y) of a point f feet along the line and `south` feet south of it"""
    x = D[0] + U[0] * f * FT
    z = D[1] + U[1] * f * FT + south * FT
    return x * 100.0, z * 100.0


GRID = json.load(open(LAYOUT)).get("ground_grid") if STANDALONE else None


def ground_z(x, y, trees):
    """The landscape height under (x, y): the browser's ground grid (standalone), else inverse-distance from the layout's trees (their z is the heightmap)."""
    if GRID:
        fx = min(max(x / 100.0 - GRID["x0_m"], 0.0), GRID["nx"] - 1.001) / GRID["cs_m"]
        fz = min(max(y / 100.0 - GRID["z0_m"], 0.0), GRID["nz"] - 1.001) / GRID["cs_m"]
        i, j = int(fx), int(fz)
        tx, tz = fx - i, fz - j
        h = GRID["h_cm"]
        return (h[j][i] * (1 - tx) * (1 - tz) + h[j][i + 1] * tx * (1 - tz) + h[j + 1][i] * (1 - tx) * tz + h[j + 1][i + 1] * tx * tz)
    near = sorted(trees, key=lambda t: (t["x"] - x) ** 2 + (t["y"] - y) ** 2)[:4]
    wsum = zsum = 0.0
    for t in near:
        w = 1.0 / (1.0 + math.hypot(t["x"] - x, t["y"] - y))
        wsum += w
        zsum += w * t["z"]
    return zsum / wsum


def make_instance(name, colour, rough):
    path = f"{MI_DIR}/{name}"
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    parent = assets.load_asset("/Game/World/M_WorldTint")
    if parent is None:
        return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = tools.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(r=colour[0], g=colour[1], b=colour[2], a=1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    mel.set_material_instance_scalar_parameter_value(mi, "Emissive", 0.0)
    assets.save_loaded_asset(mi)
    return mi


def spawn(cls, loc, rot=(0.0, 0.0, 0.0), label=None, folder=None):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if a is None:
        raise RuntimeError(f"could not spawn {cls}")
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


def prop(mesh, loc, rot, scale, mat, label, folder, tag="LDSCampaign"):
    a = spawn(unreal.StaticMeshActor, loc, rot, label, folder)
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    c.set_world_scale3d(unreal.Vector(*scale))
    c.set_collision_profile_name("NoCollision")
    c.set_cast_shadow(True)
    if mat:
        c.set_material(0, mat)
    a.set_editor_property("tags", [unreal.Name(tag)])
    a.set_editor_property("hidden", True)   # the campaign director shows it
    return a


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    trees = json.load(open(LAYOUT))["trees"]
    if os.path.exists(os.path.join(ROOT, "Content", MAP_FILE)):
        if not levels.load_level(MAP):
            raise RuntimeError(f"could not load {MAP}")
        for a in actors.get_all_level_actors():
            if not isinstance(a, (unreal.Brush, unreal.WorldSettings)):
                actors.destroy_actor(a)
    elif not levels.new_level(MAP):
        raise RuntimeError(f"could not create {MAP}")

    cyl = assets.load_asset("/Engine/BasicShapes/Cylinder")
    cube = assets.load_asset("/Engine/BasicShapes/Cube")
    wood = make_instance("MI_CampaignWood", (0.09, 0.06, 0.03), 0.9)
    stone = make_instance("MI_CampaignStone", (0.2, 0.18, 0.15), 0.95)
    string = make_instance("MI_CampaignString", (0.8, 0.7, 0.42), 0.8)

    # the dig spots
    for key, f, south, name, verb, secs in SPOTS:
        x, y = at(f, south)
        z = ground_z(x, y, trees)
        a = spawn(unreal.LDSCampaignDigSpot, (x, y, z), label=f"Dig_{key}", folder="Campaign/Spots")
        a.set_editor_property("spot_key", unreal.Name(key))
        a.set_editor_property("spot_name", name)
        a.set_editor_property("verb", verb)
        a.set_editor_property("dig_seconds", secs)
        log(f"{key}: ({x:.0f}, {y:.0f}, {z:.0f})")

    # the tape: stakes and the taut line
    for f in (0, 8, 27, 33, 36, 45):
        x, y = at(f)
        z = ground_z(x, y, trees)
        prop(cyl, (x, y, z + 30.0), (0, 0, 0), (0.055, 0.055, 0.7), wood, f"Stake_{f}ft", "Campaign/Tape")
    (x0, y0), (x1, y1) = at(0), at(45)
    z0, z1 = ground_z(x0, y0, trees), ground_z(x1, y1, trees)
    length = math.hypot(x1 - x0, y1 - y0)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    prop(cyl, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2 + 60.0), (0, 90.0, yaw), (0.012, 0.012, length / 100.0), string, "String", "Campaign/Tape")

    # the false wall: a dry-stone stack across the line from 42 to 45 feet (the browser's R = mulberry32(42); a fixed seed here)
    wx, wy = at(43.5)
    wz = ground_z(wx, wy, trees)
    across = math.degrees(math.atan2(0.772, 0.635))   # the stack runs across the line
    rnd = random.Random(42)
    ca, sa = math.cos(math.radians(across)), math.sin(math.radians(across))
    n = 0
    for row in range(5):
        for i in range(9 - row):
            w = 0.35 + rnd.random() * 0.25
            h = 0.18 + rnd.random() * 0.1
            d = 0.5 + rnd.random() * 0.3
            lx = -1.6 + row * 0.18 + i * 0.4 + rnd.random() * 0.06   # along the stack
            ly = (rnd.random() - 0.5) * 0.1                           # along the string
            lz = 0.1 + row * 0.22
            # local frame at yaw = across: X across the line, Y along it (the Y axis of the browser's group is its z)
            px = wx + (lx * ca - ly * sa) * 100.0
            py = wy + (lx * sa + ly * ca) * 100.0
            prop(cube, (px, py, wz + lz * 100.0), (rnd.random() * 6, rnd.random() * 17, across + rnd.random() * 6), (w, d, h), stone,
                 f"WallStone_{n}", "Campaign/Wall", tag="LDSCampaignWall")
            n += 1
    log(f"{n} wall stones")

    levels.save_current_level()
    log(f"saved {MAP}")


main()
