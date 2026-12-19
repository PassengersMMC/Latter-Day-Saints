import unreal
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
st = {"f": 0, "s": False, "t0": None, "q": None, "h": None}
RELIC = unreal.load_class(None, "/Script/LatterDaySaints.LDSRelic")
FORGE = unreal.load_class(None, "/Script/LatterDaySaints.LDSForge")
def L(m): unreal.log(f"[mods] {m}")
def tick(_):
    st["f"] += 1; f = st["f"]
    if not st["s"]:
        if f == 30: le.editor_request_begin_play(); st["s"] = True
        return
    if st["q"] is not None:
        if f >= st["q"]:
            unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
        return
    w = ed.get_game_world()
    if w is None: return
    if st["t0"] is None: st["t0"] = f
    k = f - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    if not pawn: return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
    ps = pc.player_state
    shop = ps.get_component_by_class(unreal.LDSShopComponent)
    wc = pawn.get_component_by_class(unreal.LDSWeaponComponent)
    fg = unreal.GameplayStatics.get_all_actors_of_class(w, FORGE)
    def info(t):
        cw = wc.get_current_weapon()
        L(f"{t}: key={cw.key} ammo={cw.ammo} mag={wc.get_magazine_size()} forge={shop.get_forge_level(cw.key)} dmgx={shop.get_damage_multiplier()*shop.get_forge_damage_multiplier(cw.key)} cd_mult={shop.get_fire_interval_multiplier()} inf={shop.is_infinite_magazine()} taken={shop.get_damage_taken_multiplier()}")
    def grab():
        for r in unreal.GameplayStatics.get_all_actors_of_class(w, RELIC):
            pawn.set_actor_location(r.get_actor_location() + unreal.Vector(0,0,20), False, True)
    if k in (290, 430, 720): grab()
    if k == 100: cmd("LDSPoints 50000"); cmd("LDSWeapon give carbine"); L(f"forges={len(fg)}")
    if k == 130 and fg:
        loc = fg[0].get_actor_location(); fw = fg[0].get_actor_forward_vector()
        pawn.set_actor_location(loc + fw*130 + unreal.Vector(0,0,100), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0,pitch=0,yaw=0))
    if k == 150: info("before forge")
    if k in (160, 200, 240): cmd("LDSUse")
    if k in (170, 210, 250): info("after forge")
    if k == 270: cmd("LDSDrop relic 3")  # redstone
    if k == 330: info("redstone")
    if 340 <= k < 400 and k % 3 == 0: cmd("LDSWeapon fire")
    if k == 400: info("redstone after 20 shots")
    if k == 410: cmd("LDSDrop relic 5")
    if k == 440: info("fifteen")
    if k == 470: cmd("LDSHurtSelf 20")
    if k == 700: cmd("LDSDrop relic 7")
    if k == 740: info("heart")
    if k == 760: cmd("LDSHurtSelf 99999"); cmd("LDSHurtSelf 10")
    if k == 800: cmd("LDSHurtSelf 99999")
    if k == 1400: le.editor_request_end_play(); st["q"] = f + 60
st["h"] = unreal.register_slate_post_tick_callback(tick)
