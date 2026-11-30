"""Build the Poly Haven material pack (maads.polyhaven) inside Unreal: one material instance per texture set.
Env: MCG_PACK_SPEC (Config/Packs/maads.polyhaven.json), MCG_PACK_RANGE "start:end" over the sorted texture ids.
Per texture: T_<id>_diff / _rough / _nor in <mount>/Textures/<id>, and MI_PH_<id> on M_MCG_Triplanar in
<mount>/Materials/<Category> with TextureSizeCm = Poly Haven's real-world width, Tint white (the Livery page recolours it).
"""
import json, os, unreal

spec = json.load(open(os.environ["MCG_PACK_SPEC"], encoding="utf-8-sig"))
SRC, MOUNT = spec["export"], spec["mount"]
eal = unreal.EditorAssetLibrary; tools = unreal.AssetToolsHelpers.get_asset_tools(); mel = unreal.MaterialEditingLibrary
TRI = eal.load_asset("/MAADSCityGenerator/Materials/M_MCG_Triplanar")

def import_texture(path, folder, srgb=True, normal=False):
    name = "T_" + os.path.splitext(os.path.basename(path))[0]; p = f"{folder}/{name}"
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", folder), ("destination_name", name), ("automated", True), ("save", False)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); tex = eal.load_asset(p)
    if tex:
        if not srgb:
            tex.set_editor_property("srgb", False)
        if normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        eal.save_asset(p)
    return tex

def cat_folder(c):
    return "".join(w.title() for w in c.replace("&", " ").split()) or "Misc"

index = json.load(open(os.path.join(SRC, "index.json"), encoding="utf-8"))
ids = sorted(index)
a, b = (int(x) for x in os.environ.get("MCG_PACK_RANGE", f"0:{len(ids)}").split(":"))
done = 0
for tid in ids[a:b]:
    e = index[tid]; d = os.path.join(SRC, tid); files = e["files"]
    cat = cat_folder(e["categories"][0] if e["categories"] else "misc")
    mp = f"{MOUNT}/Materials/{cat}/MI_PH_{tid}"
    if eal.does_asset_exist(mp):
        continue
    tf = f"{MOUNT}/Textures/{tid}"
    mi = tools.create_asset(f"MI_PH_{tid}", f"{MOUNT}/Materials/{cat}", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, TRI)
    mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", import_texture(os.path.join(d, files["diff"]), tf))
    if "rough" in files:
        mel.set_material_instance_texture_parameter_value(mi, "RoughnessTex", import_texture(os.path.join(d, files["rough"]), tf, False))
    if "nor" in files:
        mel.set_material_instance_texture_parameter_value(mi, "NormalTex", import_texture(os.path.join(d, files["nor"]), tf, False, True))
    mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", float(e.get("size_cm", 200)))
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(1, 1, 1, 1))
    eal.save_asset(mp); done += 1
print(f"[MCGTEX] {a}:{b} -> {done} materials")
unreal.SystemLibrary.quit_editor()
