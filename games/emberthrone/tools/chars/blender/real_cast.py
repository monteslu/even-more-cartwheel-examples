# Ember Throne's realistic cast: each figure made from the MakeHuman CC0 assets through MPFB2 (the MakeHuman plugin for
# Blender), headless. A body shaped by MakeHuman's macro targets (sex, age, muscle, weight, proportions), its skin, eyes,
# brows, lashes and teeth, its hair, MakeHuman clothes refitted to the body, the ARKit face units as shape keys (the
# lips, the jaw, the brows and the lids that cw_face drives), MPFB's game-engine skeleton and weights; then generated
# leather and plate fitted over the clothes (real_gear.py) and every texture laid into a few atlases (real_tex.py) with
# ambientCG's CC0 PBR materials at their true size. The figure is posed from MakeHuman's A pose to the game's rest (arms
# hanging, as the other figures and the clips' weapons expect), sized to its kind's height, its soles on the ground,
# and dumped for tools/chars/make-real-cast.mjs, which writes the glb:
#   out/real/<name>.json  the skeleton (glTF axes), the groups (material, node, layout), the face targets
#   out/real/<name>.bin   the streams
#   out/textures/<name>_<set>_{c,n,orm,e}.png
# Run (tools/chars/build-real-cast.sh does): flatpak Blender with MPFB 2 installed as an extension (fetch-real.sh),
#   blender --background --factory-startup --python <abs>/real_cast.py -- <mh data> <out> <pbr> <name>
import bpy, bmesh, sys, os, json, math, addon_utils
import numpy as np
from mathutils import Vector, Matrix, Quaternion

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
argv = sys.argv[sys.argv.index('--') + 1:]
MH, OUT, PBR, NAME = argv[0], argv[1], argv[2], argv[3]
import real_tex as T
import real_gear as G
import real_specs as S
import build_chars as BC  # swing_chains: hair and skirts on bone chains for the springs

T.PBR = PBR
ROUT = os.path.join(OUT, 'real')
TEX = os.path.join(OUT, 'textures')
os.makedirs(ROUT, exist_ok=True)
os.makedirs(TEX, exist_ok=True)
log = T.log

addon_utils.enable('bl_ext.user_default.mpfb', default_set=True)
from bl_ext.user_default.mpfb.services.locationservice import LocationService
LocationService._user_data = MH
from bl_ext.user_default.mpfb.services.humanservice import HumanService
from bl_ext.user_default.mpfb.services.targetservice import TargetService
from bl_ext.user_default.mpfb.entities.clothes.mhclo import Mhclo

# MPFB's game-engine skeleton onto the game's names (the same names the cast had: view.c, the retargeting's map)
FINE = {'pelvis': 'Hips', 'Root': 'Hips', 'spine_01': 'Spine', 'spine_02': 'Spine2', 'spine_03': 'Chest', 'neck_01': 'Neck', 'head': 'Head'}
for s, Sd in (('l', 'L'), ('r', 'R')):
    FINE.update({'clavicle_' + s: 'Shoulder' + Sd, 'upperarm_' + s: 'UpperArm' + Sd, 'lowerarm_' + s: 'LowerArm' + Sd, 'hand_' + s: 'Hand' + Sd,
                 'thigh_' + s: 'UpperLeg' + Sd, 'calf_' + s: 'LowerLeg' + Sd, 'foot_' + s: 'Foot' + Sd, 'ball_' + s: 'Toes' + Sd})
    for f, F in (('thumb', 'Thumb'), ('index', 'Index'), ('middle', 'Middle'), ('ring', 'Ring'), ('pinky', 'Pinky')):
        for k in (1, 2, 3):
            FINE['%s_0%d_%s' % (f, k, s)] = '%s%s%d' % (F, Sd, k)
# the face targets the game's faces read (ARKit names; cw_face finds them by name) from MakeHuman's face units
FACE = {}
for k in ('jawOpen', 'mouthClose', 'mouthFunnel', 'mouthPucker', 'browInnerUp'):
    FACE[k] = k
for k in ('mouthSmile', 'mouthFrown', 'mouthStretch', 'noseSneer', 'browOuterUp', 'browDown', 'eyeWide', 'eyeSquint', 'eyeBlink'):
    FACE[k + '_L'] = k + 'Left'
    FACE[k + '_R'] = k + 'Right'
FACE_NAMES = list(FACE)


def mh(*p):
    return os.path.join(MH, *p)


def mhmat_tex(path, key='diffuseTexture'):
    for line in open(path, encoding='utf-8', errors='replace'):
        if line.startswith(key + ' '):
            return os.path.join(os.path.dirname(path), line.split(None, 1)[1].strip())
    return None


def find_mhclo(kind, name):
    d = mh(kind, name)
    for f in os.listdir(d):
        if f.endswith('.mhclo'):
            return os.path.join(d, f)
    raise IOError(d)


def find_mhmat(path_mhclo):
    d = os.path.dirname(path_mhclo)
    for line in open(path_mhclo, encoding='utf-8', errors='replace'):
        if line.startswith('material '):
            return os.path.join(d, line.split(None, 1)[1].strip())
    for f in os.listdir(d):
        if f.endswith('.mhmat'):
            return os.path.join(d, f)


# ── the body ────────────────────────────────────────────────────────────────────────────────
def make_human(sp):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    macro = TargetService.get_default_macro_info_dict()
    macro.update(sp['macro'])
    macro['race'] = dict(sp.get('race', {'asian': 0.1, 'caucasian': 0.8, 'african': 0.1}))
    b = HumanService.create_human(macro_detail_dict=macro)
    for nm, fu in (FACE.items() if sp.get('face', True) else ()):
        TargetService.load_target(b, mh('targets', 'faceunits', fu + '.target'), weight=0.0, name=nm)
    for t, w in sp.get('targets', {}).items():  # extra shape targets (MPFB's own data)
        TargetService.load_target(b, t, weight=w)
    rig = HumanService.add_builtin_rig(b, 'game_engine')
    parts = [dict(obj=b, role='body', face=sp.get('face', True))]
    add = lambda path, typ, role, **kw: parts.append(dict(obj=HumanService.add_mhclo_asset(path, b, asset_type=typ, subdiv_levels=0, material_type='MAKESKIN'), role=role, mhclo=path, **kw))
    add(mh('eyes', 'high-poly', 'high-poly.mhclo'), 'Eyes', 'eyes')
    if sp.get('brows'):
        add(find_mhclo('eyebrows', sp['brows']), 'Eyebrows', 'brows')
    add(find_mhclo('eyelashes', sp.get('lashes', 'eyelashes02')), 'Eyelashes', 'lashes')
    if sp.get('face', True):
        add(mh('teeth', 'teeth_base', 'teeth_base.mhclo'), 'Teeth', 'teeth')
    if sp.get('hair'):
        add(find_mhclo('hair', sp['hair']['asset']), 'Hair', 'hair', spec=sp['hair'])
    for c in sp.get('clothes', []):
        add(find_mhclo('clothes', c['asset']), 'Clothes', 'clothes', spec=c)
    return b, rig, parts


def sp_face(parts):
    return parts[0].get('face', True)


def face_deltas(b, parts):
    """each face target's offsets on the body and on what is fitted to the face (the brows and lashes ride the skin,
    the teeth the jaw's helper)"""
    if not sp_face(parts):
        return
    kb = b.data.shape_keys.key_blocks
    n = len(b.data.vertices)
    base = np.empty(n * 3, np.float32)
    kb['Basis'].data.foreach_get('co', base)
    base = base.reshape(n, 3)
    D = {}
    for nm in FACE_NAMES:
        a = np.empty(n * 3, np.float32)
        kb[nm].data.foreach_get('co', a)
        D[nm] = a.reshape(n, 3) - base
    parts[0]['deltas'] = D
    for p in parts[1:]:
        if p['role'] not in ('brows', 'lashes', 'teeth'):
            continue
        m = Mhclo()
        m.load(p['mhclo'])
        nv = len(p['obj'].data.vertices)
        idx = np.zeros((nv, 3), np.int64)
        w = np.zeros((nv, 3), np.float32)
        for i in range(nv):
            r = m.verts[i]
            idx[i] = r['verts']
            w[i] = r['weights']
        p['deltas'] = {nm: (D[nm][idx] * w[..., None]).sum(1) for nm in FACE_NAMES}
    for nm in FACE_NAMES:
        kb[nm].value = 0.0


def make_beard(sp, body, J, eyes):
    """a beard: the body's own faces over the jaw, the chin and the upper lip (the lips left bare) copied out 4 to 9 mm
    along their normals, with the face targets of the skin under them (it opens with the jaw), strands in the hair
    atlas, the chin on its swing chain"""
    me = body.data
    n = len(me.vertices)
    co = np.array([v.co[:] for v in me.vertices])
    H = np.array(J['Head'][:])
    kb = me.shape_keys.key_blocks if me.shape_keys else None
    lips = np.zeros(n, bool)
    if kb is not None:
        base = np.array([d.co[:] for d in kb['Basis'].data])
        for k in ('mouthPucker', 'mouthFunnel'):
            d = np.array([x.co[:] for x in kb[k].data]) - base
            lips |= np.linalg.norm(d, axis=1) > sp['beard'].get('lip_mm', 2.2) * 1e-3
    rel = co - H
    g = sp['beard']
    # the face's landmarks: the eyes' centre, the mouth (the lips' centre), the chin below it
    ez = float(np.mean([v.co.z for v in eyes.data.vertices]))
    # the mouth: where pucker pushes the skin furthest forward, near the middle
    if kb is not None:
        dp = np.linalg.norm(np.array([x.co[:] for x in kb['mouthPucker'].data]) - base, axis=1)
        mid = np.abs(co[:, 0]) < 0.025
        top_lip = np.argsort(-(dp * mid))[:40]
        mz, fy = float(co[top_lip, 2].mean()), float(co[top_lip, 1].mean())
    else:
        mz, fy = ez - 0.07, H[1] - 0.09
    up = ez - mz  # (about 7 cm)
    log('beard: eyes', round(ez, 3), 'mouth', round(mz, 3), 'front', round(fy, 3), 'up', round(up, 3))
    # the cheek line: from just over the upper lip at the middle up toward the cheekbones at the sides
    ax = np.abs(rel[:, 0])
    top = mz + up * (g.get('moustache', 0.38) + g.get('cheek', 0.32) * np.clip(ax / 0.06, 0, 1))
    sel = (co[:, 2] < top) & (co[:, 2] > mz - up * g.get('under', 1.25)) & ~lips
    sel &= co[:, 1] < fy + g.get('back', 0.085)  # (round the jaw to below the ears)
    sel &= ax < g.get('width', 0.085)
    # under the chin it runs back to the throat, not down the neck
    sel &= ~((co[:, 2] < mz - up * 0.75) & (co[:, 1] > fy + 0.06))
    keep = {p.index for p in me.polygons if all(sel[i] for i in p.vertices)}
    o = body.copy()
    o.data = body.data.copy()
    o.name = o.data.name = 'beard'
    bpy.context.scene.collection.objects.link(o)
    nm = o.data
    bm = bmesh.new()
    bm.from_mesh(nm)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in keep], context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bm.to_mesh(nm)
    bm.free()
    nm.update()
    # out along the normals: thicker at the chin
    m = len(nm.vertices)
    vn = np.array([v.normal[:] for v in nm.vertices])
    pz = np.array([v.co.z for v in nm.vertices])
    off = g.get('thick', 0.004) + g.get('chin', 0.006) * np.clip((mz - pz) / (up * 0.9), 0, 1)
    delta = vn * off[:, None]
    if nm.shape_keys:
        for k in nm.shape_keys.key_blocks:
            a = np.array([d.co[:] for d in k.data]) + delta
            k.data.foreach_set('co', a.astype(np.float32).ravel())
    else:
        a = np.array([v.co[:] for v in nm.vertices]) + delta
        nm.vertices.foreach_set('co', a.astype(np.float32).ravel())
    if nm.shape_keys:
        nm.vertices.foreach_set('co', np.array([d.co[:] for d in nm.shape_keys.key_blocks['Basis'].data], np.float32).ravel())
    nm.update()
    # a front projection for the strands: v 0 under the chin, 1 at the cheek line
    uv = nm.uv_layers['UVMap'].data
    z0, z1 = mz - up * 1.3, mz + up * 0.95
    for poly in nm.polygons:
        for li, vi in zip(poly.loop_indices, poly.vertices):
            c = nm.vertices[vi].co
            uv[li].uv = (0.5 + (c.x - H[0]) / 0.2, (c.z - z0) / (z1 - z0))
    for poly in nm.polygons:
        poly.use_smooth = True
    log('beard: faces', len(nm.polygons))
    return o


def strands(size, colr, seed=7, density=1.0):
    """a tile of short hair strands (colour, alpha): full at the bottom (v 0: under the chin), thinning out and breaking
    up toward the top (the cheek line)"""
    rng = np.random.default_rng(seed)
    S = size
    acc = np.zeros((S, S), np.float32)
    shade = np.zeros((S, S), np.float32)
    nstr = int(4200 * density * (S / 256) ** 2)
    for _ in range(nstr):
        y0 = rng.uniform(-0.1, 1.0) * S
        x0 = rng.random() * S
        L = rng.uniform(0.05, 0.11) * S
        ang = math.pi / 2 + rng.normal(0, 0.3)
        curl = rng.normal(0, 0.7)
        v = rng.uniform(0.5, 1.15)
        for t in np.linspace(0, 1, int(L)):
            a = ang + curl * t
            x = int(x0 + math.cos(a) * L * t) % S
            y = int(y0 + math.sin(a) * L * t) % S
            acc[y, x] = 1.0
            shade[y, x] = v * (0.7 + 0.3 * t)
    a = np.clip(T.blur(acc, 1) * 2.4, 0, 1)
    sh = T.blur(shade, 1) / np.maximum(T.blur(acc, 1), 1e-3)
    rows = (np.arange(S) + 0.5) / S
    ramp = np.clip((rows - 0.06) / 0.4, 0, 1)[:, None]
    noise = T.blur(rng.random((S, S)).astype(np.float32), 3)
    noise = (noise - noise.min()) / max(1e-6, noise.max() - noise.min())
    a = a * np.clip(ramp * 1.6 - (1 - ramp) * 0.0 + (noise - 0.5) * 0.9 * (1 - ramp), 0, 1)
    c = T.lin2srgb(T.srgb2lin(np.array(colr, np.float32)) * np.clip(sh, 0.3, 1.3)[..., None])
    return c, a


def pose_rest(rig, sp):
    """from MakeHuman's A pose to the game's rest: each upper arm turned about the figure's forward axis to hang
    arm_out degrees from the vertical"""
    bpy.context.view_layer.objects.active = rig
    for side, sx in (('l', 1), ('r', -1)):
        bone = rig.data.bones['upperarm_' + side]
        v = (bone.tail_local - bone.head_local)
        ang = math.degrees(math.atan2(abs(v.x), -v.z))
        turn = math.radians(ang - sp.get('arm_out', 8))
        R = Matrix.Rotation(sx * turn, 3, 'Y')
        M = bone.matrix_local.to_3x3()
        q = (M.inverted() @ R @ M).to_quaternion()
        pb = rig.pose.bones['upperarm_' + side]
        pb.rotation_mode = 'QUATERNION'
        pb.rotation_quaternion = q
        log('arm', side, 'from', round(ang, 1), 'to', sp.get('arm_out', 8))
        # the legs straight down from the hips (MakeHuman stands with its feet apart: the clips' legs turn from this
        # rest, and the coats' and robes' leg capsules hang from it): each thigh turned so its ankle is under its hip
        th = rig.data.bones['thigh_' + side]
        ft = rig.data.bones['foot_' + side]
        v = ft.head_local - th.head_local
        a = math.atan2(v.x, -v.z)
        R = Matrix.Rotation(a, 3, 'Y') if v.z < 0 else Matrix.Identity(3)
        M = th.matrix_local.to_3x3()
        pt = rig.pose.bones['thigh_' + side]
        pt.rotation_mode = 'QUATERNION'
        pt.rotation_quaternion = (M.inverted() @ R @ M).to_quaternion()
        log('leg', side, 'splay', round(math.degrees(a), 1))
    bpy.context.view_layer.update()


def bake_posed(parts, rig):
    """every part's vertices where the posed skeleton puts them (the shape keys' face targets added back), its
    modifiers dropped (the mask modifiers become deletions), its vertex groups on the game's bone names"""
    dg = bpy.context.evaluated_depsgraph_get()
    for p in parts:
        o = p['obj']
        masks = [(m.vertex_group, m.invert_vertex_group, m.threshold) for m in o.modifiers if m.type == 'MASK']
        for m in o.modifiers:
            if m.type != 'ARMATURE':
                m.show_viewport = False
        dg.update()
        eo = o.evaluated_get(dg)
        me = eo.to_mesh()
        n = len(o.data.vertices)
        assert len(me.vertices) == n, (o.name, len(me.vertices), n)
        co = np.empty(n * 3, np.float32)
        me.vertices.foreach_get('co', co)
        eo.to_mesh_clear()
        co = co.reshape(n, 3)
        mw = np.array(o.matrix_world)
        co = co @ mw[:3, :3].T + mw[:3, 3]
        p['masks'] = masks
        if o.data.shape_keys:
            o.shape_key_clear()
        for m in list(o.modifiers):
            o.modifiers.remove(m)
        o.parent = None
        o.matrix_world = Matrix.Identity(4)
        o.data.vertices.foreach_set('co', co.ravel())
        o.data.update()
        p['co'] = co
    # the joints, posed
    J = {}
    PAR = {}
    for pb in rig.pose.bones:
        f = FINE.get(pb.name)
        if not f or pb.name == 'Root':
            continue
        J[f] = rig.matrix_world @ pb.head
        par = pb.parent
        while par is not None and par.name == 'Root':
            par = par.parent
        PAR[f] = FINE.get(par.name) if par is not None else None
    return J, PAR


def rename_groups(o):
    """vertex groups onto the game's names (two source bones onto one name: their weights added)"""
    for g in list(o.vertex_groups):
        f = FINE.get(g.name)
        if not f or f == g.name:
            continue
        tgt = o.vertex_groups.get(f)
        if tgt is None:
            g.name = f
            continue
        for v in o.data.vertices:
            for x in v.groups:
                if x.group == g.index and x.weight > 0:
                    tgt.add([v.index], x.weight, 'ADD')
        o.vertex_groups.remove(g)


def add_keys(p):
    o = p['obj']
    D = p.get('deltas')
    if not D:
        return
    o.shape_key_add(name='Basis', from_mix=False)
    for nm in FACE_NAMES:
        k = o.shape_key_add(name=nm, from_mix=False)
        k.data.foreach_set('co', (p['co'] + D[nm]).astype(np.float32).ravel())


def delete_masked(body, masks):
    """the body's vertices under the clothes (MPFB's delete groups) and its helper geometry, removed"""
    me = body.data
    n = len(me.vertices)
    dele = np.zeros(n, bool)
    gi = {g.name: g.index for g in body.vertex_groups}
    for grp, inv, thr in masks:
        if grp not in gi:
            continue
        inside = np.zeros(n, bool)
        for v in me.vertices:
            for x in v.groups:
                if x.group == gi[grp] and x.weight > thr:
                    inside[v.index] = True
        dele |= inside if inv else ~inside
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.verts[i] for i in np.nonzero(dele)[0]], context='VERTS')
    bm.to_mesh(me)
    bm.free()
    log('body: removed', int(dele.sum()), 'of', n, 'vertices (helpers, under the clothes)')


def cull(target, covers, dmax):
    """the faces of target hidden under covers removed: a vertex is covered when a ray out along its normal meets a
    cover within dmax; a face goes when its vertices and all their neighbours are covered (a margin at every opening)"""
    from mathutils.bvhtree import BVHTree
    import bmesh as _bm
    bm = _bm.new()
    for c in covers:
        m = c.data.copy()
        bm.from_mesh(m)
        bpy.data.meshes.remove(m)
    tree = BVHTree.FromBMesh(bm)
    bm.free()
    me = target.data
    n = len(me.vertices)
    cov = np.zeros(n, bool)
    for v in me.vertices:
        nv = v.normal
        hit = tree.ray_cast(v.co + nv * 0.0015, nv, dmax)
        if hit[0] is not None:
            cov[v.index] = True
    nb = [[] for _ in range(n)]
    for e in me.edges:
        a, b = e.vertices
        nb[a].append(b)
        nb[b].append(a)
    er = cov.copy()
    for i in np.nonzero(cov)[0]:
        if not all(cov[j] for j in nb[i]):
            er[i] = False
    bm = _bm.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    gone = [f for f in bm.faces if all(er[v.index] for v in f.verts)]
    _bm.ops.delete(bm, geom=gone, context='FACES_ONLY')
    loose = [v for v in bm.verts if not v.link_faces]
    _bm.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(me)
    bm.free()
    log('cull', target.name, 'faces removed', len(gone))


def decimate_hands(p, share):
    """the hands' dense mesh thinned (MakeHuman's fingers carry more faces than a gameplay camera can show): only the
    vertices mostly on the hand and finger bones collapse, to share of their faces"""
    o = p['obj']
    hand = [g.index for g in o.vertex_groups if g.name.startswith(('hand_', 'thumb_', 'index_', 'middle_', 'ring_', 'pinky_'))]
    w = np.zeros(len(o.data.vertices))
    for v in o.data.vertices:
        for x in v.groups:
            if x.group in hand:
                w[v.index] += x.weight
    g = o.vertex_groups.new(name='DecHands')
    sel = np.nonzero(w > 0.6)[0]
    g.add([int(i) for i in sel], 1.0, 'REPLACE')
    nf = len(o.data.polygons)
    hf = sum(1 for poly in o.data.polygons if all(w[i] > 0.6 for i in poly.vertices))
    ratio = (nf - hf * (1 - share)) / nf
    m = o.modifiers.new('dech', 'DECIMATE')
    m.ratio = ratio
    m.vertex_group = 'DecHands'
    m.vertex_group_factor = 1000.0
    m.use_collapse_triangulate = False
    return m


def decimate(p, ratio):
    """a part made lighter (the teeth, the eyes): its face targets carried over from the nearest original vertex"""
    from mathutils.kdtree import KDTree
    o = p['obj']
    if o.data.shape_keys:
        o.shape_key_clear()
    co0 = p['co']
    kd = KDTree(len(co0))
    for i, c in enumerate(co0):
        kd.insert(c, i)
    kd.balance()
    if ratio == 'hands':
        m = decimate_hands(p, p['hand_share'])
    else:
        m = o.modifiers.new('dec', 'DECIMATE')
        m.ratio = ratio
    nf0 = len(o.data.polygons)
    bpy.context.view_layer.objects.active = o
    with bpy.context.temp_override(object=o, active_object=o):
        bpy.ops.object.modifier_apply(modifier=m.name)
    log('decimate', o.name, nf0, '->', len(o.data.polygons))
    n = len(o.data.vertices)
    co = np.empty(n * 3, np.float32)
    o.data.vertices.foreach_get('co', co)
    co = co.reshape(n, 3)
    idx = np.array([kd.find(c)[1] for c in co])
    if p.get('deltas'):
        p['deltas'] = {k: d[idx] for k, d in p['deltas'].items()}
    p['co'] = co


def apply_xform(objs, s, dz):
    for o in objs:
        o.scale = (s, s, s)
        o.location = (0, 0, 0)
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    for o in objs:
        o.location = (0, 0, dz)
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)


# ── textures ────────────────────────────────────────────────────────────────────────────────
def uv_area(o, faces=None):
    me = o.data
    uv = me.uv_layers['UVMap'].data
    A3 = Auv = 0.0
    for p in me.polygons:
        if faces is not None and p.index not in faces:
            continue
        A3 += p.area
        l = list(p.loop_indices)
        a = uv[l[0]].uv
        for k in range(1, len(l) - 1):
            b, c = uv[l[k]].uv, uv[l[k + 1]].uv
            Auv += abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) / 2
    return A3, max(Auv, 1e-9)


def all_loops(o):
    return list(range(len(o.data.loops)))


def mh_clothes_fill(src_tex, mat, metres_u, metres_v, detail):
    """a MakeHuman garment's own UV square filled with a material at its true size, the garment's painted texture kept
    as light and shade (its folds and seams) by detail"""
    src = T.load(src_tex) if src_tex else None

    def fill(w, h):
        col, nrm, rough, metal, alpha = T.material_tile(mat, w, h, metres_u / T.LIB[mat['lib']]['tile'], metres_v / T.LIB[mat['lib']]['tile'])
        ao = np.ones((h, w), np.float32)
        if src is not None:
            s = T.resize(src[..., :3], w, h)
            L = T.lum(s)
            low = T.blur(L, max(2, w // 64))
            hp = L / np.maximum(low, 1e-3)  # the painted folds and seams, relative to their surroundings
            shade = np.clip(1 + (hp - 1) * detail, 0.35, 1.5)
            col = T.lin2srgb(T.srgb2lin(col) * shade[..., None])
            ao = np.clip(0.55 + 0.45 * (low / max(1e-3, float(np.percentile(low, 90)))), 0, 1) if detail > 0 else ao
            nrm = T.blend_normals(nrm, T.normal_from_height(T.blur(L, 1), 2.5 * detail))
            if src.shape[2] == 4 and mat.get('use_alpha'):
                alpha = T.resize(src[..., 3], w, h)
        return dict(col=col, nrm=nrm, rough=rough, metal=metal, ao=ao, alpha=alpha)
    return fill


def gear_fill(mat, mu, mv, seams=None):
    if mat.get('lib') == 'gem':
        def fill(w, h):
            c = np.zeros((h, w, 3), np.float32) + np.array(mat['tint'], np.float32)
            return dict(col=c, nrm=np.zeros((h, w, 3)) + np.array([0.5, 0.5, 1.0]), rough=np.full((h, w), 0.15), metal=np.zeros((h, w)))
        return fill

    def fill(w, h):
        col, nrm, rough, metal, alpha = T.material_tile(mat, w, h, mu / T.LIB[mat['lib']]['tile'], mv / T.LIB[mat['lib']]['tile'])
        if seams:
            nu, nv, st = seams
            g = np.zeros((h, w), np.float32)
            xs = np.arange(w)
            ys = np.arange(h)
            px = max(1.5, w / max(mu, 1e-3) * 0.0025)  # a seam's half width: 2.5 mm
            for k in range(1, nu):
                g = np.maximum(g, np.clip(1 - np.abs(xs - k * w / nu) / px, 0, 1)[None, :])
            for k in range(1, nv):
                g = np.maximum(g, np.clip(1 - np.abs(ys - k * h / nv) / px, 0, 1)[:, None])
            # stitches beside each seam: short dashes 6 mm apart, 4 mm out
            if st:
                dash = (np.floor(ys / max(1, h / max(mv, 1e-3) * 0.006)) % 2)[:, None]
                for k in range(1, nu):
                    for sgn in (-1, 1):
                        x0 = k * w / nu + sgn * px * 2.2
                        g = np.maximum(g, 0.6 * dash * np.clip(1 - np.abs(xs - x0) / (px * 0.5), 0, 1)[None, :])
            col = col * (1 - 0.45 * g[..., None])
            nrm = T.blend_normals(nrm, T.normal_from_height(-g * 2.0, 1.5))
        return dict(col=col, nrm=nrm, rough=rough, metal=metal)
    return fill


def skin_maps(sp, body, teeth, size, hair=None):
    """the skin: MakeHuman's painted skin at the figure's size, the teeth moved into a free corner of it, the gloves
    painted over the hands' islands in leather, a normal map from the paint's fine light and dark (pores, creases), and
    a roughness that is lower on the lips and the eyes' rims"""
    skin_path = mhmat_tex(mh('skins', sp['skin'], sp['skin'] + '.mhmat'))
    col = T.resize(T.load(skin_path)[..., :3], size)
    if sp.get('skin_tint'):
        lin = T.srgb2lin(col)
        m = lin.reshape(-1, 3)
        l = T.lum(m)
        sel = m[(l > 0.05) & (l < 0.9)].mean(0)
        col = T.lin2srgb(lin * (T.srgb2lin(np.array(sp['skin_tint'], np.float32)) / np.maximum(sel, 1e-4)) ** 1.0)
    if sp.get('skin_sat') is not None:
        L = T.lum(col)[..., None]
        col = np.clip(L + (col - L) * sp['skin_sat'], 0, 1)
    L = T.lum(col)
    hp = L - T.blur(L, max(2, size // 256))
    nrm = T.normal_from_height(hp * 10, sp.get('skin_bump', 0.8))
    # skin roughness: 0.55, oilier (lower) where the paint is redder and darker (lips), never shiny
    red = np.clip((col[..., 0] - col[..., 1]) * 3, 0, 1)
    rough = np.clip(0.64 - 0.1 * red + hp * 0.6, 0.45, 0.8)
    orm = np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], -1)
    # the teeth into the bottom-left free square of the MakeHuman layout (left of the hands, under the legs' islands)
    tex = mhmat_tex(find_mhmat(mh('teeth', 'teeth_base', 'teeth_base.mhclo')))
    tw = size // 16
    x0, y0 = int(size * 0.005), int(size * 0.62)
    if teeth is not None:
        tt = T.resize(T.load(tex)[..., :3], tw)
        col[y0:y0 + tw, x0:x0 + tw] = tt
        nrm[y0:y0 + tw, x0:x0 + tw] = [0.5, 0.5, 1.0]
        orm[y0:y0 + tw, x0:x0 + tw] = [1.0, 0.3, 0.0]
        uv = teeth.data.uv_layers['UVMap'].data
        for l in range(len(teeth.data.loops)):
            u, v = uv[l].uv
            uv[l].uv = ((x0 + u * tw) / size, 1 - (y0 + (1 - v) * tw) / size)
    if hair is not None and sp.get('hair'):
        paint_scalp(sp, body, hair, col, size)
    glove_faces = set()
    if sp.get('gloves'):
        glove_faces = paint_gloves(sp, body, col, nrm, orm, size)
    return col, nrm, orm, glove_faces


def paint_scalp(sp, body, hair, col, size):
    """the scalp under the hair painted the hair's colour, darker (the gaps between the cards and the hairline show
    hair, not bare skin)"""
    from mathutils.bvhtree import BVHTree
    bm = bmesh.new()
    bm.from_mesh(hair.data)
    tree = BVHTree.FromBMesh(bm)
    bm.free()
    me = body.data
    under = np.zeros(len(me.vertices), bool)
    for v in me.vertices:
        if v.co.z < 1.2:
            continue
        if tree.ray_cast(v.co + v.normal * 0.001, v.normal, 0.07)[0] is not None:
            under[v.index] = True
    mask = np.zeros((size, size), np.float32)
    uv = me.uv_layers['UVMap'].data
    n = 0
    for p in me.polygons:
        if not all(under[i] for i in p.vertices):
            continue
        n += 1
        l = list(p.loop_indices)
        pts = [(uv[i].uv.x * size, (1 - uv[i].uv.y) * size) for i in l]
        for k in range(1, len(pts) - 1):
            tri(mask, pts[0], pts[k], pts[k + 1])
    mask = np.clip(T.blur(mask, max(3, size // 128)) * 2.0, 0, 1) * 0.94
    hc = T.lin2srgb(T.srgb2lin(np.array(sp['hair']['color'], np.float32)) * 0.45)
    L = T.lum(col)
    shade = np.clip(L / max(1e-3, float(np.median(L))), 0.7, 1.3)[..., None]
    col[:] = col * (1 - mask[..., None]) + np.clip(hc * shade, 0, 1) * mask[..., None]
    log('scalp: faces', n)


def paint_gloves(sp, body, col, nrm, orm, size):
    """gloves: the hands' faces (mostly weighted to the hands and fingers, up past the wrist by cuff) painted leather in
    the skin's own UV islands"""
    me = body.data
    hand_groups = {g.index for g in body.vertex_groups if g.name.startswith(('Hand', 'Thumb', 'Index', 'Middle', 'Ring', 'Pinky'))}
    la = {g.index for g in body.vertex_groups if g.name.startswith('LowerArm')}
    hw = np.zeros(len(me.vertices))
    aw = np.zeros(len(me.vertices))
    for v in me.vertices:
        for x in v.groups:
            if x.group in hand_groups:
                hw[v.index] += x.weight
            elif x.group in la:
                aw[v.index] += x.weight
    faces = set()
    for p in me.polygons:
        if np.mean([hw[i] for i in p.vertices]) > 0.5 - sp.get('glove_cuff', 0.0):
            faces.add(p.index)
    # rasterize those faces' UV triangles into a mask
    mask = np.zeros((size, size), np.float32)
    uv = me.uv_layers['UVMap'].data
    for fi in faces:
        p = me.polygons[fi]
        l = list(p.loop_indices)
        pts = [(uv[i].uv.x * size, (1 - uv[i].uv.y) * size) for i in l]
        for k in range(1, len(pts) - 1):
            tri(mask, pts[0], pts[k], pts[k + 1])
    mask = np.clip(T.blur(mask, 2) * 1.5, 0, 1)
    A3, Auv = uv_area(body, faces)
    metres = math.sqrt(A3 / Auv)
    mat = sp['gloves']
    c, n, r, m, a = T.material_tile(mat, size, size, metres / T.LIB[mat['lib']]['tile'], metres / T.LIB[mat['lib']]['tile'])
    L = T.lum(col)
    shade = np.clip(L / max(1e-3, float(np.percentile(L[mask > 0.5], 60))) if (mask > 0.5).any() else 1, 0.6, 1.2)
    c = T.lin2srgb(T.srgb2lin(c) * shade[..., None])
    k = mask[..., None]
    col[:] = col * (1 - k) + c * k
    nrm[:] = nrm * (1 - k) + n * k
    orm[..., 1] = orm[..., 1] * (1 - mask) + r * mask
    log('gloves: faces', len(faces))
    return faces


def tri(img, a, b, c):
    """fill a triangle in a mask"""
    xs = [a[0], b[0], c[0]]
    ys = [a[1], b[1], c[1]]
    x0, x1 = max(0, int(min(xs))), min(img.shape[1] - 1, int(max(xs)) + 1)
    y0, y1 = max(0, int(min(ys))), min(img.shape[0] - 1, int(max(ys)) + 1)
    if x1 < x0 or y1 < y0:
        return
    X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
    d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(d) < 1e-9:
        return
    l1 = ((b[1] - c[1]) * (X - c[0]) + (c[0] - b[0]) * (Y - c[1])) / d
    l2 = ((c[1] - a[1]) * (X - c[0]) + (a[0] - c[0]) * (Y - c[1])) / d
    l3 = 1 - l1 - l2
    e = -0.02
    img[y0:y1 + 1, x0:x1 + 1][(l1 >= e) & (l2 >= e) & (l3 >= e)] = 1


def eye_maps(sp, size=512):
    """MakeHuman's eye texture in the figure's colour (the irises are the saturated discs), a glow over them for the
    foes whose eyes burn"""
    path = mh('eyes', 'materials', sp.get('eye_tex', 'brown') + '_eye.png')
    a = T.resize(T.load(path), size)
    rgb = a[..., :3]
    mx, mn = rgb.max(-1), rgb.min(-1)
    sat = (mx - mn) / np.maximum(mx, 1e-3)
    iris = np.clip((sat - 0.18) / 0.1, 0, 1) * (a[..., 3] > 0.5)
    iris = np.clip(T.blur(iris, 2) * 1.4, 0, 1)
    if sp.get('iris'):
        L = T.lum(rgb)[..., None]
        ref = max(1e-3, float(L[iris > 0.5].mean())) if (iris > 0.5).any() else 0.3
        tint = np.clip(np.array(sp['iris'], np.float32) * (L / ref) ** 0.9, 0, 1)
        rgb = rgb * (1 - iris[..., None]) + tint * iris[..., None]
    h, w = rgb.shape[:2]
    nrm = np.zeros((h, w, 3)) + np.array([0.5, 0.5, 1.0])
    orm = np.stack([np.ones((h, w)), np.full((h, w), 0.25), np.zeros((h, w))], -1)
    e = None
    if sp.get('glow_eyes'):
        e = np.clip(iris[..., None] * np.array(sp['glow_eyes']), 0, 1)
    return rgb, nrm, orm, e


def drop_cornea(p):
    """the eyes' clear shell (transparent in MakeHuman's texture) removed: an opaque shell would hide the iris"""
    o = p['obj']
    path = mh('eyes', 'materials', 'brown_eye.png')
    a = T.load(path)[..., 3]
    H, W = a.shape
    me = o.data
    uv = me.uv_layers['UVMap'].data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    gone = []
    for f in me.polygons:
        us = [uv[l].uv for l in f.loop_indices]
        u = sum(x.x for x in us) / len(us)
        v = sum(x.y for x in us) / len(us)
        if a[min(H - 1, int((1 - v) * H)), min(W - 1, int(u * W))] < 0.5:
            gone.append(bm.faces[f.index])
    bmesh.ops.delete(bm, geom=gone, context='FACES')
    bm.to_mesh(me)
    bm.free()
    log('eyes: cornea faces removed', len(gone))


def hair_atlas(sp, items, size):
    """the hair, the brows and the lashes in one alpha-tested set, each coloured from its own painted value: the hair
    three quarters of the square, the brows and the lashes a quarter each in the strip beside it"""
    S = size
    col = np.zeros((S, S, 3), np.float32)
    nrm = np.zeros((S, S, 3), np.float32) + np.array([0.5, 0.5, 1.0], np.float32)
    orm = np.zeros((S, S, 3), np.float32) + np.array([1.0, 0.6, 0.0], np.float32)
    al = np.zeros((S, S), np.float32)
    big, small = S * 3 // 4, S // 4
    rects = {'hair': (0, 0, big), 'brows': (big, 0, small), 'lashes': (big, small, small), 'beard': (big, 2 * small, small)}
    for p in items:
        o, role = p['obj'], p['role']
        x, y, w = rects[role]
        if role == 'beard':
            colr = np.array(sp.get('beard_color', sp.get('hair', {}).get('color', (0.12, 0.08, 0.05))), np.float32)
            c, a = strands(w, colr, density=sp['beard'].get('density', 1.0))
            col[y:y + w, x:x + w] = c
            al[y:y + w, x:x + w] = a
            orm[y:y + w, x:x + w, 1] = 0.6
            uv = o.data.uv_layers['UVMap'].data
            for l in range(len(o.data.loops)):
                u, v_ = uv[l].uv
                u, v_ = min(max(u, 0.01), 0.99), min(max(v_, 0.01), 0.99)
                uv[l].uv = ((x + u * w) / S, 1 - (y + (1 - v_) * w) / S)
            continue
        src = T.load(mhmat_tex(find_mhmat(p['mhclo'])))
        if role == 'hair':
            colr = np.array(sp['hair']['color'], np.float32)
        elif role == 'brows':
            colr = np.array(sp.get('brow_color', sp.get('hair', {}).get('color', (0.12, 0.08, 0.05))), np.float32)
        else:
            colr = np.array((0.05, 0.035, 0.03), np.float32)
        s_ = T.resize(src, w, w)
        L = T.lum(s_[..., :3])
        a = s_[..., 3]
        if role == 'hair':
            ref = max(1e-3, float(np.percentile(L[a > 0.5], 70))) if (a > 0.5).any() else 0.5
            v = np.clip(L / ref, 0, 1.5) ** 1.2
        else:  # the brows and lashes are painted black: their strands are their alpha
            v = np.ones_like(L)
        c = T.lin2srgb(T.srgb2lin(colr) * v[..., None])
        # the colour runs out past the strands (alpha-tested edges and mip levels pick up no dark fringe)
        wgt = T.blur(a, 3) + 1e-4
        bleed = np.stack([T.blur(c[..., k] * a, 3) / wgt for k in range(3)], -1)
        c = c * a[..., None] + bleed * (1 - a[..., None])
        col[y:y + w, x:x + w] = c
        nrm[y:y + w, x:x + w] = T.normal_from_height(T.blur(L, 1), 3.0) if role == 'hair' else [0.5, 0.5, 1.0]
        orm[y:y + w, x:x + w, 1] = 0.5 if role == 'hair' else 0.75
        al[y:y + w, x:x + w] = a
        uv = o.data.uv_layers['UVMap'].data
        for l in range(len(o.data.loops)):
            u, v_ = uv[l].uv
            uv[l].uv = ((x + u * w) / S, 1 - (y + (1 - v_) * w) / S)
    return dict(col=col, nrm=nrm, orm=orm, alpha=al)


def gear_atlas(sp, clothes, gear, size):
    """the costume: the MakeHuman garments (their own UV squares, refilled with their material) and the generated
    pieces (their grid UVs at their real size), one square set of maps"""
    at = T.Atlas(size)
    for p in clothes:
        o, c = p['obj'], p['spec']
        mat = S.MATS[c['mat']] if isinstance(c['mat'], str) else c['mat']
        A3, Auv = uv_area(o)
        side = math.sqrt(A3 / Auv)
        src = mhmat_tex(find_mhmat(p['mhclo']))
        at.add(dict(w_m=side, h_m=side, weight=c.get('weight', 1.0), fill=mh_clothes_fill(src, mat, side, side, c.get('detail', 0.5)), uvs=[(o.data, all_loops(o))]))
    for o in gear:
        mat = S.MATS[o['_mat']]
        mu, mv = o['_uvsize']
        # very long thin strips (rims) laid out folded into a squarer block would cost seams; they keep their aspect
        at.add(dict(w_m=mu, h_m=mv, weight=1.0, fill=gear_fill(mat, mu, mv, tuple(o['_seams']) if '_seams' in o else None), uvs=[(o.data, all_loops(o))]))
    return at.build()


# ── the dump ────────────────────────────────────────────────────────────────────────────────
def vertex_normals(me, co):
    tmp = me.copy()
    tmp.vertices.foreach_set('co', co.astype(np.float32).ravel())
    tmp.update()
    n = np.empty(len(tmp.vertices) * 3, np.float32)
    tmp.vertex_normals.foreach_get('vector', n)
    bpy.data.meshes.remove(tmp)
    return n.reshape(-1, 3)


def dump(o, sp, J, PAR, bones, mats):
    """the joined figure: each triangle into a group by (node, material); a face node holds the triangles that the face
    targets move (and one ring round them), with the targets"""
    me = o.data
    me.calc_loop_triangles()
    n = len(me.vertices)
    base = np.empty(n * 3, np.float32)
    me.vertices.foreach_get('co', base)
    base = base.reshape(n, 3)
    keys = {}
    if me.shape_keys:
        for nm in FACE_NAMES:
            kb = me.shape_keys.key_blocks.get(nm)
            if kb is None:
                continue
            a = np.empty(n * 3, np.float32)
            kb.data.foreach_get('co', a)
            keys[nm] = a.reshape(n, 3) - base
    moving = np.zeros(n, bool)
    for d in keys.values():
        moving |= np.linalg.norm(d, axis=1) > 2e-5
    # one ring out: the border of the face node never moves (its copy in the body node has no targets)
    ring = moving.copy()
    for p in me.polygons:
        if moving[list(p.vertices)].any():
            ring[list(p.vertices)] = True
    vn0 = vertex_normals(me, base)
    kn = {nm: vertex_normals(me, base + d) - vn0 for nm, d in keys.items()}
    # weights onto the bone list
    bi = {b: i for i, b in enumerate(bones)}
    W = np.zeros((n, len(bones)), np.float32)
    gmap = {g.index: bi.get(g.name) for g in o.vertex_groups}
    for v in me.vertices:
        for x in v.groups:
            b = gmap.get(x.group)
            if b is not None:
                W[v.index, b] += x.weight
    order = np.argsort(-W, 1)[:, :4]
    top = np.take_along_axis(W, order, 1)
    top /= np.maximum(top.sum(1, keepdims=True), 1e-9)
    missing = int((W.sum(1) < 1e-6).sum())
    if missing:
        log('WARNING: vertices with no weight', missing)
    cn = me.corner_normals
    uvd = me.uv_layers['UVMap'].data
    groups = {}
    for t in me.loop_triangles:
        mi = mats[t.material_index]
        node = mi['node']
        if node == 'Body' and ring[list(t.vertices)].any() and keys:
            node = 'Face'
        key = (node, mi['key'])
        g = groups.setdefault(key, {'info': mi, 'node': node, 'map': {}, 'vi': [], 'li': [], 'idx': []})
        for li, vi in zip(t.loops, t.vertices):
            u, v = uvd[li].uv
            nx, ny, nz = cn[li].vector
            k = (vi, round(u, 5), round(v, 5), round(nx, 3), round(ny, 3), round(nz, 3))
            j = g['map'].get(k)
            if j is None:
                j = len(g['vi'])
                g['map'][k] = j
                g['vi'].append(vi)
                g['li'].append(li)
            g['idx'].append(j)
    G3 = lambda a: np.stack([a[:, 0], a[:, 2], -a[:, 1]], 1)
    blobs, meta, off = [], [], 0

    def put(arr, dt):
        nonlocal off
        b = np.ascontiguousarray(arr, dt).tobytes()
        pad = (-len(b)) % 4
        r = [off, int(np.asarray(arr).size)]
        blobs.append(b + b'\0' * pad)
        off += len(b) + pad
        return r
    tris = 0
    for (node, mk), g in groups.items():
        vi = np.array(g['vi'])
        li = np.array(g['li'])
        nrm = np.array([cn[i].vector[:] for i in li], np.float32)
        uv = np.array([uvd[i].uv[:] for i in li], np.float32)
        uv[:, 1] = 1 - uv[:, 1]
        rec = {'key': mk, 'node': node, **{k: v for k, v in g['info'].items() if k not in ('key', 'node')}}
        rec['pos'] = put(G3(base[vi]), np.float32)
        rec['nrm'] = put(G3(nrm), np.float32)
        rec['uv'] = put(uv, np.float32)
        rec['joints'] = put(order[vi].astype(np.uint8), np.uint8)
        rec['weights'] = put(top[vi], np.float32)
        rec['idx'] = put(np.array(g['idx'], np.uint32), np.uint32)
        if node == 'Face':
            rec['targets'] = [{'pos': put(G3(keys[nm][vi]), np.float32), 'nrm': put(G3(kn[nm][vi]), np.float32)} for nm in FACE_NAMES]
        meta.append(rec)
        tris += len(g['idx']) // 3
    with open(os.path.join(ROUT, sp['name'] + '.bin'), 'wb') as f:
        for b in blobs:
            f.write(b)
    G1 = lambda v: [v.x, v.z, -v.y]
    js = {'name': sp['name'], 'bones': bones, 'parents': {b: PAR.get(b) for b in bones}, 'joints': {b: G1(J[b]) for b in bones},
          'groups': meta, 'targetNames': FACE_NAMES if keys else [], 'tris': tris, 'scale': sp['scale'],
          'ankle': (J['FootL'].z + J['FootR'].z) / 2, 'source': sp.get('source', [])}
    with open(os.path.join(ROUT, sp['name'] + '.json'), 'w') as f:
        json.dump(js, f, indent=1)
    log(sp['name'], 'tris', tris, 'groups', [(m['node'], m['key'], m['idx'][1] // 3) for m in meta], 'ankle', round(js['ankle'], 4))


# ── one figure ──────────────────────────────────────────────────────────────────────────────
def build(sp):
    b, rig, parts = make_human(sp)
    face_deltas(b, parts)
    pose_rest(rig, sp)
    J, PAR = bake_posed(parts, rig)
    bpy.data.objects.remove(rig)
    for p in parts:
        if p['role'] == 'eyes':
            drop_cornea(p)
            p['co'] = np.array([v.co[:] for v in p['obj'].data.vertices], np.float32)
        if p['role'] in ('clothes', 'hair') and p['spec'].get('decimate'):
            decimate(p, p['spec']['decimate'])
        if p['role'] == 'body' and sp.get('hands', 0.45) < 1:
            p['hand_share'] = sp.get('hands', 0.45)
            decimate(p, 'hands')
        if p['role'] in sp.get('decimate', {'teeth': 0.35, 'eyes': 0.5}):
            decimate(p, sp.get('decimate', {'teeth': 0.35, 'eyes': 0.5})[p['role']])
        add_keys(p)
        rename_groups(p['obj'])
    delete_masked(b, parts[0]['masks'])
    objs = [p['obj'] for p in parts]
    # the size: the head joint at the kind's height (before its scale), the soles on the ground
    s = sp['head_y'] / J['Head'].z
    apply_xform(objs, s, 0.0)
    zmin = min(min(v.co.z for v in o.data.vertices) for o in objs if o.data.vertices)
    apply_xform(objs, 1.0, -zmin)
    for k in J:
        J[k] = Vector((J[k].x * s, J[k].y * s, J[k].z * s - zmin))
    s2 = sp['head_y'] / J['Head'].z  # (again, about the ground: the soles stay on it)
    apply_xform(objs, s2, 0.0)
    for k in J:
        J[k] = J[k] * s2
    log('head', round(J['Head'].z, 3), 'hips', round(J['Hips'].z, 3), 'ankle', round(J['FootL'].z, 3), 'scale', round(s, 4))
    # the face's landmarks for the pieces worn on it: the eyes' height, the mouth's (from the lips' pucker target, else
    # its usual distance under the eyes)
    eyes_o = next(p['obj'] for p in parts if p['role'] == 'eyes')
    ez = float(np.mean([v.co.z for v in eyes_o.data.vertices]))
    mz = ez - 0.068 * sp['head_y'] / 1.55
    if b.data.shape_keys and 'mouthPucker' in b.data.shape_keys.key_blocks:
        kb = b.data.shape_keys.key_blocks
        base = np.array([d.co[:] for d in kb['Basis'].data])
        dp = np.linalg.norm(np.array([x.co[:] for x in kb['mouthPucker'].data]) - base, axis=1) * (np.abs(base[:, 0]) < 0.025)
        mz = float(base[np.argsort(-dp)[:40], 2].mean())
    J['_eye'], J['_mouth'] = Vector((0, 0, ez)), Vector((0, 0, mz))
    # hair on its chains
    BC.FINE_PARENT_SRC.update(PAR)
    sp['_hair_bones'] = []
    if sp.get('beard'):
        bo = make_beard(sp, b, J, next(p['obj'] for p in parts if p['role'] == 'eyes'))
        bo.vertex_groups.new(name='HairSrc').add(range(len(bo.data.vertices)), 1.0, 'REPLACE')
        if sp.get('beard_chains'):
            BC.swing_chains(bo, J, sp, 'beard_chains', 'HairSrc', 'Head')
        parts.append(dict(obj=bo, role='beard'))
        objs.append(bo)
    hair = [p for p in parts if p['role'] == 'hair']
    for p in hair:
        p['obj'].vertex_groups.new(name='HairSrc').add(range(len(p['obj'].data.vertices)), 1.0, 'REPLACE')
        if sp.get('hair_chains'):
            BC.swing_chains(p['obj'], J, sp, 'hair_chains', 'HairSrc', 'Head')
    # the generated pieces, each over what is on already
    under = [p['obj'] for p in parts if p['role'] in ('body', 'clothes')]
    bones = list(dict.fromkeys(FINE.values()))
    gear = []
    for i, g in enumerate(sp.get('gear', [])):
        surf = G.Surface(under + gear, bones)
        if g['kind'] == 'helm':
            made = G.helm(surf, J, g, 'gear%d_helm' % i, None)
        elif g['kind'] == 'crown':
            eyes = next(p['obj'] for p in parts if p['role'] == 'eyes')
            zb = max(v.co.z for v in eyes.data.vertices) + g.get('above', 0.03)
            made = G.crown(surf, J, g, 'gear%d_crown' % i, zb)
        else:
            made = G.MAKERS[g['kind']](surf, J, g, 'gear%d_%s' % (i, g['kind']))
        gear += made
        log('gear', g['kind'], sum(len(o.data.polygons) for o in made), 'faces')
    # the generated pieces made lighter where the budget asks (the foes: up to eight on screen)
    if sp.get('gear_decimate'):
        for o in gear:
            if o.get('_part') == 'skirt' or len(o.data.polygons) < 120:
                continue
            m = o.modifiers.new('dec', 'DECIMATE')
            m.ratio = sp['gear_decimate']
            bpy.context.view_layer.objects.active = o
            with bpy.context.temp_override(object=o, active_object=o):
                bpy.ops.object.modifier_apply(modifier='dec')
    # what the layers hide: the body under the clothes and the pieces, each garment under what is worn over it
    clothes_o = [p['obj'] for p in parts if p['role'] == 'clothes']
    cull(b, clothes_o + [o for o in gear if o.get('_part') != 'mask'], sp.get('cull_body', 0.06))
    for i, c in enumerate(clothes_o):
        over = [x for x in clothes_o if x is not c and x.name.split('.')[-1] in sp.get('over', {}).get(c.name.split('.')[-1], [])] + gear
        if over:
            cull(c, over, sp.get('cull_clothes', 0.04))
    if sp.get('body_decimate') and not sp.get('face', True):
        decimate(parts[0], sp['body_decimate'])
    if any(g['kind'] == 'skirt' for g in sp.get('gear', [])) and sp.get('skirt_chains'):
        sk = [o for o in gear if 'SkirtSrc' in o.vertex_groups]
        bpy.ops.object.select_all(action='DESELECT')
        for o in sk:
            o.select_set(True)
        bpy.context.view_layer.objects.active = sk[0]
        if len(sk) > 1:
            bpy.ops.object.join()
        BC.swing_chains(sk[0], J, sp, 'skirt_chains', 'SkirtSrc', 'Hips')
        gear = [o for o in gear if o.name in bpy.data.objects]
    for hb in sp['_hair_bones']:  # (swing_chains put each chain's joints into J)
        if hb not in bones:
            bones.append(hb)
        PAR[hb] = BC.FINE_PARENT_SRC[hb]
    # textures and materials
    name = sp['name']
    big = sp.get('tex', 1024)
    body = b
    teeth = next((p['obj'] for p in parts if p['role'] == 'teeth'), None)
    hair_o = next((p['obj'] for p in parts if p['role'] == 'hair'), None)
    col, nrm, orm, glove_faces = skin_maps(sp, body, teeth, big, hair_o)
    T.save(col, os.path.join(TEX, f'{name}_skin_c.png'))
    T.save(nrm, os.path.join(TEX, f'{name}_skin_n.png'))
    T.save(orm, os.path.join(TEX, f'{name}_skin_orm.png'))
    ec, en, eo, ee = eye_maps(sp)
    T.save(ec, os.path.join(TEX, f'{name}_eye_c.png'))
    T.save(en, os.path.join(TEX, f'{name}_eye_n.png'))
    T.save(eo, os.path.join(TEX, f'{name}_eye_orm.png'))
    if ee is not None:
        T.save(ee, os.path.join(TEX, f'{name}_eye_e.png'))
    hp = [p for p in parts if p['role'] in ('hair', 'brows', 'lashes', 'beard')]
    if hp:
        H = hair_atlas(sp, hp, sp.get('hair_tex', big // 2))
        T.save(np.concatenate([H['col'], H['alpha'][..., None]], -1), os.path.join(TEX, f'{name}_hair_c.png'), alpha=True)
        T.save(H['nrm'], os.path.join(TEX, f'{name}_hair_n.png'))
        T.save(H['orm'], os.path.join(TEX, f'{name}_hair_orm.png'))
    clothes = [p for p in parts if p['role'] == 'clothes']
    if clothes or gear:
        A = gear_atlas(sp, clothes, gear, sp.get('gear_tex', big))
        T.save(A['col'], os.path.join(TEX, f'{name}_gear_c.png'))
        T.save(A['nrm'], os.path.join(TEX, f'{name}_gear_n.png'))
        T.save(A['orm'], os.path.join(TEX, f'{name}_gear_orm.png'))
    # every part onto one mesh, its faces on their material
    MATS = []
    mindex = {}

    def mat_of(key, info):
        if key not in mindex:
            mindex[key] = len(MATS)
            MATS.append(dict(key=key, **info))
            bpy.data.materials.new(key)
        return mindex[key]

    def set_mat(o, key, info, faces=None):
        i = mat_of(key, info)
        m = bpy.data.materials[key]
        if m.name not in o.data.materials:
            o.data.materials.append(m)
        slot = list(o.data.materials).index(m)
        for p in o.data.polygons:
            if faces is None or p.index in faces:
                p.material_index = slot
    for o in objs + gear:
        o.data.materials.clear()
    skin_info = dict(cls='skin', set=f'{name}_skin', node='Body')
    set_mat(b, 'skin', skin_info)
    if glove_faces:
        set_mat(b, 'glove', dict(cls='leather', set=f'{name}_skin', node='Body'), glove_faces)
    for p in parts:
        o = p['obj']
        r = p['role']
        if r == 'teeth':
            set_mat(o, 'skin', skin_info)
        elif r == 'eyes':
            set_mat(o, 'eye', dict(cls='eye', set=f'{name}_eye', node='Body', **({'glow': sp['glow_eyes']} if sp.get('glow_eyes') else {})))
        elif r in ('hair', 'brows', 'lashes', 'beard'):
            set_mat(o, 'hair', dict(cls='hair', set=f'{name}_hair', node='Hair' if r == 'hair' else 'Body', alpha=True))
        elif r == 'clothes':
            m = S.MATS[p['spec']['mat']] if isinstance(p['spec']['mat'], str) else p['spec']['mat']
            k = {'cloth': 'outfit', 'leather': 'leather', 'metal': 'metal'}[T.LIB[m['lib']]['cls']]
            set_mat(o, k, dict(cls=k, set=f'{name}_gear', node='Body'))
    for o in gear:
        m = S.MATS[o['_mat']]
        k = 'gem' if m['lib'] == 'gem' else {'cloth': 'outfit', 'leather': 'leather', 'metal': 'metal'}[T.LIB[m['lib']]['cls']]
        if o.get('_part') == 'skirt' and k == 'outfit':
            k = 'robe'  # (tools/chars/robe-front.mjs finds a robe's cloth by its material's name)
        set_mat(o, k, dict(cls=k, set=f'{name}_gear', node='Body', **({'glow': m['glow']} if m.get('glow') else {})))
    # a figure's mesh: one object (the shape keys merge by name)
    bpy.ops.object.select_all(action='DESELECT')
    allo = [o for o in objs + gear if o.name in bpy.data.objects]
    for o in allo:
        o.select_set(True)
    bpy.context.view_layer.objects.active = b
    bpy.ops.object.join()
    fig = bpy.context.view_layer.objects.active
    # materials by name after the join
    mats = []
    for m in fig.data.materials:
        mats.append(MATS[mindex[m.name]])
    bones_out = [x for x in bones if x in J and not x.startswith('_')]
    dump(fig, sp, J, PAR, bones_out, mats)
    if os.environ.get('REAL_BLEND'):
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROUT, name + '.blend'))


if __name__ == '__main__':
    sp = next(s for s in S.SPECS if s['name'] == NAME)
    log('building', NAME)
    build(sp)
    log('done', NAME)
