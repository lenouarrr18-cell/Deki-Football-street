"""
Lecture du maillage de base MakeHuman (CC0) et application des cibles de morphologie.
Sans dependance a Blender : numpy seulement.

Repere MakeHuman : +y en haut, +z vers l'avant (le visage), +x a gauche du personnage, unites en
decimetres. On convertit en metres, pieds au sol, dans le repere du jeu (identique : +x a gauche du
joueur, +z vers l'avant).
"""
import os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, '..', '..', 'assets_src', 'makehuman'))


class BaseMesh:
    def __init__(self, path=os.path.join(SRC, 'base.obj')):
        v, vt, faces = [], [], []
        group = None
        with open(path) as f:
            for line in f:
                if line.startswith('v '):
                    v.append([float(x) for x in line.split()[1:4]])
                elif line.startswith('vt '):
                    vt.append([float(x) for x in line.split()[1:3]])
                elif line.startswith('g '):
                    group = line.split()[1]
                elif line.startswith('f '):
                    vi, ti = [], []
                    for tok in line.split()[1:]:
                        p = tok.split('/')
                        vi.append(int(p[0]) - 1)
                        ti.append(int(p[1]) - 1 if len(p) > 1 and p[1] else -1)
                    faces.append((group, vi, ti))
        self.v0 = np.array(v, dtype=np.float64)
        self.vt = np.array(vt, dtype=np.float64)
        self.faces = faces
        self.groups = {}
        for i, (g, vi, ti) in enumerate(faces):
            self.groups.setdefault(g, []).append(i)

    def group_verts(self, name, v=None):
        idx = sorted({k for fi in self.groups[name] for k in self.faces[fi][1]})
        return np.array(idx, dtype=np.int64)

    def center(self, name, v):
        return v[self.group_verts(name)].mean(axis=0)


_target_cache = {}


def load_target(name):
    """Cible MakeHuman : lignes 'indice dx dy dz'."""
    if name in _target_cache:
        return _target_cache[name]
    path = os.path.join(SRC, 'targets', name.replace('/', '__') + '.target')
    idx, d = [], []
    with open(path) as f:
        for line in f:
            if not line.strip() or line.startswith('#'):
                continue
            p = line.split()
            idx.append(int(p[0]))
            d.append([float(p[1]), float(p[2]), float(p[3])])
    t = (np.array(idx, dtype=np.int64), np.array(d, dtype=np.float64))
    _target_cache[name] = t
    return t


def morph(base, targets):
    """targets : liste (nom, poids). Renvoie les positions en decimetres."""
    v = base.v0.copy()
    for name, w in targets:
        if abs(w) < 1e-6:
            continue
        idx, d = load_target(name)
        v[idx] += d * w
    return v


def to_game_units(base, v, hip_height):
    """Metres, sol a y = 0, hanches (articulations des cuisses) a hip_height."""
    v = v * 0.1
    ground = base.center('joint-ground', v)[1]
    v = v - np.array([0.0, ground, 0.0])
    hip = 0.5 * (base.center('joint-l-upper-leg', v) + base.center('joint-r-upper-leg', v))
    s = hip_height / hip[1]
    v = v * s
    # centrer le bassin sur l'axe vertical du joueur
    hip = hip * s
    v[:, 0] -= hip[0]
    v[:, 2] -= hip[2]
    return v
