# Blender (headless): renders every rim .glb face-on (looking along its axle), square, orthographic,
# on a transparent background. meta.txt: name radius_m  (half its height: the rim's outer radius).
# usage: blender -b --factory-startup --python render_rims.py -- <glb dir> <png dir> [size] [side]
#   side: +x (default) looks from +X, -x from -X
import bpy, sys, os, math, mathutils
argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
N = int(argv[2]) if len(argv) > 2 else 192
SIDE = argv[3] if len(argv) > 3 else "+x"
os.makedirs(dst, exist_ok=True)
meta_path = os.path.join(dst, "meta.txt")
done = set()
if os.path.exists(meta_path):
    done = {l.split()[0] for l in open(meta_path) if l.strip()}
meta = open(meta_path, "a")
for f in sorted(os.listdir(src)):
    if not f.endswith(".glb") or f[:-4] in done:
        continue
    name = f[:-4]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            sc.render.engine = eng; break
        except TypeError:
            pass
    sc.render.resolution_x = sc.render.resolution_y = N
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w"); sc.world = world; world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.55, 0.57, 0.6, 1); bg.inputs[1].default_value = 0.45
    sgn = 1 if SIDE == "+x" else -1
    l = bpy.data.lights.new("key", "SUN"); l.energy = 2.2
    lo = bpy.data.objects.new("key", l); sc.collection.objects.link(lo)
    lo.rotation_euler = (math.radians(50), 0, math.radians(90 * sgn - 30))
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
    cy, cz = (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2
    radius = max(mx[1] - mn[1], mx[2] - mn[2]) / 2
    cam = bpy.data.cameras.new("cam"); cam.type = "ORTHO"; cam.ortho_scale = radius * 2.04; cam.clip_end = 100
    co = bpy.data.objects.new("cam", cam); sc.collection.objects.link(co); sc.camera = co
    co.rotation_euler = (math.radians(90), 0, math.radians(90 * sgn))
    co.location = ((mx[0] + 10) if sgn > 0 else (mn[0] - 10), cy, cz)
    sc.render.filepath = os.path.join(dst, name + ".png")
    bpy.ops.render.render(write_still=True)
    meta.write("%s %.4f\n" % (name, radius)); meta.flush()
    print("OK", name)
meta.close()
