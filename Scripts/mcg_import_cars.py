"""Import exported cars (mcg_export_car.py output) as MCG Cinematic Car blueprints.
Env MCG_CARS_DIR (default D:/Project_S_Main/Plugin_Vehicles/Export). Each <Car>/ folder: SM_<Car>_Body.fbx, SM_<Car>_Wheel_XX.fbx, <Car>.json.
Creates /Game/MCG_Vehicles/<Car>/ meshes + BP_MCG_<Car> (parent MCGCineCar) with meshes, hubs, wheel radius, plates, paint slot.
Project content only: third-party car models stay out of the plugin library until their licences are confirmed.
"""
import json, os, unreal
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC = os.environ.get("MCG_CARS_DIR", r"D:\Project_S_Main\Plugin_Vehicles\Export")
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

def import_mesh(fbx, folder):
    name = os.path.splitext(os.path.basename(fbx))[0]
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)):
        ui.set_editor_property(k, v)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.static_mesh_import_data.set_editor_property("combine_meshes", True)
    ui.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    t = unreal.AssetImportTask()
    for k, v in (("filename", fbx), ("destination_path", folder), ("destination_name", name), ("replace_existing", True), ("automated", True), ("save", True), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    return eal.load_asset(f"{folder}/{name}")

import re
# Real lengths in cm (manufacturer figures) - the rig's ModelScale corrects each import to its true size.
REAL_LENGTH = {"Baleno2022": 399, "CelerioGl2024": 370, "Swift12Glx2022": 384, "SwiftHybridPlus2024": 386, "SCross4x2GlxHybrid2024": 430,
    "VitaraHybrid14Eu2024": 418, "Creta2023": 433, "I20NLine2022": 400, "Ioniq5N2025": 472, "Ioniq62025": 486, "Carens": 454,
    "Ev9GtLine2024": 502, "K4Hatchback2025": 444, "Seltos2022": 432, "Sonet": 400, "FocusSt2022": 439, "Fusion2010": 484,
    "KugaPhevStLine2022": 461, "TaurusSho2010": 515, "OctaviaPro2021": 469, "Rapid2020": 441, "ScorpioN2022": 466,
    "CoupeS65": 503, "SportsM2": 458, "WagonR2013": 360, "Ertiga2022": 440, "SwiftDzire2022": 400, "Classic350": 214}
mel = unreal.MaterialEditingLibrary
FLAT = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Flat"); UVT = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_UVTex")
GLASS = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Glass")
key = lambda s: re.sub(r"[^A-Za-z0-9]", "", s).lower()

def import_tex(path, folder):
    name = "T_" + re.sub(r"[^A-Za-z0-9_]", "_", os.path.splitext(os.path.basename(path))[0])
    if eal.does_asset_exist(f"{folder}/{name}"): return eal.load_asset(f"{folder}/{name}")
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", folder), ("destination_name", name), ("automated", True), ("save", True)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); return eal.load_asset(f"{folder}/{name}")

def make_mi(name, d, folder, texdir):
    p = f"{folder}/Materials/MI_{name}"
    mi = eal.load_asset(p) if eal.does_asset_exist(p) else tools.create_asset(f"MI_{name}", f"{folder}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    c = unreal.LinearColor(*d["color"], 1)
    if d.get("glass"):
        mel.set_material_instance_parent(mi, GLASS); mel.set_material_instance_vector_parameter_value(mi, "Tint", c)
    elif d.get("tex"):
        mel.set_material_instance_parent(mi, UVT)
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", import_tex(os.path.join(texdir, d["tex"]), f"{folder}/Textures"))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(d["rough"]))
    else:
        mel.set_material_instance_parent(mi, FLAT); mel.set_material_instance_vector_parameter_value(mi, "Tint", c)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(d["rough"])); mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(d["metal"]))
    eal.save_asset(p); return mi

def assign(mesh, mats, folder, texdir):
    lookup = {key(n): (n, d) for n, d in mats.items()}
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        sn = str(s.get_editor_property("material_slot_name"))
        hit = lookup.get(key(sn)) or next((v for k, v in lookup.items() if k and (k in key(sn) or key(sn) in k)), None)
        if hit:
            mesh.set_material(i, make_mi(re.sub(r"[^A-Za-z0-9_]", "_", hit[0])[:48], hit[1], folder, texdir))
    eal.save_asset(mesh.get_path_name().split(".")[0])

ONLY = [c for c in os.environ.get("MCG_CARS", "").split(",") if c]   # e.g. "WagonR2013,Classic350"; empty = all
for car in sorted(os.listdir(SRC)):
    d = os.path.join(SRC, car); j = os.path.join(d, car + ".json")
    if not os.path.isfile(j) or (ONLY and car not in ONLY):
        continue
    info = json.load(open(j))
    folder = f"/Game/MCG_Vehicles/{car}"
    body = import_mesh(os.path.join(d, f"SM_{car}_Body.fbx"), folder)
    wheels = {k: import_mesh(os.path.join(d, f"SM_{car}_Wheel_{k}.fbx"), folder) for k in ("FL", "FR", "RL", "RR")}
    for m in [body] + list(wheels.values()): assign(m, info.get("materials", {}), folder, os.path.join(d, "textures"))
    bp_path = f"{folder}/BP_MCG_{car}"
    if eal.does_asset_exist(bp_path):
        bp = eal.load_asset(bp_path)
    else:
        f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", unreal.MCGCineCar)
        bp = tools.create_asset(f"BP_MCG_{car}", folder, unreal.Blueprint, f)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("body_mesh", body)
    for k, m in wheels.items():
        cdo.set_editor_property(f"wheel_mesh_{k.lower()}", m)
    for k in ("FL", "FR", "RL", "RR"):
        x, y, z = info["wheels"][k]
        cdo.set_editor_property(f"hub_{k.lower()}", unreal.Vector(x, -y, z))   # FBX import flips Y into Unreal's left-handed space
    cdo.set_editor_property("wheel_radius", info["wheel_diameter_cm"] / 2)
    if "front" in info.get("plates", {}):
        x, y, z = info["plates"]["front"]; cdo.set_editor_property("plate_front_pos", unreal.Vector(x, -y, z))
    if "rear" in info.get("plates", {}):
        x, y, z = info["plates"]["rear"]; cdo.set_editor_property("plate_rear_pos", unreal.Vector(x, -y, z))
    slots = info.get("body_slots", []); paint = info.get("paint_slots", [])
    if paint and paint[0] in slots:
        cdo.set_editor_property("paint_slot", slots.index(paint[0]))
    for k, (x, y, z) in info.get("doors", {}).items():
        fbx = os.path.join(d, f"SM_{car}_Door_{k}.fbx")
        if os.path.isfile(fbx):
            dm = import_mesh(fbx, folder); assign(dm, info.get("materials", {}), folder, os.path.join(d, "textures"))
            cdo.set_editor_property(f"door_mesh_{k.lower()}", dm); cdo.set_editor_property(f"hinge_{k.lower()}", unreal.Vector(x, -y, z))
    cdo.set_editor_property("paint_materials", info.get("paint_materials", []))
    if info.get("two_wheeler"): cdo.set_editor_property("show_plates", False)   # plate finder is for car bumpers
    if car in REAL_LENGTH: cdo.set_editor_property("model_scale", round(REAL_LENGTH[car] / info["size_cm"][0], 3))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    eal.save_asset(bp_path)
    unreal.log_warning(f"[CARIMPORT] {car}: BP {bp_path}, size {info['size_cm']}")
unreal.SystemLibrary.quit_editor()
