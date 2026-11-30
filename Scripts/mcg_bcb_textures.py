"""Give the BCB building kits real surfaces: every flat MI under /MAADSCityGenerator/BuildingKits/*/Materials whose name
says what it is (Paint, Concrete, Granite, Wood, Metal, Brick ...) is re-parented to M_MCG_Triplanar with the matching
Poly Haven texture set (from the maads.polyhaven pack). Its old colour becomes the Tint, so the palette variants (_P1.._P7)
keep their paint colours. Glass, LED, signs, ACP, plastic and tanks stay as they are.
"""
import unreal
eal = unreal.EditorAssetLibrary; mel = unreal.MaterialEditingLibrary
TRI = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Triplanar")
PH = "/MCGPack_PolyHaven/Materials"

RULES = [  # (keyword in MI name, Poly Haven id, texture size cm, keep old colour as tint?)
    ("Weathered", "rough_plaster_brick", 200, True), ("Plaster", "plastered_wall_02", 220, True),
    ("Paint", "painted_plaster_wall", 200, True), ("RedOxide", "concrete_floor_painted", 150, True),
    ("Concrete", "concrete_wall_008", 150, False), ("FloorTile", "dirty_tiles", 120, False),
    ("StoneTile", "grey_cartago_02", 150, False), ("Granite", "granite_tile", 230, False),
    ("StoneCladding", "sandstone_blocks_08", 200, False), ("StoneDark", "grey_cartago_02", 150, True),
    ("Sandstone", "sandstone_blocks_08", 200, False), ("Stone", "grey_cartago_02", 150, False),
    ("Brick", "red_brick_03", 150, False), ("Terracotta", "clay_roof_tiles_02", 200, False),
    ("MetalShutter", "corrugated_iron_02", 120, True), ("MetalSheet", "corrugated_iron_02", 150, True),
    ("Metal", "metal_plate_02", 120, True), ("WoodHPL", "laminate_floor_02", 150, True), ("Wood", "wood_planks_dirt", 120, True),
]
SKIP = ("Glass", "LED", "Sign", "ACP", "Plastic", "Tank", "Epoxy", "Aluminium")

def ph(pid):
    for d in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(PH, True):
        if str(d.asset_name) == "MI_PH_" + pid:
            return d.get_asset()

cache = {}; n = 0
for path in eal.list_assets("/MAADSCityGenerator/BuildingKits", recursive=True, include_folder=False):
    name = path.split(".")[-1]
    if not name.startswith("MI_BCB") or any(s in name for s in SKIP):
        continue
    rule = next((r for r in RULES if r[0] in name), None)
    if not rule:
        continue
    mi = eal.load_asset(path)
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        continue
    src = cache.get(rule[1]) or ph(rule[1]); cache[rule[1]] = src
    if not src:
        unreal.log_warning(f"[BCBTEX] missing Poly Haven {rule[1]}"); continue
    old = None
    for p in ("Tint", "BaseColor", "Color", "Colour"):
        try:
            old = mel.get_material_instance_vector_parameter_value(mi, p)
            if old and (old.r + old.g + old.b) > 0:
                break
        except Exception:
            pass
    mel.set_material_instance_parent(mi, TRI)
    for tp in ("BaseColorTex", "RoughnessTex", "NormalTex"):
        t = mel.get_material_instance_texture_parameter_value(src, tp)
        if t:
            mel.set_material_instance_texture_parameter_value(mi, tp, t)
    mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", float(rule[2]))
    tint = old if (rule[3] and old) else unreal.LinearColor(1, 1, 1, 1)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(min(tint.r * 1.15, 1), min(tint.g * 1.15, 1), min(tint.b * 1.15, 1), 1))
    eal.save_asset(path.split(".")[0]); n += 1
unreal.log_warning(f"[BCBTEX] {n} BCB materials now textured")
unreal.SystemLibrary.quit_editor()
