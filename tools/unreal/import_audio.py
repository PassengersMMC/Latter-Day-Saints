"""Import the game's audio into Unreal, headless. Run:

  UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/import_audio.py -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput

What it does
  1. (Re)converts the browser game's 7 public-domain MP3s to WAV with ffmpeg   -> SourceArt/Audio/Recorded/*.wav
     (Unreal's importer does not read MP3), when the MP3s are present and ffmpeg is on PATH.
  2. Imports SourceArt/Audio/Recorded/*.wav -> /Game/Audio/Imported
     and        SourceArt/Audio/*.wav          -> /Game/Audio/SFX     (made by tools/audio/synth_sfx.py)
  3. Creates sound classes, a sound mix and attenuation presets under /Game/Audio/Control and /Game/Audio/Attenuation,
     and assigns each wave to its class (Ambience for amb_*, UI for ui_*/hit/kill markers, otherwise SFX) and sets looping.
"""
import glob
import os
import shutil
import subprocess

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
ART = os.path.join(ROOT, "SourceArt", "Audio")
REC = os.path.join(ART, "Recorded")
BROWSER_SOUNDS = r"C:\Users\Admin\.t3\scratch\2026-12-11-4-18-2026-glb-t3-e9825c86\sounds"

LOOPS = {"amb_woods", "amb_town", "amb_fire", "amb_night", "amb_storm", "rain_light", "rain_heavy", "portal_hum", "music_drone",
         "flame_loop", "minigun_loop", "bee_buzz"}
UI = {"ui_click", "ui_wave", "hit_marker", "headshot", "kill_confirm", "deny", "chime_up", "chime_win", "purchase",
      "perk_drink", "mystery_box"}

# sound class name -> (volume, parent)
CLASSES = {
    "SC_Master": (1.0, None),
    "SC_SFX": (1.0, "SC_Master"),
    "SC_Music": (0.6, "SC_Master"),
    "SC_UI": (0.9, "SC_Master"),
    "SC_Ambience": (0.7, "SC_Master"),
}

at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def log(*a):
    unreal.log("[import_audio] " + " ".join(str(x) for x in a))


def convert_mp3():
    ff = shutil.which("ffmpeg")
    if not ff or not os.path.isdir(BROWSER_SOUNDS):
        log("skipping mp3 conversion (ffmpeg or the browser sounds folder is missing); using existing Recorded/*.wav")
        return
    os.makedirs(REC, exist_ok=True)
    for f in glob.glob(os.path.join(BROWSER_SOUNDS, "*.mp3")):
        out = os.path.join(REC, os.path.splitext(os.path.basename(f))[0] + ".wav")
        subprocess.run([ff, "-y", "-loglevel", "error", "-i", f, "-ar", "44100", "-ac", "1", "-c:a", "pcm_s16le", out], check=True)
        log("converted", os.path.basename(f))


def import_dir(files, dest):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", os.path.splitext(os.path.basename(f))[0])
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        t.set_editor_property("factory", unreal.SoundFactory())
        tasks.append(t)
    if tasks:
        at.import_asset_tasks(tasks)
    log("imported", len(tasks), "into", dest)


def make(name, folder, asset_cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    a = at.create_asset(name, folder, asset_cls, factory)
    if not a:
        log("FAILED to create", path)
    return a


def build_controls():
    cls = {}
    for name, (vol, parent) in CLASSES.items():
        sc = make(name, "/Game/Audio/Control", unreal.SoundClass, unreal.SoundClassFactory())
        props = sc.get_editor_property("properties")
        props.set_editor_property("volume", vol)
        sc.set_editor_property("properties", props)
        cls[name] = sc
    # parent -> children
    master = cls["SC_Master"]
    kids = [cls[n] for n in CLASSES if n != "SC_Master"]
    try:
        master.set_editor_property("child_classes", kids)
    except Exception as e:
        log("could not set child_classes:", e)
    for n, sc in cls.items():
        eal.save_loaded_asset(sc)

    mix = make("SM_Default", "/Game/Audio/Control", unreal.SoundMix, unreal.SoundMixFactory())
    adj = []
    for n, sc in cls.items():
        if n == "SC_Master":
            continue
        e = unreal.SoundClassAdjuster()
        e.set_editor_property("sound_class_object", sc)
        e.set_editor_property("volume_adjuster", 1.0)
        e.set_editor_property("pitch_adjuster", 1.0)
        e.set_editor_property("apply_to_children", True)
        adj.append(e)
    mix.set_editor_property("sound_class_effects", adj)
    eal.save_loaded_asset(mix)

    # attenuation presets
    def att(name, inner, falloff, spatialize=True, attenuate=True, lpf=None, shape_extra=None, occlude=None):
        a = make(name, "/Game/Audio/Attenuation", unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = a.get_editor_property("attenuation")   # (re)applied every run, so changes here reach existing assets
        s.set_editor_property("attenuate", attenuate)
        s.set_editor_property("spatialize", spatialize)
        s.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
        s.set_editor_property("attenuation_shape_extents", unreal.Vector(inner, 0, 0))
        s.set_editor_property("falloff_distance", falloff)
        s.set_editor_property("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND)
        if lpf:
            s.set_editor_property("attenuate_with_lpf", True)
            s.set_editor_property("lpf_radius_min", lpf[0])
            s.set_editor_property("lpf_radius_max", lpf[1])
            s.set_editor_property("lpf_frequency_at_min", 20000.0)
            s.set_editor_property("lpf_frequency_at_max", 1800.0)
        if occlude:   # (low-pass Hz behind geometry, volume multiplier behind geometry): one visibility trace per playing sound
            try:
                s.set_editor_property("enable_occlusion", True)
                s.set_editor_property("occlusion_low_pass_filter_frequency", occlude[0])
                s.set_editor_property("occlusion_volume_attenuation", occlude[1])
                s.set_editor_property("occlusion_interpolation_time", 0.25)
                s.set_editor_property("use_complex_collision_for_occlusion", False)
            except Exception as e:
                log("occlusion not set on", name, e)
        a.set_editor_property("attenuation", s)
        eal.save_loaded_asset(a)
        return a

    # distances are in cm
    att("ATT_GunFar", 300.0, 25000.0, lpf=(3000.0, 25000.0), occlude=(4500.0, 0.6))      # a gunshot is heard across the valley, dulled behind walls
    att("ATT_GunNear", 150.0, 6000.0, lpf=(1500.0, 6000.0))        # reloads, mechanics, melee
    att("ATT_Enemy", 250.0, 4500.0, lpf=(1500.0, 4500.0), occlude=(1800.0, 0.55))          # growls and groans, ~45 m
    att("ATT_Footstep", 100.0, 2500.0, lpf=(800.0, 2500.0), occlude=(1200.0, 0.5))
    att("ATT_World", 300.0, 12000.0, lpf=(2000.0, 12000.0), occlude=(3000.0, 0.7))        # bells, doors, props
    att("ATT_UI", 0.0, 0.0, spatialize=False, attenuate=False)     # 2D
    return cls


def assign(cls):
    n = 0
    for folder in ("/Game/Audio/SFX", "/Game/Audio/Imported"):
        for p in eal.list_assets(folder, recursive=False, include_folder=False):
            w = eal.load_asset(p)
            if not isinstance(w, unreal.SoundWave):
                continue
            name = w.get_name()
            if name.startswith(("amb_", "rain_")) or name == "portal_hum":
                c = "SC_Ambience"
            elif name.startswith(("sting_", "music_")):
                c = "SC_Music"
            elif name in UI:
                c = "SC_UI"
            else:
                c = "SC_SFX"
            w.set_editor_property("sound_class_object", cls[c])
            w.set_editor_property("looping", name in LOOPS)
            eal.save_loaded_asset(w)
            n += 1
    log("assigned classes to", n, "waves")


def main():
    convert_mp3()
    import_dir(sorted(glob.glob(os.path.join(REC, "*.wav"))), "/Game/Audio/Imported")
    import_dir(sorted(glob.glob(os.path.join(ART, "*.wav"))), "/Game/Audio/SFX")
    cls = build_controls()
    assign(cls)
    log("done")


main()
