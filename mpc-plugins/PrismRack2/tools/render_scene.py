#!/usr/bin/env python3
"""render_scene.py - path-traced artwork for Prism Rack 2 (Blender / Cycles).

    pip install bpy numpy pillow
    python3 tools/render_scene.py pedals  --theme 0 --out renders [--spp 256] [--scale 1.0]
    python3 tools/render_scene.py perform --theme 0 --out renders
    python3 tools/render_scene.py setup   --theme 0 --out renders
    python3 tools/render_scene.py knobs   --style 0 --out renders

1 Blender unit = 100 MPC pixels; the camera looks straight down, so a pixel in
layout.py is exactly a pixel in the picture. Every model, texture and print is
generated here; nothing is traced or copied from a real product.

SPDX-License-Identifier: MIT
"""
import argparse
import math
import os
import sys

import bpy
import bmesh
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import layout as L  # noqa: E402

TMP = os.environ.get("PR2_TMP", "/tmp/pr2_tex")
os.makedirs(TMP, exist_ok=True)

# ---------------------------------------------------------------------------------------------
# Seven finishes. Colours are sRGB 0..255. "paint" = (kind, colour); ink = print colour.
# ---------------------------------------------------------------------------------------------
CREAM, BLACK, WHITE = (244, 232, 206), (22, 22, 24), (246, 246, 244)
THEMES = [
    dict(name="Boutique", rack=(30, 31, 34), unit=(168, 171, 176), unit_kind="brushed", unit_ink=(24, 25, 28), pedals=[
        (("powder", (206, 74, 28)), CREAM), (("sparkle", (74, 38, 132)), WHITE),
        (("hammer", (18, 92, 104)), (232, 246, 244)), (("powder", (222, 206, 172)), (38, 32, 28))]),
    dict(name="Blackout", rack=(14, 14, 16), unit=(26, 27, 30), unit_kind="powder", unit_ink=(222, 222, 220), pedals=[
        (("powder", (24, 24, 26)), (242, 150, 62)), (("powder", (24, 24, 26)), (178, 146, 250)),
        (("powder", (24, 24, 26)), (108, 206, 230)), (("powder", (24, 24, 26)), (240, 110, 128))]),
    dict(name="Bare Metal", rack=(44, 46, 50), unit=(176, 179, 184), unit_kind="brushed", unit_ink=(20, 21, 24), pedals=[
        (("brushed", (178, 180, 184)), (150, 42, 12)), (("brushed", (178, 180, 184)), (66, 32, 132)),
        (("brushed", (178, 180, 184)), (6, 78, 96)), (("brushed", (178, 180, 184)), (20, 20, 22))]),
    dict(name="Vintage", rack=(52, 40, 30), unit=(196, 178, 140), unit_kind="brushed", unit_ink=(46, 32, 20), pedals=[
        (("hammer", (150, 104, 38)), (252, 240, 210)), (("hammer", (54, 78, 58)), (244, 234, 206)),
        (("hammer", (52, 72, 98)), (244, 234, 206)), (("powder", (226, 212, 180)), (92, 34, 22))]),
    dict(name="Candy", rack=(236, 236, 238), unit=(232, 232, 236), unit_kind="powder", unit_ink=(44, 44, 52), pedals=[
        (("sparkle", (214, 44, 56)), WHITE), (("sparkle", (214, 60, 150)), WHITE),
        (("sparkle", (24, 140, 206)), WHITE), (("sparkle", (30, 160, 110)), WHITE)]),
    dict(name="Copper", rack=(34, 24, 20), unit=(186, 112, 76), unit_kind="brushed", unit_ink=(255, 240, 218), pedals=[
        (("brushed", (190, 108, 70)), (255, 240, 218)), (("powder", (44, 32, 30)), (236, 168, 126)),
        (("brushed", (190, 108, 70)), (255, 240, 218)), (("powder", (44, 32, 30)), (236, 168, 126))]),
    dict(name="Midnight", rack=(14, 18, 32), unit=(30, 42, 74), unit_kind="powder", unit_ink=(206, 218, 244), pedals=[
        (("sparkle", (22, 32, 66)), (250, 186, 96)), (("sparkle", (22, 32, 66)), (196, 172, 255)),
        (("sparkle", (22, 32, 66)), (134, 222, 246)), (("sparkle", (22, 32, 66)), (252, 146, 160))]),
]


def lin(c):
    out = []
    for v in c:
        v = v / 255.0
        out.append(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4)
    return tuple(out) + (1.0,)


def font(name, size):
    return ImageFont.truetype(os.path.join(HERE, "fonts", name + ".ttf"), int(round(size)))


# ---------------------------------------------------------------------------------------------
# Scene set-up
# ---------------------------------------------------------------------------------------------
def reset_scene(w_px, h_px, scale, spp, transparent=False, cx=None, cy=None):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = spp
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = 0.012
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except TypeError:
        pass
    sc.cycles.max_bounces = 6
    sc.cycles.glossy_bounces = 4
    sc.cycles.caustics_reflective = False
    sc.cycles.caustics_refractive = False
    sc.cycles.filter_width = 1.2
    sc.render.film_transparent = transparent
    sc.render.resolution_x = int(round(w_px * scale))
    sc.render.resolution_y = int(round(h_px * scale))
    sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = "AgX" if False else "Standard"
    sc.view_settings.look = "None"
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    sc.render.threads_mode = "AUTO"
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = max(w_px, h_px) / 100.0
    ob = bpy.data.objects.new("cam", cam)
    ob.location = ((w_px / 2 if cx is None else cx) / 100.0, -(h_px / 2 if cy is None else cy) / 100.0, 30)
    sc.collection.objects.link(ob)
    sc.camera = ob
    return sc


def studio_world(strength=1.0):
    """A photo studio as a direction-only light: dark room, big key softbox upper left,
    a strip light on the right, a low fill below."""
    w, h = 1024, 512
    img = np.zeros((h, w, 4), np.float32)
    img[..., 3] = 1
    lon = (np.arange(w) + 0.5) / w * 2 * math.pi - math.pi
    lat = math.pi / 2 - (np.arange(h) + 0.5) / h * math.pi
    lo, la = np.meshgrid(lon, lat)
    # Blender equirect: direction = (cos(la)*sin?..) -> x = cos(la)cos(lo'), use its convention
    dx = np.cos(la) * np.sin(lo)
    dy = np.cos(la) * np.cos(lo)
    dz = np.sin(la)
    base = 0.10 + 0.10 * np.clip(dz, 0, 1)

    def box(u0, v0, su, sv, soft):
        # softbox on the plane z = 1 above the scene, centre (u0, v0)
        with np.errstate(divide="ignore", invalid="ignore"):
            u = np.where(dz > 0.02, dx / np.maximum(dz, 0.02), 99)
            v = np.where(dz > 0.02, dy / np.maximum(dz, 0.02), 99)
        a = 1 / (1 + np.exp(np.clip((np.abs(u - u0) - su) / soft, -60, 60)))
        b = 1 / (1 + np.exp(np.clip((np.abs(v - v0) - sv) / soft, -60, 60)))
        return a * b
    key = box(-0.50, 0.62, 0.40, 0.30, 0.04)
    strip = box(1.9, 0.1, 0.22, 1.5, 0.05)
    fill = box(0.2, -1.9, 1.3, 0.25, 0.08)
    over = box(0.03, -0.02, 0.26, 0.24, 0.10)      # ceiling bounce: what flat metal mirrors
    warm = np.array([1.0, 0.965, 0.91])
    cool = np.array([0.86, 0.93, 1.0])
    for i in range(3):
        img[..., i] = base + key * 7.0 * warm[i] + strip * 2.6 * cool[i] + fill * 0.9 + over * 0.95
    im = bpy.data.images.new("studio", w, h, float_buffer=True)
    im.pixels.foreach_set(np.flipud(img).ravel())
    im.update()
    wd = bpy.data.worlds.new("world")
    bpy.context.scene.world = wd
    wd.use_nodes = True
    nt = wd.node_tree
    nt.nodes.clear()
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Rotation"].default_value = (0, 0, math.radians(-90))
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = im
    b = nt.nodes.new("ShaderNodeBackground")
    b.inputs["Strength"].default_value = strength
    o = nt.nodes.new("ShaderNodeOutputWorld")
    nt.links.new(tc.outputs["Generated"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], env.inputs["Vector"])
    nt.links.new(env.outputs["Color"], b.inputs["Color"])
    nt.links.new(b.outputs["Background"], o.inputs["Surface"])


def area_light(x_px, y_px, z, size, power, colour=(1, 1, 1), target=None):
    ld = bpy.data.lights.new("area", "AREA")
    ld.shape = "RECTANGLE"
    ld.size, ld.size_y = size
    ld.energy = power
    ld.color = colour
    ob = bpy.data.objects.new("area", ld)
    ob.location = (x_px / 100, -y_px / 100, z)
    if target:
        import mathutils
        d = mathutils.Vector((target[0] / 100, -target[1] / 100, 0)) - ob.location
        ob.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(ob)
    return ob


# ---------------------------------------------------------------------------------------------
# Materials
# ---------------------------------------------------------------------------------------------
class NT:
    """Tiny helper around a material node tree."""
    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.t.nodes.clear()
        self.out = self.t.nodes.new("ShaderNodeOutputMaterial")
        self.bsdf = self.t.nodes.new("ShaderNodeBsdfPrincipled")
        self.t.links.new(self.bsdf.outputs[0], self.out.inputs["Surface"])

    def n(self, typ, **props):
        node = self.t.nodes.new(typ)
        for k, v in props.items():
            if k in node.inputs.keys() if hasattr(node, "inputs") else False:
                node.inputs[k].default_value = v
            else:
                setattr(node, k, v)
        return node

    def link(self, a, b):
        self.t.links.new(a, b)

    def set(self, **kw):
        names = dict(color="Base Color", metal="Metallic", rough="Roughness", coat="Coat Weight", coat_rough="Coat Roughness",
                     spec="Specular IOR Level", aniso="Anisotropic", emit="Emission Color", emit_s="Emission Strength",
                     trans="Transmission Weight", ior="IOR", alpha="Alpha")
        for k, v in kw.items():
            self.bsdf.inputs[names[k]].default_value = v
        return self

    def coords(self, scale=(1, 1, 1)):
        g = self.n("ShaderNodeNewGeometry")
        mp = self.n("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = scale
        self.link(g.outputs["Position"], mp.inputs["Vector"])
        return mp.outputs["Vector"]

    def noise(self, scale, detail=3.0, rough=0.5, stretch=(1, 1, 1)):
        n = self.n("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        self.link(self.coords(stretch), n.inputs["Vector"])
        return n.outputs["Fac"] if "Fac" in n.outputs.keys() else n.outputs[0]

    def bump(self, height, strength, dist=0.01, normal=None):
        b = self.n("ShaderNodeBump")
        b.inputs["Strength"].default_value = strength
        b.inputs["Distance"].default_value = dist
        self.link(height, b.inputs["Height"])
        if normal is not None:
            self.link(normal, b.inputs["Normal"])
        return b.outputs["Normal"]

    def ramp(self, fac, stops):
        r = self.n("ShaderNodeValToRGB")
        el = r.color_ramp.elements
        while len(el) < len(stops):
            el.new(0.5)
        for e, (p, c) in zip(el, stops):
            e.position = p
            e.color = c if len(c) == 4 else tuple(c) + (1,)
        self.link(fac, r.inputs["Fac"])
        return r.outputs["Color"]

    def mix(self, fac, a, b):
        m = self.n("ShaderNodeMix")
        m.data_type = "RGBA"
        if hasattr(fac, "node"):
            self.link(fac, m.inputs[0])
        else:
            m.inputs[0].default_value = fac
        for sock, v in ((m.inputs[6], a), (m.inputs[7], b)):
            if hasattr(v, "node"):
                self.link(v, sock)
            else:
                sock.default_value = v
        return m.outputs[2]

    def mixf(self, fac, a, b):
        m = self.n("ShaderNodeMix")
        m.data_type = "FLOAT"
        self.link(fac, m.inputs[0])
        for sock, v in ((m.inputs[2], a), (m.inputs[3], b)):
            if hasattr(v, "node"):
                self.link(v, sock)
            else:
                sock.default_value = v
        return m.outputs[0]


def decal(nt, png, rect):
    """Project a PNG straight down onto rect (page px). Returns (colour, alpha) sockets."""
    img = bpy.data.images.load(png)
    img.colorspace_settings.name = "sRGB"
    x0, y0, x1, y1 = [v / 100 for v in rect]
    g = nt.n("ShaderNodeNewGeometry")
    mp = nt.n("ShaderNodeMapping")
    mp.vector_type = "POINT"
    mp.inputs["Scale"].default_value = (1 / (x1 - x0), 1 / (y1 - y0), 1)
    mp.inputs["Location"].default_value = (-x0 / (x1 - x0), y1 / (y1 - y0), 0)
    nt.link(g.outputs["Position"], mp.inputs["Vector"])
    t = nt.n("ShaderNodeTexImage")
    t.image = img
    t.extension = "CLIP"
    t.interpolation = "Cubic"
    nt.link(mp.outputs["Vector"], t.inputs["Vector"])
    return t.outputs["Color"], t.outputs["Alpha"]


def paint(kind, rgb, name, print_png=None, rect=None, seed=0.0):
    nt = NT(name)
    col = lin(rgb)
    base, rough, normal = None, 0.45, None
    metal = 0.0
    if kind == "powder":
        n1 = nt.noise(16, 2.5, 0.55)
        n2 = nt.noise(1.1 + seed * 0.1, 3)
        normal = nt.bump(n1, 0.34, 0.012)
        base = nt.mix(nt.ramp(n2, [(0.3, (0, 0, 0)), (0.7, (1, 1, 1))]), tuple(c * 0.86 for c in col[:3]) + (1,), col)
        rough = 0.40
        nt.set(coat=0.12, coat_rough=0.3)
    elif kind == "hammer":
        v = nt.n("ShaderNodeTexVoronoi")
        v.feature = "SMOOTH_F1"
        v.inputs["Scale"].default_value = 7.5
        v.inputs["Smoothness"].default_value = 0.75
        nt.link(nt.coords(), v.inputs["Vector"])
        normal = nt.bump(v.outputs["Distance"], 0.42, 0.05)
        base = nt.mix(nt.ramp(v.outputs["Distance"], [(0.05, (0, 0, 0)), (0.6, (1, 1, 1))]), tuple(min(1, c * 1.55 + 0.012) for c in col[:3]) + (1,), tuple(c * 0.62 for c in col[:3]) + (1,))
        rough = 0.26
        metal = 0.55
        nt.set(coat=0.6, coat_rough=0.08)
    elif kind == "sparkle":
        v = nt.n("ShaderNodeTexVoronoi")
        v.inputs["Scale"].default_value = 42
        nt.link(nt.coords(), v.inputs["Vector"])
        sep = nt.n("ShaderNodeSeparateColor")
        nt.link(v.outputs["Color"], sep.inputs[0])
        fl = nt.ramp(sep.outputs[0], [(0.72, (0, 0, 0)), (0.98, (1, 1, 1))])
        bright = tuple(min(1, c * 3.2 + 0.10) for c in col[:3]) + (1,)
        base = nt.mix(fl, col, bright)
        # flakes tilt at random
        nm = nt.n("ShaderNodeMix")
        nm.data_type = "VECTOR"
        g = nt.n("ShaderNodeNewGeometry")
        sub = nt.n("ShaderNodeVectorMath")
        sub.operation = "SUBTRACT"
        nt.link(v.outputs["Color"], sub.inputs[0])
        sub.inputs[1].default_value = (0.5, 0.5, 0.5)
        sc = nt.n("ShaderNodeVectorMath")
        sc.operation = "SCALE"
        nt.link(sub.outputs[0], sc.inputs[0])
        sc.inputs["Scale"].default_value = 0.42
        add = nt.n("ShaderNodeVectorMath")
        add.operation = "ADD"
        nt.link(g.outputs["Normal"], add.inputs[0])
        nt.link(sc.outputs[0], add.inputs[1])
        nz = nt.n("ShaderNodeVectorMath")
        nz.operation = "NORMALIZE"
        nt.link(add.outputs[0], nz.inputs[0])
        normal = nz.outputs[0]
        rough = 0.26
        metal = 0.62
        nt.set(coat=1.0, coat_rough=0.045)
    elif kind == "brushed":
        s1 = nt.noise(3.2, 6, 0.72, stretch=(0.35, 26, 1))
        s2 = nt.noise(9.0, 4, 0.7, stretch=(0.25, 30, 1))
        h = nt.mixf(s2, s1, 0.5)
        normal = nt.bump(h, 0.10, 0.012)
        base = nt.mix(nt.ramp(s1, [(0.32, (0, 0, 0)), (0.68, (1, 1, 1))]), tuple(c * 0.78 for c in col[:3]) + (1,), tuple(min(1, c * 1.12) for c in col[:3]) + (1,))
        rough = nt.mixf(s1, 0.27, 0.42)
        metal = 1.0
        nt.set(aniso=0.55)
        tv = nt.n("ShaderNodeCombineXYZ")          # grain runs left to right everywhere
        tv.inputs[0].default_value = 1.0
        nt.link(tv.outputs[0], nt.bsdf.inputs["Tangent"])
    if print_png:
        dc, da = decal(nt, print_png, rect)
        # slightly worn silk-screen: tiny pinholes in the ink
        wear = nt.ramp(nt.noise(55, 4, 0.7), [(0.20, (0, 0, 0)), (0.30, (1, 1, 1))])
        mul = nt.n("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        nt.link(da, mul.inputs[0])
        nt.link(wear, mul.inputs[1])
        a = mul.outputs[0]
        base = nt.mix(a, base, dc)
        rough = nt.mixf(a, rough, 0.62)
        nt.link(nt.mixf(a, 0.5, 0.12), nt.bsdf.inputs["Specular IOR Level"])
        nt.link(nt.mixf(a, nt.bsdf.inputs["Coat Weight"].default_value, 0.0), nt.bsdf.inputs["Coat Weight"])
        mt = nt.mixf(a, metal, 0.0)
        nt.link(mt, nt.bsdf.inputs["Metallic"])
        normal = nt.bump(a, 0.25, 0.01, normal)
    else:
        nt.bsdf.inputs["Metallic"].default_value = metal
    if hasattr(base, "node"):
        nt.link(base, nt.bsdf.inputs["Base Color"])
    else:
        nt.bsdf.inputs["Base Color"].default_value = base
    if hasattr(rough, "node"):
        nt.link(rough, nt.bsdf.inputs["Roughness"])
    else:
        nt.bsdf.inputs["Roughness"].default_value = rough
    if normal is not None:
        nt.link(normal, nt.bsdf.inputs["Normal"])
    return nt.m


def simple(name, rgb, metal=0.0, rough=0.4, coat=0.0, coat_rough=0.05, emit=None, emit_s=0.0, bump=None):
    nt = NT(name)
    nt.set(color=lin(rgb), metal=metal, rough=rough, coat=coat, coat_rough=coat_rough)
    if emit:
        nt.set(emit=lin(emit), emit_s=emit_s)
    if bump:
        nt.link(nt.bump(nt.noise(bump[0], 3), bump[1], 0.01), nt.bsdf.inputs["Normal"])
    return nt.m


MAT = {}


def lcd_glass():
    nt = NT("lcd")
    nt.set(color=lin((9, 13, 18)), rough=0.22, spec=0.10)
    return nt.m


def std(name):
    """Shared hardware materials."""
    if name in MAT:
        try:
            MAT[name].name
            return MAT[name]
        except ReferenceError:
            pass
    m = {
        "chrome": lambda: simple("chrome", (214, 216, 220), 1.0, 0.10),
        "steel": lambda: simple("steel", (178, 180, 186), 1.0, 0.24, bump=(30, 0.08)),
        "zinc": lambda: simple("zinc", (150, 152, 158), 1.0, 0.34, bump=(24, 0.12)),
        "brass": lambda: simple("brass", (214, 170, 88), 1.0, 0.2),
        "black_plastic": lambda: simple("black_plastic", (20, 20, 22), 0.0, 0.36, bump=(40, 0.10)),
        "rubber": lambda: simple("rubber", (16, 16, 17), 0.0, 0.62, bump=(50, 0.2)),
        "glass": lambda: simple("glass", (4, 6, 9), 0.0, 0.05, 1.0, 0.02),
        "lcd": lambda: lcd_glass(),
        "dark": lambda: simple("dark", (11, 11, 13), 0.3, 0.55, bump=(12, 0.2)),
    }[name]()
    MAT[name] = m
    return m


# ---------------------------------------------------------------------------------------------
# Geometry (page pixels in, Blender units out)
# ---------------------------------------------------------------------------------------------
def link(ob):
    bpy.context.scene.collection.objects.link(ob)
    return ob


def smooth(ob, angle=35):
    for p in ob.data.polygons:
        p.use_smooth = True
    m = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
    m.keep_sharp = True
    return ob


def round_box(rect, z0, z1, r, mat, edge=0.0, segs=12, name="box", crown=0.0):
    """Rounded-rectangle plate from z0 to z1; `edge` rounds the top edge (px)."""
    x0, y0, x1, y1 = rect
    cx, cy, w, h = (x0 + x1) / 200, -(y0 + y1) / 200, (x1 - x0) / 100, (y1 - y0) / 100
    r = min(r / 100, w / 2 - 1e-4, h / 2 - 1e-4)
    bm = bmesh.new()
    pts = []
    for (sx, sy, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(segs + 1):
            a = math.radians(a0 + 90 * i / segs)
            pts.append((cx + sx * (w / 2 - r) + r * math.cos(a), cy + sy * (h / 2 - r) + r * math.sin(a)))
    vs = [bm.verts.new((x, y, z0)) for x, y in pts]
    f = bm.faces.new(vs)
    ext = bmesh.ops.extrude_face_region(bm, geom=[f])
    top = [v for v in ext["geom"] if isinstance(v, bmesh.types.BMVert)]
    for v in top:
        v.co.z = z1
    bm.normal_update()
    if edge > 0:
        ts = set(top)
        ed = [e for e in bm.edges if e.verts[0] in ts and e.verts[1] in ts]
        bmesh.ops.bevel(bm, geom=ed, offset=edge / 100, segments=8, profile=0.5, affect="EDGES", clamp_overlap=True)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    if mat:
        ob.data.materials.append(mat)
    smooth(ob)
    return ob


def cut(ob, rects, depth_z, r=5, bevel=1.4):
    """Mill pockets into ob down to depth_z, then break every sharp edge."""
    for i, rc in enumerate(rects):
        rr = rc[4] if len(rc) > 4 else r
        c = round_box(rc[:4], depth_z, 50, rr, None, name="cutter")
        for md in list(c.modifiers):
            c.modifiers.remove(md)
        m = ob.modifiers.new("cut%d" % i, "BOOLEAN")
        m.operation = "DIFFERENCE"
        m.object = c
        m.solver = "EXACT"
        c.hide_render = True
    wn = ob.modifiers.get("wn")
    if wn:
        ob.modifiers.remove(wn)
    b = ob.modifiers.new("bev", "BEVEL")
    b.width = bevel / 100
    b.segments = 3
    b.limit_method = "ANGLE"
    b.angle_limit = math.radians(50)
    b.harden_normals = False
    w = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
    w.keep_sharp = True
    return ob


def lathe(cx, cy, profile, mat, segs=96, name="lathe", flute=None):
    """Revolve profile [(radius px, z units), ...] around a vertical axis at (cx, cy) px."""
    bm = bmesh.new()
    rings = []
    for (r, z) in profile:
        ring = []
        for i in range(segs):
            a = 2 * math.pi * i / segs
            rr = r / 100
            if flute and flute[1] <= z <= flute[2] and r > flute[3]:
                rr *= 1 - flute[0] * (0.5 + 0.5 * math.cos(a * flute[4]))
            ring.append(bm.verts.new((cx / 100 + rr * math.cos(a), -cy / 100 + rr * math.sin(a), z)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(segs):
            j = (i + 1) % segs
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[-1])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(mat)
    for p in ob.data.polygons:
        p.use_smooth = True
    m = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
    m.keep_sharp = True
    return ob


def prism(cx, cy, r, sides, z0, z1, mat, rot=0.0, bevel=2.0, name="prism"):
    bm = bmesh.new()
    vs = [bm.verts.new((cx / 100 + r / 100 * math.cos(rot + 2 * math.pi * i / sides), -cy / 100 + r / 100 * math.sin(rot + 2 * math.pi * i / sides), z0)) for i in range(sides)]
    f = bm.faces.new(vs)
    ext = bmesh.ops.extrude_face_region(bm, geom=[f])
    for v in ext["geom"]:
        if isinstance(v, bmesh.types.BMVert):
            v.co.z = z1
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(mat)
    b = ob.modifiers.new("bev", "BEVEL")
    b.width = bevel / 100
    b.segments = 3
    for p in ob.data.polygons:
        p.use_smooth = True
    ob.modifiers.new("wn", "WEIGHTED_NORMAL").keep_sharp = True
    return ob


def screw(cx, cy, z, r=8, mat=None, rot=None, kind="phillips"):
    mat = mat or std("steel")
    rot = rot if rot is not None else (cx * 0.37 + cy * 0.71) % 3.14
    head = lathe(cx, cy, [(r, z), (r, z + 0.02), (r * 0.93, z + 0.045), (r * 0.6, z + 0.068), (0.01, z + 0.075)], mat, 48, "screw")
    if kind == "hex":
        c = prism(cx, cy, r * 0.46, 6, z + 0.01, 5, None or mat, rot, 0.01)
        cs = [c]
    else:
        cs = []
        for k in range(2):
            a = rot + k * math.pi / 2
            b = round_box((-r * 0.62, -r * 0.12, r * 0.62, r * 0.12), z + 0.02, 5, 0.4, None, name="slot")
            for md in list(b.modifiers):
                b.modifiers.remove(md)
            b.rotation_euler = (0, 0, a)
            b.location = (cx / 100, -cy / 100, 0)
            cs.append(b)
    for i, c in enumerate(cs):
        for md in list(c.modifiers):
            c.modifiers.remove(md)
        m = head.modifiers.new("s%d" % i, "BOOLEAN")
        m.operation = "DIFFERENCE"
        m.object = c
        m.solver = "EXACT"
        c.hide_render = True
    return head


def footswitch(cx, cy, z, d):
    """3PDT stomp switch: washer, hex nut, collar, domed plunger."""
    R = d / 2
    lathe(cx, cy, [(R, z), (R, z + 0.025), (R * 0.965, z + 0.045), (R * 0.6, z + 0.045)], std("zinc"), 96, "washer")
    prism(cx, cy, R * 0.90, 6, z + 0.04, z + 0.20, std("steel"), 0.26, 2.2, "nut")
    lathe(cx, cy, [(R * 0.62, z + 0.18), (R * 0.62, z + 0.27), (R * 0.60, z + 0.285), (R * 0.40, z + 0.285)], std("zinc"), 96, "collar")
    lathe(cx, cy, [(R * 0.50, z + 0.25), (R * 0.50, z + 0.56), (R * 0.47, z + 0.60), (R * 0.36, z + 0.635), (R * 0.2, z + 0.65), (0.01, z + 0.655)], std("chrome"), 96, "plunger")


def led_bezel(cx, cy, z, r, lens_rgb):
    lathe(cx, cy, [(r, z), (r, z + 0.05), (r * 0.93, z + 0.08), (r * 0.70, z + 0.085), (r * 0.66, z + 0.05), (r * 0.66, z + 0.01)], std("chrome"), 64, "bezel")
    lens = NT("lens")
    lens.set(color=lin(lens_rgb), rough=0.08, coat=1.0, coat_rough=0.02)
    rr = r * 0.64
    lathe(cx, cy, [(rr, z + 0.01), (rr, z + 0.07), (rr * 0.9, z + 0.13), (rr * 0.65, z + 0.17), (rr * 0.3, z + 0.19), (0.01, z + 0.195)], lens.m, 48, "lens")


# ---------------------------------------------------------------------------------------------
# Prints (PIL, 4x)
# ---------------------------------------------------------------------------------------------
PS = 4


def new_print(w, h):
    im = Image.new("RGBA", (w * PS, h * PS), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def ptext(d, xy, txt, fnt, size, col, anchor="mm", track=0):
    f = font(fnt, size * PS)
    x, y = xy[0] * PS, xy[1] * PS
    if not track:
        d.text((x, y), txt, font=f, fill=col + (255,), anchor=anchor)
        return
    widths = [d.textlength(c, font=f) for c in txt]
    total = sum(widths) + track * PS * (len(txt) - 1)
    cx = x - total / 2 if anchor[0] == "m" else (x - total if anchor[0] == "r" else x)
    for c, w in zip(txt, widths):
        d.text((cx, y), c, font=f, fill=col + (255,), anchor="l" + anchor[1])
        cx += w + track * PS


def flood(im, col):
    """Fill fully transparent pixels with the ink colour so edges do not darken."""
    a = np.array(im)
    a[a[..., 3] == 0, :3] = col
    return Image.fromarray(a, "RGBA")


def tick_ring(d, cx, cy, r0, r1, col, n=11, w=2.0):
    for i in range(n):
        if i == n // 2:
            continue                     # the caption sits at 12 o'clock
        a = math.radians(135 + 270 * i / (n - 1))
        big = i in (0, n - 1)
        rr = r1 + (2 if big else 0)
        d.line((cx * PS + r0 * PS * math.cos(a), cy * PS + r0 * PS * math.sin(a), cx * PS + rr * PS * math.cos(a), cy * PS + rr * PS * math.sin(a)),
               fill=col + (255,), width=int((w * 1.5 if big else w) * PS))


def pedal_print(i, ink):
    p = L.PEDALS[i]
    im, d = new_print(L.PED_W, L.PED_H)
    # model name and function
    ptext(d, (16, 31), p["name"], p["font"], p["size"], ink, "lm")
    nw = d.textlength(p["name"], font=font(p["font"], p["size"] * PS)) / PS
    rs = 17
    while 16 + nw + 9 + d.textlength(p["role"], font=font("barlow-condensed", rs * PS)) / PS + len(p["role"]) * 0.8 > L.SLOT[0] - 7:
        rs -= 0.5
    ptext(d, (16 + nw + 9, 37), p["role"], "barlow-condensed", rs, ink, "lm", track=0.8)
    for k, cap in enumerate(p["caps"]):
        cx, cy = L.KNOB_CX[k % 2], L.KNOB_CY[k // 2]
        ptext(d, (cx, cy + L.CAP_DY), cap, "barlow-condensed", 23, ink, track=1.0)
        tick_ring(d, cx, cy, L.KNOB_D / 2 + 3, L.KNOB_D / 2 + 8, ink)
    # a different line motif per pedal, behind the foot switch
    y0 = L.FOOT[1]
    if i == 0:      # embers: rays
        for a in range(0, 360, 12):
            t = math.radians(a)
            r0, r1 = 43, 50 + 4 * ((a // 12) % 2)
            d.line((L.FOOT[0] * PS + r0 * PS * math.cos(t), y0 * PS + r0 * PS * math.sin(t), L.FOOT[0] * PS + r1 * PS * math.cos(t), y0 * PS + r1 * PS * math.sin(t)), fill=ink + (255,), width=int(2.2 * PS))
    elif i == 1:    # sway: waves
        for k in range(5):
            pts = [(x * PS, (y0 - 24 + k * 12 + 5 * math.sin(x / 13.0 + k * 0.7)) * PS) for x in range(14, 275)]
            pts1 = [q for q in pts if q[0] < 98 * PS]
            pts2 = [q for q in pts if q[0] > 190 * PS]
            for q in (pts1, pts2):
                q = [z for z in q if (z[0] / PS - L.LED[0]) ** 2 + (z[1] / PS - y0) ** 2 > 24 ** 2 and (z[0] / PS - L.ACT[0]) ** 2 + (z[1] / PS - y0) ** 2 > 24 ** 2]
                run = []
                for z in q:
                    if run and z[0] - run[-1][0] > 1.5 * PS:
                        if len(run) > 1:
                            d.line(run, fill=ink + (255,), width=int(2 * PS), joint="curve")
                        run = []
                    run.append(z)
                if len(run) > 1:
                    d.line(run, fill=ink + (255,), width=int(2 * PS), joint="curve")
    elif i == 2:    # halo: rings
        for r in (44, 50, 56):
            d.ellipse(((L.FOOT[0] - r) * PS, (y0 - r) * PS, (L.FOOT[0] + r) * PS, (y0 + r) * PS), outline=ink + (255,), width=int(1.8 * PS))
    else:           # grain: scattered dots, denser towards the switch
        rng = np.random.default_rng(4)
        for _ in range(420):
            x, y = rng.uniform(12, 276), rng.uniform(424, 508)
            dd = math.hypot(x - L.FOOT[0], y - y0)
            if dd < 42 or math.hypot(x - L.LED[0], y - y0) < 22 or math.hypot(x - L.ACT[0], y - y0) < 22:
                continue
            r = max(0.6, 3.0 - (dd - 42) / 40)
            d.ellipse(((x - r) * PS, (y - r) * PS, (x + r) * PS, (y + r) * PS), fill=ink + (255,))
    f = os.path.join(TMP, "pedal_%d_%02x%02x%02x.png" % ((i,) + ink))
    flood(im, ink).save(f)
    return f


# ---------------------------------------------------------------------------------------------
# Models
# ---------------------------------------------------------------------------------------------
PED_Z = 0.95      # pedal height above the tray


def rack_frame(th, tray=True):
    """Tray, side ears with slotted holes, rails."""
    if tray:
        round_box((-40, -40, 1320, 668), -0.9, -0.8, 1, std("dark"), name="tray")
        # perforated back: dark slots
        slot = simple("slot", (3, 3, 4), 0, 0.8)
        for yy in range(12, 628, 20):
            for xx in range(20, 1280, 44):
                round_box((xx, yy, xx + 30, yy + 7), -0.80, -0.795, 3.4, slot, segs=4, name="vent")
    kind = "brushed" if sum(th["rack"]) > 660 else "powder"
    mat = paint(kind if False else "powder", th["rack"], "rackpaint")
    for side in (0, 1):
        x0, x1 = (-20, L.EAR_W) if side == 0 else (1280 - L.EAR_W, 1300)
        e = round_box((x0, -20, x1, 648), -0.2, 0.42, 3, mat, 2.5, name="ear")
        cx = 12.5 if side == 0 else 1280 - 12.5
        ys = [51, 180, 314, 448, 577]
        cut(e, [(cx - 6.5, y - 10, cx + 6.5, y + 10, 6.4) for y in ys], -0.5, bevel=1.2)
        for y in ys[::2]:
            lathe(cx, y, [(11, 0.42), (11, 0.44), (10, 0.455), (6, 0.455)], std("zinc"), 48, "cup")
            screw(cx, y, 0.45, 8.2, std("steel"))


def pedal(i, spec):
    (kind, rgb), ink = spec
    x, y = L.PED_X[i], L.PED_Y
    R = (x, y, x + L.PED_W, y + L.PED_H)
    mat = paint(kind, rgb, "pedal%d" % i, pedal_print(i, ink), R, seed=i)
    body = round_box(R, -0.55, PED_Z, 17, mat, 9, 14, "pedal%d" % i)
    off = lambda r: (x + r[0], y + r[1], x + r[2], y + r[3])
    pockets = [off(L.LCD) + (6,), off(L.SLOT) + (5,)]
    for k in range(4):
        cx, cy = x + L.KNOB_CX[k % 2], y + L.KNOB_CY[k // 2] + L.VAL_DY
        pockets.append((cx - L.VAL_W / 2, cy - L.VAL_H / 2, cx + L.VAL_W / 2, cy + L.VAL_H / 2, 5))
    cut(body, pockets, PED_Z - 0.10)
    for p in pockets:
        q = (p[0] - 1, p[1] - 1, p[2] + 1, p[3] + 1)
        round_box(q, PED_Z - 0.2, PED_Z - 0.055, p[4], std("lcd"), 0.5, name="screen")
    footswitch(x + L.FOOT[0], y + L.FOOT[1], PED_Z, L.FOOT_D)
    lens = [(120, 34, 10), (70, 30, 128), (8, 74, 100), (110, 16, 34)][i]
    led_bezel(x + L.LED[0], y + L.LED[1], PED_Z, 17, lens)
    led_bezel(x + L.ACT[0], y + L.ACT[1], PED_Z, 13, (30, 34, 36))


def patch_plugs():
    """Stereo couplers joining the pedals side by side."""
    for k in range(3):
        a, b = L.PED_X[k] + L.PED_W, L.PED_X[k + 1]
        for yy in (L.PED_Y + 236, L.PED_Y + 288):
            round_box((a - 6, yy - 15, b + 6, yy + 15), 0.10, 0.66, 7, std("steel"), 5, name="plug")
            for xx in (a, b - 4):
                round_box((xx, yy - 18, xx + 4, yy + 18), 0.0, 0.72, 2, std("black_plastic"), 1.5, name="ring")


def unit_plate(rect, th, print_png, pockets, name="unit", z0=-0.1, z1=0.62):
    mat = paint(th["unit_kind"], th["unit"], name, print_png, rect, seed=3)
    ob = round_box(rect, z0, z1, 5, mat, 3.2, 8, name)
    cut(ob, pockets, z1 - 0.10)
    for p in pockets:
        q = (p[0] - 1, p[1] - 1, p[2] + 1, p[3] + 1)
        round_box(q, z1 - 0.2, z1 - 0.055, p[4], std("lcd"), 0.5, name="screen")
    return ob


def round_button(cx, cy, z, d, rgb):
    """Illuminated push button: chrome ring, translucent cap."""
    R = d / 2
    lathe(cx, cy, [(R, z), (R, z + 0.06), (R * 0.95, z + 0.095), (R * 0.82, z + 0.10), (R * 0.79, z + 0.06), (R * 0.79, z)], std("steel"), 96, "btnring")
    cap = simple("btncap", rgb, 0.0, 0.32, 0.5, 0.12)
    rr = R * 0.76
    lathe(cx, cy, [(rr, z), (rr, z + 0.13), (rr * 0.96, z + 0.155), (rr * 0.86, z + 0.165), (rr * 0.5, z + 0.150), (0.01, z + 0.145)], cap, 96, "btncap")


def master_print(ink):
    x0, y0, x1, y1 = L.TOP
    im, d = new_print(x1 - x0, y1 - y0)
    o = lambda x, y: (x - x0, y - y0)
    ptext(d, o(101, 38), "PRISM", "righteous", 35, ink)
    ptext(d, o(101, 65), "RACK 2", "barlow-condensed", 19, ink, track=5)
    ptext(d, o(101, 84), "BRITO WORX", "barlow-condensed", 14, ink, track=1.6)
    names = {"capture": "CAPTURE", "rec": "GEST REC", "play": "GEST PLAY", "tap": "TAP"}
    for k, cx in L.M_BTN.items():
        ptext(d, o(cx, 14), names[k], "barlow-condensed", 16.5, ink, track=0.5)
    ptext(d, o(L.M_BYPASS[0], 13.5), "BYPASS", "barlow-condensed", 16, ink, track=0.8)
    ptext(d, o(L.M_BYPLED + 8, 13.5), "ACTIVE", "barlow-condensed", 16, ink, track=0.8)
    f = os.path.join(TMP, "master_%02x%02x%02x.png" % ink)
    flood(im, ink).save(f)
    return f


UZ = 0.62


def master_unit(th):
    unit_plate(L.TOP, th, master_print(th["unit_ink"]), [L.M_LCD + (7,), L.M_METER + (6,)], "master", z1=UZ)
    for k, cx in L.M_BTN.items():
        rgb = {"capture": (30, 74, 92), "rec": (96, 22, 22), "play": (24, 82, 40), "tap": (104, 78, 26)}[k]
        round_button(cx, L.M_BTN_Y + 1, UZ, L.M_BTN_D, rgb)
    footswitch(L.M_BYPASS[0], L.M_BYPASS[1] + 1, UZ, L.M_BYPASS_D)
    led_bezel(L.M_BYPLED + 8, L.M_BTN_Y + 1, UZ, 17, (14, 70, 26))
    x0, y0, x1, y1 = L.TOP
    for sx in (x0 + 12, x1 - 12):
        for sy in (y0 + 12, y1 - 12):
            screw(sx, sy, UZ, 6.5, std("steel"), kind="hex")


def scene_pedals(th):
    rack_frame(th)
    master_unit(th)
    for i in range(4):
        pedal(i, th["pedals"][i])
    patch_plugs()


def lights():
    studio_world(0.62)
    # both stand outside the frame, so the flat displays never mirror them
    area_light(330, -330, 6.6, (8.0, 3.0), 760, (1.0, 0.955, 0.89), target=(560, 300))
    area_light(1520, 480, 5.0, (1.6, 6), 190, (0.86, 0.93, 1.0), target=(860, 330))


# ---------------------------------------------------------------------------------------------
# Knobs: every frame of the film strip is one knob in a single picture
# ---------------------------------------------------------------------------------------------
FRAMES = 101


def knob_model(style, cx, cy, ang, d=L.KNOB_D):
    """ang: pointer angle, radians, screen convention (0 = right, clockwise positive)."""
    R = d / 2 * 0.94
    a = -ang
    obs = []
    if style == 0:      # fluted black phenolic with a spun aluminium cap
        body = simple("k0", (17, 17, 19), 0, 0.28, 0.5, 0.08)
        obs.append(lathe(cx, cy, [(R, 0.02), (R, 0.10), (R * 0.97, 0.13), (R * 0.88, 0.16), (R * 0.86, 0.20), (R * 0.82, 0.62), (R * 0.78, 0.68), (R * 0.70, 0.70), (0.01, 0.70)], body, 240, "body", flute=(0.12, 0.18, 0.66, R * 0.7, 10)))
        obs.append(lathe(cx, cy, [(R * 0.60, 0.69), (R * 0.60, 0.715), (R * 0.58, 0.73), (0.01, 0.73)], std_spun(), 128, "cap"))
        ptr = simple("k0p", (248, 246, 238), 0, 0.4)
        obs.append(bar(cx, cy, a, R * 0.60, R * 0.985, 5.0, 0.12, 0.725, ptr, taper=True))
    elif style == 1:    # solid machined aluminium, knurled
        body = simple("k1", (196, 198, 204), 1, 0.22)
        obs.append(lathe(cx, cy, [(R * 0.98, 0.02), (R * 0.98, 0.06), (R * 0.95, 0.09), (R * 0.93, 0.12), (R * 0.91, 0.62), (R * 0.87, 0.67), (R * 0.83, 0.69)], body, 480, "body", flute=(0.035, 0.11, 0.63, R * 0.7, 80)))
        obs.append(lathe(cx, cy, [(R * 0.86, 0.66), (R * 0.835, 0.692), (R * 0.80, 0.70), (0.01, 0.685)], std_spun(), 160, "cap"))
        ptr = simple("k1p", (12, 12, 14), 0, 0.5)
        obs.append(bar(cx, cy, a, R * 0.28, R * 0.84, 5.4, 0.60, 0.705, ptr))
    elif style == 2:    # ivory, dished top
        body = simple("k2", (236, 228, 208), 0, 0.30, 0.7, 0.07)
        obs.append(lathe(cx, cy, [(R, 0.02), (R, 0.09), (R * 0.975, 0.12), (R * 0.80, 0.16), (R * 0.765, 0.20), (R * 0.72, 0.64), (R * 0.68, 0.705), (R * 0.60, 0.715), (R * 0.45, 0.690), (R * 0.2, 0.672), (0.01, 0.668)], body, 200, "body"))
        ptr = simple("k2p", (20, 28, 34), 0, 0.35)
        obs.append(bar(cx, cy, a, R * 0.30, R * 0.98, 5.0, 0.10, 0.722, ptr, taper=True))
    else:               # fluted bakelite with a brass inlay
        body = simple("k3", (74, 30, 16), 0, 0.20, 0.9, 0.05)
        obs.append(lathe(cx, cy, [(R, 0.02), (R, 0.08), (R * 0.98, 0.115), (R * 0.93, 0.14), (R * 0.90, 0.17), (R * 0.84, 0.60), (R * 0.80, 0.665), (R * 0.72, 0.69), (R * 0.56, 0.69), (R * 0.55, 0.675), (0.01, 0.675)], body, 288, "body", flute=(0.075, 0.155, 0.64, R * 0.7, 18)))
        brass = NT("brassspun")
        brass.set(color=lin((222, 178, 96)), metal=1.0, rough=0.24, aniso=0.85)
        tg = brass.n("ShaderNodeTangent")
        tg.direction_type = "RADIAL"
        tg.axis = "Z"
        brass.link(tg.outputs[0], brass.bsdf.inputs["Tangent"])
        obs.append(lathe(cx, cy, [(R * 0.53, 0.66), (R * 0.53, 0.695), (R * 0.50, 0.71), (0.01, 0.705)], brass.m, 128, "inlay"))
        ptr = simple("k3p", (250, 242, 220), 0, 0.4)
        obs.append(bar(cx, cy, a, R * 0.56, R * 0.985, 5.2, 0.12, 0.70, ptr, taper=True))
    return obs


def std_spun():
    """Concentric-turned aluminium: anisotropic with radial tangents."""
    if "spun" in MAT:
        try:
            MAT["spun"].name
            return MAT["spun"]
        except ReferenceError:
            pass
    nt = NT("spun")
    nt.set(color=lin((205, 207, 212)), metal=1.0, rough=0.26, aniso=0.85)
    tg = nt.n("ShaderNodeTangent")
    tg.direction_type = "RADIAL"
    tg.axis = "Z"
    nt.link(tg.outputs[0], nt.bsdf.inputs["Tangent"])
    MAT["spun"] = nt.m
    return nt.m


def bar(cx, cy, a, r0, r1, w, z0, z1, mat, taper=False):
    """Pointer line from r0 to r1; with taper it follows a sloping flank down to z0."""
    bm = bmesh.new()
    ca, sa = math.cos(a), math.sin(a)
    prof = [(r0, z1), (r1, z1)] if not taper else [(r0, z1), (r0 + (r1 - r0) * 0.40, z1), (r0 + (r1 - r0) * 0.62, z1 - 0.02), (r1, z0 + 0.02)]
    top = []
    for r, z in prof:
        for s in (-1, 1):
            px, py = r / 100, s * w / 200
            top.append(bm.verts.new((cx / 100 + px * ca - py * sa, -cy / 100 + px * sa + py * ca, z)))
    low = [bm.verts.new((v.co.x, v.co.y, v.co.z - 0.12)) for v in top]
    n = len(prof)
    for k in range(n - 1):
        i = 2 * k
        bm.faces.new((top[i], top[i + 2], top[i + 3], top[i + 1]))
        bm.faces.new((top[i], low[i], low[i + 2], top[i + 2]))
        bm.faces.new((top[i + 1], top[i + 3], low[i + 3], low[i + 1]))
    bm.faces.new((top[0], top[1], low[1], low[0]))
    bm.faces.new((top[2 * n - 2], low[2 * n - 2], low[2 * n - 1], top[2 * n - 1]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("ptr")
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new("ptr", me))
    ob.data.materials.append(mat)
    b = ob.modifiers.new("bev", "BEVEL")
    b.width = 0.006
    b.segments = 2
    return ob


def chicken(cx, cy, a, R, mat):
    pts = []
    n = 26
    for i in range(n + 1):                       # rounded tail
        t = math.pi / 2 + math.pi * i / n
        pts.append((R * 0.44 * math.cos(t) - R * 0.28, R * 0.44 * math.sin(t)))
    pts += [(R * 0.35, -R * 0.36), (R * 1.0, -R * 0.09), (R * 1.03, 0), (R * 1.0, R * 0.09), (R * 0.35, R * 0.36)]
    bm = bmesh.new()
    ca, sa = math.cos(a), math.sin(a)
    vs = [bm.verts.new((cx / 100 + (x * ca - y * sa) / 100, -cy / 100 + (x * sa + y * ca) / 100, 0.12)) for x, y in pts]
    f = bm.faces.new(vs)
    ext = bmesh.ops.extrude_face_region(bm, geom=[f])
    tops = [v for v in ext["geom"] if isinstance(v, bmesh.types.BMVert)]
    for v in tops:
        dx, dy = v.co.x - cx / 100, v.co.y + cy / 100
        along = (dx * ca + dy * sa) / (R / 100)
        v.co.z = 0.62 - max(0, along) * 0.16
        v.co.x = cx / 100 + dx * 0.90
        v.co.y = -cy / 100 + dy * 0.90
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("chick")
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new("chick", me))
    ob.data.materials.append(mat)
    b = ob.modifiers.new("bev", "BEVEL")
    b.width = 0.035
    b.segments = 5
    b.limit_method = "ANGLE"
    b.angle_limit = math.radians(40)
    for p in ob.data.polygons:
        p.use_smooth = True
    ob.modifiers.new("wn", "WEIGHTED_NORMAL").keep_sharp = True
    return ob


def render_knobs(style, out, spp, small=False):
    """Grid of FRAMES knobs on a shadow catcher -> vertical film strip."""
    MAT.clear()
    d, box = (L.KNOB_S_D, L.KNOB_S_BOX) if small else (L.KNOB_D, L.KNOB_BOX)
    cell = int(box * 1.32)                      # room so no knob shades its neighbour's frame
    cols, rows = 11, math.ceil(FRAMES / 11)
    # Only the direction-only studio world lights them, so every knob gets identical light.
    sc = reset_scene(cols * cell, rows * cell, 1.0, spp, transparent=True)
    studio_world(1.30)
    pl = round_box((-300, -300, cols * cell + 300, rows * cell + 300), -0.05, 0.0, 1, simple("catch", (120, 120, 120), 0, 0.6), name="catcher")
    pl.is_shadow_catcher = True
    for f in range(FRAMES):
        knob_model(style, (f % cols + 0.5) * cell, (f // cols + 0.5) * cell, math.radians(135 + 270 * f / (FRAMES - 1)), d)
    tag = "knob_%d%s" % (style, "s" if small else "")
    p = os.path.join(out, "_grid_%s.png" % tag)
    sc.render.filepath = p
    bpy.ops.render.render(write_still=True)
    g = Image.open(p).convert("RGBA")
    m0 = (cell - box) // 2
    strip = Image.new("RGBA", (box, box * FRAMES))
    for f in range(FRAMES):
        x, y = (f % cols) * cell + m0, (f // cols) * cell + m0
        strip.paste(g.crop((x, y, x + box, y + box)), (0, f * box))
    # fade the shadow out before the frame edge so no square ever shows
    a = np.array(strip).astype(np.float32)
    yy, xx = np.mgrid[0:box, 0:box] + 0.5
    rr = np.hypot(xx - box / 2, yy - box / 2)
    a[..., 3] *= np.tile(np.clip((box / 2 - 0.5 - rr) / 9.0, 0, 1), (FRAMES, 1))
    f = os.path.join(out, tag + ".png")
    Image.fromarray(a.astype(np.uint8), "RGBA").save(f, optimize=True)
    return f


# ---------------------------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["pedals", "perform", "setup", "knobs"])
    ap.add_argument("--theme", type=int, default=0)
    ap.add_argument("--style", type=int, default=0)
    ap.add_argument("--small", action="store_true")
    ap.add_argument("--out", default="renders")
    ap.add_argument("--spp", type=int, default=256)
    ap.add_argument("--scale", type=float, default=1.0)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    if a.what == "knobs":
        print(render_knobs(a.style, os.path.abspath(a.out), a.spp, a.small))
        return
    th = THEMES[a.theme]
    sc = reset_scene(L.W, L.H, a.scale, a.spp)
    MAT.clear()
    lights()
    if a.what == "pedals":
        scene_pedals(th)
    else:
        from render_units import scene_units
        scene_units(a.what, th)
    p = os.path.abspath(os.path.join(a.out, "%s_%d.png" % (a.what, a.theme)))
    sc.render.filepath = p
    bpy.ops.render.render(write_still=True)
    print(p)


if __name__ == "__main__":
    main()
