# MAADS Asset Library — Phase 1 report and Phase 2 standards

Status: proposal, 2026-11-21. Nothing has been moved, renamed or deleted for this work.

---

## Phase 1 — inspection

### 1. What exists today

| Area | Location | State |
|---|---|---|
| Plugin | `SAMAYA/Plugins/MAADSCityGenerator` (v0.1.0) | Modules **MCGCore** (Runtime) and **MCGEditor** (Editor). No MCGGeo/Terrain/Roads/Buildings/Streets/Blockout/Assets/Tests modules yet. |
| Registry | `MCGCore`: `UMCGAssetCategory`, `UMCGAssetDefinition`, `UMCGAssetRegistrySubsystem` | Discovers definitions from the engine asset registry by class, in **any mounted content root**. Loads nothing to browse. |
| Editor | `MCGEditor`: Asset Library tab, console commands, integration audit, 5 automation tests | All pass on UE 5.8. |
| Content in plugin | `/MAADSCityGenerator/StreetProps/{ELEC01,BUS01,BUS02}`, `/Buildings/Commercial/{SHOP01,SHOP02}`, `/DataAssets/{Categories,Definitions}` | 64 meshes, 9 categories, 69 definitions. No materials, textures or thumbnails. |
| Source (development) | `D:/Project_S_Main/Blender/MOdular_KIt` | 15 BCB building kits (`.blend`, not exported), 7 shop/street kits (5 exported to FBX with LODs + UCX), ~270 baked PNG textures, 15 reference JPGs, Blender build scripts. |
| Import pipeline | `Scripts/mcg_seed_kits.py` + `Config/MCGSourceManifest.json` | Development-only; runs inside the editor. |

### 2. Which assets are inside the plugin
All 64 meshes and 69 definitions above. None of them is needed for the plugin to start, register, browse or validate: the code has **no hard reference** to any of them.

### 3. What depends on those assets
- `UMCGAssetDefinition` → `Mesh` / `Thumbnail` soft references (by path).
- Assembly definitions → pieces **by Asset ID**, not by path (survives moves).
- Nothing in SAMAYA levels was found referencing `/MAADSCityGenerator/...` so far (full binary scan of `Content` still running; result to be confirmed before Phase 5).
- Tests use only `/Engine/BasicShapes/Cube`.

### 4. Hard-coded paths and fragile references
| Item | Risk | Fix |
|---|---|---|
| `Config/MCGSourceManifest.json` → `D:/Project_S_Main/...` | Developer path | Development config only; move to `MAADS_Publisher` side, never shipped. |
| Soft paths `/MAADSCityGenerator/<folder>/...` inside definitions | Break if content moves to another mount point | Re-generate definitions in the pack (IDs stay the same) instead of moving `.uasset`s. |
| Content saved by UE 5.8 | Cannot load in 5.7 | Publish pack payloads from the oldest supported engine. |

### 5. Essential vs downloadable
- **Essential (stays in plugin):** C++ modules, the default category set (as data), UI icons, one tiny sample asset for tests and first-run demo, schemas, docs.
- **Downloadable:** every building kit, street kit, mesh, material, texture, thumbnail, city pack.

### 6. Quality findings that block publishing (from `MCG.Integrate.Audit`)
- **Collision: 64/64 meshes have no simple collision.** UE 5.8 imports FBX through Interchange, which ignored the UCX_ hulls. Needs the Interchange collision option or a legacy-FBX import.
- **Scale: `SM_ELEC01_Cables` is 2,800 m wide.** A stray vertex or bad cable curve in the source export.
- 69 assets have no thumbnail; 60 have no lightmap UV (fine for Lumen).

---

## Phase 2 — standards

### 7. Library folder structure (the published library, not the dev folder)

```
MAADS_ASSET_LIBRARY/
  MANIFEST/
    catalog.json              # small index: every pack + every asset, published only
    catalog.json.sha256
    packs/<pack-id>/<version>/pack.json      # full manifest of one pack version
  PACKS/
    <pack-id>/<version>/
      ue5.7/   Plugins/MCGPack_<Name>/...    # content plugin (forward compatible to 5.8/5.9)
      blender/ <kit>.blend, textures         # Blender payload, same asset IDs
      thumbnails/<asset-id>.png              # 256 px, engine-independent
  BUILDINGS/BENGALURU/  BUILDINGS/GENERAL/
  STREET_PROPS/BESCOM/  STREET_PROPS/BMTC/  STREET_PROPS/NAMMA_METRO/  STREET_PROPS/SHOPS/
  ROAD_INFRASTRUCTURE/  VEGETATION/  MATERIALS/  ENVIRONMENTS/  CITY_PACKS/
```
The category folders are **browse views**: each holds a small `index.json` listing pack IDs. Files live once, under `PACKS/`, so nothing is stored twice. New cities or categories are new folders and catalogue entries, never code.

Mapping of today's kits:

| Kit | Asset ID | Pack | Browse folder |
|---|---|---|---|
| ELEC01 | MCG-ELEC-001 | `maads.blr.street-props` | STREET_PROPS/BESCOM |
| BUS01 | MCG-BUS-001 | `maads.blr.street-props` | STREET_PROPS/BMTC |
| BUS02 | MCG-BUS-002 | `maads.blr.street-props` | STREET_PROPS/BMTC |
| SHOP01 | MCG-SHOP-001 | `maads.blr.shops` | BUILDINGS/BENGALURU, STREET_PROPS/SHOPS |
| SHOP02 | MCG-SHOP-002 | `maads.blr.shops` | BUILDINGS/BENGALURU, STREET_PROPS/SHOPS |

### 8. Asset ID system
- **Asset ID** (permanent, engine-independent): `MCG-<DOMAIN>[-<SUB>]-<NNN>`, e.g. `MCG-SHOP-001`, `MCG-BLD-RES-014`. Parts: `MCG-<KIT>-<NNN>`, e.g. `MCG-SHOP01-007`. Never reused, never renamed; a replaced asset is **deprecated**, not deleted.
- **Pack ID**: reverse-domain, lower case: `maads.blr.shops`, `maads.blr.street-props`, `maads.general.vegetation`.
- **Kit ID**: the source kit (`SHOP01`, `BCB07`), recorded as `source_kit`.
- **Variation / configuration ID** (Milestone 5): `<AssetID>~<hash8>` of its configuration parameters, so equal configurations get equal IDs.
- Validation: already enforced in C++ (`FMCGAssetValidation::IsValidAssetId`) and by the registry (duplicates rejected and reported).

### 9. Manifest formats
`catalog.json` (small, fetched to browse; cached for offline):
```json
{
  "schema": "maads.catalog/1",
  "generated": "2026-11-21T00:00:00Z",
  "packs": [{
    "id": "maads.blr.shops", "name": "Bengaluru Shops", "version": "1.0.0",
    "status": "published", "min_mcg": "0.2.0",
    "engines": {"ue": ">=5.7", "blender": ">=4.2"},
    "city": "Bengaluru", "categories": ["BLD-COM-SHOP"],
    "size_bytes": 182000000, "licence": "MAADS-EULA-1.0",
    "manifest": "packs/maads.blr.shops/1.0.0/pack.json"
  }],
  "assets": [{
    "id": "MCG-SHOP-001", "pack": "maads.blr.shops", "name": "Udupi Darshini",
    "type": "COMPLETE_BUILDING", "category": "BLD-COM-SHOP", "city": "Bengaluru",
    "tags": ["SHOP01", "food", "single-floor"], "dimensions_cm": [480, 320, 420],
    "thumbnail": "PACKS/maads.blr.shops/1.0.0/thumbnails/MCG-SHOP-001.png",
    "version": "1.0.0", "deprecated": false
  }]
}
```
`pack.json` (fetched only when installing):
```json
{
  "schema": "maads.pack/1", "id": "maads.blr.shops", "version": "1.0.0",
  "depends": [{"id": "maads.core.materials", "version": "^1.0.0"}],
  "payloads": {
    "ue5.7": {"mount": "/MCGPack_BlrShops", "files": [
      {"path": "MCGPack_BlrShops.uplugin", "size": 412, "sha256": "..."},
      {"path": "Content/Meshes/SM_SHOP01_ShopShell.uasset", "size": 1539000, "sha256": "..."}
    ]},
    "blender": {"files": [{"path": "SHOP01.blend", "size": 0, "sha256": "..."}]}
  },
  "assets": ["MCG-SHOP-001", "MCG-SHOP01-001", "..."],
  "licence": {"id": "MAADS-EULA-1.0", "redistributable": true, "attribution": []},
  "changelog": "Initial release."
}
```
Files are listed one by one with SHA-256, so updates download only files whose hash changed and nothing is downloaded twice across packs.

### 10. How installed content works in Unreal
Each pack installs as a **content-only plugin** in the user's project (`<Project>/Plugins/MAADS/MCGPack_<Name>/`) or a configured shared folder. This gives:
- a stable mount path (`/MCGPack_BlrShops/...`) on every machine, so soft references always resolve;
- automatic discovery by the existing registry (it already searches every mount);
- clean enable/disable/uninstall, and packaging with the user's game like any plugin.
Packs never contain `Binaries/` or `Source/`; the installer rejects them (downloaded content never runs code).

Install state lives in `<Project>/Config/MCG/InstalledPacks.json`: pack, version, per-file hash at install time. A local file whose hash differs from that record is **user-modified** and is never overwritten; updates put the new file aside and report a conflict.

### 11. Versioning
- Semantic versions, independent: MCG plugin `MAJOR.MINOR.PATCH`; each pack its own version; each asset its own `version` integer inside the pack.
- `min_mcg` on each pack; the plugin refuses packs it is too old for and says which plugin version is needed.
- Statuses: `draft` (never listed), `published`, `deprecated` (listed with a warning, still installable, never auto-removed), `withdrawn` (hidden from new installs only).
- Removing an asset from a pack is a **major** pack version. Already-installed assets are never deleted by an update.

### 12. Development vs published library
`D:/Project_S_Main/Blender/MOdular_KIt` stays the **development** folder. A separate **publisher** step (editor-only, admin) builds a pack into a staging folder: run audit (must be clean), check IDs, render thumbnails, compute hashes, check licence flag, write `pack.json` with `status: draft`. Only an explicit "publish" flips it to `published` and adds it to `catalog.json`. Third-party packs (Fab, FoggyStreet, etc.) are blocked unless their licence record says `redistributable: true`.

---

## Risks

1. **Engine content versions**: payload must be saved by UE 5.7; that requires a working 5.7 install (currently blocked by a duplicate CLO plugin).
2. **Runtime mounting**: installing a pack while the editor is open needs the plugin manager to mount new content plugins on the fly; verify on 5.7/5.8/5.9 early.
3. **Hosting**: any static file host works (HTTPS + range requests). Choice of host, cost and access control (paid packs, accounts) is a product decision for later; keep the catalogue source pluggable (local folder, HTTPS).
4. **Large files**: per-file downloads with resume; Windows path length under `Plugins/MAADS/...`.
5. **Collision and scale defects** above must be fixed before the first pack is published.

## Proposed sequence (each step compiled and tested before the next)

1. **Phase 3 design → code, no UI:** `MCGAssets` module: catalogue source interface (local folder + HTTPS), manifest parser, download manager (staging, resume, SHA-256, cancel/retry), installer (verify, atomic move, install record, conflict detection). Tested against a **local folder library** first, so no server is needed.
2. Fix the import defects (UCX collision under Interchange, ELEC01 cable scale).
3. **Publisher tool** (editor-only): build `maads.blr.shops` and `maads.blr.street-props` from today's kits into a local `MAADS_ASSET_LIBRARY`, with thumbnails.
4. **Phase 4 UI:** extend the existing Asset Library tab: installed/available/update badges, pack view, progress, cancel, retry.
5. **Phase 5 migration** (needs your approval): install the two packs into SAMAYA from the local library, confirm all 69 IDs resolve, then remove the copies from the plugin.
6. **Phase 6:** clean-project test, offline test, update test (change one file, check only it downloads), 5.8 then 5.9 then 5.7.
