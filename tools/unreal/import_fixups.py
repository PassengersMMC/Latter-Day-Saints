"""Second-pass imports for files the plain Interchange import can't read as they are.

* Props/gallery.glb: the hospital gallery, decoded from meshopt by tools/gltf/decompress.mjs.
* PlayerBody/m_anims.glb: the male body with the 47 player clips from anim.glb merged in by
  tools/gltf/merge_anims.mjs (anim.glb alone has no mesh, so Interchange imports nothing from it).
  The weapon and ik_w helper nodes have no counterpart on the body; weapons attach to a socket instead.
Both are produced by tools/sync_source_art.sh.
"""
import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT_DIR, "SourceArt", "BrowserGame")
DEST = "/Game/Imported/BrowserGame"

JOBS = [
    (os.path.join(SRC, "Props", "gallery.glb"), f"{DEST}/Props/gallery"),
    (os.path.join(SRC, "PlayerBody", "m_anims.glb"), f"{DEST}/PlayerBody/m_anims"),
]

tasks = []
for filename, destination in JOBS:
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    task.save = True
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for task in tasks:
    anims = [p for p in task.imported_object_paths
             if (a := unreal.load_asset(p)) and isinstance(a, unreal.AnimSequence)]
    unreal.log(f"[fixups] {os.path.basename(task.filename)} -> {len(task.imported_object_paths)} assets, {len(anims)} animations")
