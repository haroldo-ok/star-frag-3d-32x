#!/usr/bin/env python3
"""Star Frag 3D (32X) asset builder.

Inputs
  assets_md/md_assets.json   the Mega Drive edition's generated graphics, maps
                             and palettes (dumped by tools/dump_md.c from the
                             MD repository's src/gen/*.c)
  assets_md/sfx/*.wav        Brutal Doom effects (13,300 Hz, 8-bit)
  assets_md/music/*.vgm      the MD soundtrack (YM2612 + PSG + DAC drums)
  tools/doompal.lmp          the Freedoom palette (BSD), used as the 32X palette
  $BDPK3 (optional)          an extracted Brutal Doom v21 pk3: when present the
                             full-height wall textures are read from it

Outputs
  src/gen/blob.bin           every asset, packed (incbin'd by src/gen/blob.s)
  src/gen/assets.c / .h      typed tables pointing into the blob
  shots/*.png                previews

The 32X draws the whole view itself, so unlike the MD edition:
  * walls are full 64x64 textures (no horizon mirroring);
  * sprites are stored once, at the largest MD size, and scaled at run time;
  * floors, ceilings and skies are real textures (generated here);
  * every arena has a 32-level colour map for distance lighting.
"""
import json, math, os, struct, sys, wave, random, io
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
MD = os.path.join(ROOT, 'assets_md')
GEN = os.path.join(ROOT, 'src', 'gen')
SHOTS = os.path.join(ROOT, 'shots')
os.makedirs(GEN, exist_ok=True)
os.makedirs(SHOTS, exist_ok=True)
sys.path.insert(0, HERE)
from maps import ARENAS

D = json.load(open(os.path.join(MD, 'md_assets.json')))

# ------------------------------------------------------------------ palette
def load_doompal():
    d = open(os.path.join(HERE, 'doompal.lmp'), 'rb').read()
    return [tuple(d[i * 3:i * 3 + 3]) for i in range(256)]

PAL = load_doompal()
PAL_NP = np.array(PAL, dtype=np.int32)
NORMAL = 224                     # 224..255 are reused by the title screen
TITLE_BASE = 224

def mdcol(w):
    """MD VDP word 0000BBB0GGG0RRR0 -> rgb (the MD edition's LEVELS ramp)"""
    lv = [0, 36, 73, 109, 146, 182, 219, 255]
    return (lv[(w >> 1) & 7], lv[(w >> 5) & 7], lv[(w >> 9) & 7])

def weights(c):
    return np.array([2, 4, 3])

def nearest_np(rgb, lo=1, hi=NORMAL):
    """rgb: (...,3) array -> nearest palette index in [lo,hi) (redmean metric)"""
    rgb = np.asarray(rgb, dtype=np.int32)
    flat = rgb.reshape(-1, 3)
    P = PAL_NP[lo:hi]
    out = np.empty(len(flat), dtype=np.int32)
    for s in range(0, len(flat), 4096):
        a = flat[s:s + 4096][:, None, :]
        rm = (a[..., 0] + P[None, :, 0]) / 2
        d = a - P[None]
        dist = (2 + rm / 256) * d[..., 0] ** 2 + 4 * d[..., 1] ** 2 + (2 + (255 - rm) / 256) * d[..., 2] ** 2
        out[s:s + 4096] = np.argmin(dist, axis=1) + lo
    return out.reshape(rgb.shape[:-1])

_ncache = {}
def nearest(c, lo=1, hi=NORMAL):
    k = (tuple(c[:3]), lo, hi)
    r = _ncache.get(k)
    if r is None:
        r = _ncache[k] = int(nearest_np(np.array([c[:3]]), lo, hi)[0])
    return r

# ------------------------------------------------------------------ blob
class Blob:
    def __init__(self):
        self.b = bytearray()
    def align(self, n):
        while len(self.b) % n:
            self.b.append(0)
    def add(self, data, align=2):
        self.align(align)
        off = len(self.b)
        self.b += bytes(data)
        return off

blob = Blob()
blob.add(b'SF32XBLB', 4)       # marker
C = []                         # C source lines
H = []                         # header lines

def u16be(v):
    return struct.pack('>H', v & 0xFFFF)

# ------------------------------------------------------------------ MD tile decode
def decode_tiles(words, ntiles):
    """MD 4bpp tiles (8 u32 rows) -> list of 8x8 index lists"""
    out = []
    for t in range(ntiles):
        rows = []
        for y in range(8):
            v = words[t * 8 + y]
            rows.append([(v >> (28 - 4 * x)) & 15 for x in range(8)])
        out.append(rows)
    return out

def md_pal_rgb(words16):
    return [None] + [mdcol(w) for w in words16[1:16]]

def idx_to_doom(img_idx, palrgb):
    """2D list of 0..15 + palette -> 2D numpy of doom indices (0 = transparent)"""
    h = len(img_idx); w = len(img_idx[0]) if h else 0
    lut = np.zeros(16, dtype=np.int32)
    for i in range(1, 16):
        lut[i] = nearest(palrgb[i]) if palrgb[i] else 1
    a = np.array(img_idx, dtype=np.int32).reshape(h, w)
    return lut[a]

# ------------------------------------------------------------------ sprites
NLEVELS = 13
S0 = 8.0 / 96
RATIO = (88.0 / 8) ** (1.0 / (NLEVELS - 1))
SCALES = [S0 * RATIO ** i for i in range(NLEVELS)]

def gfx_image(g):
    """one MD GfxImg (largest level) -> (index image, left, top, level)"""
    ncols = g['ncols']
    st = g['strips']
    tiles = decode_tiles(g['tiles'], len(g['tiles']) // 8)
    nrows = 0
    for c in range(ncols):
        r0, n = st[c * 2], st[c * 2 + 1]
        if n:
            nrows = max(nrows, r0 + n)
    img = [[0] * (ncols * 8) for _ in range(nrows * 8)]
    t = 0
    for c in range(ncols):
        r0, n = st[c * 2], st[c * 2 + 1]
        for r in range(n):
            tl = tiles[t]; t += 1
            for y in range(8):
                for x in range(8):
                    img[(r0 + r) * 8 + y][c * 8 + x] = tl[y][x]
    return img, g['left'], g['top'], g['level']

def pack_sprite(a):
    """doom-index image (numpy, 0 transparent) -> (w, h, data bytes) with
    u16 column offsets then per column: top, len, pixels"""
    h, w = a.shape
    cols = []
    for x in range(w):
        ys = np.nonzero(a[:, x])[0]
        if len(ys) == 0:
            cols.append(bytes([0, 0]))
        else:
            y0, y1 = int(ys[0]), int(ys[-1])
            cols.append(bytes([y0, y1 - y0 + 1]) + bytes(int(v) for v in a[y0:y1 + 1, x]))
    hdr = bytearray()
    off = 2 * w
    for cb in cols:
        hdr += u16be(off)
        off += len(cb)
    return bytes(hdr) + b''.join(cols)

def trim(a, left, top):
    ys, xs = np.nonzero(a)
    if len(ys) == 0:
        return a[:1, :1] * 0, left, top
    x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
    return a[y0:y1 + 1, x0:x1 + 1], left + int(x0), top + int(y0)

def build_sprites():
    gp = md_pal_rgb(D['gen_pal'])
    G0, NSG = D['G_SKIN0'], D['NSKINGFX']
    ents = []
    prev = []
    for gi, g in enumerate(D['gfx']):
        img, left, top, lvl = gfx_image(g)
        if gi >= G0:
            skin = (gi - G0) // NSG
            pal = md_pal_rgb(D['skin_pals'][skin * 16:skin * 16 + 16])
        else:
            pal = gp
        a = idx_to_doom(img, pal) if img else np.zeros((1, 1), np.int32)
        a, left, top = trim(a, left, top)
        data = pack_sprite(a)
        off = blob.add(data, 2)
        refhh = int(round(64 * SCALES[lvl] * 256))      # 8.8 view half-height at which the image is 1:1
        h, w = a.shape
        ents.append('{%d,%d,%d,%d,%d,B(%d)}' % (w, h, left, top, refhh, off))
        if gi < 40 or gi % NSG == 0:
            prev.append(a)
    C.append('const SprImg spr_tab[%d] = {\n%s\n};\n' % (len(ents), ',\n'.join(ents)))
    H.append('#define NSPR %d' % len(ents))
    # preview
    W = sum(p.shape[1] + 2 for p in prev[:40])
    im = Image.new('RGB', (min(W, 1600), 100 * (1 + W // 1600)), (40, 40, 60))
    x = y = 0
    for p in prev:
        if x + p.shape[1] > 1600:
            x = 0; y += 100
        rgb = PAL_NP[p].astype(np.uint8)
        pi = Image.fromarray(rgb, 'RGB')
        mask = Image.fromarray(((p > 0) * 255).astype(np.uint8), 'L')
        im.paste(pi, (x, y), mask)
        x += p.shape[1] + 2
    im.save(os.path.join(SHOTS, 'sprites32x.png'))

# ------------------------------------------------------------------ first-person weapons
def wpn_canvas(f, w, h):
    """one MD weapon frame (hardware-sprite pieces) -> index canvas of the view"""
    tiles = decode_tiles(f['tiles'], len(f['tiles']) // 8)
    can = [[0] * w for _ in range(h)]
    pc = f['pieces']
    for k in range(0, len(pc), 5):
        x, y, tw, th, off = pc[k:k + 5]
        t = off
        for cx in range(tw):              # sprite tiles are column-major
            for cy in range(th):
                tl = tiles[t]; t += 1
                for yy in range(8):
                    for xx in range(8):
                        v = tl[yy][xx]
                        px, py = x + cx * 8 + xx, y + cy * 8 + yy
                        if v and 0 <= px < w and 0 <= py < h:
                            can[py][px] = v
    return can

def build_weapons():
    """First-person weapons.  The MD edition has two sets: wpn1 for its
    304-px single-player view and a smaller set for the 152-px split views.
    The 32X keeps only the big set and scales it; the per-weapon ratio
    between the two sets is kept, so split views show the MD's sizes.
    left/top are relative to the view's bottom centre (304 x 128 canvas)."""
    gp = md_pal_rgb(D['gen_pal'])
    ents = []
    ratios = []
    for wi, f in enumerate(D['wpn1']):
        a = idx_to_doom(wpn_canvas(f, 304, 128), gp)
        a, left, top = trim(a, -152, -128)
        data = pack_sprite(a)
        off = blob.add(data, 2)
        h, w = a.shape
        ents.append('{%d,%d,%d,%d,256,B(%d)}' % (w, h, left, top, off))
        if wi % 3 == 0:
            small = np.array(wpn_canvas(D['wpn'][wi], 152, 128))
            ys, xs = np.nonzero(small)
            ys1, xs1 = np.nonzero(a)
            r = (xs.max() - xs.min() + 1) / float(w) if len(xs) else 0.8
            ratios.append(int(round(r * 65536)))
    C.append('const SprImg wpn_tab[%d] = {\n%s\n};\n' % (len(ents), ',\n'.join(ents)))
    C.append('/* split-screen size of each weapon relative to the single-player view (Q16) */\n'
             'const unsigned short wpn_split_scale[%d] = { %s };\n' % (len(ratios), ', '.join(map(str, ratios))))

# ------------------------------------------------------------------ tiles (HUD, font, faces)
def tiles8(words, ntiles, palrgb):
    """MD tiles -> bytes of 8x8 doom-index tiles (0 transparent)"""
    out = bytearray()
    for tl in decode_tiles(words, ntiles):
        a = idx_to_doom(tl, palrgb)
        out += bytes(int(v) for v in a.flatten())
    return bytes(out)

def build_tiles():
    gp = md_pal_rgb(D['gen_pal'])
    for name, key, n in (('font_tiles', 'font_tiles', 128), ('bigdig_tiles', 'bigdig_tiles', 26),
                         ('panel_tiles', 'panel_tiles', len(D['panel_tiles']) // 8),
                         ('arrow_tiles', 'arrow_tiles', 16), ('radar_tiles', 'radar_tiles', 16)):
        off = blob.add(tiles8(D[key], n, gp), 4)
        C.append('const unsigned char * const %s = B(%d);\n' % (name, off))
        H.append('extern const unsigned char * const %s;' % name)
    # faces: per skin 8 faces x 12 tiles (3 wide x 4 high, row-major)
    offs = []
    for s in range(D['NSKINS']):
        pal = md_pal_rgb(D['skin_pals'][s * 16:s * 16 + 16])
        offs.append(blob.add(tiles8(D['faces'][s], 8 * 12, pal), 4))
    C.append('const unsigned char * const face_tiles[%d] = { %s };\n' % (len(offs), ', '.join('B(%d)' % o for o in offs)))
    # skin colour (for radar dots / menus): the most saturated palette entry
    cols = []
    for s in range(D['NSKINS']):
        pal = md_pal_rgb(D['skin_pals'][s * 16:s * 16 + 16])
        best = max(pal[1:], key=lambda c: (max(c) - min(c)) * 2 + sum(c) / 3)
        cols.append(nearest(best))
    C.append('const unsigned char skin_color[%d] = { %s };\n' % (len(cols), ', '.join(map(str, cols))))

def build_title():
    tp = D['title_pal']
    img = np.zeros((224, 320), dtype=np.int32)
    tiles = decode_tiles(D['title_tiles'], len(D['title_tiles']) // 8)
    for ty in range(28):
        for tx in range(40):
            e = D['title_map'][ty * 40 + tx]
            pal = e >> 13
            tl = tiles[e & 0x7FF]
            for y in range(8):
                for x in range(8):
                    v = tl[y][x]
                    img[ty * 8 + y, tx * 8 + x] = TITLE_BASE + (pal * 16 + v if v else 1)
    off = blob.add(bytes(int(v) for v in img.flatten()), 4)
    C.append('const unsigned char * const title_img = B(%d);\n' % off)
    # 32X CRAM words (0BBBBBGGGGGRRRRR) for entries 224..255
    words = []
    for i in range(32):
        r, g, b = mdcol(tp[i])
        words.append(cram(r, g, b))
    C.append('const unsigned short title_cram[32] = { %s };\n' % ', '.join('0x%04X' % w for w in words))
    prev = Image.fromarray(np.array([[mdcol(tp[(v - TITLE_BASE)]) for v in row] for row in img], dtype=np.uint8))
    prev.save(os.path.join(SHOTS, 'title32x.png'))

def cram(r, g, b):
    return ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)

def build_palette():
    words = [cram(*c) for c in PAL]
    C.append('const unsigned short doom_cram[256] = {\n%s\n};\n' %
             ',\n'.join(', '.join('0x%04X' % w for w in words[i:i + 16]) for i in range(0, 256, 16)))

# ------------------------------------------------------------------ textures
TEX = 64

def tex_force():
    im = Image.new('RGB', (TEX, TEX))
    px = im.load()
    for y in range(TEX):
        for x in range(TEX):
            v = 0.5 + 0.5 * math.sin((x * 0.35 + y * 0.6)) * math.cos(x * 0.13 - y * 0.21)
            r = int(20 + 60 * v); g = int(80 + 150 * v); b = int(160 + 95 * v)
            if (x * 7 + y * 3) % 23 == 0: r, g, b = 230, 255, 255
            px[x, y] = (r, g, b)
    for x in range(TEX):
        for y, c in ((0, (10, 10, 20)), (1, (60, 60, 70)), (TEX - 1, (10, 10, 20)), (TEX - 2, (60, 60, 70))):
            px[x, y] = c
        px[x, 2] = px[x, TEX - 3] = (150, 150, 160) if x % 8 else (20, 20, 30)
    return im

def bd_texture(name):
    """the full square Brutal Doom texture, if an extracted pk3 is available"""
    pk3 = os.environ.get('BDPK3')
    if not pk3 or not os.path.isdir(pk3):
        return None
    try:
        import bdlib            # from the MD repository's tools/ (copy it next to this file)
        from wad import patch
    except ImportError:
        return None
    path = bdlib.find(name)
    if not path:
        return None
    d = open(path, 'rb').read()
    if d[:4] == b'\x89PNG':
        im = Image.open(io.BytesIO(bdlib.strip_chunks(d))).convert('RGBA')
    else:
        w, h, lo, to, px = patch(d)
        im = Image.new('RGBA', (w, h))
        for y in range(h):
            for x in range(w):
                c = px[y][x]
                if c is not None:
                    im.putpixel((x, y), bdlib.DPAL[c] + (255,))
    bg = Image.new('RGBA', im.size, (20, 20, 20, 255))
    bg.paste(im, (0, 0), im)
    im = bg.convert('RGB')
    w, h = im.size
    sq = im.crop((0, 0, w, min(w, h))) if h >= w else im
    return sq.resize((TEX, TEX), Image.LANCZOS)

def md_texture(li, slot):
    """fallback: the MD edition stores only the top 32 rows of each texture
    (its walls were mirrored about the horizon).  Tile those rows twice so the
    32X wall is a real, unmirrored 64-row texture."""
    t = D['arenas'][li]['tex'][slot * 2]         # lit version, column-major 64 x 32
    pal = md_pal_rgb(D['lvl_pals'][li * 16:li * 16 + 16])
    im = Image.new('RGB', (TEX, TEX))
    px = im.load()
    for u in range(TEX):
        for v in range(32):
            c = pal[t[u * 32 + v]] or (0, 0, 0)
            px[u, v] = c
            px[u, v + 32] = c
    # a darker kick-plate on the last rows breaks the visible repeat a little
    for u in range(TEX):
        for v in range(60, 64):
            r, g, b = px[u, v]
            px[u, v] = (r * 3 // 5, g * 3 // 5, b * 3 // 5)
    return im

def to_doom(im, dither=0):
    a = np.asarray(im.convert('RGB'), dtype=np.float64)
    if dither:
        B4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.47
        h, w = a.shape[:2]
        t = np.tile(B4, (h // 4 + 1, w // 4 + 1))[:h, :w] * dither
        a = np.clip(a + t[..., None], 0, 255)
    return nearest_np(a.astype(np.int32))

# ---------------- procedural flats and skies (seeded, deterministic)
def noise2(w, h, scale, seed, octaves=3):
    rng = np.random.RandomState(seed)
    out = np.zeros((h, w))
    amp = 1.0
    tot = 0
    for o in range(octaves):
        s = max(1, int(scale / (2 ** o)))
        gw, gh = w // s + 2, h // s + 2
        g = rng.rand(gh, gw)
        g[:, -1] = g[:, 0]; g[-1, :] = g[0, :]              # wrap
        g[:, -2 if gw > 2 else -1] = g[:, -2 if gw > 2 else -1]
        im = Image.fromarray((g * 255).astype(np.uint8)).resize(((gw - 1) * s, (gh - 1) * s), Image.BICUBIC)
        a = np.asarray(im, dtype=np.float64)[:h, :w] / 255.0
        out += a * amp
        tot += amp
        amp *= 0.5
    return out / tot

def tint(base, v):
    """grey-ish value field v (0..1) * colour"""
    b = np.array(base, dtype=np.float64)
    return np.clip(v[..., None] * b[None, None, :], 0, 255)

def flat_plates(c, seed, bolts=True, size=32):
    n = noise2(TEX, TEX, 16, seed)
    v = 0.75 + 0.35 * n
    a = tint(c, v)
    for y in range(TEX):
        for x in range(TEX):
            e = min(x % size, y % size, size - 1 - x % size, size - 1 - y % size)
            if e == 0: a[y, x] *= 0.45
            elif e == 1: a[y, x] *= 1.25
            if bolts and (x % size in (4, 5, size - 6, size - 5)) and (y % size in (4, 5, size - 6, size - 5)):
                a[y, x] = np.clip(np.array(c) * (1.15 if (x + y) % 2 else 0.7), 0, 255)
    return np.clip(a, 0, 255)

def flat_grate(c, seed):
    n = noise2(TEX, TEX, 8, seed)
    a = tint(c, 0.7 + 0.3 * n)
    for y in range(TEX):
        for x in range(TEX):
            if (x % 8 in (0, 1)) or (y % 8 in (0, 1)):
                a[y, x] *= 1.3
            else:
                a[y, x] *= 0.35
    return np.clip(a, 0, 255)

def flat_concrete(c, seed):
    n = noise2(TEX, TEX, 8, seed, 4)
    a = tint(c, 0.6 + 0.5 * n)
    for y in range(TEX):
        for x in range(TEX):
            if x % 64 == 0 or y % 32 == 0:
                a[y, x] *= 0.6
    return np.clip(a, 0, 255)

def flat_tiles(c, seed, grout=(90, 90, 110)):
    n = noise2(TEX, TEX, 32, seed)
    a = tint(c, 0.9 + 0.12 * n)
    for y in range(TEX):
        for x in range(TEX):
            if x % 16 == 0 or y % 16 == 0:
                a[y, x] = grout
            elif x % 16 == 1 or y % 16 == 1:
                a[y, x] *= 1.05
    return np.clip(a, 0, 255)

def flat_lava(seed):
    n = noise2(TEX, TEX, 16, seed, 4)
    a = np.zeros((TEX, TEX, 3))
    crack = np.abs(n - 0.5) < 0.04
    rock = tint((90, 40, 30), 0.6 + 0.6 * noise2(TEX, TEX, 4, seed + 1))
    a[:] = rock
    a[crack] = (255, 140, 20)
    near = (np.abs(n - 0.5) < 0.08) & ~crack
    a[near] = (170, 40, 0)
    return np.clip(a, 0, 255)

def flat_grass(seed):
    n = noise2(TEX, TEX, 16, seed, 4)
    f = noise2(TEX, TEX, 2, seed + 7, 1)
    g = np.zeros((TEX, TEX, 3))
    g[..., 0] = 40 + 50 * n
    g[..., 1] = 80 + 90 * n + 40 * f
    g[..., 2] = 20 + 20 * n
    dirt = n < 0.38
    g[dirt] = np.stack([90 + 60 * f[dirt], 70 + 40 * f[dirt], 40 + 20 * f[dirt]], -1)
    return np.clip(g, 0, 255)

def flat_hex(c, seed):
    n = noise2(TEX, TEX, 16, seed)
    a = tint(c, 0.8 + 0.25 * n)
    for y in range(TEX):
        for x in range(TEX):
            r = (y // 16) & 1
            xx = (x + r * 8) % 16
            yy = y % 16
            if yy == 0 or (xx == 0 and yy < 16):
                a[y, x] *= 0.5
            elif yy == 1 or xx == 1:
                a[y, x] *= 1.2
    return np.clip(a, 0, 255)

def ceil_panels(c, light, seed):
    a = flat_plates(c, seed, bolts=False, size=32)
    for y in range(TEX):
        for x in range(TEX):
            if 12 <= x % 32 <= 19 and 6 <= y % 32 <= 25:
                a[y, x] = light if (8 <= y % 32 <= 23 and 13 <= x % 32 <= 18) else np.array(light) * 0.7
    return np.clip(a, 0, 255)

SKY_W, SKY_H = 512, 96

def sky_img(kind, top, hor, seed):
    rng = random.Random(seed)
    a = np.zeros((SKY_H, SKY_W, 3))
    for y in range(SKY_H):
        t = (y / (SKY_H - 1)) ** 1.3
        a[y, :] = np.array(top) * (1 - t) + np.array(hor) * t
    if kind in ('stars', 'dome'):
        for _ in range(500):
            x, y = rng.randrange(SKY_W), rng.randrange(SKY_H - 10)
            b = rng.choice((120, 170, 230, 255))
            a[y, x] = (b, b, min(255, b + 20))
        # a ringed planet
        cx, cy, r = 150, 30, 14
        for y in range(SKY_H):
            for x in range(SKY_W):
                d = math.hypot(x - cx, y - cy)
                if d < r:
                    s = 0.45 + 0.55 * max(0, (cx - x + cy - y) / (2 * r) + 0.5)
                    a[y, x] = (200 * s, 120 * s, 90 * s)
                if abs((y - cy) * 3.2 - (x - cx) * 0.6) < 2.5 and r < d < r * 2.2:
                    a[y, x] = (190, 170, 140)
    if kind in ('clouds', 'haze', 'fire', 'dusk'):
        n = noise2(SKY_W, SKY_H, 48, seed, 4)
        n2 = noise2(SKY_W, SKY_H, 12, seed + 3, 3)
        cl = np.clip((n * 0.7 + n2 * 0.3 - 0.52) * 3.0, 0, 1) * 0.85
        col = {'clouds': (240, 245, 255), 'haze': (150, 200, 90), 'fire': (255, 150, 40), 'dusk': (255, 190, 120)}[kind]
        shade = np.linspace(0.75, 1.0, SKY_H)[:, None]
        a = a * (1 - cl[..., None]) + np.array(col)[None, None] * shade[..., None] * cl[..., None]
    # silhouettes on the horizon
    sil = {'stars': None, 'dome': None, 'clouds': 'mountains', 'haze': 'refinery', 'fire': 'spikes', 'dusk': 'city'}[kind]
    if sil:
        h = np.zeros(SKY_W)
        if sil == 'mountains':
            n = noise2(SKY_W, 4, 64, seed + 9, 3)[0]
            h = 8 + 26 * n
        elif sil == 'spikes':
            n = noise2(SKY_W, 4, 32, seed + 9, 3)[0]
            h = 6 + 30 * n ** 2
            for x in range(0, SKY_W, 37):
                for dx in range(-6, 7):
                    h[(x + dx) % SKY_W] = max(h[(x + dx) % SKY_W], 36 - abs(dx) * 5)
        elif sil in ('city', 'refinery'):
            x = 0
            while x < SKY_W:
                w = rng.randrange(8, 26)
                hh = rng.randrange(6, 26)
                h[x:x + w] = hh
                if sil == 'refinery' and rng.random() < 0.4:
                    cx = x + w // 2
                    h[cx:cx + 3] = hh + rng.randrange(8, 20)
                x += w + rng.randrange(0, 4)
        dark = np.array(top) * 0.25 + np.array((10, 10, 14))
        for x in range(SKY_W):
            for y in range(SKY_H - int(h[x]), SKY_H):
                a[y, x] = dark
                if sil in ('city', 'refinery') and rng.random() < 0.03:
                    a[y, x] = (255, 220, 120)
    return np.clip(a, 0, 255)

# per arena: (floor, ceiling-or-sky, fog colour, fog strength 0..1)
def theme(li):
    name, sky, flr = ARENAS[li][0], ARENAS[li][1], ARENAS[li][2]
    f0, f1 = np.array(flr[0]), np.array(flr[1])
    fc = tuple((f0 * 0.6 + f1 * 0.4 + 30).clip(0, 255))
    T = {
        0: (lambda: flat_plates((120, 125, 150), 11), ('sky', 'stars'), (0, 0, 10), 0.85),
        1: (lambda: flat_plates((150, 110, 70), 12), ('ceil', (90, 70, 60), (255, 120, 60)), (20, 0, 0), 0.8),
        2: (lambda: flat_grate((100, 150, 150), 13), ('ceil', (90, 110, 110), (190, 255, 255)), (0, 12, 12), 0.8),
        3: (lambda: flat_hex((170, 170, 180), 14), ('sky', 'dome'), (0, 0, 0), 0.85),
        4: (lambda: flat_grate((110, 140, 70), 15), ('sky', 'haze'), (10, 30, 0), 0.8),
        5: (lambda: flat_lava(16), ('sky', 'fire'), (40, 0, 0), 0.8),
        6: (lambda: flat_concrete((150, 150, 130), 17), ('ceil', (100, 100, 90), (255, 240, 180)), (0, 0, 0), 0.9),
        7: (lambda: flat_plates((170, 110, 70), 18), ('sky', 'dusk'), (40, 20, 0), 0.75),
        8: (lambda: flat_grass(19), ('sky', 'clouds'), (10, 30, 50), 0.6),
        9: (lambda: flat_tiles((225, 225, 235), 20), ('ceil', (210, 210, 220), (255, 255, 255)), (200, 200, 215), 0.55),
    }
    return T[li]

def colormap(fog, strength):
    """32 light levels: level k blends towards the fog colour"""
    base = PAL_NP[:NORMAL].astype(np.float64)
    out = bytearray()
    for k in range(32):
        t = (k / 31.0) * strength
        c = base * (1 - t) + np.array(fog)[None] * t
        idx = nearest_np(c.astype(np.int32), 0, NORMAL)
        row = list(idx) + list(range(NORMAL, 256))
        out += bytes(int(v) for v in row)
    return bytes(out)

def build_arenas():
    ents = []
    for li, (name, sky, flr, walls, rows) in enumerate(ARENAS):
        wchars = sorted(walls)
        woffs = []
        prevs = []
        for k, ch in enumerate(wchars):
            nm = walls[ch]
            im = tex_force() if nm == 'FORCE' else (bd_texture(nm) or md_texture(li, k))
            idx = to_doom(im)
            col = np.ascontiguousarray(idx.T)        # column-major
            woffs.append(blob.add(bytes(int(v) for v in col.flatten()), 16))
            prevs.append(idx)
        fl_fn, top, fog, strength = theme(li)
        fl = to_doom(Image.fromarray(fl_fn().astype(np.uint8)), dither=10)
        floff = blob.add(bytes(int(v) for v in fl.flatten()), 16)
        ceiloff = skyoff = 0
        is_sky = top[0] == 'sky'
        if is_sky:
            s = sky_img(top[1], ARENAS[li][1][0], ARENAS[li][1][1], 100 + li)
            si = to_doom(Image.fromarray(s.astype(np.uint8)), dither=12)
            skyoff = blob.add(bytes(int(v) for v in np.ascontiguousarray(si.T).flatten()), 16)
            prevs.append(si[:, :256])
        else:
            c = to_doom(Image.fromarray(ceil_panels(top[1], top[2], 30 + li).astype(np.uint8)), dither=8)
            ceiloff = blob.add(bytes(int(v) for v in c.flatten()), 16)
            prevs.append(c)
        prevs.insert(0, fl)
        cmoff = blob.add(colormap(fog, strength), 16)
        m = D['arenas'][li]
        mapoff = blob.add(bytes(m['map']), 4)
        objoff = blob.add(bytes(m['objs'] + [255]), 2)
        spoff = blob.add(bytes(m['spawns']), 2)
        wl = ', '.join('B(%d)' % o for o in woffs) or '0'
        ents.append('{ {%s}, %d, B(%d), %s, %s, B(%d), B(%d), B(%d), B(%d), %d }' % (
            wl, len(woffs), floff, 'B(%d)' % ceiloff if not is_sky else '0',
            'B(%d)' % skyoff if is_sky else '0', cmoff, mapoff, objoff, spoff,
            nearest(tuple(int(v) for v in ARENAS[li][1][1]))))
        # preview strip
        hmax = max(p.shape[0] for p in prevs)
        wsum = sum(p.shape[1] + 4 for p in prevs)
        im = Image.new('RGB', (wsum, hmax), (0, 0, 0))
        x = 0
        for p in prevs:
            im.paste(Image.fromarray(PAL_NP[p].astype(np.uint8)), (x, 0))
            x += p.shape[1] + 4
        im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(os.path.join(SHOTS, 'arena32x_%d.png' % li))
    C.append('const ArenaGfx arena_tab[%d] = {\n%s\n};\n' % (len(ents), ',\n'.join(ents)))
    names = ', '.join('"%s"' % a[0] for a in ARENAS)
    C.append('const char * const level_names[%d] = { %s };\n' % (len(ARENAS), names))
    H.append('#define NARENAS %d' % len(ARENAS))
    H.append('#define SKY_W %d' % SKY_W)
    H.append('#define SKY_H %d' % SKY_H)

# ------------------------------------------------------------------ sound
SFX = ['PISTOL', 'SHOTGUN', 'SSG', 'RIFLE', 'MINIGUN', 'GREN', 'ROCKET', 'PLASMA', 'FLAME', 'RAIL', 'BFG',
       'EXPLODE', 'PICK', 'WEAPON', 'HURT', 'DIE', 'RESPAWN', 'POWER', 'MENU', 'BOUNCE', 'PUFF', 'ARMOR',
       'GIB', 'EMPTY', 'SELECT']
# all Brutal Doom: D_DM08 is the title theme, an excerpt of D_DM07 the (unlooped) victory jingle
MUSIC = ['title', 'win', 'dm05', 'dm06', 'dm07', 'dm10']

def build_sfx():
    ents = ['{0,0}']
    for s in SFX:
        w = wave.open(os.path.join(MD, 'sfx', s.lower() + '.wav'))
        assert w.getframerate() == 13300 and w.getsampwidth() == 1 and w.getnchannels() == 1, s
        d = w.readframes(w.getnframes())
        pcm = bytes(((b - 128) & 0xFF) for b in d)          # signed 8-bit
        off = blob.add(pcm, 2)
        ents.append('{B(%d),%d}' % (off, len(pcm)))
    C.append('const Pcm sfx_tab[%d] = { %s };\n' % (len(ents), ', '.join(ents)))
    H.append('enum { SFX_NONE, %s, NSFX };' % ', '.join('SFX_' + s for s in SFX))

VGM_LEN = {0x90: 5, 0x91: 5, 0x92: 6, 0x93: 11, 0x94: 2, 0x95: 5, 0x50: 2, 0x52: 3, 0x53: 3,
           0x61: 3, 0x62: 1, 0x63: 1, 0x4f: 2, 0xe0: 5}

def convert_vgm(path):
    """VGM -> compact frame stream for the 68000 player:
         0x52 r v / 0x53 r v   YM2612 port 0 / 1 write
         0x50 v                PSG write
         0x95 id               DAC drum (played by the 32X PWM mixer)
         0x62                  end of frame (one VBlank)
         0x66                  jump to the loop point (4-byte big-endian offset follows;
                               0xFFFFFFFF: the song has no loop, stop)
       data blocks become drum samples."""
    d = open(path, 'rb').read()
    off = 0x34 + struct.unpack_from('<I', d, 0x34)[0]
    loopabs = 0x1C + struct.unpack_from('<I', d, 0x1C)[0] if struct.unpack_from('<I', d, 0x1C)[0] else None
    out = bytearray()
    blocks = []
    p = off
    loop_out = 0
    pending_wait = 0
    while p < len(d):
        if loopabs is not None and p == loopabs:
            loop_out = len(out)
        b = d[p]
        if b == 0x66:
            break
        if b == 0x67:
            n = struct.unpack_from('<I', d, p + 3)[0]
            blocks.append(d[p + 7:p + 7 + n])
            p += 7 + n
            continue
        if 0x70 <= b <= 0x8F:
            p += 1
            continue
        L = VGM_LEN[b]
        if b in (0x52, 0x53):
            r, v = d[p + 1], d[p + 2]
            if not (b == 0x52 and r in (0x2A, 0x2B)):     # the 32X plays the DAC drums
                out += bytes([b, r, v])
        elif b == 0x50:
            out += bytes([0x50, d[p + 1]])
        elif b == 0x62:
            out.append(0x62)
        elif b == 0x95:
            out += bytes([0x95, d[p + 2]])
        elif b == 0x61 or b == 0x63:
            raise ValueError('unexpected wait in %s' % path)
        p += L
    out.append(0x66)
    out += struct.pack('>I', loop_out if loopabs is not None else 0xFFFFFFFF)
    return bytes(out), blocks

def build_music():
    drum_blocks = None
    ents = []
    for m in MUSIC:
        data, blocks = convert_vgm(os.path.join(MD, 'music', m + '.vgm'))
        if drum_blocks is None:
            drum_blocks = blocks
        assert blocks == drum_blocks, 'songs share one drum kit'
        off = blob.add(data, 256)
        ents.append('B(%d)' % off)
    C.append('const unsigned char * const music_tab[%d] = { %s };\n' % (len(ents), ', '.join(ents)))
    H.append('enum { %s, NSONGS };' % ', '.join('MUS_' + m.upper() for m in MUSIC))
    dents = []
    for blk in drum_blocks:
        pcm = bytes(((x - 128) & 0xFF) for x in blk)
        off = blob.add(pcm, 2)
        dents.append('{B(%d),%d}' % (off, len(pcm)))
    C.append('const Pcm drum_tab[%d] = { %s };\n' % (len(dents), ', '.join(dents)))
    H.append('#define NDRUMS %d' % len(dents))

# ------------------------------------------------------------------ names
def build_names():
    def strs(n, l):
        return 'const char * const %s[%d] = { %s };\n' % (n, len(l), ', '.join('"%s"' % s for s in l))
    C.append(strs('skin_names', D['skin_names']))
    C.append(strs('weapon_names', D['weapon_names']))
    H.append('#define NSKINS %d' % D['NSKINS'])
    H.append('#define NSKINGFX %d' % D['NSKINGFX'])
    H.append('#define G_SKIN0 %d' % D['G_SKIN0'])
    H.append('#define NWEAPONS %d' % D['NWEAPONS'])
    names = ['MEDKIT', 'ARMOR', 'AMMO', 'W_SHOTGUN', 'W_SSG', 'W_RIFLE', 'W_MINIGUN', 'W_GREN', 'W_ROCKET',
             'W_PLASMA', 'W_FLAME', 'W_RAIL', 'W_BFG', 'POWER', 'PLASMA', 'GRENADE', 'ROCKET', 'FLAME0', 'FLAME1',
             'BFGBALL', 'EXPLO0', 'EXPLO1', 'EXPLO2', 'PUFF', 'SPARK', 'TFOG0', 'TFOG1', 'BLOOD0', 'BLOOD1', 'MEGA1']
    assert len(names) == D['G_SKIN0']
    for i, n in enumerate(names):
        H.append('#define G_%s %d' % (n, i))

def main():
    # The ROM is over 2 MB, so the save RAM at $200000 hides its top while it
    # is switched in (md/m68k_crt1.s).  Everything the slave's mixer or the
    # 68000 may read meanwhile goes first, well below 2 MB.
    build_palette()
    build_sfx()
    build_music()
    build_tiles()
    build_title()
    build_sprites()
    build_weapons()
    build_arenas()
    build_names()
    blob.align(16)
    open(os.path.join(GEN, 'blob.bin'), 'wb').write(blob.b)
    src = ['/* generated by tools/build_assets.py - do not edit */',
           '#include "assets.h"',
           'extern const unsigned char asset_blob[];',
           '#define B(o) (asset_blob + (o))', ''] + C
    open(os.path.join(GEN, 'assets.c'), 'w').write('\n'.join(src))
    hdr = ['/* generated by tools/build_assets.py - do not edit */', '#ifndef ASSETS_H', '#define ASSETS_H',
           '#include "assettypes.h"'] + H + [
           'extern const SprImg spr_tab[NSPR], wpn_tab[NWEAPONS * 3];',
           'extern const unsigned short wpn_split_scale[NWEAPONS];',
           'extern const unsigned char * const face_tiles[NSKINS];',
           'extern const unsigned char skin_color[NSKINS];',
           'extern const unsigned char * const title_img;',
           'extern const unsigned short title_cram[32], doom_cram[256];',
           'extern const ArenaGfx arena_tab[NARENAS];',
           'extern const char * const level_names[NARENAS], * const skin_names[NSKINS], * const weapon_names[NWEAPONS];',
           'extern const Pcm sfx_tab[NSFX], drum_tab[NDRUMS];',
           'extern const unsigned char * const music_tab[NSONGS];',
           '#endif']
    open(os.path.join(GEN, 'assets.h'), 'w').write('\n'.join(hdr) + '\n')
    print('blob: %d KB' % (len(blob.b) // 1024))

if __name__ == '__main__':
    main()
