"""Stream the valley's sub-levels into /Game/Maps/L_Valley (always loaded) and save it.

  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/attach_valley_sublevels.py

Each sub-level is built by its own script and holds world-space actors:
  L_Valley_Woods  Bentley Branch: the scan and its trees     tools/unreal/build_woods_level.py
  L_Valley_Town   Chapmanville, 420 m down the valley         tools/unreal/build_town_level.py
  L_Valley_Cover  grass, ferns, weeds, bushes, rocks, river   tools/unreal/build_cover_level.py
  L_Valley_Gameplay  doors, wall guns, drink machines, the serpent's egg, the muster bell   tools/unreal/build_gameplay_level.py
  L_Valley_Campaign  the Bentley Branch survey: dig spots, tape, the false wall   tools/unreal/build_campaign_level.py
  L_Valley_Hills  wooded hillsides: trees (far proxies beyond 120 m) and boulders   tools/unreal/build_hills_level.py
create_valley_map.py calls attach() too, so rebuilding the landscape keeps them. Safe to re-run.
"""
import unreal

MAP = "/Game/Maps/L_Valley"
SUBLEVELS = ["/Game/Maps/Valley/L_Valley_Woods", "/Game/Maps/Valley/L_Valley_Town", "/Game/Maps/Valley/L_Valley_Cover",
             "/Game/Maps/Valley/L_Valley_Hills", "/Game/Maps/Valley/L_Valley_Gameplay",
             "/Game/Maps/Valley/L_Valley_Fort", "/Game/Maps/Valley/L_Valley_Campaign"]


def attach(world):
    # Loaded levels, by package name: an already-attached sub-level is loaded with the map.
    have = {lvl.get_outermost().get_name() for lvl in unreal.EditorLevelUtils.get_levels(world)}
    added = 0
    for path in SUBLEVELS:
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.log_warning(f"[sublevels] {path} missing: run its build script")
            continue
        if path in have:
            continue
        if unreal.EditorLevelUtils.add_level_to_world(world, path, unreal.LevelStreamingAlwaysLoaded):
            added += 1
        else:
            unreal.log_warning(f"[sublevels] could not add {path}")
    unreal.log(f"[sublevels] {added} added; loaded before: {sorted(have)}")
    return added


if __name__ == "__main__":
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    level_editor.load_level(MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    attach(world)
    level_editor.save_all_dirty_levels()
    unreal.log(f"[sublevels] saved {MAP}")
