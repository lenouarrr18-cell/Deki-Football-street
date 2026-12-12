"""
Export C des modeles de joueurs : src/player_assets.c (genere, ne pas modifier a la main).

Sommet (28 octets, ordre impose par le GE de la PSP) :
  uint8 w[8] (poids, 128 = 1.0) | uint16 u, v (32768 = 1.0) | int8 n[3] (+ 1 octet) | float p[3]
Textures en 16 bits (GU_PSM_5650), ligne 0 en haut.
"""
import numpy as np

from rig import BONES

PIECES = ['head', 'eyes', 'hair', 'arms', 'hands', 'legs', 'shirt', 'shorts', 'socks', 'boots']


def tex5650(px):
    px = np.clip(px, 0, 1)
    r = np.round(px[:, :, 0] * 31).astype(np.uint16)
    g = np.round(px[:, :, 1] * 63).astype(np.uint16)
    b = np.round(px[:, :, 2] * 31).astype(np.uint16)
    return (b << 11) | (g << 5) | r       # GU_PSM_5650 : rouge dans les bits de poids faible


def inv_bind(R, o):
    Ri = R.T
    t = -Ri @ o
    m = np.zeros(16)
    for c in range(3):
        m[c * 4:c * 4 + 3] = Ri[:, c]
    m[12:15] = t
    m[15] = 1
    return m


def vtx_rows(pc):
    rows = []
    for p, n, uv, w in zip(pc.pos, pc.nrm, pc.uv, pc.w):
        ws = [w[b] for b in pc.palette] + [0.0] * (8 - len(pc.palette))
        q = [int(round(x * 128)) for x in ws]
        k = int(np.argmax(q))
        q[k] += 128 - sum(q)
        u = int(round(uv[0] * 32768))
        v = int(round(uv[1] * 32768))
        assert 0 <= u < 65536 and 0 <= v < 65536, (pc.name, uv)
        nn = n / max(np.linalg.norm(n), 1e-9)
        ni = [int(round(x * 127)) for x in nn]
        rows.append('{{%s},%d,%d,{%d,%d,%d},0,{%.5ff,%.5ff,%.5ff}}' % (
            ','.join(str(x) for x in q), u, v, ni[0], ni[1], ni[2], p[0], p[1], p[2]))
    return rows


def emit_piece(out, sym, pc):
    out.append('static const SkinVtx __attribute__((aligned(16))) %s_v[%d] = {' % (sym, len(pc.pos)))
    rows = vtx_rows(pc)
    for i in range(0, len(rows), 3):
        out.append('    ' + ','.join(rows[i:i + 3]) + ',')
    out.append('};')
    idx = [k for t in pc.tris for k in t]
    out.append('static const uint16_t %s_i[%d] = {' % (sym, len(idx)))
    for i in range(0, len(idx), 24):
        out.append('    ' + ','.join(str(k) for k in idx[i:i + 24]) + ',')
    out.append('};')
    pal = ','.join(str(b) for b in pc.palette)
    return '{ %s_v, %s_i, %d, %d, { %s }, %d }' % (sym, sym, len(pc.pos), len(idx), pal, len(pc.palette))


def emit_tex(out, sym, px):
    t = tex5650(px)
    h, w = t.shape
    out.append('static const uint16_t __attribute__((aligned(16))) %s[%d] = {' % (sym, w * h))
    flat = t.ravel()
    for i in range(0, len(flat), 16):
        out.append('    ' + ','.join('0x%04X' % x for x in flat[i:i + 16]) + ',')
    out.append('};')
    return w


def write(models, path):
    body = models[0]['body']
    out = ['/* Genere par tools/assets/build_players.py a partir du maillage MakeHuman (CC0).',
           ' * Ne pas modifier a la main. */',
           '#include "player_assets.h"', '']
    out.append('const float skin_invbind[SKIN_BONES][16] = {')
    for b in BONES:
        R, o = body.bind[b]
        out.append('    { ' + ', '.join('%.6ff' % x for x in inv_bind(R, o)) + ' },   /* %s */' % b)
    out.append('};')
    out.append('')
    # pieces communes (corps), propres a chaque visage (tete)
    shared = {}
    for name in PIECES:
        if name in ('head',):
            continue
        pc = models[0]['pieces'].get(name)
        if pc is None:
            continue
        shared[name] = emit_piece(out, 'sp_' + name, pc)
    faces = []
    for fi, m in enumerate(models):
        faces.append(emit_piece(out, 'sp_head%d' % fi, m['pieces']['head']))
    hair_syms = []
    for kind in models[0].get('hair_kinds', []):
        hair_syms.append(emit_piece(out, 'sh_' + kind, models[0]['hair'][kind]))
    # versions allegees
    lod_shared = {}
    for name in PIECES:
        pc = models[0]['lod'].get(name)
        if name != 'head' and pc is not None:
            lod_shared[name] = emit_piece(out, 'spl_' + name, pc)
    lod_faces = [emit_piece(out, 'spl_head%d' % fi, m['lod']['head']) for fi, m in enumerate(models)]
    lod_hair = [emit_piece(out, 'shl_' + k, models[0]['hair_lod'][k]) for k in models[0].get('hair_kinds', [])]
    texs = {}
    for name in ('arms', 'hands', 'legs'):
        if name in models[0]['tex']:
            emit_tex(out, 'st_' + name, models[0]['tex'][name])
    for fi, m in enumerate(models):
        emit_tex(out, 'st_head%d' % fi, m['tex']['head'])
    for name, px in models[0].get('tex_extra', {}).items():
        emit_tex(out, 'st_' + name, px)
    out.append('')
    out.append('const SkinPiece skin_pieces[SP_COUNT] = {')
    for name in PIECES:
        if name == 'head':
            out.append('    { 0 },   /* tete : voir skin_heads */')
        elif name in shared:
            out.append('    ' + shared[name] + ',')
        else:
            out.append('    { 0 },')
    out.append('};')
    out.append('const SkinPiece skin_heads[SKIN_FACES] = {')
    for f in faces:
        out.append('    ' + f + ',')
    out.append('};')
    out.append('const uint16_t *const skin_head_tex[SKIN_FACES] = { %s };' %
               ', '.join('st_head%d' % i for i in range(len(models))))
    sizes = {n: m.shape[0] for n, m in models[0]['tex'].items()}
    out.append('const uint16_t *const skin_arms_tex = st_arms;')
    out.append('const uint16_t *const skin_legs_tex = st_legs;')
    out.append('const uint16_t *const skin_hands_tex = st_hands;')
    for name in models[0].get('tex_extra', {}):
        out.append('const uint16_t *const skin_%s_tex = st_%s;' % (name, name))
    kinds = models[0].get('hair_kinds', [])
    out.append('const SkinPiece skin_hair_pieces[SKIN_HAIR_PIECES] = {')
    for h in hair_syms:
        out.append('    ' + h + ',')
    out.append('};')
    out.append('const SkinPiece skin_pieces_lod[SP_COUNT] = {')
    for name in PIECES:
        out.append('    ' + (lod_shared[name] if name in lod_shared else '{ 0 }') + ',')
    out.append('};')
    out.append('const SkinPiece skin_heads_lod[SKIN_FACES] = {')
    for f in lod_faces:
        out.append('    ' + f + ',')
    out.append('};')
    out.append('const SkinPiece skin_hair_pieces_lod[SKIN_HAIR_PIECES] = {')
    for h in lod_hair:
        out.append('    ' + h + ',')
    out.append('};')
    out.append('const SkinHairStyle skin_hair_styles[SKIN_HAIR_STYLES] = {')
    for st in models[0].get('hair_styles', []):
        ids = [kinds.index(k) for k, _ in st] + [0] * (3 - len(st))
        cols = [c for _, c in st] + [0] * (3 - len(st))
        out.append('    { %d, { %s }, { %s } },' % (len(st), ', '.join(map(str, ids)), ', '.join(map(str, cols))))
    out.append('};')
    print('coiffures : %d pieces (%s)' % (len(kinds), ' '.join(kinds)))
    # encombrement de la tete (repere de l'os de la tete) pour recaler les coiffures
    hp = np.array(models[0]['pieces']['head'].pos) - body.bind['HEAD'][1]
    sel = hp[hp[:, 1] > 0.04]
    lo, hi = sel.min(0), sel.max(0)
    c = 0.5 * (lo + hi)
    r = 0.5 * (hi - lo)
    out.append('const float skin_head_box[6] = { %.4ff, %.4ff, %.4ff, %.4ff, %.4ff, %.4ff };   /* centre, demi-tailles */'
               % (c[0], c[1], c[2], r[0], r[1], r[2]))
    out.append('')
    with open(path, 'w') as f:
        f.write('\n'.join(out) + '\n')
    # tailles verifiees par l'en-tete ecrit a la main
    print('export : %s (%d visages, textures %s)' % (path, len(models), sizes))
