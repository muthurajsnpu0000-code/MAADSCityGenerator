"""MCG building variation generator (rule-based, no AI).

For every modular kit (manifest "modular": true) it assembles complete buildings from the kit's own pieces:
  footprint (W x D on the 1 m grid) -> floors -> four facades filled with wall panels -> floor slabs
  -> balconies on balcony panels -> roof slab + parapet.
Each building is a definition listing every piece by Asset ID + transform (no duplicated geometry); placing it
instances the shared kit meshes. MCG_VAR_MERGE=1 additionally bakes one merged static mesh per building
(heavy: detailed kit pieces make each building tens of MB). Same seed = same building.

Env:  MCG_VAR_KITS=BCB01,BCB02 (default all)   MCG_VAR_COUNT=34 (per kit)   MCG_SEED_QUIT=1
"""
import json
import math
import os
import random
import re
import zlib
import unreal

PLUGIN_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = json.load(open(os.path.join(PLUGIN_DIR, "Config", "MCGSourceManifest.json"), encoding="utf-8-sig"))
SRC_ROOT = MANIFEST["source_root"]
ROOT = MANIFEST["content_root"]
LICENCE = MANIFEST["licence"]
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

COUNT = int(os.environ.get("MCG_VAR_COUNT", "34"))
MERGE = os.environ.get("MCG_VAR_MERGE") == "1"  # default: layout only (pieces instanced at placement)
KITS = [k for k in os.environ.get("MCG_VAR_KITS", "").split(",") if k]

# Floors (above ground) and footprint ranges (metres) per building category.
PROFILE = {
    "BLD-RES": {"w": (6, 12), "d": (8, 14)},
    "BLD-COM": {"w": (8, 18), "d": (10, 18)},
    "BLD-CORP": {"w": (16, 30), "d": (14, 24)},
    "BLD-IND": {"w": (18, 36), "d": (15, 30)},
    "BLD-PUB": {"w": (14, 28), "d": (12, 22)},
}


def log(m):
    unreal.log(f"[MCGVAR] {m}")


def floors_range(kit):
    m = re.search(r"G\+?(\d+)", kit["name"] + " " + kit.get("source_blend", ""))
    top = int(m.group(1)) if m else 1
    return (max(0, top - 2), top + 1) if top > 2 else (max(0, top - 1), top)


class Kit:
    """The pieces of one modular kit, sorted into the roles the rules need."""

    def __init__(self, k):
        self.k = k
        self.id = k["kit"]
        info = json.load(open(os.path.join(SRC_ROOT, MANIFEST["export_dir"], self.id, "kit.json"), encoding="utf-8"))
        self.pieces = {}  # mesh name -> (asset id, StaticMesh, size_m, name)
        for asset in eal.list_assets(f"{ROOT}/DataAssets/Definitions/{self.id}", recursive=False):
            d = eal.load_asset(asset)
            if not isinstance(d, unreal.MCGAssetDefinition):
                continue
            mesh = d.get_editor_property("mesh")
            if not mesh:
                continue
            p = next((x for x in info["pieces"] if x["mesh"] == mesh.get_name()), None)
            if p:
                self.pieces[mesh.get_name()] = (d.get_editor_property("asset_id"), mesh, p["size_m"], mesh.get_name().split("_")[3] if mesh.get_name().count("_") >= 3 else "")
        names = list(self.pieces)

        def pick(pred):
            return [n for n in names if pred(n.lower(), self.pieces[n][2])]

        heights = [round(s[2], 2) for n, (_, _, s, _) in self.pieces.items() if re.match(r"sm_bcb\d+_w\d", n.lower()) and s[2] > 2.4]
        self.floor_h = max(set(heights), key=heights.count) if heights else 3.3
        is_wall = lambda n, s: abs(s[2] - self.floor_h) < 0.05 and s[0] >= 0.9 and s[1] < 1.2 and not any(w in n for w in ("stair", "corner", "lift", "compound", "interior", "partition", "core"))
        self.walls = pick(is_wall)
        self.plain = [n for n in self.walls if "plain" in n.lower() or "solid" in n.lower()] or self.walls[:1]
        self.window = [n for n in self.walls if any(w in n.lower() for w in ("window", "glass", "curtain", "louvre", "facade"))] or self.walls
        self.balcony_wall = [n for n in self.walls if "balcony" in n.lower()]
        # Ground floor of shops/offices is often taller (3.6-4.0 m) with its own pieces.
        shop_words = ("shop", "retail", "shutter", "lobby", "podium", "entrance", "gfwall")
        gf = pick(lambda n, s: any(w in n for w in shop_words) and 2.4 < s[2] < 5.0 and s[0] >= 0.9 and s[1] < 1.2)
        self.shopfront = gf
        self.gf_h = max((round(self.pieces[n][2][2], 2) for n in gf), default=self.floor_h)
        self.gf_plain = [n for n in gf if "gfwall" in n.lower() or "plain" in n.lower()] or [n for n in gf if "shutter" in n.lower()] or gf[:1]
        slabs = pick(lambda n, s: "slab" in n and "cantilever" not in n and "balcony" not in n and s[2] < 0.5)
        self.slab = slabs[0] if slabs else None
        self.roof = (pick(lambda n, s: "roof" in n and s[2] < 0.5) or [self.slab])[0]
        self.parapet = (pick(lambda n, s: "parapet" in n) or [None])[0]
        self.cantilever = (pick(lambda n, s: ("cantilever" in n or "balconyslab" in n) and s[2] < 0.5) or [self.slab])[0]
        self.railing = (pick(lambda n, s: "railing" in n and "stair" not in n and s[2] < 1.3) or [None])[0]
        self.tank = (pick(lambda n, s: "watertank" in n or "tank" in n) or [None])[0]

        # Openings detected in Blender (Scripts/mcg_openings.py) and the window/door units that fill them.
        self.openings = {p["mesh"]: p.get("openings", []) for p in info["pieces"] if p["mesh"] in self.pieces}
        unit = lambda n: re.match(r"sm_bcb\d+_(wn|dr)\d", n.lower())
        self.windows = [n for n in names if unit(n) and n.lower().split("_")[2].startswith("wn") and "corner" not in n.lower()]
        self.doors = [n for n in names if unit(n) and n.lower().split("_")[2].startswith("dr")]

        self.column = (pick(lambda n, s: "column" in n and s[2] > 2.4 and s[0] < 0.8) or [None])[0]
        self.accent = (pick(lambda n, s: any(w in n for w in ("vertical", "feature", "fin", "cladding")) and abs(s[2] - self.floor_h) < 0.1 and s[0] <= 1.6) or [None])[0]

    def fill_unit(self, ow, oh, door, rng):
        """Best unit for an opening ow x oh metres: closest in size, door units for floor-level openings."""
        pool = self.doors if door else self.windows
        if not pool:
            pool = self.windows if door else []
        if not pool:
            return None
        best = min(pool, key=lambda n: abs(self.pieces[n][2][0] - ow) + abs(self.pieces[n][2][2] - oh))
        twins = [n for n in pool if abs(self.pieces[n][2][0] - self.pieces[best][2][0]) < 0.05 and abs(self.pieces[n][2][2] - self.pieces[best][2][2]) < 0.05]
        return twins[0] if len(twins) == 1 else rng.choice(twins)

    def ok(self):
        return bool(self.walls)  # slab is optional (warehouses have only a roof sheet)


def fill(length, choices, rng, sizes):
    """Panels whose widths add up exactly to `length` metres (last one scaled if needed)."""
    seq, left = [], length
    while left > 0.01:
        fits = [c for c in choices if sizes[c] <= left + 0.01]
        if not fits:
            seq.append((min(choices, key=lambda c: sizes[c]), left))
            break
        c = rng.choice(fits)
        seq.append((c, sizes[c]))
        left -= sizes[c]
    return seq


def build(kit, idx):
    seed = zlib.crc32(kit.id.encode()) % 100000 * 1000 + idx  # stable across runs (unlike hash())
    rng = random.Random(seed)
    prof = PROFILE.get(kit.k.get("building_category", "BLD-RES"), PROFILE["BLD-RES"])
    lo, hi = floors_range(kit.k)
    floors = rng.randint(lo, hi)
    W, D = rng.randint(*prof["w"]), rng.randint(*prof["d"])
    H = kit.floor_h
    style = rng.choice(["windows", "balanced", "balconies", "plain"])
    if style == "balconies" and not kit.balcony_wall:
        style = "windows"
    widths = {n: max(0.5, round(kit.pieces[n][2][0], 2)) for n in kit.walls + kit.shopfront}
    # One piece of each role per building, so every floor reads as the same design.
    win = rng.choice(kit.window)
    plain = rng.choice(kit.plain)
    balc = rng.choice(kit.balcony_wall) if kit.balcony_wall else win
    shop_like = [n for n in kit.shopfront if "shop" in n.lower() or "retail" in n.lower() or "lobby" in n.lower() or "entrance" in n.lower()] or kit.shopfront
    shop = rng.choice(shop_like) if shop_like else None
    rng_gf_side = rng.choice(kit.gf_plain) if kit.gf_plain else shop
    # Entrance: a wall whose opening reaches the floor (door wall first, else a balcony-door wall).
    door_walls = [n for n in kit.walls if any(o[1] < 0.35 and o[3] - o[1] > 1.8 for o in kit.openings.get(n, []))]
    entrance = next((n for n in door_walls if "door" in n.lower()), door_walls[0] if door_walls else None)
    commercial = kit.k.get("building_category") in ("BLD-COM", "BLD-CORP", "BLD-PUB", "BLD-IND")
    gf_h = kit.gf_h if (shop and commercial) else kit.floor_h
    palette = rng.randint(1, 7)  # wall paint colour variant P1..P7
    stilt = (kit.k.get("building_category") == "BLD-RES" and kit.column is not None and floors >= 2 and rng.random() < 0.6)
    accent = kit.accent if (kit.accent and rng.random() < 0.6) else None
    accent_x = rng.choice([0.0, 1.0]) if accent else 0.0
    PATTERNS = {"windows": ["W"], "balanced": ["W", "P"], "balconies": ["B", "W"], "plain": ["P", "W", "P"]}

    def facade(length, storey, front):
        """Bays of one module width, symmetric about the centre; leftover split as plain end pieces."""
        role = {"W": win, "P": plain, "B": balc}
        if storey == 0 and shop and commercial:
            # Taller ground floor: shopfronts on the front, ground-floor walls/shutters on the sides.
            side_piece = rng_gf_side
            role = {"W": shop, "P": shop, "B": shop} if front else {"W": side_piece, "P": side_piece, "B": side_piece}
            if not front:
                bay = widths[side_piece]
                n = max(1, int(length // bay))
                seq = [(side_piece, bay)] * n
                rest = round(length - bay * n, 3)
                if rest > 0.01:
                    seq.append((side_piece, rest))
                return seq
        elif storey == 0:
            role["B"] = win  # no balconies at street level
        if not front and style == "balconies":
            role["B"] = win
        bay = widths[role["W"]]
        n = max(1, int(length // bay))
        pattern = PATTERNS[style]
        types = []
        for i in range(n):
            j = min(i, n - 1 - i)  # mirror: position i and its twin from the end share a type
            types.append(pattern[j % len(pattern)])
        if storey == 0 and front and not (shop and commercial):
            types[n // 2] = "D"  # entrance bay in the middle
        role["D"] = entrance or role["P"]
        seq = [(role[t], widths[role[t]]) for t in types]
        used = sum(w for _, w in seq)
        rest = round(length - used, 3)
        if rest > 0.01:  # split the remainder into plain pieces at both ends
            pw = widths[plain]
            half = rest / 2.0
            seq = [(plain, half)] + seq + [(plain, half)]
        elif rest < -0.01:
            seq[-1] = (seq[-1][0], seq[-1][1] + rest)
        return seq

    placed = []  # (mesh name, location cm, yaw, scale)

    # One window style and one door style per building, picked once so the facade stays consistent.
    unit_choice = {}

    def put(name, x, y, z, yaw=0.0, sx=1.0, sy=1.0, sz=1.0):
        if not name:
            return
        placed.append((name, unreal.Vector(x * 100, y * 100, z * 100), yaw, unreal.Vector(sx, sy, sz)))
        # Fill this wall panel's openings with window / door units, in the panel's own frame.
        for ox0, oz0, ox1, oz1 in kit.openings.get(name, []):
            ow, oh = ox1 - ox0, oz1 - oz0
            door = oz0 < 0.35 and oh > 1.8
            key = ("door" if door else "win", round(ow, 1), round(oh, 1))
            if key not in unit_choice:
                unit_choice[key] = kit.fill_unit(ow, oh, door, rng)
            u = unit_choice[key]
            if not u:
                continue
            us = kit.pieces[u][2]
            lx = ox0 * sx  # opening position scales with the panel's width
            rad = math.radians(yaw)
            wx, wy = x + lx * math.cos(rad), y + lx * math.sin(rad)
            placed.append((u, unreal.Vector(wx * 100, wy * 100, (z + oz0) * 100), yaw,
                           unreal.Vector(ow * sx / max(0.1, us[0]), 1.0, oh / max(0.1, us[2]))))

    # Facade rhythm decided once per storey type and mirrored front/back for a designed look.
    for f in range(floors + 1):
        z = 0.0 if f == 0 else gf_h + (f - 1) * H
        front = facade(W, f, True)
        side = facade(D, f, False)
        if f == 0 and stilt:
            # Stilt parking: open ground floor on columns; only the back wall is closed.
            cs = kit.pieces[kit.column][2]
            sz = gf_h / max(0.1, cs[2])
            xs = [i * 3.0 for i in range(int(W // 3.0) + 1)] + [W - cs[0]]
            ys = [-j * 3.0 for j in range(int(D // 3.0) + 1)] + [-D + cs[1]]
            for cx in sorted(set(round(v, 2) for v in xs)):
                for cy in (0.0, sorted(set(round(v, 2) for v in ys))[0]):
                    put(kit.column, min(cx, W - cs[0]), cy, 0, 0, 1, 1, sz)
            for cy in sorted(set(round(v, 2) for v in ys)):
                put(kit.column, 0, cy, 0, 0, 1, 1, sz)
                put(kit.column, W - cs[0], cy, 0, 0, 1, 1, sz)
            x = W
            for name, w in reversed(front):
                put(name, x, -D, z, 180, w / widths[name])
                x -= w
            if kit.slab:
                sl = kit.pieces[kit.slab][2]
                put(kit.slab, 0, 0, 0, 0, W / sl[0], D / sl[1])
            continue
        if f > 0 and accent:
            # Vertical accent band (wood / stone / fin) running up the front, set just proud of the facade.
            put(accent, accent_x * (W - kit.pieces[accent][2][0]) + (1.0 - accent_x) * 1.0, 0.06, z)
        x = 0.0
        for name, w in front:  # front: along +X at y=0, thickness inward (-Y)
            put(name, x, 0, z, 0, w / widths[name])
            if name == balc and balc != win and f > 0 and kit.cantilever:
                put(kit.cantilever, x, 1.0, z, 0, w / max(0.1, kit.pieces[kit.cantilever][2][0]), 1.0 / max(0.1, kit.pieces[kit.cantilever][2][1]))
                if kit.railing:
                    put(kit.railing, x, 1.0, z + 0.15, 0, w / max(0.1, kit.pieces[kit.railing][2][0]))
            x += w
        x = W
        for name, w in reversed(front):  # back: mirrored, facing -Y
            put(name, x, -D, z, 180, w / widths[name])
            x -= w
        y = 0.0
        for name, w in side:  # right: x=W running toward -Y
            put(name, W, y, z, -90, w / widths[name])
            y -= w
        y = -D
        for name, w in side:  # left: x=0 running toward +Y
            put(name, 0, y, z, 90, w / widths[name])
            y += w
        if kit.slab:
            sl = kit.pieces[kit.slab][2]
            put(kit.slab, 0, 0, z - sl[2] if f > 0 else 0, 0, W / sl[0], D / sl[1])
    top = gf_h + floors * H
    if kit.roof:
        rs = kit.pieces[kit.roof][2]
        put(kit.roof, 0, 0, top - rs[2], 0, W / rs[0], D / rs[1])
    if kit.parapet:
        pl = max(0.1, kit.pieces[kit.parapet][2][0])
        put(kit.parapet, 0, 0, top, 0, W / pl)
        put(kit.parapet, W, -D, top, 180, W / pl)
        put(kit.parapet, W, 0, top, -90, D / pl)
        put(kit.parapet, 0, -D, top, 90, D / pl)
    if kit.tank and rng.random() < 0.7:
        put(kit.tank, rng.uniform(1, max(1.5, W - 3)), -rng.uniform(1, max(1.5, D - 3)), top)

    config = {"kit": kit.id, "seed": seed, "width_m": W, "depth_m": D, "floors": floors, "floor_height_m": H, "facade": style,
              "balconies": any("balcony" in p[0].lower() for p in placed), "pieces": len(placed),
              "palette": palette, "stilt_parking": stilt, "accent": bool(accent)}
    return placed, config, W, D, top


_palette_cache = {}


def palette_overrides(mesh, mat_dir, palette):
    """Per-slot overrides swapping each paint material for its palette variant (MI_..._P<n>), if one exists."""
    key = (mesh.get_name(), palette)
    if key in _palette_cache:
        return _palette_cache[key]
    out, any_set = [], False
    for sm in mesh.get_editor_property("static_materials"):
        mi = sm.get_editor_property("material_interface")
        v = None
        if mi:
            path = f"{mat_dir}/{mi.get_name()}_P{palette}"
            if eal.does_asset_exist(path):
                v = eal.load_asset(path)
                any_set = True
        out.append(v)
    _palette_cache[key] = out if any_set else []
    return _palette_cache[key]


def merge_to_mesh(kit, placed, package):
    actors = []
    for name, loc, yaw, scale in placed:
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, unreal.Rotator(0, 0, yaw))
        a.static_mesh_component.set_static_mesh(kit.pieces[name][1])
        a.set_actor_scale3d(scale)
        actors.append(a)
    opts = unreal.MergeStaticMeshActorsOptions()
    opts.set_editor_property("destroy_source_actors", True)
    opts.set_editor_property("spawn_merged_actor", False)
    opts.set_editor_property("base_package_name", package)
    ms = opts.get_editor_property("mesh_merging_settings")
    ms.set_editor_property("pivot_type", unreal.MeshMergePivotType.WORLD_ORIGIN)  # building corner = mesh pivot
    ms.set_editor_property("merge_physics_data", True)
    ms.set_editor_property("merge_materials", False)
    opts.set_editor_property("mesh_merging_settings", ms)
    ok = sm_sub.merge_static_mesh_actors(actors, opts)
    mesh = eal.load_asset(package)
    if not mesh:
        found = eal.list_assets(package.rsplit("/", 1)[0], recursive=False)
        log(f"merge returned {ok}, actors {len(actors)}, valid {sum(1 for a in actors if a and a.static_mesh_component.static_mesh)}, folder has {found[:3]}")
        for a in actors:
            if a:
                actor_sub.destroy_actor(a)
    return mesh


def main():
    reg = unreal.get_engine_subsystem(unreal.MCGAssetRegistrySubsystem)
    reg.refresh()
    cat_assets = {}
    for asset in eal.list_assets(f"{ROOT}/DataAssets/Categories", recursive=False):
        c = eal.load_asset(asset)
        if isinstance(c, unreal.MCGAssetCategory):
            cat_assets[str(c.get_editor_property("category_id"))] = c
    total = 0
    for k in MANIFEST["kits"]:
        if not k.get("modular") or (KITS and k["kit"] not in KITS):
            continue
        kit = Kit(k)
        if not kit.ok():
            unreal.log_warning(f"[MCGVAR] {kit.id}: no wall panels or slab found, skipped")
            continue
        mesh_dir = f"{ROOT}/Buildings/Generated/{kit.id}"
        def_dir = f"{ROOT}/DataAssets/Definitions/{kit.id}_Buildings"
        for i in range(1, COUNT + 1):
            placed, cfg, W, D, top = build(kit, i)
            vid = f"MCG-{kit.id}-VAR-{i:03d}"
            name = f"SM_{kit.id}_VAR_{i:03d}"
            mesh = None
            if MERGE:
                # Optional: bake to one static mesh. Kit pieces are detailed, so this costs tens of MB per building.
                for stale in (f"{mesh_dir}/{name}", f"{mesh_dir}/SM_{name}"):
                    if eal.does_asset_exist(stale):
                        eal.delete_asset(stale)
                merge_to_mesh(kit, placed, f"{mesh_dir}/{name[3:]}")  # the merge tool adds its own "SM_" prefix
                mesh = eal.load_asset(f"{mesh_dir}/{name}")
            dpath = f"{def_dir}/MCGDef_{kit.id}_VAR_{i:03d}"
            if eal.does_asset_exist(dpath):
                d = eal.load_asset(dpath)
            else:
                f = unreal.DataAssetFactory()
                f.set_editor_property("data_asset_class", unreal.MCGAssetDefinition)
                d = tools.create_asset(f"MCGDef_{kit.id}_VAR_{i:03d}", def_dir, unreal.MCGAssetDefinition, f)
            s = unreal.Vector(W * 100.0, D * 100.0, top * 100.0)
            floors_txt = "G" if cfg["floors"] == 0 else f"G+{cfg['floors']}"
            d.set_editor_property("asset_id", vid)
            d.set_editor_property("display_name", f"{k['name'].split(' G+')[0]} {floors_txt} - {W}x{D} m ({cfg['facade']})")
            d.set_editor_property("category", cat_assets.get(k.get("building_category", "BLD-RES")))
            d.set_editor_property("asset_type", unreal.MCGAssetType.COMPLETE_BUILDING)
            d.set_editor_property("source_kit", kit.id)
            d.set_editor_property("source_file", k.get("source_blend", ""))
            d.set_editor_property("mesh", mesh)  # None unless baked: placement instances the shared kit pieces
            d.set_editor_property("dimensions_cm", unreal.Vector(max(s.x, 1), max(s.y, 1), max(s.z, 1)))
            d.set_editor_property("pivot", unreal.MCGPivot.CUSTOM)
            d.set_editor_property("collision", unreal.MCGCollision.SIMPLE_AUTO)
            d.set_editor_property("material_slots", [])
            d.set_editor_property("num_lo_ds", sm_sub.get_lod_count(mesh) if mesh else 1)
            d.set_editor_property("quality", unreal.MCGQuality.DRAFT)
            d.set_editor_property("compatibility_tags", [kit.id, k.get("building_category", ""), cfg["facade"], floors_txt])
            d.set_editor_property("licence", LICENCE)
            d.set_editor_property("floors", cfg["floors"])
            d.set_editor_property("configuration", json.dumps(cfg))
            mat_dir = f"{ROOT}/{k['folder']}/Materials"
            pieces_out = []
            for n, loc, yaw, sc in placed:
                piece = unreal.MCGBuildingPiece(piece_asset_id=kit.pieces[n][0], transform=unreal.Transform(loc, unreal.Rotator(0, 0, yaw), sc))
                piece.set_editor_property("material_overrides", palette_overrides(kit.pieces[n][1], mat_dir, cfg["palette"]))
                pieces_out.append(piece)
            d.set_editor_property("pieces", pieces_out)
            eal.save_loaded_asset(d, only_if_is_dirty=False)
            if mesh:
                eal.save_loaded_asset(mesh, only_if_is_dirty=False)
            total += 1
        log(f"{kit.id}: {COUNT} buildings (floor {kit.floor_h} m, walls {len(kit.walls)}, balcony {len(kit.balcony_wall)}, shopfront {len(kit.shopfront)})")
    log(f"generated {total} buildings")


main()
if os.environ.get("MCG_SEED_QUIT") == "1":
    unreal.SystemLibrary.quit_editor()
