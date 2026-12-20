"""vm4_mkspec.py <out.json> <tag> [weapons...] : hip, orbit close-up and ads shots per weapon (Afternoon)."""
import json, sys
out, tag = sys.argv[1], sys.argv[2]
ws = sys.argv[3:] or "carbine battle lever bolt smg pump autoshot sawn lmg minigun rocket nade plasma rail crossbow flame ray pistol revolver claw sword maul trowel".split()
spec = []
first = True
for w in ws:
    hip = {"name": f"{tag}_{w}_hip", "weapon": w, "aim": False, "settle": 150,
           "cvars": {"lds.vm.Orbit.Dist": 0, "lds.vm.Fov": 100}}
    if first:
        hip["pre"] = ["LDSAtmos Afternoon"]; first = False
    spec.append(hip)
    spec.append({"name": f"{tag}_{w}_orb", "weapon": w, "aim": False,
                 "cvars": {"lds.vm.Orbit.Dist": 75, "lds.vm.Orbit.Yaw": -70, "lds.vm.Orbit.Pitch": -10, "lds.vm.Fov": 42}})
json.dump(spec, open(out, "w"), indent=1)
