"""Headless sanity check of the I4 materials: load, count expressions, recompile, report. Logs [matcheck] lines."""
import unreal
mel = unreal.MaterialEditingLibrary
PATHS = ["/Game/Materials/Landscape/M_ValleyGround", "/Game/Materials/Town/M_TownGround"] + [
    f"/Game/World/Fort/M_Fort{n}" for n in ("Wood", "Plank", "Grave", "Stone", "Soil", "Iron", "Brass", "Lamp", "Mosaic", "Veil")]
for p in PATHS:
    m = unreal.load_asset(p)
    if m is None:
        unreal.log_error(f"[matcheck] MISSING {p}")
        continue
    n = mel.get_num_material_expressions(m)
    mel.recompile_material(m)
    try:
        stats = mel.get_statistics(m)
        s = f"instr ps {stats.num_pixel_shader_instructions} vs {stats.num_vertex_shader_instructions}"
    except Exception as e:  # noqa: BLE001
        s = f"stats n/a ({e})"
    params = [str(x) for x in mel.get_scalar_parameter_names(m)]
    unreal.log(f"[matcheck] {p} nodes={n} {s} scalars={params}")
unreal.log("[matcheck] done")
