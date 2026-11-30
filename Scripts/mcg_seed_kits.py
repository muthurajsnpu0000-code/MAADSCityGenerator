"""MCG asset integration pipeline (development-time tool; the shipped plugin does not need it).

Reads Config/MCGSourceManifest.json, imports each kit's exported FBX (LOD0 + _LODn + UCX collision)
into the plugin Content, and creates/updates MCG category + definition Data Assets.
Idempotent: existing meshes and data assets are reused, never duplicated. Source files are read-only.

Run in the open editor (Output Log > Python), or headless (needs the editor, not a commandlet):
  set MCG_SEED_QUIT=1 & UnrealEditor-Cmd.exe SAMAYA.uproject -ExecutePythonScript="<this file>" -nullrhi -unattended
Then: MCG.Integrate.Audit  (checks scale, pivot, UVs, collision, LODs, slots, naming).
"""
import json
import os
import re
import unreal

PLUGIN_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = json.load(open(os.path.join(PLUGIN_DIR, "Config", "MCGSourceManifest.json"), encoding="utf-8-sig"))
SRC_ROOT = MANIFEST["source_root"]
ROOT = MANIFEST["content_root"]
LICENCE = MANIFEST["licence"]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def get_or_create_data_asset(name, folder, cls):
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    return asset_tools.create_asset(name, folder, cls, factory)


REIMPORT = os.environ.get("MCG_REIMPORT") == "1"

# The legacy FBX importer honours UCX_ collision hulls; Interchange (5.8 default) drops them.
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")


def lod_size(mesh, lod):
    """Bounding size of one LOD (None if this engine build cannot report it)."""
    try:
        desc = mesh.get_static_mesh_description(lod)
        b = desc.compute_bounding_box()
        return b.max - b.min
    except Exception:
        return None


PIECE_RULES = (  # first match wins; keywords are tested against the piece name (e.g. "WallPlain", "MainDoor")
    ("COMP-STAIR", ("stair", "landing", "escalator", "steps", "liftcore", "lift")),
    ("COMP-COMPOUND", ("compound", "gate", "pillar", "cornerwall")),
    ("COMP-BALCONY", ("balcony", "railing", "terrace", "sitout", "pergola")),
    ("COMP-ROOF", ("roof", "parapet", "coping", "watertank", "solar", "skylight", "helipad", "hvac", "truss", "utility", "crown")),
    ("COMP-OPENING", ("door", "window", "sliding", "grill", "bay", "shopfront", "retailfront", "lobby", "curtainwall", "podium", "atrium", "louvre")),
    ("COMP-WALL", ("wall", "facade", "band", "partition")),
    ("COMP-STRUCT", ("column", "beam", "slab", "plinth", "canopy", "portico", "sunshade", "floor")),
)


def categorize(part, code):
    """Category for a modular kit piece from its name; W-coded pieces are wall/facade panels."""
    low = part.lower()
    if code in ("W",) and not any(w in low for w in ("stair",)):
        return "COMP-WALL"
    for cat, words in PIECE_RULES:
        if any(w in low for w in words):
            return cat
    return "COMP-PROP"


def import_mesh(fbx, folder, scale, auto_collision=False):
    name = os.path.splitext(os.path.basename(fbx))[0]
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        if not REIMPORT:
            return eal.load_asset(path)
        # A replace-import keeps the asset's old import settings (scale included), so start clean.
        eal.delete_asset(path)
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("import_materials", False)  # keep slot names; materials come from MCG MIs
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    smd = opts.static_mesh_import_data
    smd.set_editor_property("combine_meshes", True)
    smd.set_editor_property("auto_generate_collision", auto_collision)  # otherwise UCX_ from the FBX
    smd.set_editor_property("one_convex_hull_per_ucx", True)
    smd.set_editor_property("import_uniform_scale", scale)
    task = unreal.AssetImportTask()
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", opts)
    asset_tools.import_asset_tasks([task])
    return eal.load_asset(path)


def nice(part):
    return re.sub(r"(?<!^)(?=[A-Z])", " ", part).replace("_", " ")


def main():
    cats = {}
    for c in MANIFEST["categories"]:
        a = get_or_create_data_asset(f"MCGCat_{c['id'].replace('-', '_')}", f"{ROOT}/DataAssets/Categories", unreal.MCGAssetCategory)
        a.set_editor_property("category_id", c["id"])
        a.set_editor_property("display_name", c["name"])
        cats[c["id"]] = a
    for c in MANIFEST["categories"]:
        if c.get("parent"):
            cats[c["id"]].set_editor_property("parent", cats[c["parent"]])

    kit_filter = os.environ.get("MCG_KITS", "")  # e.g. "BCB" to (re)import only those kits
    for k in MANIFEST["kits"]:
        kit = k["kit"]
        if kit_filter and not kit.startswith(kit_filter):
            continue
        src = os.path.join(SRC_ROOT, MANIFEST["export_dir"], kit)
        if not os.path.isdir(src):
            unreal.log_warning(f"[MCG] {kit}: no export folder {src} (export it from Blender first)")
            continue
        mesh_folder = f"{ROOT}/{k['folder']}/Meshes"
        def_folder = f"{ROOT}/DataAssets/Definitions/{kit}"
        bases = sorted(f for f in os.listdir(src) if f.lower().endswith(".fbx") and not re.search(r"_LOD\d+\.fbx$", f, re.I))
        pieces = []
        lo = [1e9] * 3
        hi = [-1e9] * 3
        for i, base in enumerate(bases, start=1):
            fbx = os.path.join(src, base)
            scale = float(k.get("import_scale", MANIFEST.get("import_scale", 1.0)))
            modular = bool(k.get("modular"))
            mesh = import_mesh(fbx, mesh_folder, scale, bool(k.get("auto_collision")))
            if not mesh:
                unreal.log_error(f"[MCG] import failed {base}")
                continue
            stem = os.path.splitext(base)[0]
            lod_files = sorted(
                (int(m.group(1)), f) for f in os.listdir(src)
                for m in [re.match(re.escape(stem) + r"_LOD(\d+)\.fbx$", f, re.I)] if m)
            for lod_index, lod_file in lod_files:
                if sm_sub.get_lod_count(mesh) <= lod_index:
                    sm_sub.import_lod(mesh, lod_index, os.path.join(src, lod_file))
            # Every LOD must match LOD0's size, or distant views pop to the wrong scale.
            s0 = lod_size(mesh, 0)
            for lod in range(1, sm_sub.get_lod_count(mesh)):
                s = lod_size(mesh, lod)
                if s0 and s and max(abs(s.x - s0.x), abs(s.y - s0.y), abs(s.z - s0.z)) > max(5.0, 0.1 * max(s0.x, s0.y, s0.z)):
                    unreal.log_warning(f"[MCG] {stem} LOD{lod} size {s} differs from LOD0 {s0}")
            body = mesh.get_editor_property("body_setup")
            agg = body.get_editor_property("agg_geom") if body else None
            hulls = (len(agg.get_editor_property("convex_elems")) + len(agg.get_editor_property("box_elems"))) if agg else 0
            with open(fbx, "rb") as fh:
                has_ucx = b"UCX_" in fh.read()
            if has_ucx and hulls == 0:
                unreal.log_warning(f"[MCG] {stem}: FBX has UCX_ hulls but none were imported")
            # Pieces exported without UCX (cables, glass, LEDs...) are decorative: no collision, never an auto box.
            if hulls == 0:
                collision = unreal.MCGCollision.NONE
            elif has_ucx:
                collision = unreal.MCGCollision.SIMPLE_UCX
            else:
                collision = unreal.MCGCollision.SIMPLE_AUTO

            box = mesh.get_bounding_box()
            size = box.max - box.min
            for n, axis in enumerate("xyz"):
                lo[n] = min(lo[n], getattr(box.min, axis))
                hi[n] = max(hi[n], getattr(box.max, axis))

            part = stem.split("_", 2)[2] if stem.count("_") >= 2 else stem
            piece_id = f"MCG-{kit}-{i:03d}"
            if modular:
                # SM_BCB01_W02_WindowSlot_2x3p3 -> code "W", name "WindowSlot", size "2x3p3"
                bits = stem.split("_")
                code = re.match(r"[A-Z]+", bits[2]).group(0) if len(bits) > 2 and re.match(r"[A-Z]+", bits[2]) else ""
                pname = bits[3] if len(bits) > 3 else part
                size_txt = bits[4].replace("p", ".") if len(bits) > 4 else ""
                part_cat = categorize(pname, code)
                label = f"{k['name']} - {nice(pname)}" + (f" {size_txt}" if size_txt else "")
            else:
                part_cat = k["part_category"]
                label = f"{k['name']} - {nice(part)}"
            d = get_or_create_data_asset(f"MCGDef_{kit}_{part}", def_folder, unreal.MCGAssetDefinition)
            d.set_editor_property("asset_id", piece_id)
            d.set_editor_property("display_name", label)
            d.set_editor_property("category", cats[part_cat])
            d.set_editor_property("asset_type", unreal.MCGAssetType.KIT_MESH)
            d.set_editor_property("source_kit", kit)
            d.set_editor_property("source_file", os.path.relpath(fbx, SRC_ROOT).replace("\\", "/"))
            d.set_editor_property("mesh", mesh)
            d.set_editor_property("dimensions_cm", unreal.Vector(max(size.x, 1), max(size.y, 1), max(size.z, 1)))
            # Modular pieces snap on the kit grid from their bottom-left-outer corner; shop/prop parts share the assembly origin.
            d.set_editor_property("pivot", unreal.MCGPivot.BOTTOM_LEFT_OUTER if modular else unreal.MCGPivot.CUSTOM)
            d.set_editor_property("collision", collision)
            d.set_editor_property("material_slots", [
                unreal.MCGMaterialSlot(slot_name=m.get_editor_property("material_slot_name"))
                for m in mesh.get_editor_property("static_materials")])
            d.set_editor_property("num_lo_ds", sm_sub.get_lod_count(mesh))
            # Simple modular pieces carry no LOD chain: Draft quality (no LOD requirement); baked kits are Production.
            d.set_editor_property("quality", unreal.MCGQuality.DRAFT if modular else unreal.MCGQuality.PRODUCTION)
            d.set_editor_property("compatibility_tags", [kit, k.get("category", k.get("building_category", "")), part_cat])
            d.set_editor_property("licence", LICENCE)
            pieces.append(unreal.MCGBuildingPiece(piece_asset_id=piece_id, transform=unreal.Transform()))

        if "assembly_id" not in k:
            unreal.log(f"[MCG] {kit}: {len(pieces)} modular pieces")
            continue
        a = get_or_create_data_asset(f"MCGDef_{kit}_Assembly", def_folder, unreal.MCGAssetDefinition)
        a.set_editor_property("asset_id", k["assembly_id"])
        a.set_editor_property("display_name", k["name"])
        a.set_editor_property("category", cats[k["category"]])
        a.set_editor_property("asset_type", getattr(unreal.MCGAssetType, k["type"]))
        a.set_editor_property("source_kit", kit)
        a.set_editor_property("source_file", k.get("source_blend", ""))
        a.set_editor_property("pieces", pieces)
        a.set_editor_property("dimensions_cm", unreal.Vector(*(max(hi[n] - lo[n], 1) for n in range(3))))
        a.set_editor_property("pivot", unreal.MCGPivot.CUSTOM)
        a.set_editor_property("quality", unreal.MCGQuality.PRODUCTION)
        a.set_editor_property("compatibility_tags", [kit, k["category"]])
        a.set_editor_property("licence", LICENCE)
        unreal.log(f"[MCG] {kit}: {len(pieces)} pieces -> {k['assembly_id']}")

    eal.save_directory(ROOT, only_if_is_dirty=False, recursive=True)
    unreal.log("[MCG] integration complete")


main()
if os.environ.get("MCG_SEED_QUIT") == "1":
    unreal.SystemLibrary.quit_editor()
