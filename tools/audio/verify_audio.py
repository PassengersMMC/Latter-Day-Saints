"""Headless check: load every sound wave under /Game/Audio, log its duration, channels and class.
  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/audio/verify_audio.py -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""
import unreal

eal = unreal.EditorAssetLibrary
bad = 0
n = 0
for folder in ("/Game/Audio/Imported", "/Game/Audio/SFX"):
    for p in sorted(eal.list_assets(folder, recursive=False, include_folder=False)):
        w = eal.load_asset(p)
        if not isinstance(w, unreal.SoundWave):
            continue
        n += 1
        d = w.get_editor_property("duration")
        ch = w.get_editor_property("num_channels")
        sc = w.get_editor_property("sound_class_object")
        lp = w.get_editor_property("looping")
        ok = d > 0.05
        bad += 0 if ok else 1
        unreal.log("[verify_audio] %s %-22s dur=%.2fs ch=%s loop=%s class=%s" % ("OK " if ok else "BAD", w.get_name(), d, ch, lp, sc.get_name() if sc else None))
for p in ("/Game/Audio/Control/SM_Default", "/Game/Audio/Attenuation/ATT_GunFar", "/Game/Audio/Attenuation/ATT_Enemy", "/Game/Audio/Attenuation/ATT_UI"):
    unreal.log("[verify_audio] %s exists=%s" % (p, eal.does_asset_exist(p)))
unreal.log("[verify_audio] %d waves, %d bad" % (n, bad))
