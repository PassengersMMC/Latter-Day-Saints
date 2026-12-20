import os, runpy
runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "fix_town_vcol.py"))
os.environ["LDS_I4_SPEC"] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Saved", "i4p", "town_lift.json")
runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "i4_shots.py"))
