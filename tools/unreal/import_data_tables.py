"""Import Data/*.csv as DataTables under /Game/Data (re-run after editing a CSV).

Each entry maps a CSV to the C++ row struct it uses. Add rows here as structs are written.
"""
import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DATA_DIR = os.path.join(PROJECT_DIR, "Data")
DEST = "/Game/Data"

TABLES = {
    "weapons.csv": ("DT_Weapons", "/Script/LatterDaySaints.LDSWeaponRow"),
}


def import_table(csv_name, asset_name, struct_path):
    struct = unreal.load_object(None, struct_path)
    if struct is None:
        unreal.log_error(f"[data] row struct {struct_path} not found (is the C++ module built?)")
        return
    factory = unreal.CSVImportFactory()
    settings = factory.get_editor_property("automated_import_settings")
    settings.set_editor_property("import_type", unreal.CSVImportType.ECSV_DATA_TABLE)
    settings.set_editor_property("import_row_struct", struct)

    task = unreal.AssetImportTask()
    task.filename = os.path.join(DATA_DIR, csv_name)
    task.destination_path = DEST
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.factory = factory
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    table = unreal.load_asset(f"{DEST}/{asset_name}")
    rows = unreal.DataTableFunctionLibrary.get_data_table_row_names(table) if table else []
    unreal.log(f"[data] {csv_name} -> {DEST}/{asset_name}: {len(rows)} rows")


for csv_name, (asset_name, struct_path) in TABLES.items():
    import_table(csv_name, asset_name, struct_path)
