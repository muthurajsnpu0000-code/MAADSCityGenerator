"""1) Reimport the real water tank onto every SM_BCB0x_WT01 mesh (same asset path, so all BCB buildings update).
2) Remove "Vijayanagar(a)" from every MCG asset definition's display name (buildings read as Bengaluru House ...).
Run headless: UnrealEditor-Cmd SAMAYA.uproject -ExecutePythonScript=<this> -nullrhi
"""
import os, unreal
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
SRC = r"D:\Project_S_Main\Blender\MOdular_KIt\Export\BCB_TankSwap"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

# Tank material: dark plastic, like the black Sintex tanks on every Bengaluru roof.
mp = "/MAADSCityGenerator/BuildingKits/Shared/MI_WaterTank_Black"
if eal.does_asset_exist(mp):
    tank_mi = eal.load_asset(mp)
else:
    tank_mi = tools.create_asset("MI_WaterTank_Black", "/MAADSCityGenerator/BuildingKits/Shared", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(tank_mi, eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Flat"))
    mel.set_material_instance_vector_parameter_value(tank_mi, "Tint", unreal.LinearColor(0.035, 0.035, 0.037, 1))
    mel.set_material_instance_scalar_parameter_value(tank_mi, "Roughness", 0.55)
    eal.save_asset(mp)

for f in ([] if os.environ.get("MCG_SKIP_TANKS") else sorted(os.listdir(SRC))):
    if not f.endswith(".fbx"):
        continue
    name = f[:-4]; kit = name.split("_")[1]          # SM_BCB01_WT01_... -> BCB01
    folder = f"/MAADSCityGenerator/BuildingKits/{kit}/Meshes"
    old = eal.load_asset(f"{folder}/{name}")
    if not old:
        unreal.log_warning(f"[TANKSWAP] no asset {folder}/{name}"); continue
    ob = old.get_bounding_box()
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)):
        ui.set_editor_property(k, v)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.static_mesh_import_data.set_editor_property("combine_meshes", True)
    ui.static_mesh_import_data.set_editor_property("import_uniform_scale", 1.0)   # our export already writes centimetres
    t = unreal.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, f)), ("destination_path", folder), ("destination_name", name), ("replace_existing", True),
                 ("automated", True), ("save", False), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = eal.load_asset(f"{folder}/{name}")
    nb = m.get_bounding_box()
    # Some kit FBX came in at 100x: match the old height.
    oh = ob.max.z - ob.min.z; nh = nb.max.z - nb.min.z
    if nh > 0 and abs(nh / oh - 1) > 0.2:
        unreal.log_warning(f"[TANKSWAP] {name} height {nh:.1f} vs old {oh:.1f} - check units")
    for i in range(len(m.get_editor_property("static_materials"))):
        m.set_material(i, tank_mi)
    eal.save_asset(f"{folder}/{name}")
    print(f"[TANKSWAP] {name}: old h {oh:.1f} new h {nh:.1f}")

n = 0
def fix(s):
    return s.replace("Vijayanagara House", "Bengaluru House").replace("Vijayanagara", "Bengaluru").replace("Vijayanagar", "Bengaluru")
for d in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(unreal.TopLevelAssetPath("/Script/MCGCore", "MCGAssetDefinition"), True):
    a = d.get_asset(); changed = False
    for prop in ("display_name", "licence", "configuration"):
        v = str(a.get_editor_property(prop))
        if "ijayanagar" in v:
            a.set_editor_property(prop, fix(v)); changed = True
    tags = [str(x) for x in a.get_editor_property("compatibility_tags")]
    if any("ijayanagar" in x for x in tags):
        a.set_editor_property("compatibility_tags", [fix(x) for x in tags]); changed = True
    if changed:
        eal.save_loaded_asset(a); n += 1
unreal.log_warning(f"[RENAME] {n} definitions changed")
unreal.SystemLibrary.quit_editor()