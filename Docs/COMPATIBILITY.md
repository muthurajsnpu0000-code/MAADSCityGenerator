# MAADS City Generator — engine compatibility

Status is recorded only from real builds and tests. "Compiles" is not "supported".

| Engine | Compiles (BuildPlugin Win64, Editor+Game) | Automation tests | Content loads | Status |
|---|---|---|---|---|
| 5.8 (primary) | Yes (2026-11-20) | 4/4 pass (M1 audit test pending re-run) | Yes | In development |
| 5.9 | Yes (2026-11-21), same source, no changes | Not run | Not tested | Experimental |
| 5.7 | Blocked by local engine setup: CLO Live Sync plugin installed twice under `UE_5.7/Engine/Plugins/Marketplace` (`CLOLiveSync` and `CLOMDLiv75da6aad4afeV5`) | Not run | Not tested | Unknown |

## Portability findings

1. **Content is not backward compatible.** `.uasset` files saved in 5.8 cannot be opened by 5.7. A single shared content folder must be saved by the *oldest* supported engine (5.7), or shipped as re-importable source (FBX/PNG + `Config/MCGSourceManifest.json`) and imported per engine. Decide before content grows.
2. **Developer paths.** `Config/MCGSourceManifest.json` points at `D:/Project_S_Main/Blender/MOdular_KIt`. It is only used by the development import script; shipped Data Assets reference plugin content (`/MAADSCityGenerator/...`) only. The packaged build must ship without depending on it.
3. **Licences.** Every definition has `Licence` and `SourceFile`. Current kits (ELEC01, BUS01, BUS02, SHOP01, SHOP02) are original MCG assets. Third-party packs used in SAMAYA levels (Fab, FoggyStreet, etc.) are not part of the plugin and must not be bundled without checking their licences.
4. Binaries are per engine: `D:/MAADS_Build/MAADSCityGenerator` (5.8), `D:/MAADS_Build/UE5.9/MAADSCityGenerator` (5.9).
