"""
Chaine d'assets des joueurs : MakeHuman (CC0) -> Blender -> donnees PSP.

  blendenv/bin/python tools/assets/build_players.py [--preview DIR]

Etapes : morphologie (cibles africaines, musculature), poids automatiques de Blender sur notre
squelette de 13 os, recalage sur les longueurs du squelette d'animation, decoupage peau / maillot /
short / chaussettes / chaussures, decimation pour la PSP, cuisson des textures (occlusion ambiante,
levres, sourcils, ongles) avec Cycles, export en C (src/player_assets.c).
"""
import os
import sys
import math
import argparse

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

from mhbase import BaseMesh, morph, to_game_units  # noqa: E402
from rig import BONES, mesh_joints, skeleton_rest, retarget, bind_rotation  # noqa: E402
import blendutil as bu  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
BI = {b: i for i, b in enumerate(BONES)}

# ---------------------------------------------------------------------------------------------
# Morphologies et visages
# ---------------------------------------------------------------------------------------------

BODY = [('macrodetails/african-male-young', 1.0),
        ('macrodetails/universal-male-young-maxmuscle-averageweight', 0.55),
        ('macrodetails/proportions/male-young-averagemuscle-averageweight-idealproportions', 0.8)]

# Visages : variations du crane, du nez, de la bouche, du menton (cibles CC0 MakeHuman).
FACES = [
    [],
    [('nose/nose-scale-horiz-incr', 0.6), ('nose/nose-flaring-incr', 0.7), ('mouth/mouth-scale-horiz-incr', 0.4),
     ('chin/chin-width-incr', 0.6), ('mouth/mouth-lowerlip-volume-incr', 0.3)],
    [('nose/nose-width1-decr', 0.7), ('mouth/mouth-lowerlip-volume-incr', 0.7), ('eyebrows/eyebrows-trans-down', 0.5),
     ('chin/chin-width-decr', 0.4)],
    [('nose/nose-width1-incr', 0.8), ('nose/nose-flaring-incr', 0.5), ('mouth/mouth-scale-horiz-decr', 0.4),
     ('chin/chin-width-incr', 0.3), ('eyebrows/eyebrows-trans-up', 0.4)],
]

# Budget en triangles par piece (une equipe de 6 : environ 2 600 triangles par joueur).
TRIS = {'head': 820, 'arms': 200, 'hands': 240, 'legs': 140, 'shirt': 560, 'shorts': 260, 'socks': 180, 'boots': 200}

TEX = {'head': 128, 'arms': 64, 'hands': 32, 'legs': 32}
BAKE_SAMPLES = 48


# ---------------------------------------------------------------------------------------------
# Construction du corps haute definition
# ---------------------------------------------------------------------------------------------

def body_faces(base):
    fids = base.groups['body']
    used = sorted({k for fi in fids for k in base.faces[fi][1]})
    remap = {o: i for i, o in enumerate(used)}
    faces = [[remap[k] for k in base.faces[fi][1]] for fi in fids]
    uvs = [[base.vt[t] for t in base.faces[fi][2]] for fi in fids]
    return np.array(used), faces, uvs


def vertex_normals(verts, faces):
    n = np.zeros_like(verts)
    for f in faces:
        p = verts[f]
        fn = np.zeros(3)
        for i in range(len(f)):
            fn += np.cross(p[i], p[(i + 1) % len(f)])
        for k in f:
            n[k] += fn
    l = np.linalg.norm(n, axis=1, keepdims=True)
    l[l < 1e-12] = 1
    return n / l


class Body:
    """Corps haute definition recale, poids, articulations et parametres de region."""

    def __init__(self, base, targets):
        v = to_game_units(base, morph(base, targets), 0.92)
        self.base = base
        self.v_all = v
        used, faces, uvs = body_faces(base)
        self.used, self.faces, self.uvs = used, faces, uvs
        vb = v[used]
        j, wrist = mesh_joints(base, v)
        bu.reset_scene()
        ob = bu.make_mesh('body_hi', vb, faces)
        arm = bu.make_armature(j)
        W = bu.auto_weights(ob, arm)
        W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
        self.W = W
        origin, length, s_t = skeleton_rest(j, wrist)
        self.v, self.joint, self.A = retarget(vb, W, j, wrist, origin, length, s_t)
        self.s_t = s_t
        # axes et longueurs du jeu (pose de liaison) pour les parametres de region
        self.axis, self.len = {}, {}
        ends = {}
        for side in ('L', 'R'):
            o, no, S = self.A['FARM_' + side]
            ends['FARM_' + side] = no + S @ (wrist[side] - o)
            ends['UARM_' + side] = self.joint['FARM_' + side]
            ends['THIGH_' + side] = self.joint['SHIN_' + side]
            ends['SHIN_' + side] = self.joint['FOOT_' + side]
        self.ends = ends
        for b, e in ends.items():
            d = e - self.joint[b]
            self.len[b] = float(np.linalg.norm(d))
            self.axis[b] = d / self.len[b]
        self.bind = {}
        for b in BONES:
            R = bind_rotation(b, self.joint, ends.get(b, self.joint[b]))
            self.bind[b] = (R, self.joint[b].copy())
        self.n = vertex_normals(self.v, faces)
        self.dom = np.argmax(W, axis=1)
        # helpers (yeux, cheveux) : suivent la tete
        oh, nh, Sh = self.A['HEAD']
        self.head_shift = nh - oh

    def t_along(self, b, p):
        return (p - self.joint[b]) @ self.axis[b] / self.len[b]

    def helper(self, name):
        """Maillage d'aide MakeHuman (yeux, cheveux) : sommets recales avec la tete."""
        base = self.base
        fids = base.groups[name]
        used = sorted({k for fi in fids for k in base.faces[fi][1]})
        remap = {o: i for i, o in enumerate(used)}
        faces = [[remap[k] for k in base.faces[fi][1]] for fi in fids]
        uvs = [[base.vt[t] for t in base.faces[fi][2]] for fi in fids]
        return self.v_all[used] + self.head_shift, faces, uvs


# ---------------------------------------------------------------------------------------------
# Regions
# ---------------------------------------------------------------------------------------------

def classify(body):
    """Region de chaque face pour la peau (avec marge sous les vetements) et pour les vetements."""
    v, dom = body.v, body.dom
    neck_y = body.joint['HEAD'][1]
    waist_y = body.joint['PELVIS'][1] + 0.08
    vt = {}
    nv = len(v)
    reg_cloth = np.full(nv, '', dtype=object)
    reg_skin = np.full(nv, '', dtype=object)
    for i in range(nv):
        b = BONES[dom[i]]
        p = v[i]
        if b == 'HEAD':
            reg_skin[i] = 'head'
            continue
        if b in ('TORSO', 'PELVIS'):
            if b == 'TORSO' and p[1] > neck_y - 0.045 and abs(p[0]) < 0.085:
                reg_skin[i] = 'head'          # cou
                if p[1] < neck_y - 0.03:
                    reg_cloth[i] = 'shirt'     # col
                continue
            reg_cloth[i] = 'shirt' if p[1] > waist_y - 0.06 else 'shorts'
            if p[1] < waist_y + 0.02 and p[1] > waist_y - 0.06:
                pass
            continue
        kind = b[:-2]
        t = body.t_along(b, p) if b in body.axis else 0.0
        if kind == 'UARM':
            if t < 0.48:
                reg_cloth[i] = 'shirt'
            if t > 0.38:
                reg_skin[i] = 'arms'
        elif kind == 'FARM':
            reg_skin[i] = 'hands' if t > 0.97 else 'arms'
        elif kind == 'THIGH':
            if t < 0.6:
                reg_cloth[i] = 'shorts'
            if t > 0.5:
                reg_skin[i] = 'legs'
        elif kind == 'SHIN':
            if t < 0.24:
                reg_skin[i] = 'legs'
            if t > 0.14:
                reg_cloth[i] = 'boots' if t > 0.93 else 'socks'
        elif kind == 'FOOT':
            reg_cloth[i] = 'boots'
    return reg_skin, reg_cloth


def face_sets(body, reg):
    out = {}
    for fi, f in enumerate(body.faces):
        labels = [reg[k] for k in f]
        best = max(set(labels), key=labels.count)
        if best:
            # une face au bord d'une region est gardee si au moins un sommet y est (pas de trou)
            out.setdefault(best, []).append(fi)
        for lab in set(labels):
            if lab and lab != best and labels.count(lab) >= 2:
                out.setdefault(lab, []).append(fi)
    return out


CLOTH_OFFSET = {'shirt': 0.009, 'shorts': 0.012, 'socks': 0.004, 'boots': 0.008}


def cloth_offset(body, region, idx):
    """Decalage des vetements le long de la normale : short evase vers le bas, manches amples."""
    off = np.full(len(idx), CLOTH_OFFSET[region])
    for k, i in enumerate(idx):
        b = BONES[body.dom[i]]
        if region == 'shorts' and b.startswith('THIGH'):
            t = max(0.0, body.t_along(b, body.v[i]))
            off[k] += 0.035 * t
        if region == 'shirt' and b.startswith('UARM'):
            t = max(0.0, body.t_along(b, body.v[i]))
            off[k] += 0.012 * t
        if region == 'shirt' and b in ('PELVIS',):
            off[k] += 0.006
    return off


# ---------------------------------------------------------------------------------------------
# Pieces Blender (decimation, poids, UV)
# ---------------------------------------------------------------------------------------------

def make_piece(body, name, fids, with_uv=True):
    used = sorted({k for fi in fids for k in body.faces[fi]})
    remap = {o: i for i, o in enumerate(used)}
    verts = body.v[used].copy()
    faces = [[remap[k] for k in body.faces[fi]] for fi in fids]
    uvs = [body.uvs[fi] for fi in fids] if with_uv else None
    ob = bu.make_mesh(name, verts, faces, uvs)
    add_groups(ob, body.W[used])
    return ob, np.array(used)


def add_groups(ob, W):
    for b in BONES:
        g = ob.vertex_groups.new(name=b)
        col = W[:, BI[b]]
        for i in np.nonzero(col > 1e-4)[0]:
            g.add([int(i)], float(col[i]), 'REPLACE')


def boundary_verts(ob):
    cnt = {}
    for poly in ob.data.polygons:
        vs = list(poly.vertices)
        for i in range(len(vs)):
            e = tuple(sorted((vs[i], vs[(i + 1) % len(vs)])))
            cnt[e] = cnt.get(e, 0) + 1
    out = set()
    for e, c in cnt.items():
        if c == 1:
            out.update(e)
    return out


def snap_edge(body, region, gi, p):
    """Ramene un sommet de bord de vetement sur une ligne nette (col, ourlets)."""
    b = BONES[body.dom[gi]]
    p = p.copy()

    def along(bone, t_target):
        t = body.t_along(bone, p)
        return p + body.axis[bone] * (t_target - t) * body.len[bone]
    neck = body.joint['HEAD']
    if region == 'shirt':
        if b.startswith('UARM') or b.startswith('FARM'):
            return along('UARM_' + b[-1], 0.48)
        if p[1] > body.joint['UARM_L'][1] - 0.06:
            dz, dx = p[2] - neck[2], p[0] - neck[0]
            front = max(0.0, dz / max(math.hypot(dx, dz), 1e-6))
            p[1] = neck[1] - 0.035 - 0.04 * front ** 2
            return p
        p[1] = body.joint['PELVIS'][1] + 0.02
        return p
    if region == 'shorts':
        if b.startswith('THIGH') or b.startswith('SHIN'):
            return along('THIGH_' + b[-1], 0.6)
        p[1] = body.joint['PELVIS'][1] + 0.06
        return p
    if region == 'socks':
        if b.startswith('SHIN') and body.t_along(b, p) < 0.5:
            return along(b, 0.16)
        if b.startswith('THIGH'):
            return along('SHIN_' + b[-1], 0.16)
        return p
    if region == 'boots':
        if b.startswith('SHIN'):
            return along(b, 0.93)
        return p
    return p


def offset_piece(ob, body, used, region):
    off = cloth_offset(body, region, used)
    n = body.n[used]
    edge = boundary_verts(ob)
    for i, v in enumerate(ob.data.vertices):
        p = body.v[used[i]]
        if i in edge:
            p = snap_edge(body, region, used[i], p)
        p = p + n[i] * off[i]
        v.co = Vector(tuple(map(float, p)))
    ob.data.update()


def boots_shape(ob):
    """Chaussure : pied lisse (plus d'orteils), gonfle, semelle a plat au sol."""
    smooth_piece(ob, 0.9, 30)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.normal_update()
    for v in bm.verts:
        v.co += v.normal * 0.01
        if v.co[1] < 0.012:
            v.co[1] = 0.004 if v.co[1] < 0.004 else v.co[1]
    bm.to_mesh(me)
    bm.free()
    me.update()


def smooth_piece(ob, factor=0.6, iterations=6):
    m = ob.modifiers.new('smooth', 'SMOOTH')
    m.factor = factor
    m.iterations = iterations
    bu.apply_modifier(ob, m)


def decimate(ob, tris):
    nt = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    if nt <= tris:
        return
    m = ob.modifiers.new('dec', 'DECIMATE')
    m.decimate_type = 'COLLAPSE'
    m.ratio = tris / nt
    m.use_collapse_triangulate = True
    m.delimit = {'UV'}
    bu.apply_modifier(ob, m)


# version allegee (joueurs lointains, ombres projetees) : memes UV et textures
LOD_TRIS = {'head': 200, 'arms': 64, 'hands': 36, 'legs': 56, 'shirt': 150, 'shorts': 76, 'socks': 48,
            'boots': 56}
LOD_HAIR = 0.3


def lod_copy(ob, tris):
    c = ob.copy()
    c.data = ob.data.copy()
    c.name = ob.name + '_lod'
    bpy.context.scene.collection.objects.link(c)
    decimate(c, tris)
    return c


def triangulate(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()


def fit_uv_bbox(ob, margin=0.02):
    """Recadre les UV MakeHuman de la piece sur toute la texture."""
    uv = ob.data.uv_layers.active.data
    a = np.array([d.uv[:] for d in uv])
    lo, hi = a.min(0), a.max(0)
    s = (1 - 2 * margin) / max(hi - lo)
    for d in uv:
        d.uv = ((d.uv[0] - lo[0]) * s + margin, (d.uv[1] - lo[1]) * s + margin)


def smart_uv(ob, margin=0.02):
    """Nouvelles UV compactes pour la piece basse definition : les ilots MakeHuman sont disperses
    dans l'atlas du corps entier et laissaient la plupart des texels vides (peau noire en jeu)."""
    bu.select_only(ob, active=ob)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=margin, area_weight=0.0, scale_to_bounds=True)
    bpy.ops.object.mode_set(mode='OBJECT')


def head_uv(ob):
    """Projection cylindrique de la tete : visage d'un seul tenant au centre (u = 0.5), couture
    derriere le crane (sous les cheveux). Les faces qui la chevauchent depassent u = 1 et lisent,
    en GU_REPEAT, les texels voisins du debut de la bande."""
    me = ob.data
    P = np.array([v.co[:] for v in me.vertices])
    y0, y1 = P[:, 1].min(), P[:, 1].max()
    upper = P[P[:, 1] > y0 + 0.6 * (y1 - y0)]
    cz = float(upper[:, 2].mean())
    uvl = me.uv_layers.active or me.uv_layers.new(name='UVMap')
    for poly in me.polygons:
        uvs = []
        for li in poly.loop_indices:
            p = P[me.loops[li].vertex_index]
            u = 0.5 + math.atan2(p[0], p[2] - cz) / (2 * math.pi)
            v = 0.02 + 0.96 * (p[1] - y0) / (y1 - y0)
            uvs.append([u, v])
        if max(q[0] for q in uvs) - min(q[0] for q in uvs) > 0.5:
            for q in uvs:
                if q[0] < 0.5:
                    q[0] += 1.0
        for li, q in zip(poly.loop_indices, uvs):
            uvl.data[li].uv = q


def dilate(px, mask, steps=8):
    """Etend les texels cuits sur les texels vides voisins (filtrage et mipmaps sans bord noir)."""
    px = px.copy()
    m = mask.copy()
    for _ in range(steps):
        acc = np.zeros_like(px)
        cnt = np.zeros(m.shape)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            acc += np.roll(np.roll(px * m[..., None], dy, 0), dx, 1)
            cnt += np.roll(np.roll(m, dy, 0), dx, 1)
        grow = (~m) & (cnt > 0)
        px[grow] = acc[grow] / cnt[grow][:, None]
        m = m | grow
    return px


# ---------------------------------------------------------------------------------------------
# Cuisson des textures
# ---------------------------------------------------------------------------------------------

def paint_colors(body, idx):
    """Couleur de base (avant la teinte de peau, multipliee au rendu) : levres, sourcils, ongles,
    paumes et plantes plus claires, interieur des yeux sombre."""
    base = body.base
    v = body.v[idx]
    col = np.ones((len(idx), 3)) * 1.0
    # le joint MakeHuman de la bouche est sous le nez : les levres sont ~3 cm plus bas
    mouth = base.center('joint-mouth', body.v_all) + body.head_shift + np.array([0.0, -0.032, 0.0])
    front = max(body.v[i][2] for i in idx)
    eyes = [base.center('joint-l-eye', body.v_all) + body.head_shift,
            base.center('joint-r-eye', body.v_all) + body.head_shift]
    for k, p in enumerate(v):
        d = p - mouth
        # levres : ellipse devant la bouche
        e = (d[0] / 0.027) ** 2 + ((d[1] + 0.004) / 0.012) ** 2
        if e < 1.0 and p[2] > front - 0.035:   # surface avant seulement (pas la cavite)
            w = min(1.0, (1.0 - e) * 3.0)
            col[k] = col[k] * (1 - w) + np.array([0.62, 0.42, 0.42]) * w
        for ec in eyes:
            de = p - ec
            # sourcils : arc au-dessus de l'oeil
            yb = 0.019 + 0.004 * (1 - (de[0] / 0.024) ** 2)
            ax = abs(de[0]) / 0.022
            if ax < 1.0 and abs(de[1] - yb) < 0.0032 * (1.15 - 0.5 * ax) and de[2] > -0.02:
                w = 0.75 * (1.0 - ax ** 3)
                col[k] = col[k] * (1 - w) + np.array([0.16, 0.12, 0.10]) * w
            # bord des paupieres : trait sombre (cils)
            r = math.hypot(de[0] / 0.016, de[1] / 0.008)
            if 0.85 < r < 1.15 and de[2] > 0.0 and de[1] > -0.002:
                col[k] = col[k] * 0.45
    return col


def set_vertex_colors(ob, cols):
    me = ob.data
    attr = me.color_attributes.new('col', 'FLOAT_COLOR', 'POINT')
    for i, c in enumerate(cols):
        attr.data[i].color = (float(c[0]), float(c[1]), float(c[2]), 1.0)


def bake_material(ob, img):
    mat = bpy.data.materials.new(ob.name + '_mat')
    mat.use_nodes = True
    nt = mat.node_tree
    tex = nt.nodes.new('ShaderNodeTexImage')
    tex.image = img
    nt.nodes.active = tex
    ob.data.materials.clear()
    ob.data.materials.append(mat)


def emit_material(ob):
    mat = bpy.data.materials.new(ob.name + '_emit')
    mat.use_nodes = True
    nt = mat.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    em = nt.nodes.new('ShaderNodeEmission')
    ca = nt.nodes.new('ShaderNodeVertexColor')
    ca.layer_name = 'col'
    nt.links.new(ca.outputs['Color'], em.inputs['Color'])
    nt.links.new(em.outputs['Emission'], out.inputs['Surface'])
    ob.data.materials.clear()
    ob.data.materials.append(mat)


def bake(hi, lo, size, kind):
    img = bpy.data.images.new(lo.name + '_' + kind, size, size, alpha=False, float_buffer=True)
    bake_material(lo, img)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = BAKE_SAMPLES
    sc.render.bake.use_selected_to_active = True
    sc.render.bake.cage_extrusion = 0.015
    sc.render.bake.max_ray_distance = 0.035
    sc.render.bake.margin = 4
    if kind == 'EMIT':
        emit_material(hi)
    else:
        mat = bpy.data.materials.new(hi.name + '_ao')
        hi.data.materials.clear()
        hi.data.materials.append(mat)
    # seules les deux pieces comptent ; la basse definition ne doit pas occulter la haute (AO noire)
    for o in bpy.context.view_layer.objects:
        o.hide_render = o not in (hi, lo)
    for attr in ('visible_diffuse', 'visible_glossy', 'visible_shadow', 'visible_transmission',
                 'visible_volume_scatter'):
        setattr(lo, attr, False)
    if sc.world is None:
        sc.world = bpy.data.worlds.new('w')
    sc.world.light_settings.distance = 0.25
    bu.select_only(hi, lo, active=lo)
    bpy.ops.object.bake(type=kind)
    px = np.array(img.pixels[:]).reshape(size, size, 4)[:, :, :3]
    return px[::-1]   # ligne 0 en haut (convention PSP)


# ---------------------------------------------------------------------------------------------
# Export
# ---------------------------------------------------------------------------------------------

class Piece:
    def __init__(self, name):
        self.name = name
        self.pos, self.nrm, self.uv, self.w, self.tris = [], [], [], [], []
        self.palette = []


ALLOWED = {
    'head': ['HEAD', 'TORSO'],
    'eyes': ['HEAD'], 'hair': ['HEAD'],
    'arms': ['TORSO', 'UARM_L', 'FARM_L', 'UARM_R', 'FARM_R'],
    'hands': ['FARM_L', 'FARM_R'],
    'legs': ['THIGH_L', 'SHIN_L', 'THIGH_R', 'SHIN_R'],
    'shirt': ['PELVIS', 'TORSO', 'HEAD', 'UARM_L', 'FARM_L', 'UARM_R', 'FARM_R'],
    'shorts': ['PELVIS', 'TORSO', 'THIGH_L', 'SHIN_L', 'THIGH_R', 'SHIN_R'],
    'socks': ['THIGH_L', 'SHIN_L', 'FOOT_L', 'THIGH_R', 'SHIN_R', 'FOOT_R'],
    'boots': ['SHIN_L', 'FOOT_L', 'SHIN_R', 'FOOT_R'],
}


def extract(ob, kind, uv_fn=None, flip_v=False):
    """Sommets uniques (position, UV), poids limites a 4 os et renormalises, palette <= 8 os."""
    triangulate(ob)
    me = ob.data
    me.calc_loop_triangles() if hasattr(me, 'calc_loop_triangles') else None
    W = bu.read_weights(ob)
    uvl = me.uv_layers.active.data if me.uv_layers.active else None
    pc = Piece(ob.name)
    key = {}
    for poly in me.polygons:
        tri = []
        uvs = []
        for li in poly.loop_indices:
            vi = me.loops[li].vertex_index
            uv = tuple(uvl[li].uv) if uvl else (0.0, 0.0)
            if flip_v:   # textures cuites : ligne 0 en haut (PSP), v Blender part du bas
                uv = (uv[0], 1.0 - uv[1])
            uvs.append(uv)
        if uv_fn:
            uvs = uv_fn(poly, me, W)
        for li, uv in zip(poly.loop_indices, uvs):
            vi = me.loops[li].vertex_index
            k = (vi, round(uv[0], 5), round(uv[1], 5))
            if k not in key:
                key[k] = len(pc.pos)
                pc.pos.append(np.array(me.vertices[vi].co[:]))
                pc.nrm.append(np.array(me.vertices[vi].normal[:]))
                pc.uv.append(uv)
                w = W[vi].copy()
                mask = np.zeros(len(BONES))
                for b in ALLOWED[kind]:
                    mask[BI[b]] = 1
                w = w * mask
                order = np.argsort(-w)
                w[order[4:]] = 0
                w[w < 0.03] = 0
                if w.sum() <= 0:
                    w[order[0]] = 1
                w /= w.sum()
                pc.w.append(w)
            tri.append(key[k])
        pc.tris.append(tri)
    used = sorted({b for w in pc.w for b in np.nonzero(w)[0]})
    assert len(used) <= 8, (ob.name, [BONES[b] for b in used])
    pc.palette = used
    return pc


# ---------------------------------------------------------------------------------------------
# Construction d'un modele (corps + un visage)
# ---------------------------------------------------------------------------------------------

def shirt_uv_fn(body):
    """UV du maillot : u fait le tour du buste comme mesh_torso_tex (dos en 0.25, poitrine en 0.75,
    couture sur le flanc gauche), v va du col (0) a l'ourlet (1) ; manches sur une bande pres des flancs."""
    y_col = body.joint['HEAD'][1] - 0.03
    y_hem = body.joint['PELVIS'][1] + 0.02
    ua = {'L': BI['UARM_L'], 'R': BI['UARM_R']}

    def fn(poly, me, W):
        uvs = []
        for li in poly.loop_indices:
            vi = me.loops[li].vertex_index
            p = np.array(me.vertices[vi].co[:])
            w = W[vi]
            if w[ua['L']] + w[BI['FARM_L']] > 0.5 or w[ua['R']] + w[BI['FARM_R']] > 0.5:
                side = 'L' if w[ua['L']] + w[BI['FARM_L']] > 0.5 else 'R'
                b = 'UARM_' + side
                t = float(np.clip(body.t_along(b, p), 0, 1))
                ax = body.axis[b]
                d = p - body.joint[b] - ax * ((p - body.joint[b]) @ ax)
                ang = math.atan2(d[2], abs(d[1]) + 1e-6) / math.pi
                u = (0.0 if side == 'L' else 0.5) + 0.06 * ang
                v = 0.08 + 0.35 * t
            else:
                th = math.atan2(p[2], p[0])
                if th < 0:
                    th += 2 * math.pi
                u = 1.0 - th / (2 * math.pi)
                v = float(np.clip((y_col - p[1]) / (y_col - y_hem), 0.0, 1.0))
            uvs.append([u, v])
        us = [q[0] for q in uvs]
        if max(us) - min(us) > 0.5:
            for q in uvs:
                if q[0] < 0.5:
                    q[0] += 1.0
        for q in uvs:
            if q[0] < 0:
                q[0] += 1.0
        return [tuple(q) for q in uvs]
    return fn


def build_model(base, face_targets, log=print):
    body = Body(base, BODY + face_targets)
    reg_skin, reg_cloth = classify(body)
    fs_skin = face_sets(body, reg_skin)
    fs_cloth = face_sets(body, reg_cloth)
    # le haut du short passe sous le maillot (pas de jour a la taille)
    top = body.joint['PELVIS'][1] + 0.06
    for fi in fs_cloth['shirt']:
        f = body.faces[fi]
        if all(body.v[k][1] < top and BONES[body.dom[k]] in ('TORSO', 'PELVIS') for k in f):
            fs_cloth['shorts'].append(fi)
    out = {'body': body, 'pieces': {}, 'tex': {}, 'lod': {}}
    for name in ('head', 'arms', 'hands', 'legs'):
        hi, used = make_piece(body, name + '_hi', fs_skin[name])
        set_vertex_colors(hi, paint_colors(body, used))
        lo, _ = make_piece(body, name, fs_skin[name])
        decimate(lo, TRIS[name])
        if name == 'head':
            head_uv(lo)
        else:
            smart_uv(lo)
        size = TEX[name]
        col = bake(hi, lo, size, 'EMIT')
        ao = bake(hi, lo, size, 'AO')
        mask = col.max(axis=2) > 0.02
        log('%-6s texels cuits %.0f%%' % (name, 100.0 * mask.mean()))
        # AO nulle = rayon perdu (cavites de la bouche, des orbites) : comble par les voisins
        aok = mask & (ao.max(axis=2) > 0.08)
        ao = dilate(ao, aok, steps=48)
        tex = np.clip(col * (0.45 + 0.55 * ao), 0, 1)
        out['tex'][name] = dilate(tex, mask)
        out['pieces'][name] = extract(lo, name, flip_v=True)
        out['lod'][name] = extract(lod_copy(lo, LOD_TRIS[name]), name, flip_v=True)
        log('%-6s %4d sommets %4d triangles' % (name, len(out['pieces'][name].pos), len(out['pieces'][name].tris)))
    for name in ('shirt', 'shorts', 'socks', 'boots'):
        ob, used = make_piece(body, name, fs_cloth[name], with_uv=False)
        offset_piece(ob, body, used, name)
        if name == 'boots':
            boots_shape(ob)
        decimate(ob, TRIS[name])
        uvf = shirt_uv_fn(body) if name == 'shirt' else None
        out['pieces'][name] = extract(ob, name, uvf)
        out['lod'][name] = extract(lod_copy(ob, LOD_TRIS[name]), name, uvf)
        log('%-6s %4d sommets %4d triangles' % (name, len(out['pieces'][name].pos), len(out['pieces'][name].tris)))
    return out


# ---------------------------------------------------------------------------------------------
# Yeux et coiffures (construits une fois, sur le premier visage : le crane est commun)
# ---------------------------------------------------------------------------------------------

HAIR_TRIS = {'buzz': 200, 'short': 220, 'afro': 320, 'hightop': 280, 'curls': 300, 'cornrows': 260,
             'crest': 240, 'mohawk': 260, 'spikes': 300, 'top': 140, 'beard': 170, 'moustache': 40,
             'dreads': 400, 'tresses': 260, 'bun': 80, 'ponytail': 100}


def head_only_groups(ob):
    W = np.zeros((len(ob.data.vertices), len(BONES)))
    W[:, BI['HEAD']] = 1.0
    add_groups(ob, W)


def uv_from(fn, wrap=False):
    def f(poly, me, W):
        uvs = [list(fn(np.array(me.vertices[me.loops[li].vertex_index].co[:]))) for li in poly.loop_indices]
        if wrap and max(q[0] for q in uvs) - min(q[0] for q in uvs) > 0.5:
            for q in uvs:
                if q[0] < 0.5:
                    q[0] += 1.0
        return [tuple(q) for q in uvs]
    return f


def build_eyes(body):
    import hair
    parts = []
    for name in ('helper-l-eye', 'helper-r-eye'):
        v, f, _ = body.helper(name)
        parts.append((v, f))
    verts, faces = hair.merge(parts)
    ob = bu.make_mesh('eyes', verts, faces)
    for poly in ob.data.polygons:
        poly.use_smooth = True
    head_only_groups(ob)
    centers = [np.mean(p[0], axis=0) for p in parts]
    radius = max(np.ptp(parts[0][0][:, 0]), np.ptp(parts[0][0][:, 1])) * 0.5

    def eye_uv(p):
        c = centers[0] if p[0] > 0 else centers[1]
        return (0.5 + (p[0] - c[0]) / (2.2 * radius), 0.5 - (p[1] - c[1]) / (2.2 * radius))
    return extract(ob, 'eyes', uv_from(eye_uv))


def build_hair(body, log=print):
    import hair
    head = hair.HeadRef(body)
    scalp = hair.scalp_faces(body, head)
    used = sorted({k for fi in scalp for k in body.faces[fi]})
    scalp_v = body.v[used]
    pieces, lods = {}, {}
    kinds = []
    for st in hair.STYLES:
        for k, _ in st:
            if k not in kinds:
                kinds.append(k)
    for kind in kinds:
        if kind in ('dreads', 'tresses', 'bun', 'ponytail'):
            verts, faces = hair.extra_volume(kind, head, scalp_v)
            ob = bu.make_mesh('hair_' + kind, verts, faces)
        else:
            fids = hair.beard_faces(body, head, kind) if kind in ('beard', 'moustache') else scalp
            uv_used = sorted({k for fi in fids for k in body.faces[fi]})
            remap = {o: i for i, o in enumerate(uv_used)}
            loc_faces = [[remap[k] for k in body.faces[fi]] for fi in fids]
            ring = hair.rings(loc_faces, len(uv_used))
            pos = []
            keep = np.ones(len(uv_used), dtype=bool)
            for i, gi in enumerate(uv_used):
                p = body.v[gi]
                if kind in ('beard', 'moustache'):
                    off = (0.0035 if kind == 'beard' else 0.003) * [0.4, 0.8][ring[i]] if ring[i] < 2 else \
                        (0.0035 if kind == 'beard' else 0.003)
                else:
                    off = hair.style_offset(kind, p, head, ring[i])
                if off < 0:
                    keep[i] = False
                    off = 0.0
                pos.append(p + body.n[gi] * off)
            loc_faces = [f for f in loc_faces if all(keep[k] for k in f)]
            ob = bu.make_mesh('hair_' + kind, np.array(pos), loc_faces)
            if kind in ('afro', 'hightop', 'curls'):
                smooth_piece(ob, 0.5, 4)
        for poly in ob.data.polygons:
            poly.use_smooth = True
        head_only_groups(ob)
        decimate(ob, HAIR_TRIS[kind])
        uvf = uv_from(lambda p: hair.spherical_uv(head, p), wrap=True)
        pieces[kind] = extract(ob, 'hair', uvf)
        lods[kind] = extract(lod_copy(ob, max(16, int(HAIR_TRIS[kind] * LOD_HAIR))), 'hair', uvf)
        log('cheveux %-9s %4d sommets %4d triangles' % (kind, len(pieces[kind].pos), len(pieces[kind].tris)))
    return kinds, pieces, lods


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--faces', type=int, default=len(FACES))
    ap.add_argument('--preview', default='')
    args = ap.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:])
    base = BaseMesh()
    models = []
    for fi in range(args.faces):
        print('visage', fi)
        models.append(build_model(base, FACES[fi]))
    import hair
    m0 = models[0]
    m0['pieces']['eyes'] = build_eyes(m0['body'])
    m0['hair_kinds'], m0['hair'], m0['hair_lod'] = build_hair(m0['body'])
    m0['hair_styles'] = hair.STYLES
    m0['tex_extra'] = {'hair': hair.hair_texture(), 'eyes': hair.eye_texture()}
    if args.preview:
        import preview_render
        preview_render.render(models, args.preview)
    import export_c
    export_c.write(models, os.path.join(ROOT, 'src', 'player_assets.c'))


if __name__ == '__main__':
    main()
