"""
Squelette du jeu (13 os) cale sur les articulations MakeHuman, poids automatiques par Blender
(diffusion de chaleur), recalage du maillage sur les longueurs du squelette d'animation.
"""
import numpy as np

# Os du jeu, dans l'ordre de l'enum Bone (src/anim.h).
BONES = ['PELVIS', 'TORSO', 'HEAD', 'UARM_L', 'FARM_L', 'UARM_R', 'FARM_R',
         'THIGH_L', 'SHIN_L', 'FOOT_L', 'THIGH_R', 'SHIN_R', 'FOOT_R']
PARENT = {'TORSO': 'PELVIS', 'HEAD': 'TORSO', 'UARM_L': 'TORSO', 'FARM_L': 'UARM_L', 'UARM_R': 'TORSO',
          'FARM_R': 'UARM_R', 'THIGH_L': 'PELVIS', 'SHIN_L': 'THIGH_L', 'FOOT_L': 'SHIN_L',
          'THIGH_R': 'PELVIS', 'SHIN_R': 'THIGH_R', 'FOOT_R': 'SHIN_R'}

# Constantes de src/anim.h (repos : tous les angles a zero, membres vers le bas).
SK = dict(THIGH=0.44, SHIN=0.44, UARM=0.29, FARM=0.27, TORSO=0.50, HIP_X=0.10,
          SHOULDER_X=0.19, SHOULDER_Y=0.44, PELVIS_Y=0.94)


def mesh_joints(base, v):
    """Origine, extremite (pour la diffusion de chaleur) de chaque os, dans le maillage."""
    c = lambda n: base.center(n, v)
    hip = 0.5 * (c('joint-l-upper-leg') + c('joint-r-upper-leg')) + np.array([0, 0.02, 0])
    j = {}
    j['PELVIS'] = (hip, c('joint-spine-3'))
    j['TORSO'] = (hip + np.array([0, 0.06, 0]), c('joint-neck'))
    j['HEAD'] = (c('joint-neck'), c('joint-head-2'))
    for s, S in (('l', 'L'), ('r', 'R')):
        j['UARM_' + S] = (c('joint-%s-shoulder' % s), c('joint-%s-elbow' % s))
        j['FARM_' + S] = (c('joint-%s-elbow' % s), c('joint-%s-finger-3-4' % s))
        j['THIGH_' + S] = (c('joint-%s-upper-leg' % s), c('joint-%s-knee' % s))
        j['SHIN_' + S] = (c('joint-%s-knee' % s), c('joint-%s-ankle' % s))
        j['FOOT_' + S] = (c('joint-%s-ankle' % s), c('joint-%s-toe-3-4' % s))
    wrist = {'L': c('joint-l-hand'), 'R': c('joint-r-hand')}
    return j, wrist


def skeleton_rest(j, wrist):
    """Position de repos des origines des os dans le jeu, et longueur des segments du jeu.

    Le buste est allonge pour que le cou tombe a la base de la tete du jeu ; les epaules suivent le
    maillage (SK_SHOULDER_Y/X sont mis a jour en consequence dans src/anim.h)."""
    pel = np.array([0.0, SK['PELVIS_Y'], 0.0])
    tor = pel + np.array([0, 0.06, 0])
    head = tor + np.array([0, SK['TORSO'], 0])
    mesh_tor, mesh_neck = j['TORSO'][0], j['HEAD'][0]
    s_t = (head[1] - tor[1]) / (mesh_neck[1] - mesh_tor[1])
    origin = {'PELVIS': pel, 'TORSO': tor, 'HEAD': head}
    length = {}
    for S, sx in (('L', 1.0), ('R', -1.0)):
        sh = j['UARM_' + S][0]
        sh_new = tor + np.array([sh[0] - mesh_tor[0], (sh[1] - mesh_tor[1]) * s_t, sh[2] - mesh_tor[2]])
        origin['UARM_' + S] = sh_new
        length['UARM_' + S] = SK['UARM']
        length['FARM_' + S] = SK['FARM']
        origin['THIGH_' + S] = pel + np.array([sx * SK['HIP_X'], -0.02, 0.0])
        length['THIGH_' + S] = SK['THIGH']
        length['SHIN_' + S] = SK['SHIN']
    return origin, length, s_t


def unit(d):
    n = np.linalg.norm(d)
    return d / n if n > 1e-9 else np.array([0.0, -1.0, 0.0])


def retarget(v, weights, j, wrist, origin, length, s_t):
    """Deformation affine melangee (comme un skinning) : chaque os translate son segment vers sa
    position de repos du jeu et l'etire le long de son axe a la longueur du jeu.
    weights : (N, 13). Renvoie les positions recalees et les nouvelles articulations."""
    newj = {}
    A = {}
    # buste : echelle verticale autour de son origine
    for b in ('PELVIS', 'TORSO', 'HEAD'):
        o = j[b][0]
        S = np.eye(3)
        if b == 'TORSO':
            S[1, 1] = s_t
        A[b] = (o, origin[b], S)
        newj[b] = origin[b]
    for side in ('L', 'R'):
        # bras : l'epaule suit, l'axe garde sa direction, longueur du jeu
        for seg, child_o in (('UARM', j['FARM_' + side][0]), ('FARM', wrist[side])):
            b = seg + '_' + side
            o = j[b][0]
            ax = unit(child_o - o)
            lm = np.linalg.norm(child_o - o)
            s = length[b] / lm
            S = np.eye(3) + (s - 1.0) * np.outer(ax, ax)
            if seg == 'UARM':
                no = origin[b]
            else:
                pu = A['UARM_' + side]
                no = pu[1] + pu[2] @ (o - pu[0])
            A[b] = (o, no, S)
            newj[b] = no
        for seg, child_o in (('THIGH', j['SHIN_' + side][0]), ('SHIN', j['FOOT_' + side][0])):
            b = seg + '_' + side
            o = j[b][0]
            ax = unit(child_o - o)
            lm = np.linalg.norm(child_o - o)
            s = length[b] / lm
            S = np.eye(3) + (s - 1.0) * np.outer(ax, ax)
            if seg == 'THIGH':
                no = origin[b]
            else:
                pu = A['THIGH_' + side]
                no = pu[1] + pu[2] @ (o - pu[0])
            A[b] = (o, no, S)
            newj[b] = no
        b = 'FOOT_' + side
        o = j[b][0]
        ps = A['SHIN_' + side]
        no = ps[1] + ps[2] @ (o - ps[0])
        A[b] = (o, no, np.eye(3))
        newj[b] = no
    out = np.zeros_like(v)
    for i, b in enumerate(BONES):
        o, no, S = A[b]
        w = weights[:, i:i + 1]
        if not np.any(w):
            continue
        out += w * (no + (v - o) @ S.T)
    return out, newj, A


def bind_rotation(b, newj, v_child):
    """Rotation de liaison : l'axe -y de l'os (membre au repos dans le jeu) vers la direction du membre
    dans la pose du maillage (pose en A). Buste, tete, bassin et pieds : identite."""
    if b in ('PELVIS', 'TORSO', 'HEAD') or b.startswith('FOOT'):
        return np.eye(3)
    d = unit(v_child - newj[b])
    a = np.array([0.0, -1.0, 0.0])
    axis = np.cross(a, d)
    s = np.linalg.norm(axis)
    c = float(np.dot(a, d))
    if s < 1e-8:
        return np.eye(3)
    axis /= s
    K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    ang = np.arctan2(s, c)
    return np.eye(3) + np.sin(ang) * K + (1 - np.cos(ang)) * (K @ K)
