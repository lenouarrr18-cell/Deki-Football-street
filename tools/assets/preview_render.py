"""Rendu de controle (Cycles) des modeles exportes, en pose de liaison."""
import os
import numpy as np
import bpy
from mathutils import Vector

import blendutil as bu

SKIN = (0.36, 0.22, 0.14)
KIT = {'shirt': (0.85, 0.55, 0.05), 'shorts': (0.05, 0.25, 0.55), 'socks': (0.85, 0.55, 0.05),
       'boots': (0.05, 0.05, 0.05)}


def piece_object(pc, name, tex=None, color=(0.8, 0.8, 0.8), tint=(1, 1, 1)):
    verts = [tuple(map(float, (p[0], -p[2], p[1]))) for p in pc.pos]   # jeu (+y haut) -> Blender (+z haut)
    ob = bu.make_mesh(name, verts, pc.tris, [[pc.uv[k] for k in t] for t in pc.tris])
    for poly in ob.data.polygons:
        poly.use_smooth = True
    mat = bpy.data.materials.new(name + '_m')
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes['Principled BSDF']
    bsdf.inputs['Roughness'].default_value = 0.55
    if tex is not None:
        h, w, _ = tex.shape
        img = bpy.data.images.new(name + '_img', w, h)
        rgba = np.ones((h, w, 4))
        rgba[:, :, :3] = tex[::-1] * np.array(tint)
        img.pixels = rgba.ravel()
        tn = nt.nodes.new('ShaderNodeTexImage')
        tn.image = img
        nt.links.new(tn.outputs['Color'], bsdf.inputs['Base Color'])
    else:
        bsdf.inputs['Base Color'].default_value = (*color, 1)
    ob.data.materials.append(mat)
    return ob


def render(models, outdir):
    os.makedirs(outdir, exist_ok=True)
    for mi, m in enumerate(models):
        bu.reset_scene()
        x0 = 0.0
        for name, pc in m['pieces'].items():
            if name in m['tex']:
                ob = piece_object(pc, name, m['tex'][name], tint=np.array(SKIN) / 0.86)
            else:
                ob = piece_object(pc, name, color=KIT.get(name, (0.8, 0.8, 0.8)))
        sc = bpy.context.scene
        sc.render.engine = 'CYCLES'
        sc.cycles.samples = 32
        sc.render.resolution_x, sc.render.resolution_y = 480, 640
        sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN'))
        sun.data.energy = 3.5
        sun.rotation_euler = (0.9, 0.2, 0.6)
        sc.collection.objects.link(sun)
        world = bpy.data.worlds.new('w')
        world.use_nodes = True
        world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.6
        sc.world = world
        cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
        sc.collection.objects.link(cam)
        sc.camera = cam
        for vi, (pos, look, lens) in enumerate([((0.0, -3.4, 1.0), (0, 0, 0.9), 50),
                                               ((1.6, -2.6, 1.1), (0, 0, 0.9), 50),
                                               ((0.25, -0.75, 1.62), (0, 0, 1.6), 50)]):
            cam.location = pos
            d = Vector(look) - Vector(pos)
            cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
            cam.data.lens = lens
            sc.render.filepath = os.path.join(outdir, 'modele%d_vue%d.png' % (mi, vi))
            bpy.ops.render.render(write_still=True)
