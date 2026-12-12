# The realistic cast's generated costume pieces (real_cast.py): leather and plate made in the script on the figure as it
# stands, each fitted to what it is worn over by casting rays at the layer beneath (the body and the clothes already on),
# so a jerkin sits over the tunic, a greave over the boot. Each piece is a shell with a thickness, bevelled edges, a
# rolled rim and rivets where plate has them, with a grid UV in real proportions (real_tex.py tiles its material at
# its true size), skinned by the weights of the surface under it. Blender axes: z up, the figure faces -y, its left +x.
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

V = Vector


def log(*a):
    print('[real]', *a, flush=True)


def sstep(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


class Surface:
    """the layer pieces are fitted over: every mesh so far, its vertex weights by bone (FINE names), and ray casting
    restricted to the faces whose vertices belong mostly to a set of bones"""

    def __init__(self, objs, bones):
        self.bones = bones
        self.bi = {b: i for i, b in enumerate(bones)}
        P, F, W = [], [], []
        off = 0
        for o in objs:
            me = o.data
            n = len(me.vertices)
            co = np.empty(n * 3, np.float32)
            me.vertices.foreach_get('co', co)
            P.append(co.reshape(n, 3))
            w = np.zeros((n, len(bones)), np.float32)
            gi = {g.index: self.bi.get(g.name) for g in o.vertex_groups}
            for v in me.vertices:
                for g in v.groups:
                    b = gi.get(g.group)
                    if b is not None:
                        w[v.index, b] += g.weight
            W.append(w)
            for p in me.polygons:
                F.append([off + i for i in p.vertices])
            off += n
        self.P = np.concatenate(P).astype(np.float64)
        self.W = np.concatenate(W)
        s = self.W.sum(1, keepdims=True)
        self.W = self.W / np.maximum(s, 1e-9)
        self.F = F
        self.dom = np.argmax(self.W, 1)
        self.trees = {}

    def tree(self, bones):
        key = tuple(sorted(bones))
        if key in self.trees:
            return self.trees[key]
        ok = np.zeros(len(self.bones), bool)
        for b in bones:
            ok[self.bi[b]] = True
        vok = ok[self.dom]
        faces = [f for f in self.F if all(vok[i] for i in f)]
        t = BVHTree.FromPolygons([V(p) for p in self.P], faces, all_triangles=False)
        self.trees[key] = (t, faces)
        return self.trees[key]

    def weights_at(self, co, bones):
        """the interpolated bone weights of the surface nearest co (among the faces of bones)"""
        t, faces = self.tree(bones)
        loc, nrm, fi, d = t.find_nearest(co)
        if fi is None:
            return None
        f = faces[fi]
        P = self.P[f]
        dd = np.linalg.norm(P - np.array(loc), axis=1)
        w = 1 / np.maximum(dd, 1e-5)
        w /= w.sum()
        return (self.W[f] * w[:, None]).sum(0)


def ray_radius(tree, c, r, far=0.6):
    """the outermost surface along the ray from c out along r: its distance from c (None: nothing there)"""
    o = c + r * far
    loc, nrm, fi, d = tree.ray_cast(o, -r, far * 1.5)
    if loc is None:
        return None
    return (loc - c).dot(r)


def smooth_grid(R, iters, closed_u, keep=None):
    R = R.copy()
    for _ in range(iters):
        A = R.copy()
        if closed_u:
            A = (np.roll(R, 1, 1) + np.roll(R, -1, 1) + 2 * R) / 4
        else:
            A[:, 1:-1] = (R[:, :-2] + R[:, 2:] + 2 * R[:, 1:-1]) / 4
        B = A.copy()
        B[1:-1] = (A[:-2] + A[2:] + 2 * A[1:-1]) / 4
        R = B
        if keep is not None:
            R = np.maximum(R, keep)
    return R


def frame(d, front=V((0, -1, 0))):
    """axes round direction d: f (toward the front), s (toward the figure's left, +x), d"""
    d = d.normalized()
    f = front - d * front.dot(d)
    if f.length < 1e-4:
        f = V((0, 0, 1)) - d * d.z
    f.normalize()
    s = d.cross(f)
    if s.x < 0 and abs(s.x) > 0.3:
        s = -s
    return f, s, d


def tube_shell(surf, bones, centers, angles, offset, smooth=3, min_gap=None, closed=None, radius_fn=None, ax=None):
    """a shell round a run of centres (the axis, bottom to top or along a limb): rings of rays at angles (radians, 0 the
    front, + toward the figure's left round to the back) cast inward at the surface of bones, each ring pushed out by
    offset (a number or a function of the ring's t), the radii smoothed. Returns the grid (rings x segs) of points and
    radii, and whether it closes round."""
    tree, _ = surf.tree(bones)
    n, m = len(centers), len(angles)
    closed = closed if closed is not None else abs((angles[-1] - angles[0]) - 2 * math.pi) < 1e-6
    if closed:
        angles = angles[:-1]
        m -= 1
    R = np.full((n, m), np.nan)
    dirs = []
    for i, c in enumerate(centers):
        d = (centers[min(i + 1, n - 1)] - centers[max(i - 1, 0)]) if ax is None else ax
        f, s, dd = frame(d)
        row = []
        for j, a in enumerate(angles):
            r = f * math.cos(a) + s * math.sin(a)
            row.append(r)
            h = ray_radius(tree, c, r)
            if h is not None and h > 0:
                R[i, j] = h
        dirs.append(row)
    # holes (a ray that found nothing) filled from the ring, then the column
    for i in range(n):
        row = R[i]
        if np.isnan(row).all():
            continue
        good = ~np.isnan(row)
        idx = np.arange(m)
        R[i] = np.interp(idx, idx[good], row[good], period=m if closed else None)
    for j in range(m):
        col = R[:, j]
        good = ~np.isnan(col)
        if good.any():
            R[:, j] = np.interp(np.arange(n), np.arange(n)[good], col[good])
    raw = R.copy()
    off = np.array([offset(i / max(1, n - 1)) if callable(offset) else offset for i in range(n)])[:, None]
    R = smooth_grid(raw + off, smooth, closed, keep=raw + off * 0.6)
    if radius_fn:
        R = radius_fn(R)
    P = [[centers[i] + dirs[i][j] * R[i, j] for j in range(m)] for i in range(n)]
    return P, closed


def grid_object(name, P, closed, uv_u=None, uv_v=None):
    """a quad grid (rings x segs) as a mesh object with a UV map: u round, v along"""
    n, m = len(P), len(P[0])
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [[bm.verts.new(P[i][j]) for j in range(m)] for i in range(n)]
    uvl = bm.loops.layers.uv.new('UVMap')
    cols = m if closed else m - 1
    for i in range(n - 1):
        for j in range(cols):
            j2 = (j + 1) % m
            f = bm.faces.new((vs[i][j], vs[i][j2], vs[i + 1][j2], vs[i + 1][j]))
            for l, (ii, jj) in zip(f.loops, ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j))):
                l[uvl].uv = (jj / cols, ii / (n - 1))
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    # faces outward: a ray from the centre side of the first ring
    return o


def outward(o, center_fn):
    """flip the faces whose normals point back toward the axis"""
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bad = 0
    for f in bm.faces:
        c = f.calc_center_median()
        if f.normal.dot(c - center_fn(c)) < 0:
            bad += 1
    if bad > len(bm.faces) / 2:
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
    bm.to_mesh(me)
    bm.free()


def boundary_loops(o):
    """the mesh's open edges as ordered point loops (for rims)"""
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    edges = [e for e in bm.edges if e.is_boundary]
    adj = {}
    for e in edges:
        a, b = e.verts
        adj.setdefault(a.index, []).append(b.index)
        adj.setdefault(b.index, []).append(a.index)
    co = {v.index: v.co.copy() for v in bm.verts}
    seen = set()
    loops = []
    for s in list(adj):
        if s in seen:
            continue
        loop = [s]
        seen.add(s)
        prev, cur = None, s
        while True:
            nx = [x for x in adj[cur] if x != prev and x not in seen]
            if not nx:
                break
            prev, cur = cur, nx[0]
            loop.append(cur)
            seen.add(cur)
        closed = s in adj[cur] and len(loop) > 2
        loops.append(([co[i] for i in loop], closed))
    bm.free()
    return loops


def finish(o, thickness, bevel=0.0025, segs=2, flip=False):
    """thickness (inward), the edges bevelled, smooth shading with sharp creases kept"""
    bpy.context.view_layer.objects.active = o
    if thickness:
        m = o.modifiers.new('solid', 'SOLIDIFY')
        m.thickness = thickness
        m.offset = -1 if not flip else 1
        m.use_rim = True
        m.use_even_offset = True
    if bevel:
        b = o.modifiers.new('bevel', 'BEVEL')
        b.width = bevel
        b.segments = segs
        b.limit_method = 'ANGLE'
        b.angle_limit = math.radians(40)
        b.harden_normals = False
    for mod in list(o.modifiers):
        with bpy.context.temp_override(object=o, active_object=o):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in o.data.polygons:
        p.use_smooth = True
    return o


def tube_along(name, pts, radius, closed, sides=6, flat=1.0, up=None):
    """a round (or flattened) tube along a polyline: a rolled rim, a strap, a cord"""
    n = len(pts)
    rings = []
    for i in range(n):
        a = pts[(i - 1) % n] if closed or i > 0 else pts[i]
        b = pts[(i + 1) % n] if closed or i < n - 1 else pts[i]
        t = (b - a)
        if t.length < 1e-6:
            t = V((1, 0, 0))
        t.normalize()
        u = (up or V((0, 0, 1)))
        u = u - t * u.dot(t)
        if u.length < 1e-4:
            u = V((1, 0, 0)) - t * t.x
        u.normalize()
        w = t.cross(u)
        rings.append([pts[i] + (u * math.cos(2 * math.pi * k / sides) * flat + w * math.sin(2 * math.pi * k / sides)) * radius for k in range(sides)])
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    uvl = bm.loops.layers.uv.new('UVMap')
    L = sum((pts[(i + 1) % n] - pts[i]).length for i in range(n if closed else n - 1))
    acc = [0.0]
    for i in range(1, n + (1 if closed else 0)):
        acc.append(acc[-1] + (pts[i % n] - pts[i - 1]).length)
    for i in range(n if closed else n - 1):
        i2 = (i + 1) % n
        for k in range(sides):
            k2 = (k + 1) % sides
            f = bm.faces.new((vs[i][k], vs[i][k2], vs[i2][k2], vs[i2][k]))
            for l, (ii, kk) in zip(f.loops, ((i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k))):
                l[uvl].uv = (kk / sides, acc[ii] / max(L, 1e-6))
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    for p in me.polygons:
        p.use_smooth = True
    o['_uvsize'] = (2 * math.pi * radius, L)
    return o


def rivets(name, pts, normals, r=0.005):
    """small domed rivet heads at points, facing out along normals"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new('UVMap')
    for p, nv in zip(pts, normals):
        nv = nv.normalized()
        f, s, d = frame(nv)
        ring = []
        rings = []
        NS = 5
        for k in range(2):
            phi = (k + 1) / 2 * math.pi / 2
            rings.append([bm.verts.new(p + nv * (r * 0.6 * math.cos(phi)) + (f * math.cos(2 * math.pi * j / NS) + s * math.sin(2 * math.pi * j / NS)) * r * math.sin(phi)) for j in range(NS)])
        top = bm.verts.new(p + nv * r * 0.6)
        for j in range(NS):
            j2 = (j + 1) % NS
            fc = bm.faces.new((top, rings[0][j], rings[0][j2]))
            for l in fc.loops:
                l[uvl].uv = (0.5, 0.5)
            for k in range(1):
                fc = bm.faces.new((rings[k][j], rings[k + 1][j], rings[k + 1][j2], rings[k][j2]))
                for l in fc.loops:
                    l[uvl].uv = (0.5 + 0.4 * math.cos(2 * math.pi * j / NS) * (k + 1) / 2, 0.5 + 0.4 * math.sin(2 * math.pi * j / NS) * (k + 1) / 2)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    for p in me.polygons:
        p.use_smooth = True
    o['_uvsize'] = (0.02, 0.02)
    return o


def along(loop, step):
    """points every step metres along a polyline"""
    pts, closed = loop
    out = []
    L = 0.0
    nxt = step / 2
    seg = list(zip(pts, pts[1:] + ([pts[0]] if closed else [])))
    for a, b in seg:
        l = (b - a).length
        while nxt <= L + l:
            t = (nxt - L) / max(l, 1e-9)
            out.append(a.lerp(b, t))
            nxt += step
        L += l
    return out


def skin(o, surf, bones, rigid=None):
    """vertex weights from the surface under each vertex (rigid: one bone for all, or a function of the point)"""
    for g in list(o.vertex_groups):
        o.vertex_groups.remove(g)
    groups = {}
    for v in o.data.vertices:
        if rigid is not None:
            w = rigid(v.co) if callable(rigid) else rigid if isinstance(rigid, dict) else {rigid: 1.0}
        else:
            ww = surf.weights_at(v.co, bones)
            if ww is None:
                continue
            w = {surf.bones[i]: float(ww[i]) for i in np.nonzero(ww > 0.02)[0]}
        for b, x in w.items():
            if b not in groups:
                groups[b] = o.vertex_groups.new(name=b)
            groups[b].add([v.index], x, 'REPLACE')


def piece(o, mat, size, part='gear'):
    """tag an object: its material key and the metres its UV square covers (u, v)"""
    o['_mat'] = mat
    o['_uvsize'] = tuple(size)
    o['_part'] = part
    return o


def grid_size(P, closed):
    """the metres a grid's UV covers: its mean width round and its length along"""
    n, m = len(P), len(P[0])
    w = np.mean([sum((P[i][(j + 1) % m] - P[i][j]).length for j in range(m if closed else m - 1)) for i in range(n)])
    h = np.mean([sum((P[i + 1][j] - P[i][j]).length for i in range(n - 1)) for j in range(m)])
    return (float(w), float(h))


# ── the pieces ───────────────────────────────────────────────────────────────────────────────
TORSO = ['Hips', 'Spine', 'Spine2', 'Chest', 'Neck', 'ShoulderL', 'ShoulderR']
LEGS = ['Hips', 'UpperLegL', 'UpperLegR', 'LowerLegL', 'LowerLegR']


def angles(a0, a1, n):
    return [a0 + (a1 - a0) * k / (n - 1) for k in range(n)]


def torso_shell(surf, J, g, name):
    """a jerkin, a cuirass, a gambeson: from the hips (or the waist) up to the chest's top, round the torso, open at the
    front above the waist for a jerkin (open: half the opening's angle at the top, degrees)"""
    z0 = J['Hips'].z + g.get('bottom', -0.02)
    z1 = J['Chest'].z + g.get('top', 0.1)
    n = g.get('rings', 14)
    cx = lambda z: V((0, (J['Spine'].y + J['Chest'].y) / 2, z))
    centers = [cx(z0 + (z1 - z0) * i / (n - 1)) for i in range(n)]
    op = math.radians(g.get('open', 0))
    segs = g.get('segs', 30)
    P, closed = tube_shell(surf, TORSO + (['UpperLegL', 'UpperLegR'] if g.get('bottom', 0) < -0.05 else []), centers,
                           angles(op, 2 * math.pi - op, segs + 1) if op else angles(0, 2 * math.pi, segs + 1),
                           lambda t: g.get('offset', 0.012) + g.get('flare', 0.0) * (1 - t) ** 2, smooth=g.get('smooth', 4), ax=V((0, 0, 1)))
    if op and g.get('open_bottom') is not None:
        # the opening narrows toward the waist: columns near the edges pulled toward the front centre below
        pass
    o = grid_object(name, P, closed)
    outward(o, lambda c: V((0, cx(c.z).y, c.z)))
    sz = grid_size(P, closed)
    loops = boundary_loops(o)
    finish(o, g.get('thick', 0.005), bevel=0 if g.get('rim') else g.get('bevel', 0.002))
    out = [piece(o, g['mat'], sz)]
    if g.get('seams'):
        o['_seams'] = [int(x) for x in g['seams']]
    if g.get('rim'):
        for k, lp in enumerate(loops):
            r = tube_along(name + '_rim%d' % k, lp[0], g.get('rim_r', 0.006), lp[1], sides=6, flat=0.7)
            out.append(piece(r, g.get('rim_mat', g['mat']), r['_uvsize']))
            if g.get('rivets'):
                pts = along(lp, g['rivets'])
                nr = [(p - V((0, cx(p.z).y, p.z))).normalized() for p in pts]
                rv = rivets(name + '_rv%d' % k, [p + n * 0.004 for p, n in zip(pts, nr)], nr, g.get('rivet_r', 0.005))
                out.append(piece(rv, g.get('rivet_mat', g.get('rim_mat', g['mat'])), (0.02, 0.02)))
    if g.get('ridge'):
        # a raised ridge down the front of a breastplate
        front = [P[i][0] if not op else None for i in range(len(P))]
        pts = [p + (p - V((0, cx(p.z).y, p.z))).normalized() * 0.002 for p in front if p is not None][len(P) // 4:]
        if len(pts) > 2:
            r = tube_along(name + '_ridge', pts, g['ridge'], False, sides=6, flat=0.5)
            out.append(piece(r, g['mat'], r['_uvsize']))
    for x in out:
        skin(x, surf, TORSO + ['UpperLegL', 'UpperLegR'])
    return out


def belt(surf, J, g, name):
    z = J['Hips'].z + g.get('z', 0.06)
    hgt = g.get('height', 0.05)
    centers = [V((0, J['Hips'].y, z - hgt / 2 + hgt * i / 3)) for i in range(4)]
    P, closed = tube_shell(surf, TORSO + ['UpperLegL', 'UpperLegR'], centers, angles(0, 2 * math.pi, 49), g.get('offset', 0.008), smooth=6, ax=V((0, 0, 1)))
    # a belt is straight: every ring the widest
    for j in range(len(P[0])):
        c = V((0, J['Hips'].y, 0))
        rs = [((P[i][j] - V((0, c.y, P[i][j].z))).length) for i in range(len(P))]
        rmax = max(rs)
        for i in range(len(P)):
            d = P[i][j] - V((0, c.y, P[i][j].z))
            P[i][j] = V((0, c.y, P[i][j].z)) + d.normalized() * rmax
    o = grid_object(name, P, closed)
    outward(o, lambda c: V((0, J['Hips'].y, c.z)))
    sz = grid_size(P, closed)
    finish(o, 0.004, bevel=0.0015)
    out = [piece(o, g['mat'], sz)]
    # the buckle: a bevelled frame at the front
    fr = P[1][0].lerp(P[2][0], 0.5)
    bk = buckle(name + '_buckle', fr + V((0, -0.006, 0)), g.get('buckle', 0.045))
    out.append(piece(bk, g.get('buckle_mat', 'steel'), (0.05, 0.05)))
    for x in out:
        skin(x, surf, TORSO + ['UpperLegL', 'UpperLegR'])
    if g.get('pouch'):
        j = int(len(P[0]) * 0.18)
        p = P[0][j]
        po = box(name + '_pouch', p + (p - V((0, J['Hips'].y, p.z))).normalized() * 0.01 + V((0, 0, -0.04)), (0.08, 0.03, 0.085), bevel=0.01)
        po.rotation_euler = (0, 0, math.atan2(p.x, -(p.y - J['Hips'].y)))
        bpy.context.view_layer.objects.active = po
        with bpy.context.temp_override(object=po, active_object=po, selected_editable_objects=[po]):
            bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
        skin(po, surf, None, rigid={'Hips': 1.0})
        out.append(piece(po, g['mat'], (0.25, 0.25)))
    return out


def box(name, c, size, bevel=0.004):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = V((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
    uvl = bm.loops.layers.uv.new('UVMap')
    for f in bm.faces:
        n = f.normal
        for l in f.loops:
            p = l.vert.co
            if abs(n.z) > 0.5:
                l[uvl].uv = (p.x / max(size) + 0.5, p.y / max(size) + 0.5)
            elif abs(n.x) > 0.5:
                l[uvl].uv = (p.y / max(size) + 0.5, p.z / max(size) + 0.5)
            else:
                l[uvl].uv = (p.x / max(size) + 0.5, p.z / max(size) + 0.5)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    o.location = c
    bpy.context.view_layer.objects.active = o
    finish(o, 0, bevel=bevel, segs=2)
    with bpy.context.temp_override(object=o, active_object=o, selected_editable_objects=[o]):
        bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)
    return o


def buckle(name, c, s):
    pts = [c + V((x, 0, z)) for x, z in ((-s / 2, -s / 2), (s / 2, -s / 2), (s / 2, s / 2), (-s / 2, s / 2))]
    loop = []
    for i in range(4):
        a, b = pts[i], pts[(i + 1) % 4]
        for k in range(4):
            loop.append(a.lerp(b, k / 4))
    return tube_along(name, loop, 0.005, True, sides=6, up=V((0, -1, 0)))


def limb_shell(surf, J, g, name, a, b, bones, t0, t1, ang=(0, 2 * math.pi), segs=16, rings=7):
    A, B = J[a], J[b]
    centers = [A.lerp(B, t0 + (t1 - t0) * i / (rings - 1)) for i in range(rings)]
    P, closed = tube_shell(surf, bones, centers, angles(ang[0], ang[1], segs + 1), lambda t: g.get('offset', 0.006) + g.get('flare', 0.0) * t, smooth=g.get('smooth', 3))
    o = grid_object(name, P, closed)
    outward(o, lambda c: A + (B - A) * max(0.0, min(1.0, (c - A).dot(B - A) / (B - A).length_squared)))
    sz = grid_size(P, closed)
    loops = boundary_loops(o)
    finish(o, g.get('thick', 0.004), bevel=0 if g.get('rim') else g.get('bevel', 0.0015))
    out = [piece(o, g['mat'], sz)]
    if g.get('rim'):
        for k, lp in enumerate(loops):
            r = tube_along(name + '_rim%d' % k, lp[0], g.get('rim_r', 0.005), lp[1], sides=6, flat=0.7)
            out.append(piece(r, g.get('rim_mat', g['mat']), r['_uvsize']))
            if g.get('rivets'):
                pts = along(lp, g['rivets'])
                ctr = lambda p: A + (B - A) * max(0.0, min(1.0, (p - A).dot(B - A) / (B - A).length_squared))
                nr = [(p - ctr(p)).normalized() for p in pts]
                rv = rivets(name + '_rv%d' % k, [p + n * 0.003 for p, n in zip(pts, nr)], nr, g.get('rivet_r', 0.0045))
                out.append(piece(rv, g.get('rivet_mat', g.get('rim_mat', g['mat'])), (0.02, 0.02)))
    for x in out:
        skin(x, surf, bones)
    return out


def bracers(surf, J, g, name):
    out = []
    for sd in g.get('sides', 'LR'):
        out += limb_shell(surf, J, g, name + sd, 'LowerArm' + sd, 'Hand' + sd, ['LowerArm' + sd, 'Hand' + sd, 'UpperArm' + sd], g.get('t0', 0.38), g.get('t1', 0.95))
    return out


def greaves(surf, J, g, name):
    out = []
    for sd in g.get('sides', 'LR'):
        # the front and the sides of the shin, over the boot
        out += limb_shell(surf, J, g, name + sd, 'LowerLeg' + sd, 'Foot' + sd, ['LowerLeg' + sd, 'Foot' + sd], g.get('t0', 0.12), g.get('t1', 0.82),
                          ang=(-math.radians(120), math.radians(120)), segs=14)
    return out


def pauldron(surf, J, g, name, sd):
    """layered plates over the shoulder: a domed cap and lames below it round the outside of the arm"""
    sx = 1 if sd == 'L' else -1
    sh, el = J['UpperArm' + sd], J['LowerArm' + sd]
    arm = (el - sh).normalized()
    size = g.get('size', 1.0)
    bones = ['UpperArm' + sd, 'Shoulder' + sd, 'Chest', 'Spine2', 'Neck']
    out = []
    # the cap: rays from a point inside the shoulder over a dome whose pole leans out and up
    c = sh + V((-sx * 0.01, 0, -0.02))
    pole = V((sx * 0.55, 0, 0.84)).normalized()
    f, s, d = frame(pole, V((0, -1, 0)))
    tree, _ = surf.tree(bones)
    nr, ns = 5, 20
    rmax = math.radians(g.get('spread', 62))
    P = []
    for i in range(nr):
        th = rmax * (i + 0.6) / (nr - 0.4)
        row = []
        for j in range(ns):
            ph = 2 * math.pi * j / ns
            r = (pole * math.cos(th) + (f * math.cos(ph) + s * math.sin(ph)) * math.sin(th)).normalized()
            h = ray_radius(tree, c, r, 0.4)
            row.append(h if h else np.nan)
        P.append(row)
    R = np.array(P, np.float64)
    for i in range(nr):
        good = ~np.isnan(R[i])
        R[i] = np.interp(np.arange(ns), np.arange(ns)[good], R[i][good], period=ns) if good.any() else 0.1
    off = g.get('offset', 0.022) * size
    R = smooth_grid(R + off, 6, True, keep=R + off * 0.7)
    R = np.maximum(R, R.mean() * 0.85)
    grid = []
    for i in range(nr):
        th = rmax * (i + 0.6) / (nr - 0.4)
        grid.append([c + (pole * math.cos(th) + (f * math.cos(2 * math.pi * j / ns) + s * math.sin(2 * math.pi * j / ns)) * math.sin(th)).normalized() * R[i, j] * (1 + 0.04 * (size - 1)) for j in range(ns)])
    # a pole cap of one ring: close the top with a fan
    cap = grid_object(name + '_cap', grid, True)
    me = cap.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    top = bm.verts.new(c + pole * float(R[0].mean()) * 1.02)
    uvl = bm.loops.layers.uv.active
    bm.verts.ensure_lookup_table()
    for j in range(ns):
        fc = bm.faces.new((top, bm.verts[j], bm.verts[(j + 1) % ns]))
        for l in fc.loops:
            l[uvl].uv = (j / ns, 0.0)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    outward(cap, lambda p: c)
    loops = boundary_loops(cap)
    sz = grid_size(grid, True)
    finish(cap, g.get('thick', 0.006), bevel=0)
    out.append(piece(cap, g['mat'], sz))
    for k, lp in enumerate(loops):
        rr = tube_along(name + '_caprim%d' % k, lp[0], g.get('rim_r', 0.007), lp[1], sides=6, flat=0.7)
        out.append(piece(rr, g.get('rim_mat', g['mat']), rr['_uvsize']))
        pts = along(lp, 0.05)
        nrm = [(p - c).normalized() for p in pts]
        rv = rivets(name + '_caprv%d' % k, [p + n * 0.005 for p, n in zip(pts, nrm)], nrm, 0.005)
        out.append(piece(rv, g.get('rim_mat', g['mat']), (0.02, 0.02)))
    # the lames: bands round the outside of the upper arm, each overlapping the one below
    for k in range(g.get('layers', 2)):
        t0 = 0.05 + 0.13 * k
        A = sh + arm * (0.05 + 0.1 * k)
        centers = [sh.lerp(el, t0 + 0.12 * i / 3) for i in range(4)]
        Pk, closed = tube_shell(surf, ['UpperArm' + sd, 'Shoulder' + sd], centers,
                                angles(sx * math.radians(-30), sx * math.radians(210), 15), off * (1.15 - 0.15 * k) + 0.012 * (g.get('layers', 2) - k), smooth=4)
        lo = grid_object(name + '_lame%d' % k, Pk, closed)
        outward(lo, lambda p, A=sh, B=el: A + (B - A) * max(0.0, min(1.0, (p - A).dot(B - A) / (B - A).length_squared)))
        lps = boundary_loops(lo)
        szk = grid_size(Pk, closed)
        finish(lo, g.get('thick', 0.005), bevel=0)
        out.append(piece(lo, g['mat'], szk))
        for q, lp in enumerate(lps):
            rr = tube_along(name + '_lrim%d%d' % (k, q), lp[0], g.get('rim_r', 0.007) * 0.8, lp[1], sides=6, flat=0.7)
            out.append(piece(rr, g.get('rim_mat', g['mat']), rr['_uvsize']))
    for x in out:
        skin(x, surf, bones)
    return out


def pauldrons(surf, J, g, name):
    out = []
    for sd in g.get('sides', 'LR'):
        out += pauldron(surf, J, g, name + sd, sd)
    return out


def helm(surf, J, g, name, head_top):
    """a dome over the skull, open at the face, a rim round its edge with rivets; style: plain, crest, horns, crown"""
    hc = V((J['Head'].x, J['Head'].y + 0.012, J['_eye'].z + 0.012))  # (the skull's middle, at the eyes' height)
    tree, _ = surf.tree(['Head', 'Neck'])
    nr, ns = 10, 32
    R = np.zeros((nr, ns))
    D = []
    # the edge: low at the back (the nape), up at the brow at the front (the face open from the brows down)
    for i in range(nr):
        row = []
        for j in range(ns):
            ph = 2 * math.pi * j / ns  # 0: the front
            fr = 0.5 + 0.5 * math.cos(ph)  # 1 at the front
            th_max = math.radians(g.get('back', 122) - (g.get('back', 122) - g.get('front', 78)) * fr ** 1.2)
            th = th_max * (i + 0.5) / (nr - 0.5)
            r = V((math.sin(th) * math.sin(ph), -math.sin(th) * math.cos(ph), math.cos(th)))
            row.append(r)
            h = ray_radius(tree, hc, r, 0.35)
            R[i, j] = h if h else np.nan
        D.append(row)
    for i in range(nr):
        good = ~np.isnan(R[i])
        R[i] = np.interp(np.arange(ns), np.arange(ns)[good], R[i][good], period=ns)
    off = g.get('offset', 0.014)
    R = smooth_grid(R + off, 5, True, keep=R + off * 0.8)
    grid = [[hc + D[i][j] * R[i, j] * g.get('size', 1.0) for j in range(ns)] for i in range(nr)]
    o = grid_object(name, grid, True)
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    top = bm.verts.new(hc + V((0, 0, 1)) * float(R[0].mean()) * g.get('size', 1.0) * 1.01)
    uvl = bm.loops.layers.uv.active
    bm.verts.ensure_lookup_table()
    for j in range(ns):
        fc = bm.faces.new((top, bm.verts[j], bm.verts[(j + 1) % ns]))
        for l in fc.loops:
            l[uvl].uv = (j / ns, 0.0)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    outward(o, lambda p: hc)
    loops = boundary_loops(o)
    sz = grid_size(grid, True)
    finish(o, g.get('thick', 0.006), bevel=0)
    out = [piece(o, g['mat'], sz)]
    for k, lp in enumerate(loops):
        rr = tube_along(name + '_rim%d' % k, lp[0], g.get('rim_r', 0.008), lp[1], sides=6, flat=0.7)
        out.append(piece(rr, g.get('rim_mat', g['mat']), rr['_uvsize']))
        pts = along(lp, 0.04)
        nrm = [(p - hc).normalized() for p in pts]
        rv = rivets(name + '_rv%d' % k, [p + n * 0.006 for p, n in zip(pts, nrm)], nrm, 0.0055)
        out.append(piece(rv, g.get('rim_mat', g['mat']), (0.02, 0.02)))
    topz = hc.z + float(R[0].mean()) * g.get('size', 1.0)
    style = g.get('style', 'plain')
    if style == 'crest':
        pts = [hc + V((0, -math.cos(a), math.sin(a))) * (float(R[0].mean()) * g.get('size', 1.0) + 0.012) for a in np.linspace(math.radians(35), math.radians(165), 14)]
        cr = tube_along(name + '_crest', pts, 0.022, False, sides=8, flat=0.35, up=V((1, 0, 0)))
        out.append(piece(cr, g.get('crest_mat', g.get('rim_mat', g['mat'])), cr['_uvsize']))
    if style == 'nasal' or g.get('nasal'):
        j0 = 0
        p0 = grid[-1][j0]
        pts = [p0 + V((0, -0.004, 0.02)), p0 + V((0, -0.008, -0.03)), p0 + V((0, -0.006, -0.065))]
        ns_ = tube_along(name + '_nasal', pts, 0.011, False, sides=6, flat=0.35, up=V((0, -1, 0)))
        out.append(piece(ns_, g['mat'], ns_['_uvsize']))
    if style == 'horns':
        for sx in (1, -1):
            # from inside the helm's side, out through it and up
            base = hc + V((sx * 0.06, 0.005, 0.06)) * g.get('size', 1.0)
            pts = []
            L = g.get('horn_len', 0.22)
            for k in range(9):
                t = k / 8
                pts.append(base + V((sx * (0.95 * L * t), 0.04 * t, 0.15 * L * t + 0.9 * L * t * t)))
            r0 = 0.035
            # a tapered horn: rings shrinking to a point
            hn = horn(name + '_horn' + ('L' if sx > 0 else 'R'), pts, r0)
            out.append(piece(hn, g.get('horn_mat', 'leather_old'), hn['_uvsize']))
    for x in out:
        skin(x, surf, None, rigid='Head')
    return out


def horn(name, pts, r0, sides=10):
    n = len(pts)
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new('UVMap')
    rings = []
    for i, p in enumerate(pts):
        t = pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]
        f, s, d = frame(t, V((0, 0, 1)))
        r = r0 * (1 - i / (n - 1)) ** 0.9 + 0.002
        rings.append([bm.verts.new(p + (f * math.cos(2 * math.pi * k / sides) + s * math.sin(2 * math.pi * k / sides)) * r) for k in range(sides)])
    for i in range(n - 1):
        for k in range(sides):
            k2 = (k + 1) % sides
            fc = bm.faces.new((rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]))
            for l, (ii, kk) in zip(fc.loops, ((i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k))):
                l[uvl].uv = (kk / sides, ii / (n - 1))
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    for p in me.polygons:
        p.use_smooth = True
    L = sum((pts[i + 1] - pts[i]).length for i in range(n - 1))
    o['_uvsize'] = (2 * math.pi * r0, L)
    return o


def crown(surf, J, g, name, z_brow):
    """a circlet round the head (or the helm) at the brow with points rising from it, gems set below each point"""
    hc = V((J['Head'].x, J['Head'].y + 0.012, J['_eye'].z + 0.012))
    tree, _ = surf.tree(['Head', 'Neck'] + (['Head'] if False else []))
    ns = 40
    zc = z_brow
    pts = []
    for j in range(ns):
        ph = 2 * math.pi * j / ns
        r = V((math.sin(ph), -math.cos(ph), 0))
        c = V((hc.x, hc.y, zc))
        h = ray_radius(tree, c, r, 0.35) or 0.1
        pts.append((c, r, h))
    Rm = np.array([p[2] for p in pts])
    Rm = smooth_grid(Rm[None, :], 6, True)[0] + g.get('offset', 0.012)
    hgt = g.get('height', 0.05)
    spikes = g.get('points', 8)
    grid = []
    rows = 6
    for i in range(rows):
        t = i / (rows - 1)
        row = []
        for j in range(ns):
            c, r, _ = pts[j]
            ph = j / ns * spikes
            pk = max(0.0, 1 - abs((ph % 1) - 0.5) * 2) ** 2  # a point at each spike's middle
            z = c.z + hgt * t * (0.45 + 1.4 * pk * g.get('spike', 1.0)) * (1 if t > 0.0 else 0)
            row.append(V((c.x, c.y, z)) + r * (Rm[j] + 0.012 * t * pk))
        grid.append(row)
    o = grid_object(name, grid, True)
    outward(o, lambda p: V((hc.x, hc.y, p.z)))
    loops = boundary_loops(o)
    sz = grid_size(grid, True)
    finish(o, 0.005, bevel=0.0015)
    out = [piece(o, g['mat'], sz)]
    for k, lp in enumerate(loops):
        if min(p.z for p in lp[0]) < zc + 0.005:
            rr = tube_along(name + '_rim%d' % k, lp[0], 0.006, lp[1], sides=6, flat=0.7)
            out.append(piece(rr, g['mat'], rr['_uvsize']))
    # the gems: a domed stone below each point
    gp, gn = [], []
    for s in range(spikes):
        j = int((s + 0.5) / spikes * ns) % ns
        c, r, _ = pts[j]
        gp.append(V((c.x, c.y, zc + hgt * 0.32)) + r * (Rm[j] + 0.008))
        gn.append(r)
    gm = rivets(name + '_gems', gp, gn, g.get('gem_r', 0.011))
    out.append(piece(gm, g.get('gem_mat', 'gem'), (0.02, 0.02)))
    for x in out:
        skin(x, surf, None, rigid='Head')
    return out


def mask(surf, J, g, name):
    """a cloth over the lower face, from the bridge of the nose round under the ears to under the chin (J['_eye'],
    J['_mouth']: the face's landmarks' heights)"""
    ez, mz = J['_eye'].z, J['_mouth'].z
    up = ez - mz
    hc = V((J['Head'].x, J['Head'].y + 0.01, mz))
    tree, _ = surf.tree(['Head', 'Neck'])
    nr, ns = 9, 24
    z_top, z_bot = ez - up * g.get('top', 0.3), mz - up * g.get('bottom', 1.35)
    R = np.zeros((nr, ns))
    D = []
    for i in range(nr):
        z = z_top + (z_bot - z_top) * i / (nr - 1)
        row = []
        for j in range(ns):
            ph = math.radians(-112 + 224 * j / (ns - 1))
            r = V((math.sin(ph), -math.cos(ph), 0))
            c = V((hc.x, hc.y, z))
            h = ray_radius(tree, c, r, 0.3)
            R[i, j] = h if h else np.nan
            row.append((c, r))
        D.append(row)
    for i in range(nr):
        good = ~np.isnan(R[i])
        R[i] = np.interp(np.arange(ns), np.arange(ns)[good], R[i][good]) if good.any() else 0.08
    R = smooth_grid(R + g.get('offset', 0.006), 3, False, keep=R + 0.004)
    # the cloth hangs straight down from the nose (no lips or chin shape under it)
    for j in range(ns):
        for i in range(1, nr):
            R[i, j] = max(R[i, j], R[i - 1, j] - 0.003)
    grid = [[D[i][j][0] + D[i][j][1] * R[i, j] for j in range(ns)] for i in range(nr)]
    o = grid_object(name, grid, False)
    outward(o, lambda p: V((hc.x, hc.y, p.z)))
    sz = grid_size(grid, False)
    finish(o, 0.003, bevel=0)
    out = [piece(o, g['mat'], sz, part='mask')]
    for x in out:
        skin(x, surf, None, rigid=lambda p: {'Head': 1.0} if p.z > J['Neck'].z + 0.03 else {'Head': 0.6, 'Neck': 0.4})
    return out


def skirt(surf, J, g, name):
    """a coat's skirt or a robe from the waist down: open at the front (open: degrees each side of the front), flared,
    its cloth tagged for the swing chains (SkirtSrc)"""
    z0 = J['Hips'].z + g.get('top', 0.08)
    z1 = g.get('hem', 0.3)
    n = g.get('rings', 14)
    cy = J['Hips'].y
    centers = [V((0, cy, z0 + (z1 - z0) * i / (n - 1))) for i in range(n)]
    op = math.radians(g.get('open', 20))
    segs = g.get('segs', 40)
    P, closed = tube_shell(surf, TORSO + LEGS, centers, angles(op, 2 * math.pi - op, segs + 1), g.get('offset', 0.015), smooth=8, ax=V((0, 0, -1)))
    # flare: the radius grows toward the hem, and every ring is at least as wide as the hips (cloth does not follow the
    # legs' gap)
    for j in range(len(P[0])):
        rmax = 0
        for i in range(n):
            d = P[i][j] - V((0, cy, P[i][j].z))
            rmax = max(rmax, d.length)
            t = i / (n - 1)
            P[i][j] = V((0, cy, P[i][j].z)) + d.normalized() * (rmax + g.get('flare', 0.12) * t ** 1.5)
    o = grid_object(name, P, closed)
    outward(o, lambda p: V((0, cy, p.z)))
    sz = grid_size(P, closed)
    o.vertex_groups.new(name='SkirtSrc').add(range(len(o.data.vertices)), 1.0, 'REPLACE')
    finish(o, g.get('thick', 0.0), bevel=0.0)  # (a thin shell drawn both ways, as cloth: view.c casts its shadow from the back faces)
    out = [piece(o, g['mat'], sz, part='skirt')]
    hz = J['Hips'].z

    def wts(p):  # the hips above, the thighs below (the left one on the left: the chains take the sides and the back)
        f = sstep(hz - 0.02, hz - 0.28, p.z)
        wl = min(1.0, max(0.0, 0.5 + p.x / 0.08))
        w = {'Hips': 1 - f}
        if f > 0:
            if wl > 0:
                w['UpperLegL'] = f * wl
            if wl < 1:
                w['UpperLegR'] = f * (1 - wl)
        return w
    skin(o, surf, None, rigid=wts)
    o.vertex_groups.new(name='SkirtSrc').add(range(len(o.data.vertices)), 1.0, 'REPLACE')
    return out


MAKERS = {'jerkin': torso_shell, 'cuirass': torso_shell, 'gambeson': torso_shell, 'belt': belt, 'bracers': bracers, 'greaves': greaves,
          'pauldrons': pauldrons, 'mask': mask, 'skirt': skirt}
