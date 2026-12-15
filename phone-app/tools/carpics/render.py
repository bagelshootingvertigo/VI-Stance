# Blender (headless): renders every car .glb in a folder from the side, front to the right,
# orthographic, on a transparent background. Writes <name>.png and one line per car to meta.txt:
# name cy cz ppm  (model-space centre of the picture and pixels per metre).
# usage: blender -b --factory-startup --python render.py -- <glb dir> <png dir> [W H]
import bpy, sys, os, math, mathutils
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
W = int(argv[2]) if len(argv) > 2 else 512
H = int(argv[3]) if len(argv) > 3 else 192
os.makedirs(dst, exist_ok=True)
meta_path = os.path.join(dst, "meta.txt")
done = set()
if os.path.exists(meta_path):
    done = {l.split()[0] for l in open(meta_path) if l.strip()}
meta = open(meta_path, "a")

def scene_setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            sc.render.engine = eng; break
        except TypeError:
            pass
    sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w"); sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.55, 0.57, 0.6, 1); bg.inputs[1].default_value = 0.45
    for name, rot, e in (("key", (math.radians(50), 0, math.radians(60)), 2.2),
                         ("fill", (math.radians(70), 0, math.radians(200)), 0.5)):
        l = bpy.data.lights.new(name, "SUN"); l.energy = e
        o = bpy.data.objects.new(name, l); o.rotation_euler = rot
        sc.collection.objects.link(o)
    cam = bpy.data.cameras.new("cam"); cam.type = "ORTHO"
    co = bpy.data.objects.new("cam", cam); sc.collection.objects.link(co); sc.camera = co
    co.rotation_euler = (math.radians(90), 0, math.radians(90))  # looks along -X: +Y (front) to the right
    return sc, co

for f in sorted(os.listdir(src)):
    if not f.endswith(".glb"):
        continue
    name = f[:-4]
    if name in done:
        continue
    sc, co = scene_setup()
    try:
        bpy.ops.import_scene.gltf(filepath=os.path.join(src, f))
    except Exception as e:
        print("FAIL", name, e); continue
    mn = [1e9] * 3; mx = [-1e9] * 3
    for o in sc.objects:
        if o.type == "MESH":
            for c in o.bound_box:
                w = o.matrix_world @ mathutils.Vector(c)
                for i in range(3):
                    mn[i] = min(mn[i], w[i]); mx[i] = max(mx[i], w[i])
    if mn[0] > mx[0]:
        print("FAIL", name, "no mesh"); continue
    L, Hm = mx[1] - mn[1], mx[2] - mn[2]
    cy, cz = (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2
    scale = max(L, Hm * W / H) * 1.03
    co.data.ortho_scale = scale
    co.location = (mx[0] + 20, cy, cz)
    co.data.clip_end = 100
    sc.render.filepath = os.path.join(dst, name + ".png")
    bpy.ops.render.render(write_still=True)
    meta.write("%s %.4f %.4f %.4f\n" % (name, cy, cz, W / scale)); meta.flush()
    print("OK", name)
meta.close()
