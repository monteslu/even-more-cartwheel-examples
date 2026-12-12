# Texture work for the realistic cast (real_cast.py): image IO through Blender, the PBR material library (ambientCG
# sets, CC0, fetched by tools/chars/fetch-real.sh), dyeing, normal maps from height, and the atlas packer that lays
# every piece of a figure's costume into one square set of maps (colour, normal, occlusion-roughness-metal).
import bpy, os, math
import numpy as np

PBR = None  # set by real_cast.py: the directory holding the ambientCG sets


def log(*a):
    print('[real]', *a, flush=True)


def load(path):
    """an image file as float RGBA (rows top first), values as stored (no colour conversion)"""
    im = bpy.data.images.load(path, check_existing=False)
    im.colorspace_settings.name = 'Non-Color'
    w, h = im.size
    a = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(a)
    bpy.data.images.remove(im)
    return a.reshape(h, w, 4)[::-1].copy()


def save(arr, path, alpha=False):
    """float RGB(A) rows top first to an 8 bit PNG"""
    h, w = arr.shape[:2]
    if arr.ndim == 2:
        arr = np.repeat(arr[..., None], 3, -1)
    c = arr.shape[2]
    out = np.ones((h, w, 4), np.float32)
    out[..., :min(c, 3)] = arr[..., :3] if c >= 3 else arr
    if alpha and c == 4:
        out[..., 3] = arr[..., 3]
    im = bpy.data.images.new('save', w, h, alpha=alpha)
    im.colorspace_settings.name = 'Non-Color'
    im.pixels.foreach_set(np.clip(out[::-1], 0, 1).ravel())
    im.filepath_raw = path
    im.file_format = 'PNG'
    im.save()
    bpy.data.images.remove(im)


def resize(a, w, h=None):
    """box/bilinear resample to w x h"""
    h = h or w
    H, W = a.shape[:2]
    if (H, W) == (h, w):
        return a
    # a box filter first when shrinking by more than 2 (keeps the fine weave from aliasing)
    while W >= 2 * w and H >= 2 * h:
        a = a[:H // 2 * 2, :W // 2 * 2]
        a = 0.25 * (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])
        H, W = a.shape[:2]
    ys = (np.arange(h) + 0.5) * H / h - 0.5
    xs = (np.arange(w) + 0.5) * W / w - 0.5
    y0 = np.clip(np.floor(ys).astype(int), 0, H - 1)
    x0 = np.clip(np.floor(xs).astype(int), 0, W - 1)
    y1 = np.clip(y0 + 1, 0, H - 1)
    x1 = np.clip(x0 + 1, 0, W - 1)
    fy = np.clip(ys - y0, 0, 1)[:, None, None]
    fx = np.clip(xs - x0, 0, 1)[None, :, None]
    sq = a.ndim == 2
    if sq:
        a = a[..., None]
    r = (a[y0][:, x0] * (1 - fy) * (1 - fx) + a[y0][:, x1] * (1 - fy) * fx + a[y1][:, x0] * fy * (1 - fx) + a[y1][:, x1] * fy * fx)
    return r[..., 0] if sq else r


def srgb2lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin2srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def lum(rgb):
    return rgb[..., 0] * 0.2126 + rgb[..., 1] * 0.7152 + rgb[..., 2] * 0.0722


def blur(a, r):
    """a separable box blur, radius r pixels (three passes: near gaussian), wrapping"""
    for _ in range(3):
        for ax in (0, 1):
            c = np.cumsum(np.concatenate([a.take(range(-r - 1, 0), ax), a, a.take(range(0, r), ax)], ax), ax)
            n = a.shape[ax]
            a = (c.take(range(2 * r + 1, 2 * r + 1 + n), ax) - c.take(range(0, n), ax)) / (2 * r + 1)
    return a


def normal_from_height(h, strength):
    """a tangent space normal map (OpenGL: +y up the texture) from a height field (texels), strength: slope per unit"""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, 1, 0) - np.roll(h, -1, 0)) * 0.5 * strength
    n = np.stack([-dx, -dy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def blend_normals(a, b):
    """two tangent space normal maps (0..1 encoded) combined (whiteout)"""
    A, B = a * 2 - 1, b * 2 - 1
    n = np.stack([A[..., 0] + B[..., 0], A[..., 1] + B[..., 1], A[..., 2] * B[..., 2]], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


# ── the material library: ambientCG sets (CC0 1.0, https://ambientcg.com), each with the real size its texture covers ──
# set: the ambientCG asset; tile: metres one repeat covers on the figure; dye: the albedo is coloured to this sRGB tint
# (keeping the texture's own light and dark, its mean moved to the tint); rough: the roughness scaled; metal: the
# texture's own metal map, or a constant; cls: the glTF shading class (cloth: matte; leather; metal)
LIB = {
    'wool': dict(set='Fabric031', tile=0.16, cls='cloth', rough=1.0),
    'linen': dict(set='Fabric030', tile=0.12, cls='cloth', rough=1.0),
    'cloth': dict(set='Fabric019', tile=0.12, cls='cloth', rough=1.0),
    'leather': dict(set='Leather037', tile=0.35, cls='leather', rough=1.0),
    'leather_old': dict(set='Leather014', tile=0.45, cls='leather', rough=1.0),
    'leather_black': dict(set='Leather026', tile=0.35, cls='leather', rough=1.0),
    'mail': dict(set='Chainmail004', tile=0.1, cls='metal', rough=1.0),
    'steel': dict(set='Metal038', tile=0.6, cls='metal', rough=1.0),
    'iron': dict(set='Metal053C', tile=0.6, cls='metal', rough=1.0),
    'iron_dark': dict(set='Metal055A', tile=0.6, cls='metal', rough=1.0),
    'gold': dict(set='Metal048C', tile=0.5, cls='metal', rough=1.0),
    'bronze': dict(set='Metal047B', tile=0.5, cls='metal', rough=1.0),
}
_CACHE = {}


def pbr_set(name):
    """the set's maps at 1024: colour (sRGB), normal (GL), roughness, metal, alpha (1 where none)"""
    if name in _CACHE:
        return _CACHE[name]
    d = os.path.join(PBR, name)
    f = lambda k: os.path.join(d, f'{name}_2K-PNG_{k}.png')
    col = resize(load(f('Color'))[..., :3], 1024)
    nrm = resize(load(f('NormalGL'))[..., :3], 1024)
    rough = resize(load(f('Roughness'))[..., 0], 1024)
    metal = resize(load(f('Metalness'))[..., 0], 1024) if os.path.exists(f('Metalness')) else None
    alpha = resize(load(f('Opacity'))[..., 0], 1024) if os.path.exists(f('Opacity')) else None
    r = dict(col=col, nrm=nrm, rough=rough, metal=metal, alpha=alpha)
    _CACHE[name] = r
    return r


def dye(col, tint, keep=0.25):
    """an albedo coloured to tint (sRGB): its luminance pattern over the tint's colour, the mean at the tint; keep: how
    much of the source's own hue stays"""
    lin = srgb2lin(col)
    l = lum(lin)
    m = max(1e-4, float(l.mean()))
    t = srgb2lin(np.array(tint, np.float32))
    out = t * (l / m)[..., None]
    out = out * (1 - keep) + lin * (lum(t) / m) * keep
    return lin2srgb(out)


def material_tile(mat, w, h, reps_u, reps_v, rot=False):
    """a w x h block of material mat (a dict: lib name, tint, rough, metal overrides) repeated reps_u across and reps_v
    down. Returns colour (sRGB), normal, roughness, metal, alpha."""
    L = LIB[mat['lib']]
    S = pbr_set(L['set'])
    if L['cls'] == 'metal':  # (plate reads in the game's light: a little rougher and brighter than the scans, part diffuse)
        mat = {'metal': 0.78, 'grade': 1.35, 'rough_add': 0.12, **mat}
    n = S['col'].shape[0]
    # sample coordinates into the tile
    ys = ((np.arange(h) + 0.5) / h * reps_v * n).astype(np.int64) % n
    xs = ((np.arange(w) + 0.5) / w * reps_u * n).astype(np.int64) % n
    take = lambda a: a[ys][:, xs]
    col = take(S['col'])
    if mat.get('tint') is not None:
        col = dye(col, mat['tint'], mat.get('keep', 0.25))
    if mat.get('grade'):
        col = np.clip(col * mat['grade'], 0, 1)
    nrm = take(S['nrm'])
    if mat.get('flat'):
        nrm = (nrm - 0.5) * (1 - mat['flat']) + 0.5
        nrm[..., 2] = np.maximum(nrm[..., 2], 0.5)
    rough = np.clip(take(S['rough']) * mat.get('rough', L['rough']) + mat.get('rough_add', 0.0), 0.04, 1)
    if mat.get('metal') is not None:
        metal = np.full((h, w), float(mat['metal']), np.float32)
    elif S['metal'] is not None:
        metal = take(S['metal'])
    else:
        metal = np.zeros((h, w), np.float32)
    alpha = take(S['alpha']) if S['alpha'] is not None else np.ones((h, w), np.float32)
    return col, nrm, rough, metal, alpha


# ── the atlas ────────────────────────────────────────────────────────────────────────────────
def pack(rects, size, pad=6):
    """shelf packing: rects [(w, h)] in pixels into a size x size square; returns [(x, y)] or None when they do not fit"""
    order = sorted(range(len(rects)), key=lambda i: -rects[i][1])
    pos = [None] * len(rects)
    x = y = shelf = 0
    for i in order:
        w, h = rects[i]
        w += 2 * pad
        h += 2 * pad
        if x + w > size:
            x, y, shelf = 0, y + shelf, 0
        if y + h > size or w > size:
            return None
        pos[i] = (x + pad, y + pad)
        x += w
        shelf = max(shelf, h)
    return pos


class Atlas:
    """pieces of a figure laid into one square: each piece a rectangle of the maps, its faces' UVs moved into it"""

    def __init__(self, size):
        self.size = size
        self.pieces = []

    def add(self, piece):
        """piece: dict(w_m, h_m (metres the rectangle covers, its aspect), fill(w, h) -> maps dict, uvs: list of
        (mesh, loop indices) whose UVs (0..1 over the piece) move into its rectangle, weight: texel density factor)"""
        self.pieces.append(piece)

    def build(self, alpha=False):
        S = self.size
        # the density (pixels per metre) that fills the square: a search
        lo, hi = 10.0, 20000.0
        best = None
        for _ in range(40):
            d = math.sqrt(lo * hi)
            rects = [(max(8, int(p['w_m'] * d * p.get('weight', 1))), max(8, int(p['h_m'] * d * p.get('weight', 1)))) for p in self.pieces]
            rects = [(min(w, S - 16), min(h, S - 16)) for w, h in rects]
            pos = pack(rects, S)
            if pos:
                lo, best = d, (rects, pos)
            else:
                hi = d
            if hi / lo < 1.01:
                break
        rects, pos = best
        log('atlas', S, 'density px/m', round(lo), 'pieces', len(self.pieces))
        col = np.zeros((S, S, 3), np.float32)
        nrm = np.zeros((S, S, 3), np.float32) + np.array([0.5, 0.5, 1.0], np.float32)
        orm = np.zeros((S, S, 3), np.float32) + np.array([1.0, 0.8, 0.0], np.float32)
        al = np.zeros((S, S), np.float32)
        for p, (w, h), (x, y) in zip(self.pieces, rects, pos):
            pad = 4  # the piece's maps run a few texels past its rectangle (mip and filter bleed)
            m = p['fill'](w + 2 * pad, h + 2 * pad)
            ys, xs = slice(y - pad, y + h + pad), slice(x - pad, x + w + pad)
            col[ys, xs] = m['col']
            nrm[ys, xs] = m['nrm']
            orm[ys, xs, 0] = m.get('ao', 1.0)
            orm[ys, xs, 1] = m['rough']
            orm[ys, xs, 2] = m['metal']
            al[ys, xs] = m.get('alpha', 1.0)
            p['rect'] = (x / S, y / S, w / S, h / S)
            for me, loops in p['uvs']:
                uv = me.uv_layers['UVMap'].data
                for li in loops:
                    u, v = uv[li].uv
                    # (UV v runs up; the image's rows run down)
                    uv[li].uv = (x / S + u * w / S, 1 - (y / S + (1 - v) * h / S))
        return dict(col=col, nrm=nrm, orm=orm, alpha=al)
