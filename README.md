# MAADS City Generator (Unreal Engine 5.8)

Editor plugin for building Indian (Bengaluru) streets and cities. The plugin ships code and a small UI only;
kit meshes, materials and textures are browsed and downloaded on demand from the MAADS asset library.

## Install
1. Copy this folder to `<YourProject>/Plugins/MAADSCityGenerator`.
2. Open the project; let Unreal compile the plugin (or run `Build.bat <Project>Editor Win64 Development -Project=<path>.uproject`).
3. Open **Window > MAADS City Generator**, go to **Packs**.

## Asset library (cloud)
Default library: `https://raw.githubusercontent.com/muthurajsnpu0000-code/MAADS-Library/main` (set under Settings > Asset library location;
a local or network folder also works).

Layout:
```
MANIFEST/catalog.json                     every pack: id, version, size, licence, thumbnails
MANIFEST/packs/<id>/<version>/pack.json   file list with size + SHA-256
PACKS/<id>/<version>/<payload>/...        content-plugin files
```
Downloads resume, every file is checked against its SHA-256, and a pack installs as a content plugin
(`Plugins/MCGPack_*`) only after all files verify. Installed versions are cached; updating a pack only fetches changed files.

## Publishing packs
`Scripts/mcg_publish_pack.py <spec.json>` writes a pack into a library folder; push that folder to the library repo.

## Licence
Code: MAADS. Library packs carry their own licence id in the catalogue (MAADS originals + Poly Haven CC0).
