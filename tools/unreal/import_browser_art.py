"""Import the browser game's art from SourceArt/BrowserGame into /Game/Imported/BrowserGame.

Run headless:
  UnrealEditor-Cmd.exe <project>.uproject -run=pythonscript -script="<abs path>/tools/unreal/import_browser_art.py"
or from the editor's Python console: exec(open(r"<abs path>").read())

GLBs go through Interchange (meshes, skeletons, animations, embedded textures).
The tiling material sets are plain JPEGs: normals are OpenGL (+Y), so their green channel is flipped;
ORM maps are linear (R = AO, G = roughness, B = metal, the same packing Unreal uses).
"""
import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT_DIR, "SourceArt", "BrowserGame")
DEST = "/Game/Imported/BrowserGame"

# folder under SourceArt/BrowserGame -> folder under DEST
GLB_FOLDERS = {
    "Viewmodels": "Viewmodels",
    "Characters": "Characters",
    "Props": "Props",
    "Vegetation": "Vegetation",
    "PlayerBody": "PlayerBody",
    "Scan": "Scan",
}
TEXTURE_FOLDERS = ["Materials", "Vegetation", "Forge"]
SKIP_GLB = {"hound.glb", "brute.glb",   # replaced in the game by wolf.glb and craftsman.glb
            "anim.glb", "m_anims.glb", "gallery.glb"}  # handled by import_fixups.py

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def make_task(filename, destination):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    task.save = True
    return task


def import_glbs():
    tasks = []
    for src_folder, dst_folder in GLB_FOLDERS.items():
        root = os.path.join(SRC, src_folder)
        if not os.path.isdir(root):
            continue
        for name in sorted(os.listdir(root)):
            if not name.lower().endswith(".glb") or name in SKIP_GLB:
                continue
            stem = os.path.splitext(name)[0]
            tasks.append(make_task(os.path.join(root, name), f"{DEST}/{dst_folder}/{stem}"))
    unreal.log(f"[import] {len(tasks)} GLB files")
    asset_tools.import_asset_tasks(tasks)
    for t in tasks:
        unreal.log(f"[import] {os.path.basename(t.filename)} -> {len(t.imported_object_paths)} assets")


def texture_role(name):
    n = name.lower()
    if "normal" in n or n.endswith("_n.jpg") or n.endswith("_n.png"):
        return "normal"
    if "orm" in n:
        return "orm"
    return "color"


def import_textures():
    tasks = []
    for folder in TEXTURE_FOLDERS:
        root = os.path.join(SRC, folder)
        for dirpath, _, files in os.walk(root):
            rel = os.path.relpath(dirpath, SRC).replace("\\", "/")
            for name in sorted(files):
                if name.lower().endswith((".jpg", ".jpeg", ".png")):
                    tasks.append(make_task(os.path.join(dirpath, name), f"{DEST}/Textures/{rel}"))
    unreal.log(f"[import] {len(tasks)} textures")
    asset_tools.import_asset_tasks(tasks)

    for t in tasks:
        role = texture_role(os.path.basename(t.filename))
        for path in t.imported_object_paths:
            tex = unreal.EditorAssetLibrary.load_asset(path)
            if not isinstance(tex, unreal.Texture2D):
                continue
            if role == "normal":
                tex.set_editor_property("srgb", False)
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                tex.set_editor_property("flip_green_channel", True)
            elif role == "orm":
                tex.set_editor_property("srgb", False)
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            unreal.EditorAssetLibrary.save_loaded_asset(tex)


def main():
    if not os.path.isdir(SRC):
        unreal.log_error(f"[import] {SRC} is missing; run tools/sync_source_art.sh first")
        return
    import_glbs()
    import_textures()
    unreal.log("[import] done")


main()
