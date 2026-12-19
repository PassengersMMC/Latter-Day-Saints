import unreal
mel = unreal.MaterialEditingLibrary
w = unreal.load_object(None, "/Game/Maps/L_Valley.L_Valley")
unreal.log("loaded %s" % w)
cl = unreal.EditorAssetLibrary.load_asset("/Game/Maps/L_Valley")
ac = unreal.EditorLevelLibrary.get_all_level_actors() if hasattr(unreal.EditorLevelLibrary,"get_all_level_actors") else []
for a in ac:
    if isinstance(a, unreal.VolumetricCloud):
        c = a.get_component_by_class(unreal.VolumetricCloudComponent)
        m = c.get_editor_property("material")
        unreal.log("CLOUDMAT %s" % m)
        if m:
            base = m
            while hasattr(base, "parent") and base.parent: base = base.parent
            unreal.log("CLOUDBASE %s scalars=%s vectors=%s" % (base.get_path_name(), mel.get_scalar_parameter_names(m), mel.get_vector_parameter_names(m)))
        for p in ("layer_bottom_altitude","layer_height","tracing_start_max_distance","tracing_max_distance","ground_albedo"):
            unreal.log("CLOUD %s=%s" % (p, c.get_editor_property(p)))
    if isinstance(a, unreal.WindDirectionalSource) or "Wind" in a.get_class().get_name():
        unreal.log("WIND %s" % a)
    if isinstance(a, (unreal.PointLight, unreal.SpotLight)):
        unreal.log("LAMP %s" % a.get_actor_label())
unreal.log("ACTORS %d" % len(ac))
