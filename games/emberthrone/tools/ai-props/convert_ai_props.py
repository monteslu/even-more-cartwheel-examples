# Ember Throne's generated props: five textured meshes made by image-to-3D models (TRELLIS.2, Step1X-3D; see CREDITS)
# turned into the game's prop glb. Each source is ~100k faces at an arbitrary scale with 2k baked textures; this
# welds it, drops what the game draws itself (the brazier's baked flame), decimates it to a budget, orients and sizes
# it to the prop it replaces (footprint and height), puts its pivot at the middle of its base with the lowest point
# exactly on y = 0, gives it the game's material values, scales its textures down and writes it as
# assets/models/<name>.glb (the names the world code places). Blender is used as a tool, headless.
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python <abs>/tools/ai-props/convert_ai_props.py -- <abs source dir> <abs out dir> [name ...]
# (tools/make-ai-props.sh runs it and checks the sources' sha256 against tools/ai-props/sources.txt.)
import bpy, bmesh, sys, os, json, math, colorsys
import numpy as np
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
SRC, OUT = argv[0], argv[1]
ONLY = argv[2:]

# Per prop: the source, the triangle budget, the texture sizes, how it is fitted, its material values.
#   fit 'xy': the longest side of the footprint to this many metres (uniform scale)
#   fit 'h': the height to this many metres (uniform scale)
#   fit 'column': the base's width to w and the height to h, the shaft alone stretched between base and capital
# yaw (degrees, about up) turns the source before fitting. metal/rough replace the source's factors (Step1X-3D writes
# no metallic factor, which glTF reads as fully metallic). tex: the base colour's size in texels (the small props 512,
# the brazier and the pillar, seen larger, 1024).
PROPS = {
    # TRELLIS.2: a cask lying on a cradle, its length along the source's z
    'barrel': dict(src='t2/ember-barrel.glb', tris=5000, tex=512, fit=('xy', 0.88), yaw=0, metal=0.0, rough=0.75),
    # Step1X-3D: an iron-bound crate
    'crate': dict(src='s1x-fair/ember-crate.glb', tris=3000, tex=512, fit=('xy', 0.8), yaw=0, metal=0.0, rough=0.8),
    # TRELLIS.2: a heap of grain sacks
    'sacks': dict(src='t2/ember-sacks.glb', tris=5000, tex=512, fit=('xy', 0.95), yaw=90, metal=0.0, rough=0.95, rebake=0.005),
    # Step1X-3D: an iron bowl on legs; its two baked flame tongues are cut away (the game builds its own glowing
    # tongues, below) and the ember glow inside the bowl and through its holes becomes an emissive map
    'brazier': dict(src='s1x-fair/ember-brazier.glb', tris=7000, tex=1024, fit=('h', 0.97), yaw=0, metal=0.35, rough=0.7,
                    cut_flame=True, glow=2.5, glow_tex=512, tongues=True),
    # TRELLIS.2: a fluted column on a square base under a square capital
    'pillar': dict(src='t2/ember-pillar.glb', tris=6000, tex=1024, fit=('column', 1.1, 4.6), yaw=0, metal=0.0, rough=0.85),
    # Poly Haven photo scans (CC0; tools/make-rocks.sh fetches them; not image-to-3D, so make-ai-props.sh leaves them):
    # a weathered boulder (the hollow's boulders, and every scattered stone: kept light) and a blocky boulder stood up
    # as a column of rock (fit 'box': the footprint and the height each to the old prop's)
    'rock': dict(src='ph/boulder_01/boulder_01_1k.gltf', tris=600, tex=512, fit=('xy', 2.1), yaw=0, metal=0.0, rough=0.9, scan=True, keep_normal=True),
    'rock_tall': dict(src='ph/namaqualand_boulder_03/namaqualand_boulder_03_1k.gltf', tris=1500, tex=1024, fit=('box', 2.2, 2.6), yaw=0, metal=0.0, rough=0.88, scan=True, keep_normal=True),
}
# the game's ember material (make-world-assets.mjs DEFS.ember): tint and emissive
EMBER_TINT = (1.0, 0.45, 0.1)
EMBER_EMISSIVE = (6.0, 2.2, 0.4)


def log(*a):
    print('[aiprops]', *a, flush=True)


def flame_hue(rgb):
    h, s, v = colorsys.rgb_to_hsv(*rgb)
    return s > 0.55 and v > 0.55 and h <= 0.17


def base_image(mat):
    bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    link = bsdf.inputs['Base Color'].links
    return link[0].from_node.image if link and link[0].from_node.type == 'TEX_IMAGE' else None


def face_colours(bm, img):
    """the base colour under each face's UV centre, as an (n, 3) array"""
    W, H = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape(H, W, 4)
    uvl = bm.loops.layers.uv.active
    out = np.zeros((len(bm.faces), 3), dtype=np.float32)
    for f in bm.faces:
        u = sum(l[uvl].uv[0] for l in f.loops) / len(f.loops)
        v = sum(l[uvl].uv[1] for l in f.loops) / len(f.loops)
        x = min(W - 1, max(0, int(u * W))); y = min(H - 1, max(0, int(v * H)))
        out[f.index] = px[y, x, :3]
    return out


def islands(bm):
    seen = np.zeros(len(bm.faces), dtype=bool); res = []
    for f in bm.faces:
        if seen[f.index]: continue
        st = [f]; seen[f.index] = True; cur = []
        while st:
            g = st.pop(); cur.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if not seen[h.index]: seen[h.index] = True; st.append(h)
        res.append(cur)
    return res


def rebake(name, P, src, src_img):
    """For a source whose surface is many small overlapping charts (decimating it in place tears the texture): a
    closed copy (voxel remesh), decimated to the budget, unwrapped afresh, and the source's base colour baked onto it
    (Cycles, CPU, the colour pass alone, no light). Returns the new object, mesh, material and image."""
    bpy.ops.object.select_all(action='DESELECT')
    src.select_set(True); bpy.context.view_layer.objects.active = src
    bpy.ops.object.duplicate()
    lo = bpy.context.view_layer.objects.active
    lo.data.materials.clear()
    md = lo.modifiers.new('remesh', 'REMESH'); md.mode = 'VOXEL'; md.voxel_size = P['rebake']
    bpy.ops.object.modifier_apply(modifier=md.name)
    cur = sum(len(p.vertices) - 2 for p in lo.data.polygons)  # (the remesh is quads: count triangles)
    md = lo.modifiers.new('dec', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = P['tris'] / cur
    md.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=md.name)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.004)
    bpy.ops.object.mode_set(mode='OBJECT')
    # the source: its colour only (no metal, so the diffuse colour pass is the albedo)
    for m in src.data.materials:
        b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        for l in list(b.inputs['Metallic'].links): m.node_tree.links.remove(l)
        b.inputs['Metallic'].default_value = 0
    T = P['tex']
    out = bpy.data.images.new(name + '_c', T, T, alpha=False)
    mat = bpy.data.materials.new(name); mat.use_nodes = True
    nt = mat.node_tree; bsdf = next(n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
    tn = nt.nodes.new('ShaderNodeTexImage'); tn.image = out
    nt.links.new(tn.outputs['Color'], bsdf.inputs['Base Color'])
    nt.nodes.active = tn
    lo.data.materials.append(mat)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = 4
    bk = sc.render.bake
    bk.use_pass_direct = False; bk.use_pass_indirect = False; bk.use_pass_color = True
    bk.use_selected_to_active = True; bk.cage_extrusion = 0.03; bk.max_ray_distance = 0.12; bk.margin = 8
    bpy.ops.object.select_all(action='DESELECT')
    src.select_set(True); lo.select_set(True); bpy.context.view_layer.objects.active = lo
    bpy.ops.object.bake(type='DIFFUSE', pass_filter={'COLOR'})
    out.pack()
    bpy.data.objects.remove(src)
    log(name, 'rebaked: voxel %.4f, %d tris, %dpx' % (P['rebake'], len(lo.data.polygons), T))
    return lo, lo.data, mat, out


def convert(name, P):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, P['src']))
    obs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    for o in bpy.context.scene.objects: o.select_set(o.type == 'MESH')
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for x in [x for x in bpy.context.scene.objects if x != o]: bpy.data.objects.remove(x)
    me = o.data
    mat = me.materials[0]
    img = base_image(mat)
    src_tris = sum(len(p.vertices) - 2 for p in me.polygons)

    bm = bmesh.new(); bm.from_mesh(me)
    if P.get('weld', 1e-5): bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=P.get('weld', 1e-5))
    bm.faces.ensure_lookup_table()
    cols = None
    if P.get('cut_flame') or P.get('glow'):
        cols = face_colours(bm, img)
    if P.get('cut_flame'):
        # the flame tongues are their own islands standing above the bowl, mostly flame coloured; the bowl is the
        # largest island and its rim is its top
        isl = sorted(islands(bm), key=len, reverse=True)
        rim = max(f.calc_center_median().z for f in isl[0])
        cut = []
        for c in isl[1:]:
            top = max(f.calc_center_median().z for f in c)
            fl = sum(1 for f in c if flame_hue(cols[f.index])) / len(c)
            if top > rim + 0.05 and fl > 0.2: cut += c
        log(name, 'flame cut: %d faces in %d islands above the rim (z %.3f)' % (len(cut), len({id(c) for c in isl if c[0] in cut}), rim))
        bmesh.ops.delete(bm, geom=cut, context='FACES')
        bm.faces.ensure_lookup_table()
        cols = face_colours(bm, img)
    bm.to_mesh(me); bm.free()

    if P.get('rebake'):
        o, me, mat, img = rebake(name, P, o, img)

    # orient: a turn about up
    if P.get('yaw'):
        me.transform(Matrix.Rotation(math.radians(P['yaw']), 4, 'Z'))

    # decimate to the budget (collapse keeps the UVs; triangles out)
    cur = sum(len(p.vertices) - 2 for p in me.polygons)
    if cur > P['tris'] and not P.get('rebake'):
        md = o.modifiers.new('dec', 'DECIMATE')
        md.decimate_type = 'COLLAPSE'; md.ratio = P['tris'] / cur; md.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=md.name)

    # fit: scale (and for a column, stretch the shaft), base on y = 0, footprint centred
    co = np.array([v.co[:] for v in me.vertices])
    lo, hi = co.min(0), co.max(0)
    fit = P['fit']
    if fit[0] == 'xy':
        s = fit[1] / max(hi[0] - lo[0], hi[1] - lo[1]); co = co * s
    elif fit[0] == 'h':
        s = fit[1] / (hi[2] - lo[2]); co = co * s
    elif fit[0] == 'box':  # the footprint's longest side to w and the height to h, each by its own scale
        co[:, 0:2] *= fit[1] / max(hi[0] - lo[0], hi[1] - lo[1]); co[:, 2] *= fit[2] / (hi[2] - lo[2])
    elif fit[0] == 'column':
        w, H = fit[1], fit[2]
        half = np.maximum(np.abs(co[:, 0] - (lo[0] + hi[0]) / 2), np.abs(co[:, 1] - (lo[1] + hi[1]) / 2))
        # the half-width at each height: the shaft is where it is well under the base's
        zs = np.linspace(lo[2], hi[2], 201); hw = np.zeros(200)
        for i in range(200):
            m = (co[:, 2] >= zs[i]) & (co[:, 2] < zs[i + 1])
            hw[i] = half[m].max() if m.any() else 0
        narrow = hw < 0.8 * hw.max()
        mid = np.where(narrow)[0]
        z0, z1 = zs[mid.min()], zs[mid.max() + 1]
        s = w / (hi[0] - lo[0] if hi[0] - lo[0] > hi[1] - lo[1] else hi[1] - lo[1])
        hb, hc = (z0 - lo[2]) * s, (hi[2] - z1) * s
        k = (H - hb - hc) / ((z1 - z0) * s)
        z = co[:, 2]
        nz = np.where(z <= z0, (z - lo[2]) * s, np.where(z >= z1, hb + (z1 - z0) * s * k + (z - z1) * s, hb + (z - z0) * s * k))
        co = co * s; co[:, 2] = nz + lo[2] * s
        log(name, 'column: base to %.3f, capital from %.3f (source z), shaft stretched x%.2f' % (z0, z1, k))
    lo, hi = co.min(0), co.max(0)
    co[:, 0] -= (lo[0] + hi[0]) / 2; co[:, 1] -= (lo[1] + hi[1]) / 2; co[:, 2] -= lo[2]
    for v, c in zip(me.vertices, co): v.co = c
    me.update()
    # smooth shading, hard edges past 40 degrees
    for p in me.polygons: p.use_smooth = True
    try:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(40))
    except Exception as e:
        log(name, 'smooth by angle unavailable:', e)

    # material: the game's values, the textures scaled down
    bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    nt = mat.node_tree
    # constant metal and roughness: the sources' metallic-roughness maps are dropped (the game's cart sits close to its
    # memory ceiling at 4K, and on these props the maps vary little); only the base colour is kept, scaled
    for key, val in (('Metallic', P['metal']), ('Roughness', P['rough'])):
        inp = bsdf.inputs[key]
        for l in list(inp.links): nt.links.remove(l)
        inp.default_value = val
    # a scan keeps its normal map too (keep_normal: the surface detail a few hundred triangles cannot carry), scaled
    nimg = None
    if P.get('keep_normal'):
        nm = next((n for n in nt.nodes if n.type == 'NORMAL_MAP'), None)
        link = nm.inputs['Color'].links if nm else []
        nimg = link[0].from_node.image if link and link[0].from_node.type == 'TEX_IMAGE' else None
    for n in list(nt.nodes):
        if n.type == 'TEX_IMAGE' and n.image not in (img, nimg): nt.nodes.remove(n)
    mat.use_backface_culling = True
    if img.size[0] > P['tex']: img.scale(P['tex'], P['tex'])
    if nimg is not None and nimg.size[0] > P['tex']: nimg.scale(P['tex'], P['tex'])
    if P.get('glow'):
        # the ember glow: the base colour where it is fire coloured (the bed in the bowl, the holes in its sides)
        W, Hh = img.size
        px = np.array(img.pixels[:], dtype=np.float32).reshape(-1, 4)
        r, g, b = px[:, 0], px[:, 1], px[:, 2]
        mx, mn = np.maximum(np.maximum(r, g), b), np.minimum(np.minimum(r, g), b)
        sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
        hue_ok = (r >= g) & (g >= b * 0.9)  # red to yellow
        m = np.clip((sat - 0.45) / 0.2, 0, 1) * np.clip((mx - 0.45) / 0.2, 0, 1) * hue_ok
        e = np.zeros_like(px); e[:, 0] = r * m; e[:, 1] = g * m; e[:, 2] = b * m; e[:, 3] = 1
        k = max(1, W // P.get('glow_tex', W))  # box-filtered down to its own size
        e = e.reshape(Hh // k, k, W // k, k, 4).mean(axis=(1, 3))
        eim = bpy.data.images.new(name + '_glow', W // k, Hh // k, alpha=False)
        eim.pixels[:] = e.ravel().tolist()
        tn = nt.nodes.new('ShaderNodeTexImage'); tn.image = eim
        tn.image.colorspace_settings.name = 'sRGB'
        nt.links.new(tn.outputs['Color'], bsdf.inputs['Emission Color'])
        bsdf.inputs['Emission Strength'].default_value = P['glow']
        log(name, 'glow map: %.1f%% of texels' % (100 * float((m > 0.5).mean())))
    if P.get('tongues'):
        # the flame: glowing tongues in the game's ember material, standing in the bowl (as the old brazier's)
        em = bpy.data.materials.new('ember'); em.use_nodes = True
        eb = next(n for n in em.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        eb.inputs['Base Color'].default_value = (*EMBER_TINT, 1)
        eb.inputs['Roughness'].default_value = 0.5; eb.inputs['Metallic'].default_value = 0
        peak = max(EMBER_EMISSIVE)
        eb.inputs['Emission Color'].default_value = (*(c / peak for c in EMBER_EMISSIVE), 1)
        eb.inputs['Emission Strength'].default_value = peak
        me.materials.append(em); mi = len(me.materials) - 1
        top = max(v.co.z for v in me.vertices)
        # the bowl's inner radius at its rim
        rimr = float(np.median([math.hypot(v.co.x, v.co.y) for v in me.vertices if v.co.z > top - 0.06]))
        bm = bmesh.new(); bm.from_mesh(me)
        k = rimr / 0.5  # the old bowl was 0.5 across its rim
        for i in range(5):
            a = i * 1.26; rr = 0.2 * k if i else 0
            r0, h = (0.14 * k, 0.5) if i else (0.22 * k, 0.75)
            res = bmesh.ops.create_cone(bm, cap_ends=True, segments=8, radius1=r0, radius2=0.01, depth=h,
                                        matrix=Matrix.Translation((math.cos(a) * rr, math.sin(a) * rr, top - 0.12 + h / 2)))
            for f in {f for v in res['verts'] for f in v.link_faces}: f.material_index = mi; f.smooth = False
        bm.to_mesh(me); bm.free()
        log(name, 'tongues: rim radius %.3f, bowl top %.3f' % (rimr, top))

    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    co = np.array([v.co[:] for v in me.vertices]); lo, hi = co.min(0), co.max(0)
    # the base's contact: the vertices within 2 cm of the floor, and how far apart they reach (a prop on a point rocks)
    base = co[co[:, 2] < lo[2] + 0.02]
    reach = (base[:, 0].max() - base[:, 0].min(), base[:, 1].max() - base[:, 1].min())
    out = os.path.join(OUT, name + '.glb')
    for x in bpy.context.scene.objects: x.select_set(x == o)
    bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', use_selection=True, export_yup=True, export_apply=True,
                              export_image_format='JPEG', export_jpeg_quality=88, export_texcoords=True, export_normals=True,
                              export_tangents=False, export_materials='EXPORT', export_animations=False, export_extras=False,
                              export_cameras=False, export_lights=False)
    info = dict(name=name, src=P['src'], src_tris=src_tris, tris=tris, bytes=os.path.getsize(out),
                size=[round(float(hi[0] - lo[0]), 3), round(float(hi[2] - lo[2]), 3), round(float(hi[1] - lo[1]), 3)],
                min_up=round(float(lo[2]), 4), base_reach=[round(float(x), 3) for x in reach], base_verts=int(len(base)))
    log(json.dumps(info))
    return info


os.makedirs(OUT, exist_ok=True)
for n, P in PROPS.items():
    if ONLY and n not in ONLY: continue
    if not ONLY and P.get('scan'): continue  # (the scans: tools/make-rocks.sh)
    convert(n, P)
