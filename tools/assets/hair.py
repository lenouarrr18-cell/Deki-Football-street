"""
Coiffures, barbes et yeux, construits sur la tete realiste.

Les cheveux partent du cuir chevelu de la tete (faces au-dessus de la ligne d'implantation : front,
tempes au-dessus des oreilles, nuque), decale selon le style (ras, courts, afro, coupe haute, boucles,
tresses plaquees, crete...), plus des volumes ajoutes (dreadlocks, tresses, chignon, queue de cheval, pics).
Tout suit l'os de la tete.
"""
import math
import numpy as np

HAIR_TEX = 64
EYE_TEX = 32


class HeadRef:
    def __init__(self, body):
        base = body.base
        sh = body.head_shift
        self.eye_l = base.center('joint-l-eye', body.v_all) + sh
        self.eye_r = base.center('joint-r-eye', body.v_all) + sh
        self.mouth = base.center('joint-mouth', body.v_all) + sh
        self.top = base.center('joint-head-2', body.v_all) + sh
        self.eye_y = 0.5 * (self.eye_l[1] + self.eye_r[1])
        hv = body.v[body.dom == 2]
        hv = hv[hv[:, 1] > self.eye_y - 0.02]
        self.c = np.array([0.0, self.eye_y + 0.01, 0.5 * (hv[:, 2].min() + hv[:, 2].max()) - 0.01])

    def hairline(self, p):
        d = p - self.c
        th = math.atan2(d[0], d[2])            # 0 devant, +-pi derriere
        f = (1 - math.cos(th)) * 0.5
        return self.eye_y + 0.058 - 0.13 * f + 0.038 * math.sin(th) ** 2


def scalp_faces(body, head):
    out = []
    for fi, f in enumerate(body.faces):
        if not all(body.dom[k] == 2 for k in f):
            continue
        if all(body.v[k][1] > head.hairline(body.v[k]) for k in f):
            out.append(fi)
    return out


def beard_faces(body, head, kind):
    """kind 'beard' : machoire, menton, moustache ; 'moustache' : au-dessus de la levre."""
    m = head.mouth
    out = []
    for fi, f in enumerate(body.faces):
        if not all(body.dom[k] in (2, 1) for k in f):
            continue
        ok = True
        for k in f:
            p = body.v[k]
            d = p - m
            lips = (d[0] / 0.029) ** 2 + ((d[1] + 0.004) / 0.0135) ** 2 < 1.0
            if lips or p[2] < head.c[2] - 0.035:
                ok = False
                break
            if kind == 'moustache':
                if not (0.006 < d[1] < 0.02 and abs(d[0]) < 0.03 and d[2] > -0.01):
                    ok = False
                    break
            else:
                cheek = d[1] < 0.022 - 0.35 * max(0.0, abs(d[0]) - 0.02)
                if not (d[1] > -0.085 and cheek and abs(d[0]) < 0.075):
                    ok = False
                    break
                if d[1] < -0.05 and d[2] < -0.045:   # dessous de la machoire seulement pres du menton
                    ok = False
                    break
        if ok:
            out.append(fi)
    return out


def rings(faces, nv):
    """Distance (en anneaux) au bord de la piece, pour amincir les cheveux sur la ligne d'implantation."""
    cnt = {}
    adj = [set() for _ in range(nv)]
    for f in faces:
        for i in range(len(f)):
            a, b = f[i], f[(i + 1) % len(f)]
            e = (min(a, b), max(a, b))
            cnt[e] = cnt.get(e, 0) + 1
            adj[a].add(b)
            adj[b].add(a)
    dist = np.full(nv, 99)
    front = [v for e, c in cnt.items() if c == 1 for v in e]
    for v in front:
        dist[v] = 0
    q = list(set(front))
    while q:
        nq = []
        for v in q:
            for w in adj[v]:
                if dist[w] > dist[v] + 1:
                    dist[w] = dist[v] + 1
                    nq.append(w)
        q = nq
    return dist


def noise3(p, seed=0):
    x, y, z = p * 60.0
    return (math.sin(x * 1.7 + seed) * math.sin(y * 2.3 + seed * 0.7) * math.sin(z * 1.9 + seed * 1.3))


def style_offset(style, p, head, ring):
    """Epaisseur des cheveux au point p selon le style."""
    d = p - head.c
    up = max(0.0, d[1] / 0.11)
    taper = [0.3, 0.6, 0.85][ring] if ring < 3 else 1.0
    if style == 'buzz':
        return 0.0028 * taper
    if style == 'short':
        return (0.0045 + 0.0045 * up) * taper
    if style == 'afro':
        return (0.03 + 0.03 * up) * (0.5 + 0.5 * taper)
    if style == 'hightop':
        return (0.006 + 0.085 * up ** 2.2) * taper
    if style == 'curls':
        return (0.012 + 0.012 * up + 0.004 * noise3(p)) * taper
    if style == 'cornrows':
        ridge = abs(math.sin(d[0] * 115.0))
        return (0.0025 + 0.0035 * ridge) * taper
    if style == 'crest':
        return 0.0025 * taper + 0.028 * math.exp(-(d[0] / 0.016) ** 2) * up
    if style == 'mohawk':
        return 0.0025 * taper + 0.055 * math.exp(-(d[0] / 0.016) ** 2) * min(1.0, up * 1.3)
    if style == 'spikes':
        s = max(0.0, noise3(p, 2.0))
        return (0.006 + 0.004 * up) * taper + 0.03 * s ** 2 * up
    if style == 'top':
        return (0.011 + 0.004 * up) * taper if d[1] > 0.06 else -1.0
    raise ValueError(style)


# Coiffures du jeu (HAIR_STYLES = 16, meme ordre que l'editeur) : (piece, couleur 0 cheveux / 1 seconde)
STYLES = [
    [('short', 0)],                                   # Courts
    [('buzz', 0)],                                    # Rases
    [('afro', 0)],                                    # Afro
    [('short', 0), ('tresses', 0)],                   # Tresses
    [('crest', 0)],                                   # Crete
    [('short', 0), ('beard', 0)],                     # Courts et barbe
    [('short', 0), ('dreads', 0)],                    # Dreadlocks
    [('hightop', 0), ('moustache', 0)],               # Coupe haute
    [('short', 0), ('bun', 0)],                       # Chignon
    [('buzz', 0), ('beard', 0)],                      # Rases et barbe
    [('short', 0), ('spikes', 1)],                    # Pics meches
    [('mohawk', 1), ('beard', 0)],                    # Crete teinte
    [('cornrows', 0), ('beard', 0)],                  # Tresses plaquees
    [('short', 0), ('ponytail', 0)],                  # Queue de cheval
    [('curls', 0)],                                   # Boucles
    [('short', 0), ('top', 1), ('moustache', 0)],     # Dessus platine
]


# ---------------------------------------------------------------------------------------------
# Volumes ajoutes
# ---------------------------------------------------------------------------------------------

def tube(path, radius, sides=5):
    """Tube le long d'un chemin (liste de points, rayons) ; renvoie sommets et quads."""
    verts, faces = [], []
    n = len(path)
    for i, (p, r) in enumerate(zip(path, radius)):
        t = path[min(i + 1, n - 1)] - path[max(i - 1, 0)]
        t = t / max(np.linalg.norm(t), 1e-9)
        a = np.cross(t, [0.0, 0.0, 1.0])
        if np.linalg.norm(a) < 1e-3:
            a = np.cross(t, [1.0, 0.0, 0.0])
        a /= np.linalg.norm(a)
        b = np.cross(t, a)
        for k in range(sides):
            ang = 2 * math.pi * k / sides
            verts.append(p + r * (math.cos(ang) * a + math.sin(ang) * b))
    for i in range(n - 1):
        for k in range(sides):
            a0 = i * sides + k
            a1 = i * sides + (k + 1) % sides
            faces.append([a0, a1, a1 + sides, a0 + sides])
    # bout ferme
    tip = len(verts)
    verts.append(path[-1] + (path[-1] - path[-2]) * 0.3)
    for k in range(sides):
        a0 = (n - 1) * sides + k
        a1 = (n - 1) * sides + (k + 1) % sides
        faces.append([a0, a1, tip])
    return verts, faces


def ellipsoid(c, r, segs=8, rings_=6):
    verts, faces = [], []
    for j in range(rings_ + 1):
        ph = math.pi * j / rings_
        for i in range(segs):
            th = 2 * math.pi * i / segs
            verts.append(c + r * np.array([math.sin(ph) * math.cos(th), math.cos(ph), math.sin(ph) * math.sin(th)]))
    for j in range(rings_):
        for i in range(segs):
            a = j * segs + i
            b = j * segs + (i + 1) % segs
            faces.append([a, b, b + segs, a + segs])
    return verts, faces


def merge(parts):
    verts, faces = [], []
    for v, f in parts:
        o = len(verts)
        verts += list(v)
        faces += [[k + o for k in q] for q in f]
    return np.array(verts), faces


def surface_point(head, scalp_v, d):
    """Point du cuir chevelu le plus proche de la direction d depuis le centre de la tete."""
    dirs = scalp_v - head.c
    dirs = dirs / np.linalg.norm(dirs, axis=1, keepdims=True)
    k = int(np.argmax(dirs @ (d / np.linalg.norm(d))))
    return scalp_v[k]


def extra_volume(kind, head, scalp_v):
    rng = np.random.RandomState(7)
    c = head.c
    if kind == 'dreads':
        parts = []
        for i in range(16):
            ang = math.pi * (0.25 + 1.5 * i / 15.0)          # des tempes a la nuque, par l'arriere
            el = 0.35 + 0.45 * rng.rand()
            d = np.array([math.sin(ang) * math.cos(el), math.sin(el), math.cos(ang) * math.cos(el)])
            p0 = surface_point(head, scalp_v, d) + d * 0.004
            out = np.array([d[0], 0.0, d[2]])
            out /= max(np.linalg.norm(out), 1e-6)
            L = 0.13 + 0.06 * rng.rand()
            path = [p0 + out * 0.012 * s - np.array([0, L * s, 0]) + out * 0.02 * s * s for s in (0, 0.33, 0.66, 1.0)]
            parts.append(tube(path, [0.0085, 0.008, 0.0075, 0.007], 4))
        return merge(parts)
    if kind == 'tresses':
        parts = []
        for i in range(8):
            x = -0.05 + 0.1 * i / 7.0
            d = np.array([x * 6, 0.25, -1.0])
            p0 = surface_point(head, scalp_v, d)
            path = [p0 + np.array([x * 0.2 * s, -0.2 * s, -0.025 * s]) for s in (0, 0.25, 0.5, 0.75, 1.0)]
            parts.append(tube(path, [0.009, 0.0085, 0.008, 0.0075, 0.006], 4))
        return merge(parts)
    if kind == 'bun':
        p = surface_point(head, scalp_v, np.array([0, 0.8, -0.6]))
        return merge([ellipsoid(p + np.array([0, 0.025, -0.02]), np.array([0.042, 0.036, 0.042]), 8, 5)])
    if kind == 'ponytail':
        p0 = surface_point(head, scalp_v, np.array([0, 0.45, -1.0]))
        path = [p0 + np.array([0, -0.0, -0.01]), p0 + np.array([0, -0.05, -0.05]), p0 + np.array([0, -0.12, -0.06]),
                p0 + np.array([0, -0.19, -0.05])]
        return merge([tube(path, [0.022, 0.024, 0.018, 0.01], 6),
                      ellipsoid(p0 + np.array([0, -0.0, -0.012]), np.array([0.02, 0.016, 0.016]), 6, 4)])
    raise ValueError(kind)


def spherical_uv(head, p):
    d = p - head.c
    u = 0.5 + math.atan2(d[0], d[2]) / (2 * math.pi)
    v = 0.5 - d[1] / 0.3
    return (u, min(max(v, 0.0), 1.0))


# ---------------------------------------------------------------------------------------------
# Textures procedurales
# ---------------------------------------------------------------------------------------------

def hair_texture(size=HAIR_TEX):
    """Meches : bruit allonge, clair-obscur, en gris (teinte au rendu par la couleur des cheveux)."""
    rng = np.random.RandomState(3)
    t = np.zeros((size, size))
    for octave, amp in ((4, 0.5), (8, 0.3), (16, 0.2)):
        g = rng.rand(octave, octave * 4)
        y = np.linspace(0, octave, size, endpoint=False)
        x = np.linspace(0, octave * 4, size, endpoint=False)
        gy = g[(y.astype(int)) % octave][:, (x.astype(int)) % (octave * 4)]
        t += amp * gy
    fine = rng.rand(size, size)
    t = 0.55 + 0.35 * (t - t.mean()) / (t.std() + 1e-6) * 0.5 + 0.25 * (fine - 0.5)
    t = np.clip(t, 0.25, 1.0)
    return np.repeat(t[:, :, None], 3, axis=2)


def eye_texture(size=EYE_TEX):
    """Oeil vu de face : blanc, iris brun fonce, pupille, reflet."""
    y, x = np.mgrid[0:size, 0:size]
    u = (x + 0.5) / size - 0.5
    v = (y + 0.5) / size - 0.5
    r = np.hypot(u, v)
    col = np.ones((size, size, 3)) * np.array([0.93, 0.9, 0.86])
    iris = r < 0.24
    shade = np.clip(1.0 - (r / 0.24) ** 2 * 0.35, 0, 1)
    col[iris] = (np.array([0.30, 0.17, 0.08])[None, :] * shade[iris][:, None])
    col[r < 0.10] = np.array([0.03, 0.02, 0.02])
    hl = np.hypot(u + 0.06, v + 0.07) < 0.04
    col[hl] = np.array([0.95, 0.95, 0.95])
    edge = r > 0.42
    col[edge] *= 0.75
    return col
