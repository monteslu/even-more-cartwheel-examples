# Ember Throne's rock from CC0 Poly Haven photo scans (tools/make-scans.sh fetches them; see CREDITS). Each output glb
# is one or more parts; each part is a scan joined into one mesh, decimated to its triangle budget, turned, sized,
# centred with its lowest point on y = 0, its colour and normal maps resized, its roughness one matte value (a scan's
# roughness map reads wet in the engine's sun). Blender is a tool here, run headless:
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python <abs>/tools/real/convert_scans.py -- <abs source dir> <abs out dir> [name ...]
import bpy, bmesh, sys, os, json, math
import numpy as np
from mathutils import Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
SRC, OUT = argv[0], argv[1]
ONLY = argv[2:]

# fit: ('box', footprint's longest side, height) scales the footprint and the height each on its own (a cliff piece
# a metre unit, as world.c heaps them); ('xy', L) the footprint's longest side to L (uniform); ('h', H) the height to H
# (uniform). stand: turn the scan about x first (degrees). tris: the budget. tex: the maps' size.
def part(node, src, tris, fit, tex=1024, stand=0, yaw=0, rough=0.9, tint=None, pick=None):
    return dict(node=node, src=src, tris=tris, fit=fit, tex=tex, stand=stand, yaw=yaw, rough=rough, tint=tint, pick=pick)


# the plants the terrain scatters: one piece of a Poly Haven set each (pick: its object), its alpha-tested leaves kept
# (tools/make-scans.sh puts the set's alpha into its colour map), decimated, sized by its height
def plant(node, src, pick, tris, h, tex=512):
    return part(node, src, tris, ('h', h), tex=tex, rough=0.8, pick=pick)

MODELS = {
    # the hollow's boulders and every scattered stone (the Stones scatters draw it at 0.3..1.2): a weathered grey boulder
    # in the old prop's box (-0.74..0.74, 0..1.16, -1.05..1.05), kept light
    'rock': [part('rock', 'boulder_01', 700, ('box', 2.1, 1.16), tex=512)],
    # the standing rocks (the canyon's, the heights', the wood's) in the old box (1.72 x 2.2 footprint, 2.6 tall)
    'rock_tall': [part('rock_tall', 'namaqualand_boulder_03', 1500, ('box', 2.2, 2.6))],
    # the cliff pieces: a metre unit (1.4 across, 1 tall) that world.c leans, scales, tints and heaps over the steep faces;
    # grey rock faces for the hollow, the heights and the marsh, a warm sandstone for the canyon and the keep
    'cliffs': [
        part('cliff_a', 'rock_face_01', 1400, ('box', 1.4, 1.0)),
        part('cliff_b', 'rock_face_02', 1400, ('box', 1.4, 1.0)),
        part('cliff_c', 'mountainside', 1400, ('box', 1.4, 1.0)),
        part('crag_a', 'namaqualand_cliff_01', 1400, ('box', 1.4, 1.0)),
        part('crag_b', 'namaqualand_cliff_02', 1400, ('box', 1.4, 1.0)),
        part('crag_c', 'namaqualand_boulders_01', 1400, ('box', 1.4, 1.0)),
    ],
    # mossy rock clusters for the green regions' open ground (drawn with a body: world.c rock_cluster)
    'rock_moss_a': [part('rock_moss_a', 'rock_moss_set_01', 2500, ('xy', 4.0))],
    'rock_moss_b': [part('rock_moss_b', 'rock_moss_set_02', 2500, ('xy', 4.0))],
    # the big outcrops that break up the flat ground: a rock face about 7 m across and a ridge of boulders
    # the foliage the terrain scatters (main.cwscene's layers scale them): a fern, two shrubs, yellow celandine, dandelions,
    # two tall grass clumps and a nettle
    'fern': [plant('fern', 'fern_02', 'fern_02_b', 1200, 0.55)],
    'bush': [plant('bush', 'shrub_02', 'shrub_02_a', 1500, 1.3)],
    'bush_flowers': [plant('bush_flowers', 'shrub_02', 'shrub_02_b', 1400, 1.2)],
    'flowers_a': [plant('flowers_a', 'celandine_01', 'celandine_01_c_LOD0', 1200, 0.35)],
    'flowers_b': [plant('flowers_b', 'dandelion_01', 'dandelion_01_c_LOD0', 1000, 0.3)],
    'grass_tall': [plant('grass_tall', 'grass_medium_02', 'grass_medium_02_b', 900, 0.7)],
    'grass_wispy': [plant('grass_wispy', 'grass_medium_02', 'grass_medium_02_e', 1000, 0.85)],
    'plant': [plant('plant', 'nettle_plant', 'nettle_plant_small_a_LOD0', 1000, 0.5)],
    'outcrop_a': [part('outcrop_a', 'rock_face_01', 4000, ('xy', 7.0), tex=2048)],
    'outcrop_b': [part('outcrop_b', 'rock_face_02', 4000, ('xy', 9.0), tex=2048, yaw=90)],
}


def log(*a):
    print('[scans]', *a, flush=True)


def tex_of(nt, socket):
    link = socket.links
    if not link: return None
    n = link[0].from_node
    if n.type == 'TEX_IMAGE': return n.image
    if n.type == 'NORMAL_MAP':
        l2 = n.inputs['Color'].links
        return l2[0].from_node.image if l2 and l2[0].from_node.type == 'TEX_IMAGE' else None
    return None


def load(src, pick=None):
    """the scan's meshes joined into one object, transforms applied; returns it"""
    before = set(bpy.data.objects)
    gl = [f for f in os.listdir(os.path.join(SRC, src)) if f.endswith('.gltf')][0]
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, src, gl))
    obs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
    if pick:
        for o in obs:
            if o.name != pick: bpy.data.objects.remove(o)
        obs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
    # a scan with levels of detail: keep the finest (LOD0) of each piece, if named so
    lod0 = [o for o in obs if 'LOD0' in o.name]
    if lod0:
        for o in obs:
            if o not in lod0: bpy.data.objects.remove(o)
        obs = lod0
    bpy.ops.object.select_all(action='DESELECT')
    for o in obs: o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for x in [x for x in bpy.data.objects if x not in before and x != o]: bpy.data.objects.remove(x)
    return o


def make(P):
    o = load(P['src'], P['pick'])
    me = o.data
    src_tris = sum(len(p.vertices) - 2 for p in me.polygons)
    if P['stand']: me.transform(Matrix.Rotation(math.radians(P['stand']), 4, 'X'))
    if P['yaw']: me.transform(Matrix.Rotation(math.radians(P['yaw']), 4, 'Z'))
    bm = bmesh.new(); bm.from_mesh(me)  # welded first: a scan of unjoined triangles cannot collapse
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4); bm.to_mesh(me); bm.free()
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o
    for _ in range(6):  # (a scan of many loose pieces does not reach the budget in one pass)
        cur = sum(len(p.vertices) - 2 for p in me.polygons)
        if cur <= P['tris'] * 1.05: break
        md = o.modifiers.new('dec', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = P['tris'] / cur; md.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=md.name)
    co = np.array([v.co[:] for v in me.vertices]); lo, hi = co.min(0), co.max(0)
    f = P['fit']
    if f[0] == 'box':
        co[:, 0:2] *= f[1] / max(hi[0] - lo[0], hi[1] - lo[1]); co[:, 2] *= f[2] / (hi[2] - lo[2])
    elif f[0] == 'xy':
        co *= f[1] / max(hi[0] - lo[0], hi[1] - lo[1])
    elif f[0] == 'h':
        co *= f[1] / (hi[2] - lo[2])
    lo, hi = co.min(0), co.max(0)
    co[:, 0] -= (lo[0] + hi[0]) / 2; co[:, 1] -= (lo[1] + hi[1]) / 2; co[:, 2] -= lo[2]
    for v, c in zip(me.vertices, co): v.co = c
    me.update()
    for p in me.polygons: p.use_smooth = True
    # one material: the first's colour and normal maps (a set's pieces share them), matte, no metal
    mats = [m for m in me.materials if m]
    mat = mats[0]
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
    img, nimg = tex_of(nt, bsdf.inputs['Base Color']), tex_of(nt, bsdf.inputs['Normal'])
    for key, val in (('Metallic', 0.0), ('Roughness', P['rough'])):
        for l in list(bsdf.inputs[key].links): nt.links.remove(l)
        bsdf.inputs[key].default_value = val
    for n in list(nt.nodes):
        if n.type == 'TEX_IMAGE' and n.image not in (img, nimg): nt.nodes.remove(n)
    for i in range(len(me.materials) - 1, 0, -1): me.materials.pop(index=i)
    for p in me.polygons: p.material_index = 0
    for im in (img, nimg):
        if im is not None and im.size[0] > P['tex']: im.scale(P['tex'], P['tex'])
    mat.name = P['node']
    o.name = P['node']; me.name = P['node']
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    co = np.array([v.co[:] for v in me.vertices]); lo, hi = co.min(0), co.max(0)
    log(json.dumps(dict(node=P['node'], src=P['src'], src_tris=src_tris, tris=tris, size=[round(float(hi[0] - lo[0]), 2), round(float(hi[2] - lo[2]), 2), round(float(hi[1] - lo[1]), 2)])))
    return o


for name, parts in MODELS.items():
    if ONLY and name not in ONLY: continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objs = [make(P) for P in parts]
    # parts side by side in Blender do not matter: each is its own node at the origin in the glb
    bpy.ops.object.select_all(action='DESELECT')
    for x in objs: x.select_set(True)
    out = os.path.join(OUT, name + '.glb')
    bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', use_selection=True, export_yup=True, export_apply=True,
                              export_image_format='AUTO', export_jpeg_quality=88, export_texcoords=True, export_normals=True,
                              export_tangents=False, export_materials='EXPORT', export_animations=False, export_extras=False,
                              export_cameras=False, export_lights=False)
    log(name, '->', out, os.path.getsize(out), 'bytes')
