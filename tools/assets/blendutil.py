"""Outils Blender (bpy) de la chaine d'assets des joueurs."""
import bpy
import bmesh
import numpy as np

from rig import BONES, PARENT


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mesh(name, verts, faces, uvs=None):
    """faces : listes d'indices ; uvs : liste parallele de listes (u, v) par coin, ou None."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(map(float, p)) for p in verts], [], [list(f) for f in faces])
    if uvs is not None:
        layer = me.uv_layers.new(name='UV')
        k = 0
        for poly, fuv in zip(me.polygons, uvs):
            for li, uv in zip(poly.loop_indices, fuv):
                layer.data[li].uv = (float(uv[0]), float(uv[1]))
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def select_only(*objs, active=None):
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active or objs[-1]


def make_armature(joints):
    """joints : nom -> (tete, queue) en coordonnees du jeu (+y haut, +z avant).
    Blender a +z en haut : on construit tout dans le repere du jeu tel quel (l'axe vertical n'a pas
    d'importance pour la diffusion de chaleur)."""
    arm = bpy.data.armatures.new('rig')
    ob = bpy.data.objects.new('rig', arm)
    bpy.context.scene.collection.objects.link(ob)
    select_only(ob)
    bpy.ops.object.mode_set(mode='EDIT')
    eb = {}
    for b in BONES:
        e = arm.edit_bones.new(b)
        h, t = joints[b]
        e.head = tuple(map(float, h))
        e.tail = tuple(map(float, t))
        eb[b] = e
    for b, p in PARENT.items():
        eb[b].parent = eb[p]
    bpy.ops.object.mode_set(mode='OBJECT')
    return ob


def auto_weights(mesh_ob, arm_ob):
    """Poids par diffusion de chaleur ; renvoie (N, 13)."""
    select_only(mesh_ob, arm_ob, active=arm_ob)
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')
    return read_weights(mesh_ob)


def read_weights(mesh_ob):
    me = mesh_ob.data
    idx = {g.index: BONES.index(g.name) for g in mesh_ob.vertex_groups if g.name in BONES}
    W = np.zeros((len(me.vertices), len(BONES)))
    for v in me.vertices:
        for g in v.groups:
            if g.group in idx:
                W[v.index, idx[g.group]] = g.weight
    return W


def apply_modifier(ob, mod):
    select_only(ob)
    bpy.ops.object.modifier_apply(modifier=mod.name)
