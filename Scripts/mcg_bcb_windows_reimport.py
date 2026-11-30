"""Reimport the detailed BCB window pieces (sill, chajja, grill) onto the existing SM_BCB0x_WN* meshes and map every
material slot by name to the kit's own MI (MI_BCB0x_Concrete, MI_BCB0x_MetalDark, ...). Then runs the texture pass.
"""
import os, unreal
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC = r"D:\Project_S_Main\Blender\MOdular_KIt\Export\BCB_WindowDetails"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
n = 0
for f in sorted(os.listdir(SRC)):
    if not f.endswith(".fbx"):
        continue
    name = f[:-4]; kit = name.split("_")[1]; folder = f"/MAADSCityGenerator/BuildingKits/{kit}/Meshes"
    old = eal.load_asset(f"{folder}/{name}")
    if not old:
        unreal.log_warning(f"[WINDET] no asset {folder}/{name}"); continue
    keep = {str(s.get_editor_property("material_slot_name")): s.get_editor_property("material_interface") for s in old.get_editor_property("static_materials")}
    oh = old.get_bounding_box().max.z - old.get_bounding_box().min.z
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)):
        ui.set_editor_property(k, v)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.static_mesh_import_data.set_editor_property("combine_meshes", True)
    ui.static_mesh_import_data.set_editor_property("import_uniform_scale", 0.01)   # factory-startup Blender exports metres as x100
    t = unreal.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, f)), ("destination_path", folder), ("destination_name", name), ("replace_existing", True),
                 ("automated", True), ("save", False), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = eal.load_asset(f"{folder}/{name}")
    for i, s in enumerate(m.get_editor_property("static_materials")):
        sn = str(s.get_editor_property("material_slot_name"))
        mi = keep.get(sn) or eal.load_asset(f"/MAADSCityGenerator/BuildingKits/{kit}/Materials/{sn}")
        if not mi:   # slot names sometimes lose the MI_ prefix
            mi = eal.load_asset(f"/MAADSCityGenerator/BuildingKits/{kit}/Materials/MI_{sn}")
        if mi:
            m.set_material(i, mi)
    nh = m.get_bounding_box().max.z - m.get_bounding_box().min.z
    eal.save_asset(f"{folder}/{name}"); n += 1
    unreal.log_warning(f"[WINDET] {name}: height old {oh:.1f} new {nh:.1f}")
unreal.log_warning(f"[WINDET] {n} window pieces reimported")
if os.environ.get("MCG_WITH_TEXTURES"): exec(open(os.path.join(os.path.dirname(__file__) if "__file__" in globals() else r"C:\MrRockstar\Unreal_Engine_Projects\SAMAYA\Plugins\MAADSCityGenerator\Scripts", "mcg_bcb_textures.py")).read())
