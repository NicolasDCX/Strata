# Blender reference run: the essentials Clay brush driven by simulated mouse
# events (the real interactive stroke path), on an icosphere of radius 1.
# Our coordinates: sphere front at +Z, x right, y up. Blender front view looks
# along +Y with x right and z up, so ours (x, y, z) = Blender (x, -z, y).
import bpy, os, sys, math, traceback
import numpy as np
from bpy_extras import view3d_utils
from mathutils import Quaternion

OUT = os.environ['CLAYREF_OUT']
SUBDIV = int(os.environ.get('CLAYREF_SUBDIV', '8'))
RADIUS = float(os.environ.get('CLAYREF_RADIUS', '0.3'))
STRENGTH = os.environ.get('CLAYREF_STRENGTH')
os.makedirs(OUT, exist_ok=True)
log = open(os.path.join(OUT, 'log.txt'), 'w')


def p(*a):
    print(*a, file=log, flush=True)


# The stroke sequence, in our coordinates: (name, ctrl, [(x, y), ...] path).
def line(x0, y0, x1, y1):
    return [(x0, y0), (x1, y1)]


SEQ = [
    ('warmup', False, [(1.6, 0.0), (1.65, 0.0)]),
    ('brow1', False, line(-0.4, 0.3, 0.4, 0.3)),
    ('brow2', False, line(0.4, 0.3, -0.4, 0.3)),
    ('brow3', False, line(-0.4, 0.3, 0.4, 0.3)),
    ('blend', False, line(-0.1, 0.15, 0.6, 0.15)),
    ('carve', True, line(-0.3, 0.3, 0.1, 0.3)),
] + [('spot%d' % (i + 1), False, line(-0.05 if i % 2 == 0 else 0.05, -0.45, 0.05 if i % 2 == 0 else -0.05, -0.45)) for i in range(6)]

if os.environ.get('CLAYREF_SEQ') == 'bump':
    SEQ = [('warmup', False, [(1.6, 0.0), (1.65, 0.0)])] + [('bump%d' % (i + 1), False, line(-0.45 if i % 2 == 0 else 0.45, 0.0, 0.45 if i % 2 == 0 else -0.45, 0.0)) for i in range(3)]
if os.environ.get('CLAYREF_SEQ') == 'grab':
    # Pull the right silhouette out; pull the left one out and reverse past the start; lift the top.
    SEQ = [('warmup', False, [(1.6, 0.0), (1.65, 0.0)]),
           ('pull', False, [(0.85, 0.0), (1.05, 0.0)]),
           ('reverse', False, [(-0.85, 0.0), (-1.05, 0.0), (-0.75, 0.0)]),
           ('lift', False, [(0.0, 0.85), (0.0, 0.92), (0.0, 1.05)])]
if os.environ.get('CLAYREF_SEQ') == 'smooth':
    # Smooth along the +x half of a bumpy ridge: one pass, then two more.
    SEQ = [('warmup', False, [(1.6, 0.0), (1.65, 0.0)]),
           ('smooth1', False, line(0.1, 0.0, 0.6, 0.0)),
           ('smooth2', False, line(0.6, 0.0, 0.1, 0.0)),
           ('smooth3', False, line(0.1, 0.0, 0.6, 0.0))]
if os.environ.get('CLAYREF_SEQ') == 'carve':
    SEQ = [('warmup', False, [(1.6, 0.0), (1.65, 0.0)])] + [('carve%d' % (i + 1), True, line(-0.4 if i % 2 == 0 else 0.4, 0.0, 0.4 if i % 2 == 0 else -0.4, 0.0)) for i in range(3)] + [('build%d' % (i + 1), False, line(-0.4 if i % 2 == 0 else 0.4, 0.0, 0.4 if i % 2 == 0 else -0.4, 0.0)) for i in range(2)]

state = {'i': 0, 'events': [], 'phase': 'setup'}
ctx = {}


def override():
    return bpy.context.temp_override(window=ctx['win'], area=ctx['area'], region=ctx['region'])


def to_px(x, y):
    z = math.sqrt(max(0.0, 1.0 - x * x - y * y))
    v = view3d_utils.location_3d_to_region_2d(ctx['region'], ctx['rv3d'], (x, -z, y))
    return (int(round(v.x)) + ctx['region'].x, int(round(v.y)) + ctx['region'].y)


def save(name):
    with override():
        bpy.ops.object.mode_set(mode='OBJECT')
        me = ctx['obj'].data
        a = np.empty(len(me.vertices) * 3, dtype=np.float32)
        me.vertices.foreach_get('co', a)
        a = a.reshape(-1, 3)
        ours = np.stack([a[:, 0], a[:, 2], -a[:, 1]], axis=1)
        np.save(os.path.join(OUT, name + '.npy'), ours)
        bpy.ops.object.mode_set(mode='SCULPT')
    p('saved', name)


def setup():
    win = bpy.context.window_manager.windows[0]
    area = next(a for a in win.screen.areas if a.type == 'VIEW_3D')
    region = next(r for r in area.regions if r.type == 'WINDOW')
    rv3d = area.spaces.active.region_3d
    ctx.update(win=win, area=area, region=region, rv3d=rv3d)
    with override():
        for o in list(bpy.data.objects):
            bpy.data.objects.remove(o)
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=SUBDIV, radius=1.0)
        ctx['obj'] = bpy.context.active_object
        if os.environ.get('CLAYREF_SEQ') == 'smooth':
            # A ridge along x (height 0.06, sigma 0.07 across, fading out past |x| 0.6)
            # with small bumps on its crest (height 0.015, sigma 0.02) every 0.15 in x.
            me = ctx['obj'].data
            for v in me.vertices:
                c = v.co
                if c.y < 0:
                    x, y = c.x, c.z
                    h = 0.06 * math.exp(-y * y / (2 * 0.07 * 0.07)) * math.exp(-max(0.0, abs(x) - 0.6) ** 2 / (2 * 0.08 * 0.08))
                    for bx in (-0.45, -0.3, -0.15, 0.0, 0.15, 0.3, 0.45):
                        h += 0.015 * math.exp(-((x - bx) ** 2 + y * y) / (2 * 0.02 * 0.02))
                    v.co = c * (1.0 + h)
            me.update()
        if os.environ.get('CLAYREF_SEQ') == 'bump':
            # A narrow bump (Gaussian, height 0.08, sigma 0.04) at our (0, 0, 1) = Blender (0, -1, 0).
            me = ctx['obj'].data
            for v in me.vertices:
                c = v.co
                d2 = c.x * c.x + c.z * c.z
                if c.y < 0 and d2 < 0.04:
                    v.co = c * (1.0 + 0.08 * math.exp(-d2 / (2 * 0.04 * 0.04)))
            me.update()
        area.spaces.active.overlay.show_overlays = False
        rv3d.view_perspective = 'ORTHO'
        rv3d.view_rotation = Quaternion((math.sqrt(0.5), math.sqrt(0.5), 0.0, 0.0))
        rv3d.view_location = (0.0, 0.0, 0.0)
        rv3d.view_distance = float(os.environ.get('CLAYREF_VIEW', '2.4'))
        bpy.ops.object.mode_set(mode='SCULPT')
        bpy.ops.brush.asset_activate(asset_library_type='ESSENTIALS', asset_library_identifier='',
                                     relative_asset_identifier='brushes/essentials_brushes-mesh_sculpt.blend/Brush/' + os.environ.get('CLAYREF_BRUSH', 'Clay'))
        b = bpy.context.tool_settings.sculpt.brush
    area.tag_redraw()


def configure():
    with override():
        b = bpy.context.tool_settings.sculpt.brush
        a = view3d_utils.location_3d_to_region_2d(ctx['region'], ctx['rv3d'], (0.0, -1.0, 0.0))
        c = view3d_utils.location_3d_to_region_2d(ctx['region'], ctx['rv3d'], (1.0, -1.0, 0.0))
        ppu = (c - a).length
        size = int(round(2.0 * RADIUS * ppu)) if os.environ.get('CLAYREF_DIAMETER', '1') == '1' else int(round(RADIUS * ppu))
        b.size = size
        ups = getattr(bpy.context.tool_settings.sculpt, 'unified_paint_settings', None)
        if ups is not None:
            ups.size = size
        if STRENGTH:
            b.strength = float(STRENGTH)
        p('pixels per unit', ppu, 'brush size px', size, 'radius world', size / ppu)
        for k in ['strength', 'spacing', 'hardness', 'plane_offset', 'area_radius_factor', 'normal_radius_factor',
                  'auto_smooth_factor', 'use_accumulate', 'curve_distance_falloff_preset', 'use_pressure_strength', 'size']:
            p(k, getattr(b, k))
        if ups is not None:
            p('unified', [(k, getattr(ups, k)) for k in dir(ups) if k.startswith('use_') or k in ('size', 'strength')])


def queue_stroke(ctrl, path):
    ev = []
    pts = [to_px(x, y) for x, y in path]
    x0, y0 = pts[0]
    ev.append(('MOUSEMOVE', 'NOTHING', x0, y0, False))
    if ctrl:
        ev.append(('LEFT_CTRL', 'PRESS', x0, y0, True))
    ev.append(('LEFTMOUSE', 'PRESS', x0, y0, ctrl))
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        n = max(1, int(max(abs(bx - ax), abs(by - ay)) / 2))
        for k in range(1, n + 1):
            t = k / n
            ev.append(('MOUSEMOVE', 'NOTHING', int(round(ax + (bx - ax) * t)), int(round(ay + (by - ay) * t)), ctrl))
    xe, ye = pts[-1]
    ev.append(('LEFTMOUSE', 'RELEASE', xe, ye, ctrl))
    if ctrl:
        ev.append(('LEFT_CTRL', 'RELEASE', xe, ye, False))
    return ev


def tick():
    try:
        ph = state['phase']
        if ph == 'setup':
            setup()
            state['phase'] = 'configure'
            return 0.5
        if ph == 'configure':
            configure()
            save('start')
            state['phase'] = 'stroke'
            return 0.3
        if ph == 'stroke':
            if state['events']:
                for _ in range(4):
                    if not state['events']:
                        break
                    t, v, x, y, c = state['events'].pop(0)
                    ctx['win'].event_simulate(type=t, value=v, x=x, y=y, ctrl=c)
                if not state['events']:
                    state['settle'] = True
                return 0.01
            if state.pop('settle', False):
                return 0.5
            if state.get('pending'):
                save(state.pop('pending'))
                return 0.2
            if state['i'] >= len(SEQ):
                log.close()
                bpy.ops.wm.quit_blender()
                return None
            name, ctrl, path = SEQ[state['i']]
            state['i'] += 1
            state['events'] = queue_stroke(ctrl, path)
            state['pending'] = name
            return 0.05
    except Exception:
        p(traceback.format_exc())
        log.close()
        bpy.ops.wm.quit_blender()
        return None


bpy.app.timers.register(tick, first_interval=1.0)
