"""Publisher side: build the downloadable pack `maads.blr.street` as the content plugin MCGPack_BlrStreet.
Input: Blender export D:/Project_S_Main/Blender/MOdular_KIt/Export/BlrStreet (single-mesh FBX in cm + pieces.json).
Output: <Project>/Plugins/MCGPack_BlrStreet/Content/{Meshes,Materials,Textures,Definitions}, ready for mcg_publish_pack.py.
The pack only references the MCG plugin's master materials (M_MCG_Triplanar, M_MCG_Flat); it never contains code.
Run headless after the .uplugin exists: UnrealEditor-Cmd SAMAYA.uproject -ExecutePythonScript=<this file>
"""
import json, os, unreal

SRC = r"D:\Project_S_Main\Blender\MOdular_KIt\Export\BlrStreet"
TEX = r"D:\Project_S_Main\Blender\MOdular_KIt\Textures_CC0"
MOUNT = "/MCGPack_BlrStreet"
LICENCE = "MAADS original models; textures Poly Haven CC0"
TRIPLANAR = "/MAADSCityGenerator/Materials/M_MCG_Triplanar"
FLAT = "/MAADSCityGenerator/Materials/M_MCG_Flat"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

# Blender material -> (kind, Poly Haven set or colour, texture size cm, tint, roughness/metallic)
MATS = {
    "MI_BLR_ConcreteRoad":    ("tex", "gravel_embedded_concrete", 90, (0.78, 0.78, 0.77)),
    "MI_BLR_CrackedConcrete": ("tex", "cracked_concrete", 200, (0.9, 0.9, 0.88)),
    "MI_BLR_KerbConcrete":    ("tex", "concrete_wall_008", 150, (0.85, 0.84, 0.8)),
    "MI_BLR_KerbYellow":      ("tex", "concrete_wall_008", 150, (1.6, 1.15, 0.1)),   # paint tint over concrete
    "MI_BLR_KerbBlack":       ("tex", "concrete_wall_008", 150, (0.09, 0.09, 0.1)),
    "MI_BLR_PaverBlock":      ("tex", "brushed_concrete_2", 100, (0.82, 0.82, 0.8)),
    "MI_BLR_PaverGreyDark":   ("tex", "brushed_concrete_2", 100, (0.7, 0.7, 0.69)),
    "MI_BLR_PaverGreyLight":  ("tex", "brushed_concrete_2", 100, (0.95, 0.95, 0.93)),
    "MI_BLR_JointGrit":       ("tex", "gravel_embedded_concrete", 60, (0.45, 0.42, 0.38)),
    "MI_BLR_Crack":           ("flat", (0.09, 0.085, 0.08), 0.9, 0.0),
    "MI_BLR_JointSealant":    ("flat", (0.03, 0.03, 0.03), 0.8, 0.0),
    "MI_BLR_Soil":            ("flat", (0.17, 0.12, 0.08), 0.95, 0.0),
    "MI_BLR_RailPaint":       ("flat", (0.16, 0.12, 0.14), 0.5, 0.5),
    "MI_BLR_Rust":            ("flat", (0.32, 0.14, 0.05), 0.9, 0.2),
}
CATS = {"ROAD-MODULE": ("STREET-ROAD", "Roads"), "ROAD-MEDIAN": ("STREET-MEDIAN", "Medians & Dividers"),
        "ROAD-FOOTPATH": ("STREET-FOOTPATH", "Footpaths & Kerbs")}

def get_or_create(name, folder, cls, factory):
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    return tools.create_asset(name, folder, cls, factory)

def import_texture(path, folder, srgb):
    name = "T_" + os.path.splitext(os.path.basename(path))[0]
    if eal.does_asset_exist(f"{folder}/{name}"):
        return eal.load_asset(f"{folder}/{name}")
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path); t.set_editor_property("destination_path", folder)
    t.set_editor_property("destination_name", name); t.set_editor_property("automated", True); t.set_editor_property("save", False)
    tools.import_asset_tasks([t])
    tex = eal.load_asset(f"{folder}/{name}")
    if tex and not srgb:
        tex.set_editor_property("srgb", False)
        if "nor_gl" in name:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    return tex

def tex_set(pid):
    d = os.path.join(TEX, "ph_" + pid); folder = f"{MOUNT}/Textures/{pid}"; out = {}
    for f in os.listdir(d):
        if "_diffuse" in f: out["BaseColorTex"] = import_texture(os.path.join(d, f), folder, True)
        elif "_rough" in f: out["RoughnessTex"] = import_texture(os.path.join(d, f), folder, False)
        elif "nor_gl" in f: out["NormalTex"] = import_texture(os.path.join(d, f), folder, False)
    return out

def material(name):
    spec = MATS.get(name)
    folder = f"{MOUNT}/Materials"
    parent = eal.load_asset(TRIPLANAR if spec and spec[0] == "tex" else FLAT)
    mi = get_or_create(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    if not spec:
        return mi
    if spec[0] == "tex":
        for p, t in tex_set(spec[1]).items():
            mel.set_material_instance_texture_parameter_value(mi, p, t)
        mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", float(spec[2]))
        c = spec[3]; mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(c[0], c[1], c[2], 1))
    else:
        c = spec[1]; mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(c[0], c[1], c[2], 1))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", spec[2])
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", spec[3])
    return mi

def import_mesh(fbx):
    name = os.path.splitext(os.path.basename(fbx))[0]; folder = f"{MOUNT}/Meshes"
    if eal.does_asset_exist(f"{folder}/{name}"):
        eal.delete_asset(f"{folder}/{name}")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True); ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False); ui.set_editor_property("import_textures", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    smd = ui.static_mesh_import_data
    smd.set_editor_property("combine_meshes", True); smd.set_editor_property("auto_generate_collision", True)
    smd.set_editor_property("import_uniform_scale", 1.0)
    smd.set_editor_property("build_nanite", True)  # set at import: changing Nanite on a built mesh rebuilt it mid-script and crashed
    t = unreal.AssetImportTask()
    for k, v in (("filename", fbx), ("destination_path", folder), ("destination_name", name), ("automated", True), ("save", False), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    return eal.load_asset(f"{folder}/{name}")

pieces = json.load(open(os.path.join(SRC, "pieces.json"), encoding="utf-8"))["pieces"]
street = get_or_create("MCGCat_STREET", f"{MOUNT}/Definitions/Categories", unreal.MCGAssetCategory, unreal.DataAssetFactory())
street.set_editor_property("category_id", "STREET"); street.set_editor_property("display_name", "Street")
cats = {}
for key, (cid, label) in CATS.items():
    f = unreal.DataAssetFactory(); f.set_editor_property("data_asset_class", unreal.MCGAssetCategory)
    c = get_or_create("MCGCat_" + cid.replace("-", "_"), f"{MOUNT}/Definitions/Categories", unreal.MCGAssetCategory, f)
    c.set_editor_property("category_id", cid); c.set_editor_property("display_name", label); c.set_editor_property("parent", street)
    cats[key] = c

done = 0
only = os.environ.get("MCG_PACK_PIECE")  # one piece per editor run keeps memory low on a 4 GB GPU / 16 GB PC
for p in pieces:
    if only and p["id"] != only:
        continue
    mesh = import_mesh(os.path.join(SRC, p["mesh"] + ".fbx"))
    if not mesh:
        unreal.log_error(f"[MCGPACK] import failed {p['mesh']}"); continue
    # Dense road/footpath surfaces: Nanite keeps the depth without the polygon cost.
    slots = mesh.get_editor_property("static_materials")
    for i, sm in enumerate(slots):
        mesh.set_material(i, material(str(sm.get_editor_property("material_slot_name"))))
    f = unreal.DataAssetFactory(); f.set_editor_property("data_asset_class", unreal.MCGAssetDefinition)
    d = get_or_create("MCGDef_" + p["name"], f"{MOUNT}/Definitions", unreal.MCGAssetDefinition, f)
    d.set_editor_property("asset_id", p["id"])
    d.set_editor_property("display_name", p["name"].replace("BLR_", "").replace("_", " "))
    d.set_editor_property("category", cats.get(p["category"], street))
    d.set_editor_property("asset_type", unreal.MCGAssetType.STREET_PROP)
    d.set_editor_property("source_kit", "BLR-STREET")
    d.set_editor_property("source_file", f"Export/BlrStreet/{p['mesh']}.fbx")
    d.set_editor_property("mesh", mesh)
    s = p["size_cm"]; d.set_editor_property("dimensions_cm", unreal.Vector(max(s[0], 1), max(s[1], 1), max(s[2], 1)))
    d.set_editor_property("collision", unreal.MCGCollision.SIMPLE_AUTO)
    d.set_editor_property("material_slots", [unreal.MCGMaterialSlot(slot_name=m.get_editor_property("material_slot_name")) for m in slots])
    d.set_editor_property("num_lo_ds", 1)
    d.set_editor_property("quality", unreal.MCGQuality.PRODUCTION)
    d.set_editor_property("compatibility_tags", ["BLR-STREET", p["category"], "Bengaluru"])
    d.set_editor_property("licence", LICENCE)
    done += 1

eal.save_directory(MOUNT, only_if_is_dirty=True, recursive=True)
print(f"[MCGPACK] maads.blr.street: {done} of {len(pieces)} pieces built into {MOUNT}")
unreal.SystemLibrary.quit_editor()
