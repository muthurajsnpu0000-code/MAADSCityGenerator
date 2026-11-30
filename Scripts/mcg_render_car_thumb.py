"""Catalogue thumbnail for a rigged car: import every FBX of an export folder, frame 3/4 front, render 256 px.
Usage: blender -b --factory-startup --python mcg_render_car_thumb.py -- <ExportDir> <out.png>"""
import bpy, sys, os, glob
from mathutils import Vector

src, out = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
import json
rig = {}
js = glob.glob(os.path.join(src, "*.json"))
if js:
    rig = json.load(open(js[0], encoding="utf-8"))
parts = []
for f in sorted(glob.glob(os.path.join(src, "*.fbx"))):
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.fbx(filepath=f)
    roots = [o for o in bpy.context.scene.objects if o not in before and o.parent is None]
    parts.append((os.path.basename(f), roots))
# Wheels and doors are exported at their own pivot: put them back where the rig puts them (json is in cm).
body = next((r for n, r in parts if "_Body" in n), [])
bpts = [o.matrix_world @ Vector(c) for o in body if o.type == "MESH" for c in o.bound_box]
unit = 0.01 if bpts and (max(p.x for p in bpts) - min(p.x for p in bpts)) < 20 else 1.0
for n, roots in parts:
    for kind, key in (("_Wheel_", "wheels"), ("_Door_", "doors")):
        if kind in n:
            pos = rig.get(key, {}).get(n.split(kind)[1].split(".")[0])
            if pos:
                for o in roots:
                    o.location = Vector(pos) * unit
bpy.context.view_layer.update()
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
mid, size = (lo + hi) / 2, (hi - lo).length
sc = bpy.context.scene
cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.lens = 50
cam.location = mid + Vector((0.75, -0.95, 0.42)) * size * 1.25   # front is +X in the car exports
cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
try:
    sc.render.engine = "BLENDER_WORKBENCH"
except TypeError:
    pass
sc.display.shading.light = "STUDIO"; sc.display.shading.color_type = "MATERIAL"
sc.display.shading.show_shadows = True; sc.display.shading.show_cavity = True
sc.render.resolution_x = sc.render.resolution_y = 256
sc.render.film_transparent = False
sc.world = bpy.data.worlds.new("W"); sc.world.color = (0.18, 0.18, 0.18)
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
print("[CARTHUMB]", out)
