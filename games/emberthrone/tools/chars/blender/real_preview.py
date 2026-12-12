# A quick look at a figure's glb outside the game (Cycles on the CPU, off the GPU): full length from the front and
# three quarters, and the face close, with an expression target set (--key name=weight). Writes <out>_<view>.png.
#   blender --background --factory-startup --python real_preview.py -- <figure.glb> <out prefix> [key=weight ...]
import bpy, sys, math
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:]
GLB, OUT = argv[0], argv[1]
KEYS = dict(a.split('=') for a in argv[2:])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=GLB)
sc = bpy.context.scene
for o in sc.objects:
    if o.type == 'MESH' and o.data.shape_keys:
        for k, w in KEYS.items():
            kb = o.data.shape_keys.key_blocks.get(k)
            if kb:
                kb.value = float(w)
zs = [(o.matrix_world @ Vector(c)).z for o in sc.objects if o.type == 'MESH' for c in o.bound_box]
top = max(zs)
heads = [o for o in sc.objects if o.type == 'ARMATURE']
arm = heads[0]
hb = arm.pose.bones.get('Head')
hz = (arm.matrix_world @ hb.head).z if hb else top * 0.88
sc.render.engine = 'CYCLES'
sc.cycles.device = 'CPU'
sc.cycles.samples = 32
sc.render.film_transparent = False
w = bpy.data.worlds.new('w')
sc.world = w
w.use_nodes = True
bg = w.node_tree.nodes['Background']
bg.inputs[0].default_value = (0.42, 0.48, 0.56, 1)
bg.inputs[1].default_value = 0.8
sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN'))
sun.data.energy = 4.0
sun.data.angle = math.radians(4)
sun.rotation_euler = (math.radians(55), 0, math.radians(35))
sc.collection.objects.link(sun)
fill = bpy.data.objects.new('fill', bpy.data.lights.new('fill', 'SUN'))
fill.data.energy = 0.8
fill.rotation_euler = (math.radians(70), 0, math.radians(-140))
sc.collection.objects.link(fill)
ground = bpy.data.meshes.new('g')
ground.from_pydata([(-5, -5, 0), (5, -5, 0), (5, 5, 0), (-5, 5, 0)], [], [(0, 1, 2, 3)])
go = bpy.data.objects.new('ground', ground)
sc.collection.objects.link(go)
gm = bpy.data.materials.new('gm')
gm.diffuse_color = (0.3, 0.28, 0.25, 1)
go.data.materials.append(gm)
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
sc.collection.objects.link(cam)
sc.camera = cam


def shot(name, loc, look, lens, res=(720, 1080)):
    sc.render.resolution_x, sc.render.resolution_y = res
    cam.location = loc
    cam.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = lens
    sc.render.filepath = OUT + '_' + name + '.png'
    bpy.ops.render.render(write_still=True)


# glTF +Z forward is Blender -Y: the figure faces -Y
H = top
shot('front', (0, -H * 2.4, H * 0.55), (0, 0, H * 0.5), 50)
shot('three', (H * 1.5, -H * 1.9, H * 0.6), (0, 0, H * 0.5), 50)
shot('back', (H * 0.6, H * 2.3, H * 0.6), (0, 0, H * 0.5), 50)
shot('face', (0.12 * H / 1.7, -0.62 * H / 1.7, hz + 0.1 * H / 1.7), (0, 0, hz + 0.07 * H / 1.7), 70, (800, 800))
