# MAADS City Generator (Unreal Engine 5.8)

Editor plugin for building Indian (Bengaluru) streets, buildings and traffic. The plugin is small: it ships code and UI only.
Buildings, kits and vehicles live in the free **MAADS Cloud Library** and download on demand inside Unreal, like BlenderKit.

![MAADS City Generator home screen](Docs/images/home.jpg)

- [Install](#install)
- [How to use](#how-to-use)
- [Console commands](#console-commands)
- [Troubleshooting](#troubleshooting)
- [Asset library and publishing](#asset-library-cloud)
- [Licence and credits](#licence)

## Install

**Needs:** Unreal Engine 5.8 on Windows, and Visual Studio 2022 with "Game development with C++" (the plugin is compiled on first open).

1. Download the plugin:
   - **Git:** in your project folder run
     `git clone https://github.com/muthurajsnpu0000-code/MAADSCityGenerator.git Plugins/MAADSCityGenerator`
   - **Zip:** on GitHub click **Code > Download ZIP**, unzip, and rename the folder to `MAADSCityGenerator`.
2. The folder must end up at `<YourProject>/Plugins/MAADSCityGenerator/` (with `MAADSCityGenerator.uplugin` directly inside it).
3. Open the project. When Unreal asks to rebuild missing modules, click **Yes**.
   If that fails, close Unreal and build from a terminal:
   ```
   "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" <YourProject>Editor Win64 Development -Project="<path>\<YourProject>.uproject" -WaitMutex
   ```
   (Blueprint-only project: use `UnrealEditor` instead of `<YourProject>Editor`.)
4. Check **Edit > Plugins**: *MAADS City Generator* is enabled.
5. Click the **MCG** button on the level toolbar (or find **MAADS City Generator** in the **Window** menu, or type `MCG.Open` in the console).

**Update:** `git pull` in the plugin folder (or download the zip again), then reopen the project.
Installed packs are kept; installing a pack again fetches only files that changed in its newer version.

## How to use

### 1. Download assets (Cloud Library)
1. Open the MCG window and go to the **Cloud Library** tab (it opens there automatically while nothing is installed).
2. Browse or search the packs; each shows thumbnails, size and licence.
3. Click **Download & Install**. Files resume if interrupted and are checked (SHA-256) before the pack is installed
   as a content plugin under `Plugins/MAADS/MCGPack_*`.
4. Restart Unreal if asked, so the new pack's content mounts.

![Cloud Library: packs with thumbnails, size, licence and install state](Docs/images/cloud-library.jpg)

Available packs:

| Pack id | Contents |
|---|---|
| `maads.blr.street` | Bengaluru street kit (street props) |
| `maads.blr.roads` | Road pieces |
| `maads.blr.flyover` | Flyover / metro pier pieces |
| `maads.blr.shops` | Shop fronts, shutters, signboards |
| `maads.blr.modular` | Modular wall, window and floor kit (needed by Modular Assembly) |
| `maads.blr.neighbourhood` | Residential neighbourhood pieces |
| `maads.blr.commercial` | Commercial building pieces |
| `maads.blr.bcb` | BCB modular kits (15) + 510 ready buildings |
| `maads.blr.vehicles` | 7 rigged vehicles: Baleno, Scorpio-N, Tiago, Wagon R, Ertiga, Swift Dzire, Royal Enfield Classic 350 |

### 2. Place buildings and props (Assets)
1. Open the **Assets** tab.
2. Switch between **Buildings** and **Components**, filter by category and floors (G – G+1 … G+10+), or search.
3. Select a tile to preview it in 3D (orbit, pan, zoom, Front/Back/Left/Right/Top/ISO) and see its size, floors, pack and licence.
4. **Double-click the tile** to place it in the level, or click **Add to Project**. **Paint Colour** recolours the selected
   building in the level; **Favourite** keeps it in your list.

![Assets: building library, 3D preview and details](Docs/images/assets.jpg)

### 3. Build your own building (Modular Assembly)
Needs the `maads.blr.modular` pack.
1. Open **Modular Assembly**.
2. Set the plot (**Width**, **Depth**, 4 m bays) and the **Floor Setup** (**+ Add Floor**, **Remove Top**, **Mirror**).
3. Pick a floor and bay on the right, then click a wall piece in the **Component Library** (balconies, awnings and signs
   go on the selected floor, water tanks on the roof). Choose **Roof**, **Stair Room**, **Water Tank**.
4. Pick a variant (**Standard / Premium / Bengaluru Classic**), optionally **Array copies**.
5. Click **Build / Update in Level**: the building is one instanced actor. Use **Save Preset** to reuse it.

![Modular Assembly: component library, floor setup, roof and paint](Docs/images/modular-assembly.jpg)

### 4. Cars and bikes (Vehicle Studio)
Needs the `maads.blr.vehicles` pack.
1. Open **Vehicle Studio** and pick a vehicle from the **Asset Library** list on the left. The viewport shows it
   (orbit: left drag, pan: middle drag, zoom: wheel; **Turntable**, **Garage**).
2. Set **Materials & Livery** (paint colour, roughness, metallic), the **Number Plate** (Karnataka format, e.g. `KA 05 MJ 2632`)
   and **Doors** (open/close).
3. Click **+ Place in Level**. To change cars already in the level, select them and click **Apply Paint, Plate & Doors to Selected**.
4. **Driving:** add a spline actor along the road, select it plus one or more cars, click **Drive Selected on Spline**.
   Set **Speed km/h** for auto-drive, or keyframe **Distance** in Sequencer for shots. Wheels spin and steer from the path,
   the body pitches and rolls with the ground, and **Door Open FL/FR/RL/RR**, paint and plate are keyable.
   Bikes (Royal Enfield) use the same rig: one wheel per axle, and they lean into turns.

![Vehicle Studio with a car: garage preview, livery, doors, drive and place](Docs/images/vehicle-studio-car.jpg)
![Vehicle Studio with the Royal Enfield Classic 350 (two-wheeler rig)](Docs/images/vehicle-studio-bike.jpg)

### 5. City from real map data (optional)
`MCG.City.FetchOSM <lat> <lon> <radius_m>` downloads OpenStreetMap roads and buildings around a point and builds a blockout;
`MCG.City.Populate` fills the selected blockout with library buildings. Offline: `MCG.City.ImportOSM <file.osm>`.

## Console commands

| Command | What it does |
|---|---|
| `MCG.Open` | Open the MAADS City Generator window |
| `MCG.Library.Install <pack-id>` | Download, verify and install a pack (same as the button) |
| `MCG.Library.Open` | Open the stand-alone MCG Asset Library tab |
| `MCG.City.FetchOSM <lat> <lon> <radius_m>` | Blockout from OpenStreetMap around a point |
| `MCG.City.ImportOSM <file.osm>` | Blockout from a local .osm file |
| `MCG.City.Populate` | Fill the selected blockout with buildings |
| `MCG.Registry.Report` / `MCG.Registry.ValidateAll` | List installed assets / check them |
| `MCG.Thumbnails.Generate [all]` | Render missing (or all) thumbnails |

## Troubleshooting

- **"Modules are missing or built with a different engine version"** – click Yes to rebuild; if that fails, close Unreal and run the Build.bat line above.
- **Build blocked by Live Coding** – close every Unreal window of the project, then build.
- **Cloud Library is empty / thumbnails blank** – check the internet connection, then **Refresh**. A pack published minutes ago may need ~5 minutes to appear (GitHub cache).
- **Pack installed but nothing in Assets** – restart Unreal so the new `Plugins/MAADS/MCGPack_*` plugin mounts.
- **Download stopped** – click **Download & Install** again; it resumes and only fetches missing or changed files.
- **Use your own library** – set **Settings > Asset library location** (or env var `MCG_LIBRARY`) to a folder or URL with the same layout.

## Asset library (cloud)
Default library: `https://raw.githubusercontent.com/muthurajsnpu0000-code/MAADS-Library/main`
(set under Settings > Asset library location; a local or network folder also works).

Layout:
```
MANIFEST/catalog.json                     every pack: id, version, size, licence, thumbnails
MANIFEST/packs/<id>/<version>/pack.json   file list with size + SHA-256
PACKS/<id>/<version>/<payload>/...        content-plugin files
```
Downloads resume, every file is checked against its SHA-256, and a pack installs as a content plugin
(`Plugins/MAADS/MCGPack_*`) only after all files verify. Installed versions are cached; updating a pack only fetches changed files.

## Publishing packs
1. Move finished content into a pack mount in a scratch project: `Scripts/mcg_repack.py` (writes `pieces.json` + thumbnails).
2. `python Scripts/mcg_publish_pack.py Config/Packs/<pack>.json --publish` writes it into a local library.
3. `python Scripts/mcg_export_public_library.py <local lib> <public lib> <pack ids...>` copies redistributable packs
   (refuses third-party licences; CC-BY packs must include `CREDITS.md`), then commit and push the public library repo.

## Licence
Code: MAADS. Each library pack carries its own licence id in the catalogue: MAADS originals, Poly Haven CC0, and
Sketchfab CC BY 4.0 vehicles. The vehicles pack includes `CREDITS.md` (models by BHP3D and mansoorman, modified);
keep those credits with any film or product that uses them. Brand names belong to their owners.
