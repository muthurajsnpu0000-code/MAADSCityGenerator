"""Build a High Street content pack (buildings + shared props placed by transform) from an export_hd.py folder.
Env: MCG_HS_SRC export folder, MCG_HS_MOUNT e.g. /MCGPack_BlrHighStreet, MCG_HS_ID id prefix, MCG_HS_LICENCE licence text.
Re-runnable: finished meshes are kept, so an interrupted run continues.
  UnrealEditor-Cmd.exe SAMAYA.uproject -ExecutePythonScript="<this file>" -unattended -nullrhi
"""
import json, os, traceback
import unreal
SRC, MOUNT, ID, LIC = (os.environ[k] for k in ("MCG_HS_SRC", "MCG_HS_MOUNT", "MCG_HS_ID", "MCG_HS_LICENCE"))
PH = r"D:\Project_S_Main\Blender\MOdular_KIt\Textures_CC0"; MAT = "/MAADSCityGenerator/Materials"
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
log = lambda s: unreal.log_warning(f"[HS] {s}")

def task(filename, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in (("filename", filename), ("destination_path", folder), ("destination_name", name), ("replace_existing", True), ("automated", True), ("save", False)): t.set_editor_property(k, v)
    if options: t.set_editor_property("options", options)
    tools.import_asset_tasks([t]); return eal.load_asset(f"{folder}/{name}")

def tex(path, sub, kind="C"):
    name = "T_" + os.path.splitext(os.path.basename(path))[0]; folder = f"{MOUNT}/Textures/{sub}"; p = f"{folder}/{name}"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    t = task(path, folder, name)
    if kind != "C":
        t.set_editor_property("srgb", False); t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "N" else unreal.TextureCompressionSettings.TC_MASKS)
    eal.save_asset(p); return t

def clear_master():
    p = f"{MOUNT}/Materials/M_HS_ClearGlass"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    m = tools.create_asset("M_HS_ClearGlass", f"{MOUNT}/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    c = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0); c.set_editor_property("parameter_name", "Tint"); c.set_editor_property("default_value", unreal.LinearColor(.10, .15, .16, 1)); mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    for n, v, prop, y in (("Opacity", .22, unreal.MaterialProperty.MP_OPACITY, 200), ("Roughness", .04, unreal.MaterialProperty.MP_ROUGHNESS, 320)):
        s = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, y); s.set_editor_property("parameter_name", n); s.set_editor_property("default_value", v); mel.connect_material_property(s, "", prop)
    mel.recompile_material(m); eal.save_asset(p); return m

def material(name, d):
    p = f"{MOUNT}/Materials/{name}"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    mi = tools.create_asset(name, f"{MOUNT}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); k = d["kind"]
    par = lambda m: mel.set_material_instance_parent(mi, eal.load_asset(f"{MAT}/{m}")); num = lambda n, v: mel.set_material_instance_scalar_parameter_value(mi, n, float(v))
    col = lambda n, c: mel.set_material_instance_vector_parameter_value(mi, n, unreal.LinearColor(min(c[0], 1), min(c[1], 1), min(c[2], 1), 1)); T = lambda n, t: mel.set_material_instance_texture_parameter_value(mi, n, t)
    if k == "tex":
        par("M_MCG_Triplanar"); dd = os.path.join(PH, "ph_" + d["set"])
        for f in os.listdir(dd):
            if "_diffuse" in f: T("BaseColorTex", tex(os.path.join(dd, f), d["set"]))
            elif "_rough" in f: T("RoughnessTex", tex(os.path.join(dd, f), d["set"], "R"))
            elif "nor_gl" in f: T("NormalTex", tex(os.path.join(dd, f), d["set"], "N"))
        num("TextureSizeCm", d["size_cm"]); col("Tint", d["tint"]); num("Metallic", d.get("metal", 0))
    elif k == "uvtex": par("M_MCG_UVTex"); T("BaseColorTex", tex(os.path.join(SRC, "textures", d["texture"]), "Images")); num("EmissiveStrength", float(d.get("emit_strength", 0)) * 2); num("Roughness", d.get("rough", .5))
    elif k == "pbr":
        par("M_MCG_BakedPBR"); g = lambda f, kd: tex(os.path.join(SRC, "textures", f), "Props", kd)
        T("BaseColor", g(d["BC"], "C")); T("Normal", g(d["N"] or "const_N.png", "N")); T("Roughness", g(d["R"] or ("const_R3.png" if d["rough"] < .45 else "const_R7.png"), "R")); T("Metallic", g(d["M"] or ("const_W.png" if d["metal"] > .5 else "const_K.png"), "R"))
    elif k == "clear": mel.set_material_instance_parent(mi, clear_master())
    elif d.get("emit_strength", 0) > .5: par("M_MCG_Emissive"); col("Tint", d.get("emit", d["color"])); num("EmissiveStrength", d["emit_strength"])
    elif d.get("glass"): par("M_MCG_Glass"); col("Tint", d["color"])
    else: par("M_MCG_Flat"); col("Tint", d["color"]); num("Roughness", d["rough"]); num("Metallic", d["metal"])
    mel.update_material_instance(mi); eal.save_asset(p); return mi

def mesh(name, height, MI, nanite, collide):
    folder = f"{MOUNT}/Meshes"; p = f"{folder}/{name}"
    if eal.does_asset_exist(p): return eal.load_asset(p)
    scale = 100.0                                                                          # metre FBX; measured and corrected below
    for _ in range(3):
        ui = unreal.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False)): ui.set_editor_property(k, v)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH); sd = ui.static_mesh_import_data
        for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("import_uniform_scale", scale), ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)): sd.set_editor_property(k, v)
        m = task(os.path.join(SRC, name + ".fbx"), folder, name, ui); b = m.get_bounding_box(); got = b.max.z - b.min.z
        if abs(got / (height * 100) - 1) < .03: break
        scale *= height * 100 / got; eal.delete_asset(p)
    else: raise RuntimeError(f"{name}: height {got:.1f} cm, wanted {height * 100:.1f}")
    for i, s in enumerate(m.get_editor_property("static_materials")):
        n = str(s.get_editor_property("material_slot_name"))
        if n in MI: m.set_material(i, MI[n])
        else: log(f"{name}: no material for slot {n}")
    if nanite: ns = m.get_editor_property("nanite_settings"); ns.set_editor_property("enabled", True); m.set_editor_property("nanite_settings", ns)
    if collide: m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    eal.save_asset(p); return m

def definition(name, **kw):
    f = f"{MOUNT}/Definitions"; p = f"{f}/MCGDef_{name}"
    if eal.does_asset_exist(p): a = eal.load_asset(p)
    else: fa = unreal.DataAssetFactory(); fa.set_editor_property("data_asset_class", unreal.MCGAssetDefinition); a = tools.create_asset("MCGDef_" + name, f, unreal.MCGAssetDefinition, fa)
    for k, v in kw.items(): a.set_editor_property(k, v)
    eal.save_asset(p); return a

def main():
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    J = json.load(open(os.path.join(SRC, "highstreet.json"))); MJ = json.load(open(os.path.join(SRC, "materials.json"))); MI = {k: material(k, d) for k, d in MJ.items()}; log(f"{len(MI)} materials")
    cats = {k: eal.load_asset(f"/MAADSCityGenerator/DataAssets/Categories/MCGCat_{k.replace('-', '_')}") for k in ("BLD-COM", "BLD-COM-SHOP", "COMP-SHOP", "STREET")}; assert all(cats.values()), cats
    slots = lambda m: [unreal.MCGMaterialSlot(slot_name=s.get_editor_property("material_slot_name")) for s in m.get_editor_property("static_materials")]
    com = dict(source_kit=ID, num_lo_ds=1, quality=unreal.MCGQuality.DRAFT, licence=LIC, pivot=unreal.MCGPivot.BOTTOM_CENTER); pid = {}
    for i, (k, d) in enumerate(sorted(J["props"].items()), 1):
        m = mesh(d["mesh"], d["size_m"][2], MI, True, False); b = m.get_bounding_box(); pid[k] = f"{ID}-PROP-{i:03d}"
        definition(f"{ID.split('-')[-1]}_{k}", asset_id=pid[k], display_name="Street prop - " + k.replace("_", " "), category=cats["STREET"], asset_type=unreal.MCGAssetType.STREET_PROP, mesh=m, dimensions_cm=b.max - b.min, collision=unreal.MCGCollision.NONE, material_slots=slots(m), compatibility_tags=[ID, "STREET"], **com)
    ok = 0
    for i, d in enumerate(J["buildings"], 1):
        try:
            m = mesh(d["mesh"], d["height_m"], MI, False, True); b = m.get_bounding_box(); sid = d["id"]; base = f"{ID}-BASE-{i:03d}"      # see-through glass: Nanite stays off for the shell
            th = task(os.path.join(SRC, "thumbs", sid + ".png"), f"{MOUNT}/Thumbnails", f"T_{sid}"); eal.save_asset(f"{MOUNT}/Thumbnails/T_{sid}")
            definition(f"{ID.split('-')[-1]}_{sid}_Shell", asset_id=base, display_name=d["title"] + " (building only)", category=cats["COMP-SHOP"], asset_type=unreal.MCGAssetType.KIT_MESH, mesh=m, thumbnail=th, dimensions_cm=b.max - b.min, collision=unreal.MCGCollision.COMPLEX_AS_SIMPLE, material_slots=slots(m), compatibility_tags=[ID, "COMP-SHOP"], **com)
            ps = [unreal.MCGBuildingPiece(piece_asset_id=base, transform=unreal.Transform())]
            for p in d["pieces"]: q = unreal.Quat(*p["quat"]); ps.append(unreal.MCGBuildingPiece(piece_asset_id=pid[p["prop"]], transform=unreal.Transform(unreal.Vector(*p["loc"]), q.rotator(), unreal.Vector(*[p["scale"]] * 3))))
            definition(f"{ID.split('-')[-1]}_{sid}", asset_id=f"{ID}-{i:03d}", display_name=d["title"], category=cats[d["cat"]], asset_type=unreal.MCGAssetType.COMPLETE_BUILDING, pieces=ps, thumbnail=th, dimensions_cm=unreal.Vector(*[x * 100 for x in d["size_m"]]), floors=d["floors"], collision=unreal.MCGCollision.COMPLEX_AS_SIMPLE, compatibility_tags=[ID, d["cat"]], **com)
            ok += 1; log(f"{sid} {b.max.x - b.min.x:.0f} x {b.max.y - b.min.y:.0f} x {b.max.z - b.min.z:.0f} cm, {len(ps)} pieces")
        except Exception: log(f"{d['id']} FAILED {traceback.format_exc()}")
    log(f"DONE {ok}/{len(J['buildings'])} buildings, {len(pid)} props")
try: main()
except Exception: log("CRASH " + traceback.format_exc())
unreal.SystemLibrary.quit_editor()
