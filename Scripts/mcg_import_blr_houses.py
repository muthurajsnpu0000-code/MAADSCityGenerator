"""Import the 20 Bengaluru houses (export_houses_ue.py output) as complete buildings of the MCG plugin.
Env: MCG_HOUSES_SRC = export folder (houses.json, materials.json, SM_BLR_House_*.fbx, thumb_*.png)
Creates meshes (Nanite, complex collision), shared material instances, thumbnails and MCGAssetDefinition entries
MCG-BLRH-001..020 in "Residential Buildings". Re-runnable: meshes are replaced, definitions updated, nothing else touched.
Licence: window / grille / pipe / dish parts come from BlenderKit, so these houses are project-only (never publish the pack).

  UnrealEditor-Cmd.exe SAMAYA.uproject -ExecutePythonScript="<this file>" -unattended -nullrhi
"""
import json, os, traceback
import unreal

SRC = os.environ.get("MCG_HOUSES_SRC", os.path.expanduser(r"~\Documents\BlenderAI\blr_independent_house\export_ue"))
ROOT = "/MAADSCityGenerator/Buildings/Residential/BLR_Houses"
DEFS = "/MAADSCityGenerator/DataAssets/Definitions/BLR_Houses"
MAT = "/MAADSCityGenerator/Materials"
LICENCE = "Project only - contains BlenderKit parts, do not redistribute"
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
log = lambda s: unreal.log_warning(f"[HOUSE] {s}")
TEX = {"Plaster": ("white_stucco", 200), "Concrete": ("concrete", 200), "Stone": ("stone_tile_wall", 120), "Wood": ("wood_plank_wall", 120)}


def run_import(filename, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in (("filename", filename), ("destination_path", folder), ("destination_name", name), ("replace_existing", True), ("automated", True), ("save", False)):
        t.set_editor_property(k, v)
    if options: t.set_editor_property("options", options)
    tools.import_asset_tasks([t])
    return eal.load_asset(f"{folder}/{name}")


def make_material(name, d):
    path = f"{ROOT}/Materials/{name}"
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, f"{ROOT}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    c, role = d["color"], d["role"]
    vec = lambda n, k: mel.set_material_instance_vector_parameter_value(mi, n, unreal.LinearColor(*[min(1.0, x * k) for x in c], 1))
    num = lambda n, v: mel.set_material_instance_scalar_parameter_value(mi, n, float(v))
    if role in TEX:
        mel.set_material_instance_parent(mi, eal.load_asset(f"{MAT}/M_MCG_Triplanar"))
        t, cm = TEX[role]
        for p, f in (("BaseColorTex", "Diffuse"), ("NormalTex", "nor_gl"), ("RoughnessTex", "Rough")):
            mel.set_material_instance_texture_parameter_value(mi, p, eal.load_asset(f"{MAT}/Textures/{t}/{t}_{f}_1k"))
        num("TextureSizeCm", cm); vec("Tint", {"Plaster": 1.25, "Concrete": 2.0, "Stone": 2.5, "Wood": 2.5}[role])
    elif role == "Glass":
        mel.set_material_instance_parent(mi, eal.load_asset(f"{MAT}/M_MCG_Glass")); vec("Tint", 1.0)
    else:
        mel.set_material_instance_parent(mi, eal.load_asset(f"{MAT}/M_MCG_Flat")); vec("Tint", 1.0); num("Roughness", d["rough"]); num("Metallic", d["metal"])
    mel.update_material_instance(mi)
    return mi


def import_mesh(h, d):
    name = d["mesh"]; folder = f"{ROOT}/Meshes"; want = d["size_m"][2] * 100; scale = 1.0
    for attempt in range(2):
        if eal.does_asset_exist(f"{folder}/{name}"): eal.delete_asset(f"{folder}/{name}")   # replace-import would keep the old scale
        ui = unreal.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)): ui.set_editor_property(k, v)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        sd = ui.static_mesh_import_data
        for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("import_uniform_scale", scale),
                     ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)): sd.set_editor_property(k, v)
        m = run_import(os.path.join(SRC, name + ".fbx"), folder, name, ui)
        b = m.get_bounding_box(); got = b.max.z - b.min.z
        if abs(got / want - 1) < 0.02: return m, b
        scale *= want / got
    raise RuntimeError(f"{name}: height {got:.1f} cm, expected {want:.1f}")


def main():
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    houses = json.load(open(os.path.join(SRC, "houses.json"))); mats = json.load(open(os.path.join(SRC, "materials.json")))
    MI = {k: make_material(k, d) for k, d in mats.items()}
    cat = eal.load_asset("/MAADSCityGenerator/DataAssets/Categories/MCGCat_BLD_RES"); assert cat, "category BLD-RES missing"
    ok = 0
    for i, (h, d) in enumerate(sorted(houses.items()), 1):
        try:
            m, b = import_mesh(h, d)
            slots = [str(s.get_editor_property("material_slot_name")) for s in m.get_editor_property("static_materials")]
            miss = [s for s in slots if s not in MI]
            for k, s in enumerate(slots):
                if s in MI: m.set_material(k, MI[s])
            ns = m.get_editor_property("nanite_settings"); ns.set_editor_property("enabled", True)
            m.set_editor_property("nanite_settings", ns)
            m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            tex = run_import(os.path.join(SRC, f"thumb_{h}.png"), f"{ROOT}/Thumbnails", f"T_MCG_BLRH_{i:03d}")
            dn = f"MCGDef_BLR_House_{h}"
            if eal.does_asset_exist(f"{DEFS}/{dn}"): a = eal.load_asset(f"{DEFS}/{dn}")
            else:
                f = unreal.DataAssetFactory(); f.set_editor_property("data_asset_class", unreal.MCGAssetDefinition)
                a = tools.create_asset(dn, DEFS, unreal.MCGAssetDefinition, f)
            n = d["storeys"]; size = b.max - b.min
            for k, v in (("asset_id", f"MCG-BLRH-{i:03d}"), ("display_name", f"Bengaluru House {h} - " + (f"G+{n - 1}" if n > 1 else "Ground floor")),
                         ("category", cat), ("asset_type", unreal.MCGAssetType.COMPLETE_BUILDING), ("source_kit", "BLRH"), ("mesh", m), ("thumbnail", tex),
                         ("dimensions_cm", size), ("pivot", unreal.MCGPivot.BOTTOM_CENTER), ("collision", unreal.MCGCollision.COMPLEX_AS_SIMPLE),
                         ("material_slots", [unreal.MCGMaterialSlot(slot_name=s) for s in slots]), ("num_lo_ds", 1), ("quality", unreal.MCGQuality.DRAFT),
                         ("floors", n - 1), ("compatibility_tags", ["BLRH", "BLD-RES"]), ("licence", LICENCE), ("source_file", "BLR_StreetRow_v3.blend")):
                a.set_editor_property(k, v)
            ok += 1
            log(f"{h}: MCG-BLRH-{i:03d} {size.x:.0f} x {size.y:.0f} x {size.z:.0f} cm, {len(slots)} slots, unmatched {miss}")
        except Exception:
            log(f"{h} FAILED {traceback.format_exc()}")
    for p in (ROOT, DEFS): eal.save_directory(p, only_if_is_dirty=False, recursive=True)
    log(f"DONE {ok}/{len(houses)} houses, {len(MI)} materials")


try: main()
except Exception: log("CRASH " + traceback.format_exc())
unreal.SystemLibrary.quit_editor()
