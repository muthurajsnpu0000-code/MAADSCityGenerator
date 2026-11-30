"""Publisher side, generic: build any MCG pack as a content-only plugin from a Blender export folder.
Env: MCG_PACK_SPEC = path to Config/Packs/<id>.json (needs "mount", "export", "prefix_label", "licence_text")
     MCG_PACK_RANGE = "start:end" piece slice (the driver runs batches so one editor session stays small)
Masters (created once in the MCG plugin if missing): M_MCG_Triplanar, M_MCG_Flat, M_MCG_Glass (existing),
M_MCG_UVTex (UV texture, masked alpha, emissive) and M_MCG_Emissive (lights, LED screens).
"""
import json, os, unreal

spec = json.load(open(os.environ["MCG_PACK_SPEC"], encoding="utf-8-sig"))
SRC, MOUNT = spec["export"], spec["mount"]
TEX = r"D:\Project_S_Main\Blender\MOdular_KIt\Textures_CC0"
MAT_DIR = "/MAADSCityGenerator/Materials"
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

def master(name, build):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    m = tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew()); build(m); mel.recompile_material(m); eal.save_asset(path)
    return m

def build_uvtex(m):
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED); m.set_editor_property("two_sided", True)
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0); t.set_editor_property("parameter_name", "BaseColorTex")
    mel.connect_material_property(t, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(t, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    s = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 300); s.set_editor_property("parameter_name", "EmissiveStrength"); s.set_editor_property("default_value", 0.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 250); mel.connect_material_expressions(t, "RGB", mul, "A"); mel.connect_material_expressions(s, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 450); r.set_editor_property("parameter_name", "Roughness"); r.set_editor_property("default_value", 0.6)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)

def build_emissive(m):
    c = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, 0); c.set_editor_property("parameter_name", "Tint")
    s = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 200); s.set_editor_property("parameter_name", "EmissiveStrength"); s.set_editor_property("default_value", 5.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 100); mel.connect_material_expressions(c, "", mul, "A"); mel.connect_material_expressions(s, "", mul, "B")
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

TRI = eal.load_asset(f"{MAT_DIR}/M_MCG_Triplanar"); FLAT = eal.load_asset(f"{MAT_DIR}/M_MCG_Flat"); GLASSM = eal.load_asset(f"{MAT_DIR}/M_MCG_Glass")
UVT = master("M_MCG_UVTex", build_uvtex); EMI = master("M_MCG_Emissive", build_emissive)

def import_texture(path, folder, srgb=True, normal=False):
    name = "T_" + os.path.splitext(os.path.basename(path))[0]
    p = f"{folder}/{name}"
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", folder), ("destination_name", name), ("automated", True), ("save", True)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); tex = eal.load_asset(p)
    if tex and not srgb:
        tex.set_editor_property("srgb", False)
        if normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        eal.save_asset(p)
    return tex

MATS = json.load(open(os.path.join(SRC, "materials.json"), encoding="utf-8"))
def material(name):
    path = f"{MOUNT}/Materials/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    d = MATS.get(name, {"kind": "flat", "color": [0.7, 0.7, 0.7], "rough": 0.6, "metal": 0.0})
    mi = tools.create_asset(name, f"{MOUNT}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    v = lambda c: unreal.LinearColor(c[0], c[1], c[2], 1)
    if d["kind"] == "tex":
        mel.set_material_instance_parent(mi, TRI)
        folder = f"{MOUNT}/Textures/{d['set']}"; dd = os.path.join(TEX, "ph_" + d["set"])
        for f in os.listdir(dd):
            if "_diffuse" in f: mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", import_texture(os.path.join(dd, f), folder))
            elif "_rough" in f: mel.set_material_instance_texture_parameter_value(mi, "RoughnessTex", import_texture(os.path.join(dd, f), folder, False))
            elif "nor_gl" in f: mel.set_material_instance_texture_parameter_value(mi, "NormalTex", import_texture(os.path.join(dd, f), folder, False, True))
        mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", float(d["size_cm"]))
        mel.set_material_instance_vector_parameter_value(mi, "Tint", v(d["tint"]))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(d.get("metal", 0)))
    elif d["kind"] == "uvtex":
        mel.set_material_instance_parent(mi, UVT)
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", import_texture(os.path.join(SRC, "textures", d["texture"]), f"{MOUNT}/Textures/Images"))
        mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", float(d.get("emit_strength", 0)) * 2.0)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(d.get("rough", 0.6)))
    elif d.get("emit_strength", 0) > 0.5:
        mel.set_material_instance_parent(mi, EMI)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", v(d.get("emit", d["color"])))
        mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", float(d["emit_strength"]))
    elif d.get("glass") or ("Glass" in name and d.get("rough", 1) < 0.1):
        mel.set_material_instance_parent(mi, GLASSM)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", v(d["color"]))
    else:
        mel.set_material_instance_parent(mi, FLAT)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", v(d["color"]))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(d.get("rough", 0.6)))
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(d.get("metal", 0)))
    eal.save_asset(path)
    return mi

def import_mesh(fbx):
    name = os.path.splitext(os.path.basename(fbx))[0]; folder = f"{MOUNT}/Meshes"
    if eal.does_asset_exist(f"{folder}/{name}"):
        eal.delete_asset(f"{folder}/{name}")
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)):
        ui.set_editor_property(k, v)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    smd = ui.static_mesh_import_data
    smd.set_editor_property("combine_meshes", True); smd.set_editor_property("auto_generate_collision", True)
    smd.set_editor_property("build_nanite", True)
    t = unreal.AssetImportTask()
    for k, v in (("filename", fbx), ("destination_path", folder), ("destination_name", name), ("automated", True), ("save", False), ("options", ui)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    return eal.load_asset(f"{folder}/{name}")

pieces = json.load(open(os.path.join(SRC, "pieces.json"), encoding="utf-8"))["pieces"]
a, b = (int(x) for x in os.environ.get("MCG_PACK_RANGE", f"0:{len(pieces)}").split(":"))
def dfac(cls):
    f = unreal.DataAssetFactory(); f.set_editor_property("data_asset_class", cls); return f
root_cat = tools.create_asset("MCGCat_Root", f"{MOUNT}/Definitions/Categories", unreal.MCGAssetCategory, dfac(unreal.MCGAssetCategory)) if not eal.does_asset_exist(f"{MOUNT}/Definitions/Categories/MCGCat_Root") else eal.load_asset(f"{MOUNT}/Definitions/Categories/MCGCat_Root")
root_cat.set_editor_property("category_id", spec["root_category"]); root_cat.set_editor_property("display_name", spec["name"])
cats = {}
def category(cid):
    if cid in cats:
        return cats[cid]
    n = "MCGCat_" + cid.replace("-", "_"); p = f"{MOUNT}/Definitions/Categories/{n}"
    c = eal.load_asset(p) if eal.does_asset_exist(p) else tools.create_asset(n, f"{MOUNT}/Definitions/Categories", unreal.MCGAssetCategory, dfac(unreal.MCGAssetCategory))
    c.set_editor_property("category_id", cid); c.set_editor_property("display_name", cid.split("-", 1)[-1].title()); c.set_editor_property("parent", root_cat)
    cats[cid] = c; return c
done = 0
for p in pieces[a:b]:
    mesh = import_mesh(os.path.join(SRC, p["mesh"] + ".fbx"))
    if not mesh:
        unreal.log_error(f"[MCGPACK] import failed {p['mesh']}"); continue
    slots = mesh.get_editor_property("static_materials")
    for i, sm in enumerate(slots):
        mesh.set_material(i, material(str(sm.get_editor_property("material_slot_name"))))
    eal.save_asset(mesh.get_path_name().split(".")[0])
    dp = f"{MOUNT}/Definitions/MCGDef_{p['name']}"
    d = eal.load_asset(dp) if eal.does_asset_exist(dp) else tools.create_asset("MCGDef_" + p["name"], f"{MOUNT}/Definitions", unreal.MCGAssetDefinition, dfac(unreal.MCGAssetDefinition))
    d.set_editor_property("asset_id", p["id"]); d.set_editor_property("display_name", p["name"].split("_", 1)[-1].replace("_", " "))
    d.set_editor_property("category", category(p["category"]))
    big = max(p["size_cm"]) > 600
    d.set_editor_property("asset_type", unreal.MCGAssetType.COMPLETE_BUILDING if big and p["category"].split("-")[-1] in ("TYPOLOGY", "VARIATION", "STYLE", "RESIDENTIAL", "PRESET", "RETAILSTREET", "FACADE", "SHOP", "MALL", "SHOWROOM", "DARSHINI") else unreal.MCGAssetType.STREET_PROP)
    d.set_editor_property("source_kit", spec["id"]); d.set_editor_property("source_file", f"{p['mesh']}.fbx")
    d.set_editor_property("mesh", mesh)
    s = p["size_cm"]; d.set_editor_property("dimensions_cm", unreal.Vector(max(s[0], 1), max(s[1], 1), max(s[2], 1)))
    d.set_editor_property("collision", unreal.MCGCollision.SIMPLE_AUTO)
    d.set_editor_property("material_slots", [unreal.MCGMaterialSlot(slot_name=m.get_editor_property("material_slot_name")) for m in slots])
    d.set_editor_property("num_lo_ds", 1); d.set_editor_property("quality", unreal.MCGQuality.PRODUCTION)
    d.set_editor_property("compatibility_tags", [spec["id"], p["category"], "Bengaluru", "Board" + str(p.get("board", ""))])
    d.set_editor_property("licence", spec["licence_text"])
    eal.save_asset(dp); done += 1
for c in list(cats.values()) + [root_cat]:
    eal.save_asset(c.get_path_name().split(".")[0])
print(f"[MCGPACK] {spec['id']} {a}:{b} -> {done} built")
unreal.SystemLibrary.quit_editor()
