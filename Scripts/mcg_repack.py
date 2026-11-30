"""Publisher side: move finished plugin content into a content-pack mount (references fixed up by Unreal), then write
pieces.json + PNG thumbnails for mcg_publish_pack.py. Run in a SCRATCH project that holds copies, never in SAMAYA.
Env: MCG_REPACK_DST   = "/MCGPack_BlrBCB"
     MCG_REPACK_SRC   = comma list of source folders, e.g. "/MAADSCityGenerator/BuildingKits,/MAADSCityGenerator/DataAssets/Definitions"
     MCG_REPACK_OUT   = folder for pieces.json and thumbs/
     MCG_REPACK_PREFIX= id prefix filter for catalogue entries (e.g. "MCG-BCB")"""
import json, os, unreal

DST = os.environ["MCG_REPACK_DST"]
SRCS = [s for s in os.environ["MCG_REPACK_SRC"].split(",") if s]
OUT = os.environ["MCG_REPACK_OUT"]
ROOT = os.environ.get("MCG_REPACK_ROOT", "/MAADSCityGenerator")   # source mount prefix replaced by DST
ALLOWED_EXT = (DST, "/MAADSCityGenerator/Materials", "/MAADSCityGenerator/DataAssets/Categories", "/Script", "/Engine")
ar = unreal.AssetRegistryHelpers.get_asset_registry()
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

def log(m):
    unreal.log_warning("[MCGREPACK] " + m)

# 1. Move (rename) every asset under the source folders to the same sub-path under DST.
moves = []
for src in ([] if os.environ.get("MCG_REPACK_SKIPMOVE") == "1" else SRCS):
    for a in ar.get_assets_by_path(src, recursive=True):
        pkg = str(a.package_name)
        moves.append((pkg, DST + pkg[len(ROOT):]))
log(f"moving {len(moves)} assets")
BATCH = 150
for i in range(0, len(moves), BATCH):
    data = []
    for old, new in moves[i:i + BATCH]:
        obj = eal.load_asset(old)
        if obj:
            data.append(unreal.AssetRenameData(obj, new.rsplit("/", 1)[0], new.rsplit("/", 1)[1]))
    ok = tools.rename_assets(data)
    log(f"batch {i}: {len(data)} renamed ok={ok}")
eal.save_directory(DST, only_if_is_dirty=False, recursive=True)

# 2. Anything outside the pack + shipped plugin materials would be missing after download.
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
bad = set()
for a in ar.get_assets_by_path(DST, recursive=True):
    for d in ar.get_dependencies(a.package_name, opts) or []:
        d = str(d)
        if not d.startswith(ALLOWED_EXT):
            bad.add(d)
log(f"external refs: {len(bad)} {sorted(bad)[:20]}")

# 3. Catalogue data: one entry per building/assembly definition, with a PNG thumbnail.
os.makedirs(os.path.join(OUT, "thumbs"), exist_ok=True)
pieces = []
for a in ar.get_assets_by_path(DST + "/DataAssets/Definitions", recursive=True):
    d = eal.load_asset(str(a.package_name))
    if not d or not hasattr(d, "asset_id"):
        continue
    t = str(d.get_editor_property("asset_type")).split(".")[-1]
    if t in ("KIT_MESH", "KitMesh"):
        continue   # kit pieces stay in the pack but the catalogue lists what users pick: buildings/assemblies
    aid = d.get_editor_property("asset_id")
    name = aid.replace("-", "_")
    dims = d.get_editor_property("dimensions_cm")
    cat = d.get_editor_property("category")
    pieces.append({"id": aid, "name": name, "display": str(d.get_editor_property("display_name")),
                   "type": "BUILDING", "category": cat.get_name() if cat else "BLD",
                   "size_cm": [round(dims.x, 1), round(dims.y, 1), round(dims.z, 1)],
                   "floors": d.get_editor_property("floors"), "kit": d.get_editor_property("source_kit")})
    tex = d.get_editor_property("thumbnail")
    if tex is not None and hasattr(tex, "load_synchronous"):
        tex = tex.load_synchronous()
    if tex:
        task = unreal.AssetExportTask()
        task.object = tex; task.filename = os.path.join(OUT, "thumbs", name + ".png")
        task.automated = True; task.prompt = False; task.replace_identical = True
        task.exporter = unreal.TextureExporterPNG()
        unreal.Exporter.run_asset_export_task(task)
json.dump({"collection": DST, "pieces": pieces}, open(os.path.join(OUT, "pieces.json"), "w", encoding="utf-8"), indent=1)
log(f"catalogue entries {len(pieces)} -> {OUT}")
