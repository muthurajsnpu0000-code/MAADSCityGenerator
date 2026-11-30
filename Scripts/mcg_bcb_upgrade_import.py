"""Re-import upgraded BCB kit pieces (Export/<KIT>_v2/*.fbx) onto the existing plugin meshes and give the new parts
real materials. Env MCG_KIT (default BCB01). Logs [BCBUP] old/new heights so a x100 unit slip is caught.
"""
import os, unreal
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
KIT = os.environ.get("MCG_KIT", "BCB01")
SRC = rf"D:\Project_S_Main\Blender\MOdular_KIt\Export\{KIT}_v2"
DST = f"/MAADSCityGenerator/BuildingKits/{KIT}"
SHARED = "/MAADSCityGenerator/BuildingKits/Shared"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
FLAT = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Flat"); GLASS = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Glass")
TRI = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Triplanar")

def flat_mi(name, rgb, rough, metal):
    p = f"{SHARED}/{name}"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    mi = tools.create_asset(name, SHARED, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, FLAT); mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough); mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
    eal.save_asset(p); return mi

def glass_mi():
    p = f"{SHARED}/MI_MKA_Glass"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    mi = tools.create_asset("MI_MKA_Glass", SHARED, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, GLASS); mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(0.25, 0.32, 0.33, 1))
    eal.save_asset(p); return mi

def teak_mi():
    p = f"{SHARED}/MI_MKA_Teak"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    src = None
    for d in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/MCGPack_PolyHaven/Materials", True):
        if str(d.asset_name) == "MI_PH_wood_planks_dirt": src = d.get_asset(); break
    mi = tools.create_asset("MI_MKA_Teak", SHARED, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, TRI)
    if src:
        for tp in ("BaseColorTex", "RoughnessTex", "NormalTex"):
            t = mel.get_material_instance_texture_parameter_value(src, tp)
            if t: mel.set_material_instance_texture_parameter_value(mi, tp, t)
    mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", 60.0)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(0.62, 0.38, 0.2, 1))
    eal.save_asset(p); return mi

MATS = {"grillpaint": flat_mi("MI_MKA_GrillPaint", (0.05, 0.28, 0.3), 0.45, 0.4),
        "glass": glass_mi(), "teak": teak_mi(),
        "brass": flat_mi("MI_MKA_Brass", (0.75, 0.55, 0.22), 0.3, 1.0),
        "msblack": flat_mi("MI_MKA_MSBlack", (0.03, 0.03, 0.03), 0.45, 0.7)}

import json
MATLIST = json.load(open(os.path.join(SRC, "materials.json"))) if os.path.isfile(os.path.join(SRC, "materials.json")) else {}

def pick(slot):
    s = slot.lower()
    if s == "material": return flat_mi("MI_MKA_ACUnit", (0.82, 0.83, 0.81), 0.5, 0.0)   # Sketchfab AC block
    if "wt_black" in s or "watertank" in s: return eal.load_asset(f"{SHARED}/MI_WaterTank_Black")
    for k, m in MATS.items():
        if k in s: return m
    return None

for f in sorted(os.listdir(SRC)):
    if not f.endswith(".fbx"): continue
    name = f[:-4]; path = f"{DST}/Meshes/{name}"
    old = eal.load_asset(path)
    if not old: unreal.log_warning(f"[BCBUP] missing {path}"); continue
    keep = {str(s.get_editor_property("material_slot_name")): s.get_editor_property("material_interface") for s in old.get_editor_property("static_materials")}
    oh = old.get_bounding_box().max.z - old.get_bounding_box().min.z
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)):
        ui.set_editor_property(k, v)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.static_mesh_import_data.set_editor_property("combine_meshes", True)
    t = unreal.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, f)), ("destination_path", f"{DST}/Meshes"), ("destination_name", name), ("replace_existing", True),
                 ("automated", True), ("save", False), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = eal.load_asset(path)
    # Replace-import keeps the OLD slot names, so the real materials come from Blender's list, by slot order.
    want = MATLIST.get(name, [])
    for i, s in enumerate(m.get_editor_property("static_materials")):
        sn = want[i] if i < len(want) else str(s.get_editor_property("material_slot_name"))
        mi = pick(sn) or keep.get(sn) or eal.load_asset(f"{DST}/Materials/MI_{sn.replace('M_BCB_', KIT + '_')}")
        if mi: m.set_material(i, mi)
    nh = m.get_bounding_box().max.z - m.get_bounding_box().min.z
    eal.save_asset(path)
    unreal.log_warning(f"[BCBUP] {name}: height old {oh:.1f} new {nh:.1f} slots {[str(s.get_editor_property('material_slot_name')) for s in m.get_editor_property('static_materials')]}")
unreal.SystemLibrary.quit_editor()
