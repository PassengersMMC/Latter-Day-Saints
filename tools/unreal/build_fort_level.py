"""Create /Game/Maps/Valley/L_Valley_Fort: the fortified field in Bentley Branch and the pillar portals, as a sub-level of L_Valley.

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_fort_level.py" -nosplash -unattended

Full editor, not a commandlet (materials need a renderer, and the floor is found by line traces in the loaded valley). It loads
L_Valley with its sub-levels, waits for them, traces the true floor under everything it places, then makes a new level, fills it,
saves it, and quits. Re-runnable (it replaces the level). Run attach_valley_sublevels.py afterwards to stream it.

The browser's FORT (main.js ~6310 to 6420), browser metres (x, y up, z) -> Unreal cm (X = x*100, Y = z*100, Z = y*100). The field is
hx = 50, hz = 56 m round the woods' origin.
  * Wire: a timber post every ~2.6 m (leaning a little) and four strands, a slantwise tie, barbs, all HISMs; the wire is broken by the
    twelve breaches. Spiked logs set out in front of every fifth span. Invisible pawn-only walls (ALDSFortWall) between the breaches
    keep players in and the dead out: shots and projectiles pass the wire.
  * 12 x ALDSBreach: timber frame, lamp, emblem plaque, 5 planks (BreachIndex 0..11: sides (0,-1), (0,1), (-1,0), (1,0), three to a side).
  * Graves: four rows outside the wire on every side, a mound and a marker each (a nailed cross, a cross with its arm slipped, a peaked
    headboard), with lanes left clear before the breaches. Marker and mound meshes are generated here (/Game/World/Fort/SM_*).
  * Four obelisks, one in each corner, with a gilt cap and the emblem facing the field.
  * Portals (ALDSPortal): woods 0 (-30,-22) and 1 (30,26) pair with the town's two, woods 2 (-28,32) and 3 (28,-32) pair with each
    other. Town ones are placed from SourceArt/Town/chapmanville_data.json's portals, with the town at town_centre_world_cm.
Materials, built here under /Game/World/Fort: M_FortWood, M_FortPlank, M_FortGrave, M_FortStone, M_FortSoil, M_FortIron, M_FortBrass,
M_FortLamp, M_FortMosaic, M_FortVeil.
  LDS_FORT_SKIP_MESHES=1   reuse the generated marker/mound/obelisk meshes
  LDS_TOWN_LIFT_CM=6       must match the town's
"""
import json
import math
import os
import random
import struct

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "SourceArt", "Town", "chapmanville_data.json")
VALLEY = os.path.join(ROOT, "SourceArt", "Terrain", "bentley_valley.json")
BUILD = os.path.join(ROOT, "Saved", "FortBuild")
MAP_DIR, MAP_NAME = "/Game/Maps/Valley", "L_Valley_Fort"
# LDS_FORT_TARGET=woods: the fort of the separate map L_Woods (docs/maps.md): /Game/Maps/Woods/L_Woods_Fort, floor traced in L_Woods, the woods' four
# pairs only. Pairs 0 and 1 are the way to L_Town (cross-map: DestMap/DestPortalId, the run carried by Game/LDSTravel), 2 and 3 pair each other.
# Existing materials and meshes are reused (nothing is rebuilt), and a muster bell stands by each of the two pairs that lead to the town.
WOODS = os.environ.get("LDS_FORT_TARGET") == "woods"
if WOODS:
    MAP_DIR, MAP_NAME = "/Game/Maps/Woods", "L_Woods_Fort"
FOLDER = "/Game/World/Fort"
TEX = "/Game/Imported/BrowserGame/Textures/Materials"
LIFT_CM = float(os.environ.get("LDS_TOWN_LIFT_CM", "6"))
SKIP_MESHES = os.environ.get("LDS_FORT_SKIP_MESHES") == "1" or WOODS   # the woods map reuses the generated meshes
HX, HZ = 50.0, 56.0

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log(f"[fort] {msg}")


# ---------------------------------------------------------------- materials

def build_material(name, builder, unlit=False, additive=False):
    path = f"{FOLDER}/{name}"
    if assets.does_asset_exist(path):
        # rebuilt in place: the loaded levels hold references, so the asset can't be deleted
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    y = [0]

    def node(cls, x=-1000):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -1600)
        n.set_editor_property("r", v)
        return n

    def vec3(r, g, b):
        n = node(unreal.MaterialExpressionConstant3Vector, -1600)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    def param(pname, v):
        n = node(unreal.MaterialExpressionScalarParameter, -1600)
        n.set_editor_property("parameter_name", pname)
        n.set_editor_property("default_value", v)
        return n

    def vparam(pname, c):
        n = node(unreal.MaterialExpressionVectorParameter, -1600)
        n.set_editor_property("parameter_name", pname)
        n.set_editor_property("default_value", unreal.LinearColor(*c))
        return n

    def op(cls, a, b):
        n = node(cls, -900)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def un(cls, a, x=-700):
        n = node(cls, x)
        mel.connect_material_expressions(a, "", n, "")
        return n

    def mask(src, chans):
        # All four flags explicitly: a new ComponentMask defaults to R, G and B on.
        n = node(unreal.MaterialExpressionComponentMask, -700)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def texture(sub, kind, uv):
        n = node(unreal.MaterialExpressionTextureSample, -1000)
        n.set_editor_property("texture", unreal.load_asset(f"{TEX}/{sub}/{kind}"))
        n.set_editor_property("sampler_type", {"albedo": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                                               "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                                               "orm": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind])
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if uv is not None:
            mel.connect_material_expressions(uv, "", n, "UVs")
        return n

    h = type("H", (), {"node": staticmethod(node), "const": staticmethod(const), "vec3": staticmethod(vec3),
                       "param": staticmethod(param), "vparam": staticmethod(vparam), "op": staticmethod(op),
                       "un": staticmethod(un), "mask": staticmethod(mask), "texture": staticmethod(texture)})
    P = unreal.MaterialProperty
    if unlit:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        if additive:
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
            mat.set_editor_property("two_sided", True)
        mel.connect_material_property(builder(mat, h), "", P.MP_EMISSIVE_COLOR)
    else:
        base, normal, rough, spec, metal = builder(mat, h)
        for src, prop in ((base, P.MP_BASE_COLOR), (normal, P.MP_NORMAL), (rough, P.MP_ROUGHNESS), (metal, P.MP_METALLIC)):
            mel.connect_material_property(src, "", prop)
        front = getattr(P, "MP_FRONT_MATERIAL", None)
        if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
            sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
            for src, names in ((base, ("BaseColor", "Base Color")), (normal, ("Normal",)), (rough, ("Roughness",)),
                               (metal, ("Metallic",)), (spec, ("Specular",))):
                if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
                    unreal.log_warning(f"[fort] {name}: no pin {names} on the shading models node")
            if not mel.connect_material_property(sm, "", front):
                unreal.log_warning(f"[fort] {name}: could not connect the front material")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    log(f"material {path}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


def textured(sub, tint, tile_u, tile_v, rough_gain=1.0, normal=True):
    def builder(mat, h):
        uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
        uv.set_editor_property("u_tiling", tile_u)
        uv.set_editor_property("v_tiling", tile_v)
        alb = h.op(unreal.MaterialExpressionMultiply, h.texture(sub, "albedo", uv), h.vec3(*tint))
        nrm = h.texture(sub, "normal", uv) if normal else h.vec3(0, 0, 1)
        orm = h.texture(sub, "orm", uv)
        rough = h.mask(orm, "g")
        if rough_gain != 1.0:
            rough = h.op(unreal.MaterialExpressionMultiply, rough, h.const(rough_gain))
        return alb, nrm, rough, h.const(0.4), h.const(0.0)
    return builder


def earth(sub, tint, mean, calm, tile=1.0):
    """Fresh-turned earth: the texture's contrast pulled `calm` of the way to its mean colour (so a mound doesn't read as a speckled boulder),
    tinted dark red-brown, fully rough, with the normal map halved."""
    def builder(mat, h):
        uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
        uv.set_editor_property("u_tiling", tile)
        uv.set_editor_property("v_tiling", tile)
        alb = h.texture(sub, "albedo", uv)
        lerp = h.node(unreal.MaterialExpressionLinearInterpolate, -300)
        mel.connect_material_expressions(alb, "", lerp, "A")
        mel.connect_material_expressions(h.vec3(*mean), "", lerp, "B")
        mel.connect_material_expressions(h.const(calm), "", lerp, "Alpha")
        col = h.op(unreal.MaterialExpressionMultiply, lerp, h.vec3(*tint))
        nl = h.node(unreal.MaterialExpressionLinearInterpolate, -300)
        mel.connect_material_expressions(h.vec3(0, 0, 1), "", nl, "A")
        mel.connect_material_expressions(h.texture(sub, "normal", uv), "", nl, "B")
        mel.connect_material_expressions(h.const(0.5), "", nl, "Alpha")
        return col, nl, h.const(1.0), h.const(0.3), h.const(0.0)
    return builder


def flat(base, rough, metal):
    def builder(mat, h):
        return h.vec3(*base), h.vec3(0, 0, 1), h.const(rough), h.const(0.5), h.const(metal)
    return builder


def mosaic_builder(mat, h):
    uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
    grid = h.op(unreal.MaterialExpressionMultiply, uv, h.const(8.0))
    cell = h.un(unreal.MaterialExpressionFloor, grid)
    s = h.op(unreal.MaterialExpressionAdd, h.mask(cell, "r"), h.mask(cell, "g"))
    parity = h.op(unreal.MaterialExpressionMultiply, h.un(unreal.MaterialExpressionFrac, h.op(unreal.MaterialExpressionMultiply, s, h.const(0.5))), h.const(2.0))
    lerp = h.node(unreal.MaterialExpressionLinearInterpolate, -300)
    mel.connect_material_expressions(h.vec3(0.012, 0.011, 0.01), "", lerp, "A")
    mel.connect_material_expressions(h.vec3(0.4, 0.37, 0.32), "", lerp, "B")
    mel.connect_material_expressions(parity, "", lerp, "Alpha")
    return lerp, h.vec3(0, 0, 1), h.const(0.45), h.const(0.5), h.const(0.0)


def lamp_builder(mat, h):
    return h.op(unreal.MaterialExpressionMultiply, h.vec3(1.0, 0.55, 0.2), h.const(5.0))


def veil_builder(mat, h):
    uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
    u, v = h.mask(uv, "r"), h.mask(uv, "g")
    t = h.node(unreal.MaterialExpressionTime, -1800)
    # Soft at both sides and at top and bottom (the orientation of the plane's UVs doesn't matter then).
    su = h.un(unreal.MaterialExpressionSine, u); su.set_editor_property("period", 2.0)
    sv = h.un(unreal.MaterialExpressionSine, v); sv.set_editor_property("period", 2.0)
    edge = h.op(unreal.MaterialExpressionMultiply, h.op(unreal.MaterialExpressionMultiply, su, su), sv)
    # Streaks: two incommensurate stripe patterns across, broken up along the length and scrolling.
    s1 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionMultiply, u, h.const(23.0)))
    s2 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionMultiply, u, h.const(9.7)))
    scroll = h.op(unreal.MaterialExpressionSubtract, h.op(unreal.MaterialExpressionMultiply, v, h.const(5.0)),
                  h.op(unreal.MaterialExpressionMultiply, t, h.const(0.35)))
    s3 = h.un(unreal.MaterialExpressionSine, h.op(unreal.MaterialExpressionAdd, scroll, h.op(unreal.MaterialExpressionMultiply, s2, h.const(2.0))))
    streak = h.op(unreal.MaterialExpressionMultiply, s1, s3)
    streak = h.op(unreal.MaterialExpressionAdd, h.const(0.6), h.op(unreal.MaterialExpressionMultiply, streak, h.const(0.4)))
    col = h.op(unreal.MaterialExpressionMultiply, h.vparam("Color", (0.56, 0.78, 1.0, 1.0)), h.param("Intensity", 1.1))
    return h.op(unreal.MaterialExpressionMultiply, h.op(unreal.MaterialExpressionMultiply, col, h.param("Open", 0.5)),
                h.op(unreal.MaterialExpressionMultiply, edge, streak))


def make_materials(only=None):
    """only: optional set of keys to build (LDS_FORT_ONLY=grave,plank also works). Rebuilding several existing materials in one editor
    session has crashed the editor, so tint passes rebuild one per session."""
    if only is None and os.environ.get("LDS_FORT_ONLY"):
        only = set(os.environ["LDS_FORT_ONLY"].split(","))
    if not assets.does_directory_exist(FOLDER):
        assets.make_directory(FOLDER)
    m = {}
    specs = (
        ("wood", "M_FortWood", textured("wood_weathered", (0.62, 0.58, 0.52), 1.0, 2.0), {}),
        ("plank", "M_FortPlank", textured("wood_weathered", (0.84, 0.64, 0.45), 2.0, 1.0, 1.15), {}),
        ("grave", "M_FortGrave", textured("wood_weathered", (0.86, 0.82, 0.74), 1.0, 1.0), {}),
        ("stone", "M_FortStone", textured("stone_weathered", (0.60, 0.57, 0.52), 1.0, 2.0, 1.12), {}),
        ("soil", "M_FortSoil", earth("soil_loose", (0.58, 0.44, 0.34), (0.107, 0.078, 0.053), 0.6), {}),
        ("iron", "M_FortIron", flat((0.045, 0.04, 0.035), 0.55, 0.85), {}),
        ("brass", "M_FortBrass", flat((0.79, 0.6, 0.24), 0.3, 1.0), {}),
        ("lamp", "M_FortLamp", lamp_builder, {"unlit": True}),
        ("mosaic", "M_FortMosaic", mosaic_builder, {}),
        ("veil", "M_FortVeil", veil_builder, {"unlit": True, "additive": True}),
    )
    for key, name, builder, kw in specs:
        if only is None or key in only:
            m[key] = build_material(name, builder, **kw)
    return m


# ---------------------------------------------------------------- generated meshes (UE metres; +X is the face, +Y across, +Z up)

def write_glb(path, verts, norms, uvs, tris):
    """verts/norms in UE metres, tris index triples. Triangle order is fixed so the face looks along its normal."""
    gv = [(v[0], v[2], v[1]) for v in verts]
    gn = [(n[0], n[2], n[1]) for n in norms]
    idx = []
    for a, b, c in tris:
        pa, pb, pc = gv[a], gv[b], gv[c]
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        cr = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        nn = [sum(gn[k][i] for k in (a, b, c)) for i in range(3)]
        idx += (a, b, c) if sum(cr[i] * nn[i] for i in range(3)) >= 0 else (a, c, b)
    n = len(gv)
    pos = struct.pack(f"<{3 * n}f", *[c for v in gv for c in v])
    nor = struct.pack(f"<{3 * n}f", *[c for v in gn for c in v])
    tex = struct.pack(f"<{2 * n}f", *[c for v in uvs for c in v])
    ind = struct.pack(f"<{len(idx)}I", *idx)
    blob = pos + nor + tex + ind
    lo = [min(v[i] for v in gv) for i in range(3)]
    hi = [max(v[i] for v in gv) for i in range(3)]
    doc = {
        "asset": {"version": "2.0"},
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos)},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(nor)},
            {"buffer": 0, "byteOffset": len(pos) + len(nor), "byteLength": len(tex)},
            {"buffer": 0, "byteOffset": len(pos) + len(nor) + len(tex), "byteLength": len(ind)},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": n, "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": 1, "componentType": 5126, "count": n, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": n, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5125, "count": len(idx), "type": "SCALAR"},
        ],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3}]}],
        "nodes": [{"mesh": 0}], "scenes": [{"nodes": [0]}], "scene": 0,
    }
    js = json.dumps(doc).encode()
    js += b" " * (-len(js) % 4)
    blob += b"\0" * (-len(blob) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + blob)


def import_glb(path, dest_dir, name, material):
    target = f"{dest_dir}/{name}"
    if assets.does_asset_exist(target):
        assets.delete_asset(target)
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = f"{dest_dir}/_import_{name}"
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    mesh = next((unreal.load_asset(p) for p in task.imported_object_paths if isinstance(unreal.load_asset(p), unreal.StaticMesh)), None)
    if mesh is None:
        raise RuntimeError(f"import of {path} produced no static mesh")
    assets.rename_asset(mesh.get_path_name().split(".")[0], target)
    assets.delete_directory(f"{dest_dir}/_import_{name}")
    mesh = unreal.load_asset(target)
    mesh.set_material(0, material)
    assets.save_loaded_asset(mesh)
    return mesh


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(a):
    d = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / d, a[1] / d, a[2] / d)


class Mesh:
    """Flat-shaded convex pieces, UVs projected along the dominant normal axis (1 texture per metre)."""

    def __init__(self):
        self.v, self.n, self.uv, self.t = [], [], [], []

    def face(self, pts, centroid):
        nrm = norm(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0])))
        cx = [sum(p[i] for p in pts) / len(pts) for i in range(3)]
        if dot(nrm, sub(cx, centroid)) < 0:
            nrm = (-nrm[0], -nrm[1], -nrm[2])
        ax = max(range(3), key=lambda i: abs(nrm[i]))
        iu, iv = [(1, 2), (0, 2), (0, 1)][ax]
        base = len(self.v)
        for p in pts:
            self.v.append(p)
            self.n.append(nrm)
            self.uv.append((p[iu], -p[iv]))
        for k in range(1, len(pts) - 1):
            self.t.append((base, base + k, base + k + 1))

    def convex(self, faces):
        allp = [p for f in faces for p in f]
        c = tuple(sum(p[i] for p in allp) / len(allp) for i in range(3))
        for f in faces:
            self.face(f, c)

    def box(self, c, half, rot=lambda p: p):
        hx, hy, hz = half
        corners = {(sx, sy, sz): rot((sx * hx, sy * hy, sz * hz)) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)}
        corners = {k: (v[0] + c[0], v[1] + c[1], v[2] + c[2]) for k, v in corners.items()}
        q = lambda *ks: [corners[k] for k in ks]
        self.convex([q((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1)), q((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)),
                     q((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)), q((-1, 1, -1), (1, 1, -1), (1, 1, 1), (-1, 1, 1)),
                     q((-1, -1, -1), (-1, 1, -1), (-1, 1, 1), (-1, -1, 1)), q((1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1))])

    def frustum(self, z0, h, hw0, hw1):
        """four-sided taper, axis-aligned, base at z0"""
        b = [(-hw0, -hw0, z0), (hw0, -hw0, z0), (hw0, hw0, z0), (-hw0, hw0, z0)]
        t = [(-hw1, -hw1, z0 + h), (hw1, -hw1, z0 + h), (hw1, hw1, z0 + h), (-hw1, hw1, z0 + h)]
        faces = [b, t] + [[b[i], b[(i + 1) % 4], t[(i + 1) % 4], t[i]] for i in range(4)]
        self.convex(faces)

    def pyramid(self, z0, h, hw):
        b = [(-hw, -hw, z0), (hw, -hw, z0), (hw, hw, z0), (-hw, hw, z0)]
        apex = (0, 0, z0 + h)
        self.convex([b] + [[b[i], b[(i + 1) % 4], apex] for i in range(4)])

    def prism(self, poly_yz, depth, dz=0.0):
        """a polygon in the Y-Z plane extruded along X (convex outlines only)"""
        f = [(depth / 2, y, z + dz) for y, z in poly_yz]
        b = [(-depth / 2, y, z + dz) for y, z in poly_yz]
        n = len(poly_yz)
        self.convex([f, b] + [[f[i], f[(i + 1) % n], b[(i + 1) % n], b[i]] for i in range(n)])

    def save(self, path):
        write_glb(path, self.v, self.n, self.uv, self.t)


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    return lambda p: (p[0], p[1] * c - p[2] * s, p[1] * s + p[2] * c)


def marker_mesh(kind):
    m = Mesh()
    if kind == 0:     # a nailed cross
        m.box((0, 0, 0.5), (0.0275, 0.045, 0.575))
        m.box((0.004, 0, 0.78), (0.025, 0.3, 0.0425))
    elif kind == 1:   # a cross with its arm slipped
        m.box((0, 0, 0.5), (0.03, 0.05, 0.575))
        m.box((0.004, 0.03, 0.72), (0.025, 0.275, 0.045), rot_x(0.28))
    else:             # a plank headboard with a peaked top
        m.prism([(-0.17, 0), (0.17, 0), (0.17, 0.82), (0, 0.95), (-0.17, 0.82)], 0.04, -0.25)
    return m


def mound_mesh(k):
    """a half-sphere of earth, 1.08 m long (along X, toward the field) by 0.52 wide, lumpy; k: 0 heaped, 1 settled, 2 sunk in the middle"""
    rnd = random.Random(77 + k * 19)
    o1, o2 = rnd.random() * 9, rnd.random() * 9
    rows, cols = 7, 18
    settle = 0.65 if k == 1 else 1.0
    grid = []
    for i in range(rows + 1):
        ph = (i / rows) * math.pi / 2
        ring = []
        for j in range(cols):
            th = j / cols * math.tau
            x, y, z = math.sin(ph) * math.sin(th), math.cos(ph), math.sin(ph) * math.cos(th)    # three.js axes: x across, y up, z along
            lump = 0.11 * math.sin(x * 3.1 + o1) * math.cos(z * 2.3 + o2) + 0.06 * math.sin(x * 7 + o2) * math.cos(z * 6 - o1)
            sink = 0.35 * math.exp(-(x * x + z * z) * 3) if k == 2 else 0.0
            ring.append((z * 1.08 * (1 + lump * 0.3), x * 0.52 * (1 + lump * 0.4), max(0.0, y * settle * (1 + lump) - sink * y) * 0.34 - 0.06))
        grid.append(ring)
    verts = [p for ring in grid for p in ring]
    tris = [(i * cols + j, i * cols + (j + 1) % cols, (i + 1) * cols + j) for i in range(rows) for j in range(cols)]
    tris += [(i * cols + (j + 1) % cols, (i + 1) * cols + (j + 1) % cols, (i + 1) * cols + j) for i in range(rows) for j in range(cols)]
    acc = [[0.0, 0.0, 0.0] for _ in verts]
    for a, b, c in tris:
        n = cross(sub(verts[b], verts[a]), sub(verts[c], verts[a]))
        cen = tuple((verts[a][i] + verts[b][i] + verts[c][i]) / 3 for i in range(3))
        if dot(n, sub(cen, (0, 0, -0.4))) < 0:
            n = (-n[0], -n[1], -n[2])
        for q in (a, b, c):
            for i in range(3):
                acc[q][i] += n[i]
    norms = [norm(tuple(a)) for a in acc]
    uvs = [(v[0], v[1]) for v in verts]
    return verts, norms, uvs, tris


def obelisk_mesh():
    m = Mesh()
    m.box((0, 0, 0.2), (0.75, 0.75, 0.25))                  # base 1.5 x 1.5 x 0.5, its top at 0.45
    m.frustum(0.45, 4.4, 0.37, 0.21)                        # the shaft
    return m


def cap_mesh():
    m = Mesh()
    m.pyramid(0.0, 0.55, 0.21)
    return m


def make_meshes(mats):
    os.makedirs(BUILD, exist_ok=True)
    out = {}
    specs = [("SM_FortCross", marker_mesh(0), mats["grave"]), ("SM_FortCrossSlip", marker_mesh(1), mats["grave"]),
             ("SM_FortHeadboard", marker_mesh(2), mats["grave"]), ("SM_FortObelisk", obelisk_mesh(), mats["stone"]),
             ("SM_FortObeliskCap", cap_mesh(), mats["brass"])]
    for name, mesh, mat in specs:
        p = os.path.join(BUILD, name + ".glb")
        if SKIP_MESHES and assets.does_asset_exist(f"{FOLDER}/{name}"):
            out[name] = unreal.load_asset(f"{FOLDER}/{name}")
            continue
        mesh.save(p)
        out[name] = import_glb(p, FOLDER, name, mat)
    for k in range(3):
        name = f"SM_FortMound{k}"
        if SKIP_MESHES and assets.does_asset_exist(f"{FOLDER}/{name}"):
            out[name] = unreal.load_asset(f"{FOLDER}/{name}")
            continue
        p = os.path.join(BUILD, name + ".glb")
        write_glb(p, *mound_mesh(k))
        out[name] = import_glb(p, FOLDER, name, mats["soil"])
    return out


# ---------------------------------------------------------------- ground

class Ground:
    """True floor under a point: the highest of the landscape and the cleaned scan (ScanGround_n); the trees' colliders are skipped."""

    def __init__(self, world):
        self.world = world
        self.cache = {}
        self.ls = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LandscapeProxy)[0]
        self.traced = self.fell_back = 0
        self.logged = 0

    def landscape(self, x, y):
        r = unreal.LDSWorldLibrary.get_landscape_height(self.ls, unreal.Vector(x, y, 0))
        if isinstance(r, tuple):
            r = r[1] if r[0] else None
        return r if isinstance(r, float) else None

    @staticmethod
    def hit_parts(h):
        try:
            t = h.to_tuple()
            return t[5], t[9]
        except Exception:  # noqa: BLE001
            return h.get_editor_property("impact_point"), h.get_editor_property("hit_object_handle")

    def __call__(self, x, y):
        key = (round(x), round(y))
        if key in self.cache:
            return self.cache[key]
        base = self.landscape(x, y)
        z = base if base is not None else 0.0
        top = (base if base is not None else 0.0) + 3000.0
        r = unreal.SystemLibrary.line_trace_multi(self.world, unreal.Vector(x, y, top), unreal.Vector(x, y, top - 6500.0),
                                                  unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        hits = r[-1] if isinstance(r, tuple) else r
        best = None
        for h in hits or []:
            try:
                pt, actor = self.hit_parts(h)
                if actor is not None and not isinstance(actor, unreal.Actor):
                    actor = h.get_actor() if hasattr(h, "get_actor") else None
                label = actor.get_actor_label() if actor else ""
                ok = isinstance(actor, unreal.LandscapeProxy) or label.startswith("ScanGround")
                if self.logged < 6:
                    self.logged += 1
                    log(f"trace ({x:.0f},{y:.0f}) hit {label or actor} z={pt.z:.0f} ok={ok}")
                if ok and (best is None or pt.z > best):
                    best = pt.z
            except Exception as e:  # noqa: BLE001
                if self.logged < 6:
                    self.logged += 1
                    log(f"trace hit unreadable: {e}")
        if best is not None:
            z = best
            self.traced += 1
        else:
            self.fell_back += 1
        self.cache[key] = z
        return z

    def below(self, x, y, z_expect, up=200.0, down=500.0):
        """first thing under z_expect + up (town ground, no tree filtering)"""
        r = unreal.SystemLibrary.line_trace_single(self.world, unreal.Vector(x, y, z_expect + up), unreal.Vector(x, y, z_expect - down),
                                                   unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        h = r[-1] if isinstance(r, tuple) else r
        try:
            return self.hit_parts(h)[0].z
        except Exception:  # noqa: BLE001
            return z_expect


# ---------------------------------------------------------------- geometry

def up_rotation(d):
    """Rotator whose +Z axis points along unit vector d"""
    pitch = math.degrees(math.acos(max(-1.0, min(1.0, d[2]))))
    sp = math.sin(math.radians(pitch))
    yaw = math.degrees(math.atan2(-d[1], -d[0])) if sp > 1e-6 else 0.0
    return unreal.Rotator(roll=0, pitch=pitch, yaw=yaw)


def stick(out, a, b, radius_cm):
    """a cylinder instance (the engine cylinder is 100 cm across and 100 tall) between two UE-cm points"""
    d = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    ln = math.sqrt(dot(d, d))
    if ln < 0.01:
        return
    mid = unreal.Vector((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2)
    out.append(unreal.Transform(mid, up_rotation((d[0] / ln, d[1] / ln, d[2] / ln)),
                                unreal.Vector(radius_cm * 2 / 100.0, radius_cm * 2 / 100.0, ln / 100.0)))


def sides():
    return [(0, -1, HX), (0, 1, HX), (-1, 0, HZ), (1, 0, HZ)]   # outward normal, half the side's length


def gather(gy):
    """Everything to place, as plain data (UE cm)."""
    G = {"breaches": [], "walls": [], "posts": [], "wire": [], "barbs": [], "logs": [], "spikes": [],
         "marker": [[], [], []], "mound": [[], [], []], "obelisks": [], "portals": []}
    rnd = random.Random(1863)

    # the breaches: three to a side
    wins = []
    for nx, nz, half in sides():
        tx, tz = -nz, nx
        for f in (-0.62, 0.0, 0.62):
            x, z = nx * HX + tx * half * f, nz * HZ + tz * half * f
            wins.append({"i": len(wins), "x": x, "z": z, "nx": nx, "nz": nz, "tx": tx, "tz": tz, "half": half, "f": f})
    for w in wins:
        w["gz"] = gy(w["x"] * 100, w["z"] * 100)
        G["breaches"].append((w["i"], w["x"] * 100, w["z"] * 100, w["gz"], math.degrees(math.atan2(w["nz"], w["nx"]))))

    # pawn walls between the breaches (opening is 2.5 m between post centres)
    for nx, nz, half in sides():
        tx, tz = -nz, nx
        cuts = [-half] + [c for f in (-0.62, 0.0, 0.62) for c in (half * f - 1.18, half * f + 1.18)] + [half]
        for k in range(0, len(cuts), 2):
            s0, s1 = cuts[k], cuts[k + 1]
            if s1 - s0 < 0.1:
                continue
            sm = (s0 + s1) / 2
            cx, cz = (nx * HX if nx else tx * sm), (nz * HZ if nz else tz * sm)
            if nx:
                cz = tz * sm
            if nz:
                cx = tx * sm
            zs = [gy((nx * HX if nx else tx * s) * 100, (nz * HZ if nz else tz * s) * 100) for s in (s0, sm, s1)]
            # tall enough for the slope under it: from 3 m under the lowest end to 6 m over the highest
            lo, hi = min(zs) - 300.0, max(zs) + 600.0
            G["walls"].append((cx * 100, cz * 100, (lo + hi) / 2, (s1 - s0) * 50.0, math.degrees(math.atan2(nz, nx)), (hi - lo) / 2))

    # posts and wire round the whole field, leaving the breaches open
    perim = []
    for nx, nz, half in sides():
        tx, tz = -nz, nx
        n = round(half * 2 / 2.6)
        for i in range(n + 1):
            s = -half + i / n * half * 2
            perim.append({"x": nx * HX if nx else tx * s, "z": nz * HZ if nz else tz * s, "nx": nx, "nz": nz})
    gap = lambda p: any(math.hypot(w["x"] - p["x"], w["z"] - p["z"]) < 1.5 for w in wins)
    for p in perim:
        p["gz"] = gy(p["x"] * 100, p["z"] * 100)
    P = lambda x, z, gz, h: (x * 100, z * 100, gz + h * 100)
    for i, a in enumerate(perim):
        if gap(a):
            continue
        stick(G["posts"], P(a["x"], a["z"], a["gz"], -0.3), P(a["x"] + (i % 3 - 1) * 0.03, a["z"] + (i % 2) * 0.03, a["gz"], 1.7 + (i % 4) * 0.05), 6.5)
        b = perim[i + 1] if i + 1 < len(perim) else None
        if not b or b["nx"] != a["nx"] or b["nz"] != a["nz"] or gap(b):
            continue
        for k, h in enumerate((0.32, 0.72, 1.12, 1.5)):
            A = P(a["x"], a["z"], a["gz"], h)
            B = P(b["x"], b["z"], b["gz"], h + (0.04 if k == 1 else 0))
            stick(G["wire"], A, B, 0.8)
            if k != 3:
                for s in (0.3, 0.92, 1.54, 2.16):
                    c = [A[j] + (B[j] - A[j]) * s / 2.6 for j in range(3)]
                    nx_, nz_ = a["nx"], a["nz"]
                    stick(G["barbs"], (c[0] + (-nz_ * 0.04 - nx_ * 0.03) * 100, c[1] + (nx_ * 0.04 - nz_ * 0.03) * 100, c[2] - 3.5),
                          (c[0] + (nz_ * 0.04 + nx_ * 0.03) * 100, c[1] + (-nx_ * 0.04 + nz_ * 0.03) * 100, c[2] + 3.5), 0.4)
                    stick(G["barbs"], (c[0] + (-nz_ * 0.04 + nx_ * 0.03) * 100, c[1] + (nx_ * 0.04 + nz_ * 0.03) * 100, c[2] + 3.5),
                          (c[0] + (nz_ * 0.04 - nx_ * 0.03) * 100, c[1] + (-nx_ * 0.04 - nz_ * 0.03) * 100, c[2] - 3.5), 0.4)
        stick(G["wire"], P(a["x"], a["z"], a["gz"], 0.32), P(b["x"], b["z"], b["gz"], 1.5), 0.8)   # a strand run slantwise
        if i % 5 == 2:                                                                               # a spiked log set out in front
            ox, oz = a["nx"] * 1.5, a["nz"] * 1.5
            A = P(a["x"] + ox, a["z"] + oz, a["gz"], 0.62)
            B = P(b["x"] + ox, b["z"] + oz, b["gz"], 0.62)
            stick(G["logs"], A, B, 8.5)
            for s in (0.15, 0.63, 1.11, 1.59, 2.07, 2.55):
                c = [A[j] + (B[j] - A[j]) * s / 2.6 for j in range(3)]
                nx_, nz_ = a["nx"], a["nz"]
                stick(G["spikes"], (c[0] - nx_ * 60, c[1] - nz_ * 60, c[2] - 62), (c[0] + nx_ * 62, c[1] + nz_ * 62, c[2] + 60), 2.2)
                stick(G["spikes"], (c[0] + nx_ * 60, c[1] + nz_ * 60, c[2] - 62), (c[0] - nx_ * 62, c[1] - nz_ * 62, c[2] + 60), 2.2)

    # graves in rows outside the wire, lanes left clear in front of the breaches
    for nx, nz, half in sides():
        tx, tz = -nz, nx
        far = HX if nx else HZ
        for off in (5.0, 8.2, 11.4, 14.6):
            t = -half - 10
            while t <= half + 10:
                t += 2.3
                tt = t - 2.3
                if rnd.random() < 0.24:
                    continue
                al = tt + (rnd.random() - 0.5) * 0.5
                if abs(al) < half and any(abs(al - half * f) < 2.4 for f in (-0.62, 0.0, 0.62)):
                    continue
                d = far + off + (rnd.random() - 0.5) * 0.4
                x, z = nx * d + tx * al, nz * d + tz * al
                gz = gy(x * 100, z * 100)
                yaw = math.degrees(math.atan2(-nz, -nx))
                mk = 0 if rnd.random() < 0.55 else (1 if rnd.random() < 0.5 else 2)
                sc = 0.85 + rnd.random() * 0.25
                lean = (rnd.random() - 0.5) * (0.7 if rnd.random() < 0.2 else 0.16)
                G["marker"][mk].append((x * 100 + nx * 105, z * 100 + nz * 105, gz - 10, yaw + (rnd.random() - 0.5) * 17, math.degrees(lean), sc))
                G["mound"][int(rnd.random() * 3)].append((x * 100, z * 100, gz - 3, yaw + (rnd.random() - 0.5) * 7, 0.9 + rnd.random() * 0.3))

    # an obelisk in each corner, the emblem facing the field
    for sx, sz in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        x, z = sx * (HX - 4), sz * (HZ - 4)
        G["obelisks"].append((x * 100, z * 100, gy(x * 100, z * 100), math.degrees(math.atan2(-z, -x))))

    # portals: the woods' four (pair 0 and 1 lead to the town, 2 and 3 to each other), then the town's two
    woods = [(-30, -22, 1), (30, 26, 0), (-28, 32, 3), (28, -32, 2)]
    for x, z, pair in woods:
        a = math.atan2(-x, -z)
        G["portals"].append({"x": x * 100, "y": z * 100, "z": gy(x * 100, z * 100), "yaw": 90 - math.degrees(a), "town": False})
    town = [] if WOODS else json.load(open(DATA))["portals"]
    valley = json.load(open(VALLEY))
    cx, cy, cz = valley["town_centre_world_cm"]
    for q in town:
        lx, ly, lz = q["local"]
        x, y, z = cx + lx * 100, cy + lz * 100, cz + LIFT_CM + ly * 100
        G["portals"].append({"x": x, "y": y, "z": gy.below(x, y, z), "yaw": 90 - math.degrees(q.get("a", 0)), "town": True})
    return G


# ---------------------------------------------------------------- level

def spawn_hism_owner(actors, label):
    owner = actors.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
    owner.set_actor_label(label)
    owner.root_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    return owner


def gy_bell(x, y, z_near):
    """Floor under (x, y) in the loaded woods: a trace down from just above the neighbouring portal's floor."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    r = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z_near + 300.0), unreal.Vector(x, y, z_near - 600.0),
                                               unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    h = r[-1] if isinstance(r, tuple) else r
    try:
        return h.to_tuple()[5].z
    except Exception:  # noqa: BLE001
        return z_near


def build_level(G, mats, meshes):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    path = f"{MAP_DIR}/{MAP_NAME}"
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    file = os.path.join(ROOT, "Content", *MAP_DIR.split("/")[2:], MAP_NAME + ".umap")
    if os.path.exists(file):
        os.remove(file)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([file], True)
    if not level_sub.new_level(path):
        raise RuntimeError(f"could not create {path}")

    lib = unreal.LDSWorldLibrary
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")

    # wire, posts, logs, spikes
    wire = spawn_hism_owner(actors, "Fort_Wire")
    for key, mat, cull, shadow in (("posts", mats["wood"], (6000, 12000), True), ("wire", mats["iron"], (3500, 6000), False),
                                   ("barbs", mats["iron"], (1500, 2500), False), ("logs", mats["wood"], (6000, 12000), True),
                                   ("spikes", mats["wood"], (4000, 7000), False)):
        comp = lib.add_instanced_mesh(wire, cyl, G[key], cull[0], cull[1], False, shadow)
        comp.set_material(0, mat)
        log(f"{key}: {len(G[key])} instances")

    # graves
    graves = spawn_hism_owner(actors, "Fort_Graves")
    for k, name in enumerate(("SM_FortCross", "SM_FortCrossSlip", "SM_FortHeadboard")):
        xf = [unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=lean, pitch=0, yaw=yaw), unreal.Vector(s, s, s))
              for x, y, z, yaw, lean, s in G["marker"][k]]
        lib.add_instanced_mesh(graves, meshes[name], xf, 5000, 9000, False, False)
        log(f"{name}: {len(xf)}")
    for k in range(3):
        xf = [unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw), unreal.Vector(s, s, s))
              for x, y, z, yaw, s in G["mound"][k]]
        lib.add_instanced_mesh(graves, meshes[f"SM_FortMound{k}"], xf, 5000, 9000, False, False)
        log(f"SM_FortMound{k}: {len(xf)}")

    # obelisks
    for i, (x, y, z, yaw) in enumerate(G["obelisks"]):
        a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(f"Fort_Obelisk_{i}")
        a.static_mesh_component.set_static_mesh(meshes["SM_FortObelisk"])
        a.static_mesh_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        cap = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z + 485), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        cap.set_actor_label(f"Fort_ObeliskCap_{i}")
        cap.static_mesh_component.set_static_mesh(meshes["SM_FortObeliskCap"])
        cap.static_mesh_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        cap.static_mesh_component.set_collision_profile_name("NoCollision")
        fy = math.radians(yaw)
        em = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x + math.cos(fy) * 33, y + math.sin(fy) * 33, z + 190),
                                           unreal.Rotator(roll=0, pitch=90, yaw=yaw))
        em.set_actor_label(f"Fort_ObeliskEmblem_{i}")
        em.static_mesh_component.set_static_mesh(cyl)
        em.static_mesh_component.set_material(0, mats["brass"])
        em.set_actor_scale3d(unreal.Vector(0.48, 0.48, 0.03))
        em.static_mesh_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        em.static_mesh_component.set_collision_profile_name("NoCollision")
        em.static_mesh_component.set_cast_shadow(False)

    # walls
    for i, (x, y, z, half_len, yaw, half_h) in enumerate(G["walls"]):
        a = actors.spawn_actor_from_class(unreal.LDSFortWall, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(f"Fort_Wall_{i}")
        a.get_component_by_class(unreal.BoxComponent).set_editor_property("box_extent", unreal.Vector(20, half_len, half_h))

    # breaches
    for i, x, y, z, yaw in G["breaches"]:
        a = actors.spawn_actor_from_class(unreal.LDSBreach, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(f"Fort_Breach_{i}")
        a.set_editor_property("breach_index", i)

    # portals
    ps = []
    for i, p in enumerate(G["portals"]):
        a = actors.spawn_actor_from_class(unreal.LDSPortal, unreal.Vector(p["x"], p["y"], p["z"]), unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"]))
        a.set_actor_label(f"Fort_Portal_{'Town' if p['town'] else 'Woods'}_{i}")
        ps.append(a)
    pairs = [(0, 4), (1, 5), (2, 3)]   # woods 0 and 1 lead to the town's two, 2 and 3 to each other
    for a, b in pairs:
        if b < len(ps):
            ps[a].set_editor_property("partner", ps[b])
            ps[b].set_editor_property("partner", ps[a])
    if WOODS:
        for i, a in enumerate(ps):
            a.set_editor_property("portal_id", i)
        for i in (0, 1):   # across the map change: out of the town's pair i
            ps[i].set_editor_property("dest_map", "L_Town")
            ps[i].set_editor_property("dest_portal_id", i)
        # muster bells by the two pairs that lead to the town (main.js 7080): beside the pair, 2.6 m along its face
        for i in (0, 1):
            p = G["portals"][i]
            a = math.radians(90.0 - p["yaw"])   # the browser's portal angle
            bx, by = p["x"] + math.cos(a) * 260.0, p["y"] - math.sin(a) * 260.0
            bell = actors.spawn_actor_from_class(unreal.LDSMusterBell, unreal.Vector(bx, by, gy_bell(bx, by, p["z"])), unreal.Rotator(roll=0, pitch=0, yaw=0))
            bell.set_actor_label(f"Fort_MusterBell_{i}")
    # the caption is shown on arrival, so it sits on the pair you come out of
    for i, a in enumerate(ps):
        title, line = (("Chapmanville", "The town on the Guyandotte, 1863") if G["portals"][i]["town"] else
                       ("Bentley Branch", "The wood, and the wire round it") if i in (0, 1) else
                       ("Between the pillars", "You come out between the other pair"))
        a.set_editor_property("arrival_title", title)
        a.set_editor_property("arrival_sub", line)

    level_sub.save_current_level()
    log(f"saved {path}: {len(G['breaches'])} breaches, {len(G['walls'])} walls, {len(ps)} portals")


# ---------------------------------------------------------------- driver

state = {"f": 0, "phase": "start", "mats": None}


def tick(_dt):
    state["f"] += 1
    f = state["f"]
    try:
        if state["phase"] == "start" and f >= 5:
            unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
            state["mats"] = ({k: unreal.load_asset(f"{FOLDER}/M_Fort{k.capitalize()}") for k in
                              ("wood", "plank", "grave", "stone", "soil", "iron", "brass", "lamp", "mosaic", "veil")} if WOODS else make_materials())
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Woods" if WOODS else "/Game/Maps/L_Valley")
            state["phase"], state["at"] = "wait", f + 240
        elif state["phase"] == "wait" and f >= state["at"]:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            gy = Ground(world)
            G = gather(gy)
            log(f"floor: {gy.traced} traced, {gy.fell_back} fell back to the landscape")
            meshes = make_meshes(state["mats"])
            build_level(G, state["mats"], meshes)
            state["phase"] = "done"
        elif state["phase"] == "done":
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001 - always quit, so a headless run doesn't hang
        import traceback
        unreal.log_error(f"[fort] failed: {e}\n{traceback.format_exc()}")
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
