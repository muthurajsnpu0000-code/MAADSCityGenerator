"""MCG materials pipeline (development-time tool).

For every kit in Config/MCGSourceManifest.json:
  * imports the baked PBR textures  T_<KIT>_<Part>[.NNN]_{BC,N,R,M}.png  (skips existing),
  * creates one Material Instance per piece from the shared master M_MCG_BakedPBR,
  * assigns it to every slot of SM_<KIT>_<Part> and records it in the definition's material slots.
Pieces with no baked set get M_MCG_Glass (names containing Glass) or the neutral MI_MCG_Unbaked.
Re-saves every definition so new metadata tags are written.

Headless:  set MCG_SEED_QUIT=1 & UnrealEditor-Cmd.exe SAMAYA.uproject -ExecutePythonScript="<this file>" -nullrhi -unattended
"""
import json
import os
import re
import unreal

PLUGIN_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = json.load(open(os.path.join(PLUGIN_DIR, "Config", "MCGSourceManifest.json"), encoding="utf-8-sig"))
SRC_ROOT = MANIFEST["source_root"]
ROOT = MANIFEST["content_root"]
TEX_DIR = os.path.join(SRC_ROOT, MANIFEST.get("texture_dir", "Models/Textures"))

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MAT_DIR = f"{ROOT}/Materials"
MAPS = {"BC": "BaseColor", "N": "Normal", "R": "Roughness", "M": "Metallic"}
TEX_RE = re.compile(r"^T_([A-Z0-9]+)_(.+?)(?:\.\d+)?_(BC|N|R|M)\.png$", re.I)


def log(msg):
    unreal.log(f"[MCGMAT] {msg}")


def import_texture(path, folder):
    name = os.path.splitext(os.path.basename(path))[0].replace(".", "_")
    dest = f"{folder}/{name}"
    if eal.does_asset_exist(dest):
        return eal.load_asset(dest)
    t = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", folder), ("destination_name", name),
                 ("automated", True), ("save", False), ("replace_existing", True)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    return eal.load_asset(dest)


def setup_texture(tex, kind):
    if kind == "N":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind in ("R", "M"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", True)


def get_or_create_material(name, build):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    m = tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    build(m)
    mel.recompile_material(m)
    return m


def build_pbr(defaults):
    def build(m):
        y = -300
        for key, prop, out, sampler in (
                ("BC", unreal.MaterialProperty.MP_BASE_COLOR, "RGB", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
                ("N", unreal.MaterialProperty.MP_NORMAL, "RGB", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
                ("R", unreal.MaterialProperty.MP_ROUGHNESS, "R", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
                ("M", unreal.MaterialProperty.MP_METALLIC, "R", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)):
            node = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -500, y)
            node.set_editor_property("parameter_name", MAPS[key])
            node.set_editor_property("sampler_type", sampler)
            node.set_editor_property("texture", defaults[key])
            mel.connect_material_property(node, out, prop)
            y += 260
    return build


def build_glass(m):
    """Tinted reflective glass, opaque: buildings have no interiors, so nothing behind the glass shows.
    Also cheaper than translucency. Tint per building type (blue-green offices, grey-blue homes)."""
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, -200)
    col.set_editor_property("parameter_name", "Tint")
    col.set_editor_property("default_value", unreal.LinearColor(0.04, 0.07, 0.09, 1))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    met = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 0)
    met.set_editor_property("parameter_name", "Metallic")
    met.set_editor_property("default_value", 0.85)
    mel.connect_material_property(met, "", unreal.MaterialProperty.MP_METALLIC)
    r = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 150)
    r.set_editor_property("parameter_name", "Roughness")
    r.set_editor_property("default_value", 0.04)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    sp = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300)
    sp.set_editor_property("r", 1.0)
    mel.connect_material_property(sp, "", unreal.MaterialProperty.MP_SPECULAR)


GLASS_TINT = {  # building category -> glass colour
    "BLD-CORP": (0.03, 0.09, 0.10), "BLD-COM": (0.04, 0.08, 0.09), "BLD-PUB": (0.04, 0.08, 0.09),
    "BLD-IND": (0.05, 0.06, 0.07), "BLD-RES": (0.03, 0.045, 0.06),
}
# Bengaluru wall paint palette (linear colour); variant P1..P7 of every paint material.
PALETTE = [(0.80, 0.75, 0.64), (0.74, 0.68, 0.57), (0.82, 0.76, 0.55), (0.58, 0.66, 0.74),
           (0.82, 0.71, 0.63), (0.64, 0.72, 0.60), (0.85, 0.84, 0.81)]  # softened: no orange cast in sun


def build_unbaked(m):
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, -100)
    col.set_editor_property("parameter_name", "Tint")
    col.set_editor_property("default_value", unreal.LinearColor(0.45, 0.45, 0.43, 1))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 100)
    r.set_editor_property("r", 0.7)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)


def build_flat(m):
    """Colour/roughness/metallic parameters: for kits whose Blender materials are plain colours."""
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, -200)
    col.set_editor_property("parameter_name", "Tint")
    col.set_editor_property("default_value", unreal.LinearColor(0.6, 0.6, 0.6, 1))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 0)
    r.set_editor_property("parameter_name", "Roughness")
    r.set_editor_property("default_value", 0.7)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mt = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 150)
    mt.set_editor_property("parameter_name", "Metallic")
    mt.set_editor_property("default_value", 0.0)
    mel.connect_material_property(mt, "", unreal.MaterialProperty.MP_METALLIC)


def build_procedural(m):
    """World-space procedural surface (no UVs, seamless): colour variation, grain and roughness noise,
    recreating the BCB kits' Blender procedural materials."""
    def expr(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    def scalar(name, val, x, y):
        s = expr(unreal.MaterialExpressionScalarParameter, x, y)
        s.set_editor_property("parameter_name", name)
        s.set_editor_property("default_value", val)
        return s

    tint = expr(unreal.MaterialExpressionVectorParameter, -900, -300)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.6, 0.6, 0.6, 1))
    wp = expr(unreal.MaterialExpressionWorldPosition, -1300, 0)
    scale = scalar("GrainScale", 0.02, -1300, 150)
    pos = expr(unreal.MaterialExpressionMultiply, -1100, 50)
    mel.connect_material_expressions(wp, "", pos, "A")
    mel.connect_material_expressions(scale, "", pos, "B")
    noise = expr(unreal.MaterialExpressionNoise, -900, 50)
    noise.set_editor_property("output_min", 0.0)
    noise.set_editor_property("output_max", 1.0)
    noise.set_editor_property("levels", 4)
    mel.connect_material_expressions(pos, "", noise, "Position")
    fine_scale = scalar("FineScale", 0.25, -1300, 300)
    pos2 = expr(unreal.MaterialExpressionMultiply, -1100, 250)
    mel.connect_material_expressions(wp, "", pos2, "A")
    mel.connect_material_expressions(fine_scale, "", pos2, "B")
    fine = expr(unreal.MaterialExpressionNoise, -900, 250)
    fine.set_editor_property("output_min", 0.0)
    fine.set_editor_property("output_max", 1.0)
    mel.connect_material_expressions(pos2, "", fine, "Position")
    # Base colour = Tint darkened by large blotches and fine grain.
    var = scalar("Variation", 0.25, -900, -150)
    one = expr(unreal.MaterialExpressionConstant, -700, -200)
    one.set_editor_property("r", 1.0)
    amt = expr(unreal.MaterialExpressionMultiply, -700, -100)
    mel.connect_material_expressions(noise, "", amt, "A")
    mel.connect_material_expressions(var, "", amt, "B")
    shade = expr(unreal.MaterialExpressionSubtract, -550, -150)
    mel.connect_material_expressions(one, "", shade, "A")
    mel.connect_material_expressions(amt, "", shade, "B")
    grain = expr(unreal.MaterialExpressionLinearInterpolate, -550, 100)
    g_lo = expr(unreal.MaterialExpressionConstant, -700, 50)
    g_lo.set_editor_property("r", 0.9)
    mel.connect_material_expressions(g_lo, "", grain, "A")
    mel.connect_material_expressions(one, "", grain, "B")
    mel.connect_material_expressions(fine, "", grain, "Alpha")
    col1 = expr(unreal.MaterialExpressionMultiply, -400, -250)
    mel.connect_material_expressions(tint, "", col1, "A")
    mel.connect_material_expressions(shade, "", col1, "B")
    col = expr(unreal.MaterialExpressionMultiply, -250, -200)
    mel.connect_material_expressions(col1, "", col, "A")
    mel.connect_material_expressions(grain, "", col, "B")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # Roughness = base + fine noise variation.
    rough = scalar("Roughness", 0.7, -700, 400)
    rvar = expr(unreal.MaterialExpressionMultiply, -550, 450)
    mel.connect_material_expressions(fine, "", rvar, "A")
    k = expr(unreal.MaterialExpressionConstant, -700, 500)
    k.set_editor_property("r", 0.15)
    mel.connect_material_expressions(k, "", rvar, "B")
    radd = expr(unreal.MaterialExpressionAdd, -400, 400)
    mel.connect_material_expressions(rough, "", radd, "A")
    mel.connect_material_expressions(rvar, "", radd, "B")
    mel.connect_material_property(radd, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = scalar("Metallic", 0.0, -400, 600)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)


CC0_DIR = os.path.join(SRC_ROOT, "Textures_CC0")
# Blender material keyword -> (Poly Haven CC0 set, keep Blender colour as tint?, texture size in cm)
SURFACES = (
    (("corrugated", "metalwall", "sheet"), "corrugated_iron", False, 200),
    (("brick",), "brick_4", False, 150),
    (("stone", "clad", "granite"), None, False, 0),  # smooth granite (tile texture read as orange pattern)
    (("wood", "hpl", "timber", "teak"), None, False, 0),  # smooth laminate (textures read as shingles)
    (("tile", "floor"), None, False, 0),  # plain stone-beige (tile texture read as noise)
    (("metal", "steel", "iron", "alum", "rail", "grill", "frame", "mullion"), None, False, 0),  # smooth anodised, no pattern
    (("concrete", "rcc", "cement"), None, False, 0),  # plain grey (board marks read as planks)
    (("paint", "plaster", "stucco", "wall", "white", "beige", "grey", "yellow", "plastic", "tank"), "white_stucco", True, 250),
)
WAF = "/Engine/Functions/Engine_MaterialFunctions01/Texturing/WorldAlignedTexture.WorldAlignedTexture"
WAN = "/Engine/Functions/Engine_MaterialFunctions01/Texturing/WorldAlignedNormal.WorldAlignedNormal"


def build_triplanar(m):
    """World-aligned (triplanar) PBR: textures projected from world space, so UV-less kit pieces get
    seamless real surfaces. BaseColor = texture x Tint; Normal; Roughness = texture x RoughnessScale."""
    def expr(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    defaults = cc0_textures("concrete")  # each slot needs a default texture of the matching type

    def tex_param(name, x, y, sampler):
        t = expr(unreal.MaterialExpressionTextureObjectParameter, x, y)
        t.set_editor_property("parameter_name", name)
        if name in defaults:
            t.set_editor_property("texture", defaults[name])
        t.set_editor_property("sampler_type", sampler)
        return t

    size = expr(unreal.MaterialExpressionScalarParameter, -1200, 500)
    size.set_editor_property("parameter_name", "TextureSizeCm")
    size.set_editor_property("default_value", 250.0)
    size3 = expr(unreal.MaterialExpressionAppendVector, -1000, 500)
    s2 = expr(unreal.MaterialExpressionAppendVector, -1100, 550)
    mel.connect_material_expressions(size, "", s2, "A")
    mel.connect_material_expressions(size, "", s2, "B")
    mel.connect_material_expressions(s2, "", size3, "A")
    mel.connect_material_expressions(size, "", size3, "B")

    def waf(tex, fn, x, y):
        f = expr(unreal.MaterialExpressionMaterialFunctionCall, x, y)
        f.set_editor_property("material_function", unreal.load_asset(fn))
        mel.connect_material_expressions(tex, "", f, "TextureObject")
        mel.connect_material_expressions(size3, "", f, "TextureSize")
        return f

    col_t = tex_param("BaseColorTex", -1200, -300, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nrm_t = tex_param("NormalTex", -1200, 0, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rgh_t = tex_param("RoughnessTex", -1200, 250, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    col = waf(col_t, WAF, -800, -300)
    nrm = waf(nrm_t, WAN, -800, 0)
    rgh = waf(rgh_t, WAF, -800, 250)
    tint = expr(unreal.MaterialExpressionVectorParameter, -800, -500)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = expr(unreal.MaterialExpressionMultiply, -500, -350)
    mel.connect_material_expressions(col, "XYZ Texture", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nrm, "XYZ Texture", unreal.MaterialProperty.MP_NORMAL)
    rs = expr(unreal.MaterialExpressionScalarParameter, -800, 450)
    rs.set_editor_property("parameter_name", "RoughnessScale")
    rs.set_editor_property("default_value", 1.0)
    rmul = expr(unreal.MaterialExpressionMultiply, -500, 300)
    mel.connect_material_expressions(rgh, "XYZ Texture", rmul, "A")
    mel.connect_material_expressions(rs, "", rmul, "B")
    mask = expr(unreal.MaterialExpressionComponentMask, -350, 300)
    mask.set_editor_property("r", True)
    mel.connect_material_expressions(rmul, "", mask, "")
    mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_ROUGHNESS)
    met = expr(unreal.MaterialExpressionScalarParameter, -500, 550)
    met.set_editor_property("parameter_name", "Metallic")
    met.set_editor_property("default_value", 0.0)
    mel.connect_material_property(met, "", unreal.MaterialProperty.MP_METALLIC)


_cc0_cache = {}


def cc0_textures(set_name):
    """Import one CC0 set (Diffuse/nor_gl/Rough) into the plugin once; returns {BaseColorTex, NormalTex, RoughnessTex}."""
    if set_name in _cc0_cache:
        return _cc0_cache[set_name]
    folder = f"{ROOT}/Materials/Textures/{set_name}"
    out = {}
    for key, suffix, kind in (("BaseColorTex", "Diffuse", "BC"), ("NormalTex", "nor_gl", "N"), ("RoughnessTex", "Rough", "R")):
        path = os.path.join(CC0_DIR, set_name, f"{set_name}_{suffix}_1k.jpg")
        if not os.path.isfile(path):
            continue
        t = import_texture(path, folder)
        if t:
            setup_texture(t, kind)
            if kind == "R":  # sampled as linear colour in the triplanar function
                t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
                t.set_editor_property("srgb", False)
            out[key] = t
    _cc0_cache[set_name] = out
    return out


def surface_for(name):
    low = name.lower()
    for words, set_name, tint, size in SURFACES:
        if any(w in low for w in words):
            return set_name, tint, size
    return "white_stucco", True, 250


GRAIN = {  # per surface type: (large blotch scale, variation strength)
    "concrete": (0.02, 0.3), "plaster": (0.015, 0.2), "paint": (0.015, 0.18), "stone": (0.05, 0.45),
    "brick": (0.06, 0.4), "wood": (0.08, 0.35), "tile": (0.04, 0.15), "metal": (0.01, 0.12),
}


def build_modular_kit(k, mat_folder, def_folder, flat, glass, smooth=None):
    """One MI per Blender material of the kit (from kit.json), assigned by slot name."""
    info_path = os.path.join(SRC_ROOT, MANIFEST["export_dir"], k["kit"], "kit.json")
    if not os.path.isfile(info_path):
        unreal.log_warning(f"[MCGMAT] {k['kit']}: no kit.json")
        return
    info = json.load(open(info_path, encoding="utf-8"))
    mis = {}
    for name, m in info.get("materials", {}).items():
        short = re.sub(r"^M_BCB\d*_", "", name).replace("M_", "")
        is_glass = "glass" in name.lower() or m.get("opacity", 1.0) < 0.9
        c = m["base_color"]
        if is_glass:
            mi = make_mi(f"MI_{k['kit']}_{short}", mat_folder, glass)
            g = GLASS_TINT.get(k.get("building_category", "BLD-RES"), GLASS_TINT["BLD-RES"])
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(g[0], g[1], g[2], 1))
        elif surface_for(short)[0] is None:
            # Window frames, mullions, railings: smooth anodised aluminium (dark bronze on offices).
            mi = make_mi(f"MI_{k['kit']}_{short}", mat_folder, smooth)
            low = short.lower()
            office = k.get("building_category") in ("BLD-CORP", "BLD-COM", "BLD-PUB")
            if any(w in low for w in ("wood", "hpl", "timber", "teak")):
                col, rough, metal = (0.26, 0.13, 0.06), 0.45, 0.0  # satin teak-brown laminate
            elif any(w in low for w in ("tile", "floor")):
                col, rough, metal = (0.55, 0.52, 0.47), 0.4, 0.0  # plain stone-beige
            elif any(w in low for w in ("stone", "clad", "granite")):
                col, rough, metal = (0.30, 0.29, 0.27), 0.45, 0.0  # smooth grey granite
            elif any(w in low for w in ("concrete", "rcc", "cement")):
                col, rough, metal = (0.42, 0.41, 0.39), 0.85, 0.0  # plain concrete
            else:  # metals: anodised aluminium
                col = (0.035, 0.032, 0.03) if office else (max(0.04, c[0] * 0.6), max(0.04, c[1] * 0.6), max(0.04, c[2] * 0.6))
                rough, metal = 0.35, 0.9
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(col[0], col[1], col[2], 1))
            mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
            mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
        else:
            set_name, use_tint, size = surface_for(short)
            mi = make_mi(f"MI_{k['kit']}_{short}", mat_folder, flat, cc0_textures(set_name))
            # Paints keep the kit's Blender colour; textured surfaces keep their photo colour (slight warm bias).
            t = unreal.LinearColor(c[0], c[1], c[2], 1) if use_tint else unreal.LinearColor(1.0, 0.97, 0.94, 1)
            mel.set_material_instance_vector_parameter_value(mi, "Tint", t)
            mel.set_material_instance_scalar_parameter_value(mi, "TextureSizeCm", float(size))
            mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(m.get("metallic", 0.0)))
            if use_tint:  # paints: colour variants the generator picks per building
                for pi, pc in enumerate(PALETTE, start=1):
                    v = make_mi(f"MI_{k['kit']}_{short}_P{pi}", mat_folder, flat, cc0_textures(set_name))
                    mel.set_material_instance_vector_parameter_value(v, "Tint", unreal.LinearColor(pc[0], pc[1], pc[2], 1))
                    mel.set_material_instance_scalar_parameter_value(v, "TextureSizeCm", float(size))
                    mel.update_material_instance(v)
        mel.update_material_instance(mi)
        mis[name] = mi
    n = 0
    for asset in eal.list_assets(def_folder, recursive=False):
        d = eal.load_asset(asset)
        if not isinstance(d, unreal.MCGAssetDefinition):
            continue
        mesh = d.get_editor_property("mesh")
        if mesh:
            slots = []
            for i, sm in enumerate(mesh.get_editor_property("static_materials")):
                slot = str(sm.get_editor_property("material_slot_name"))
                mi = mis.get(slot) or next((v for kk, v in mis.items() if slot.startswith(kk)), None)
                if mi:
                    mesh.set_material(i, mi)
                slots.append(unreal.MCGMaterialSlot(slot_name=sm.get_editor_property("material_slot_name"), default_material=mi))
            d.set_editor_property("material_slots", slots)
            eal.save_loaded_asset(mesh, only_if_is_dirty=False)
            n += 1
        d.modify()
        eal.save_loaded_asset(d, only_if_is_dirty=False)
    log(f"{k['kit']}: {len(mis)} material instances, {n} meshes")


def make_mi(name, folder, parent, textures=None):
    path = f"{folder}/{name}"
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for key, tex in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, MAPS.get(key, key), tex)
    mel.update_material_instance(mi)
    return mi


def main():
    # 1. Import all texture sets, kit by kit.
    sets = {}  # (kit, part) -> {BC: tex, ...}
    for k in MANIFEST["kits"]:
        kit = k["kit"]
        src = os.path.join(TEX_DIR, kit)
        if not os.path.isdir(src):
            continue
        folder = f"{ROOT}/{k['folder']}/Textures"
        for f in sorted(os.listdir(src)):
            m = TEX_RE.match(f)
            if not m or m.group(1).upper() != kit:
                continue  # signage decals etc. are handled later
            tex = import_texture(os.path.join(src, f), folder)
            if tex:
                setup_texture(tex, m.group(3).upper())
                sets.setdefault((kit, m.group(2)), {})[m.group(3).upper()] = tex
    complete = {key: v for key, v in sets.items() if all(x in v for x in MAPS)}
    log(f"texture sets: {len(complete)} complete of {len(sets)}")
    if not complete:
        unreal.log_error("[MCGMAT] no complete texture set found")
        return

    any_set = next(iter(complete.values()))
    pbr = get_or_create_material("M_MCG_BakedPBR", build_pbr(any_set))
    glass = get_or_create_material("M_MCG_Glass", build_glass)
    unbaked = get_or_create_material("M_MCG_Unbaked", build_unbaked)

    # 2. One MI per piece, assigned to every slot, recorded on the definition.
    reg = unreal.get_engine_subsystem(unreal.MCGAssetRegistrySubsystem)
    reg.refresh()
    stats = {"baked": 0, "glass": 0, "unbaked": []}
    flat = get_or_create_material("M_MCG_Triplanar", build_triplanar)
    smooth = get_or_create_material("M_MCG_Flat", build_flat)  # Tint / Roughness / Metallic, no texture
    for k in MANIFEST["kits"]:
        kit = k["kit"]
        mat_folder = f"{ROOT}/{k['folder']}/Materials"
        def_folder = f"{ROOT}/DataAssets/Definitions/{kit}"
        if k.get("modular"):
            build_modular_kit(k, mat_folder, def_folder, flat, glass, smooth)
            continue
        for asset in eal.list_assets(def_folder, recursive=False):
            d = eal.load_asset(asset)
            if not isinstance(d, unreal.MCGAssetDefinition):
                continue
            mesh = d.get_editor_property("mesh")
            if mesh:
                part = mesh.get_name().split("_", 2)[2] if mesh.get_name().count("_") >= 2 else mesh.get_name()
                tex = complete.get((kit, part))
                if tex:
                    mi = make_mi(f"MI_{kit}_{part}", mat_folder, pbr, tex)
                    stats["baked"] += 1
                elif "glass" in part.lower():
                    mi = make_mi(f"MI_{kit}_{part}", mat_folder, glass)
                    stats["glass"] += 1
                else:
                    mi = make_mi(f"MI_{kit}_{part}", mat_folder, unbaked)
                    stats["unbaked"].append(f"{kit}/{part}")
                slots = []
                for i, sm in enumerate(mesh.get_editor_property("static_materials")):
                    mesh.set_material(i, mi)
                    slots.append(unreal.MCGMaterialSlot(slot_name=sm.get_editor_property("material_slot_name"), default_material=mi))
                d.set_editor_property("material_slots", slots)
                eal.save_loaded_asset(mesh, only_if_is_dirty=False)
            # Re-save every definition so the latest metadata tags are written.
            d.modify()
            eal.save_loaded_asset(d, only_if_is_dirty=False)

    eal.save_directory(ROOT, only_if_is_dirty=True, recursive=True)
    log(f"baked {stats['baked']}, glass {stats['glass']}, unbaked {len(stats['unbaked'])}: {', '.join(stats['unbaked'])}")
    log("materials complete")


main()
if os.environ.get("MCG_SEED_QUIT") == "1":
    unreal.SystemLibrary.quit_editor()
