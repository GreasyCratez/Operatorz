"""Optional art bake (Blender 5.x), after python tools/panel_paint.py:

    blender -b -P tools/render_plates.py -- --page OPERATORZ [--lit] [--draft]      (one page a run; the pages are panel.TABS)

Writes tools/chassis/plate_<page>.png and, with --lit, platelit_<page>.png (the same page with every key's lamp on); both are checked
in, the normal MPC build never runs Blender. chassis/pointer.json: where a knob's cap sits relative to its place on the panel.

The instrument: a near-black brown panel with its cream print and teal tabs between two rosewood cheeks; black knurled knobs on a
flared skirt with a nickel collar; black glass beside every knob; big keys with a lamp inside. Positions come from panel_geom.py in
screen pixels; the camera is orthographic, tilted G.TILT degrees, so the skin needs no anchors. All geometry is original.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
PAGE = ARGS[ARGS.index("--page") + 1]
LIT = "--lit" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = G.PANEL_Z

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 40 if DRAFT else 280
scene.cycles.use_denoising = True
prefs = bpy.context.preferences.addons["cycles"].preferences
for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
    try:
        prefs.compute_device_type = backend
        prefs.refresh_devices()
        if any(dev.type == backend for dev in prefs.devices):
            for dev in prefs.devices:
                dev.use = dev.type == backend
            scene.cycles.device = "GPU"
            break
    except (TypeError, RuntimeError):
        continue
scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.world = bpy.data.worlds.new("Dim studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.17, 0.18, 0.20, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"
scene.view_settings.exposure = 0.30


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.10
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


PANEL = srgb(G.PANEL)
black = material("Knob black", (0.012, 0.012, 0.014), 0.0, 0.36, 0.25)
captop = material("Knob cap", (0.011, 0.011, 0.013), 0.0, 0.48, 0.0, 0.35)
collar = material("Collar", (0.78, 0.78, 0.76), 1.0, 0.24)
nickel = material("Nickel", (0.74, 0.74, 0.72), 1.0, 0.24)
rim = material("Window rim", (0.006, 0.006, 0.007), 0.0, 0.28, 0.4)
slot = material("Slot", (0.002, 0.002, 0.003), 0.0, 0.8)
glass = material("Read-out glass", (0.010, 0.004, 0.0035), 0.0, 0.42, 0.0, 0.05)
lens = material("Big display glass", (0.010, 0.004, 0.0035), 0.0, 0.42, 0.0, 0.05)
steel = material("Screw", (0.55, 0.55, 0.54), 1.0, 0.34)
base = material("Chassis", (0.010, 0.010, 0.011), 0.0, 0.6)
trim = material("Trim", (0.7, 0.7, 0.68), 1.0, 0.30)


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    """Project a screen-pixel picture straight down onto a top face at height z. picture covers screen x0, y0, w, h."""
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:                       # the walls stay the plain colour
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def rosewood():
    """Matte rosewood: long dark figure along the cheek, an oiled finish."""
    m = material("Rosewood", (0.10, 0.06, 0.035), 0.0, 0.70, 0.0, 0.08)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (5.0, 0.32, 5.0)              # stretched along the cheek
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "BANDS"
    wave.bands_direction = "X"
    wave.inputs["Scale"].default_value = 2.3
    wave.inputs["Distortion"].default_value = 5.5
    wave.inputs["Detail"].default_value = 4.0
    wave.inputs["Detail Scale"].default_value = 1.4
    fine = nt.nodes.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 26.0
    fine.inputs["Detail"].default_value = 6.0
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = "MULTIPLY_ADD"
    add.inputs[1].default_value = 0.35
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.18, (*srgb((36, 12, 9)), 1)
    e[1].position, e[1].color = 0.95, (*srgb((138, 62, 38)), 1)
    mid = ramp.color_ramp.elements.new(0.55)
    mid.color = (*srgb((84, 32, 22)), 1)
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.10
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], fine.inputs["Vector"])
    nt.links.new(fine.outputs["Fac"], add.inputs[0])
    nt.links.new(wave.outputs["Fac"], add.inputs[2])
    nt.links.new(add.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(fine.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    """A box whose TOP face covers the screen rectangle x0 y0 x1 y1 when its top is at height z1."""
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0), ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=240):
    """A turned part from (z, r, flute weight) rings; flutes > 0 cuts that many grooves where the weight is 1."""
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def slider(px, py):
    """A data-entry slider's track: a black escutcheon with a slot down its middle (the cap is the skin's film strip)."""
    slab("Track rim", px - 17, py - 52, px + 17, py + 52, Z + 0.02, 0.03, track, 0.012, 3)
    slab("Track slot", px - 3, py - 45, px + 3, py + 45, Z + 0.022, 0.02, slot, 0)


def lcd_material():
    m = material("LCD", (0, 0, 0), 0.0, 0.5, 0.0, 0.0)
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Emission Color"].default_value = (*srgb(G.LCD), 1)
    p.inputs["Emission Strength"].default_value = 2.0 ** -scene.view_settings.exposure
    return m


lcd = lcd_material()
track = material("Track plate", (0.006, 0.006, 0.006), 0.0, 0.9, 0.0, 0.0)


def window(q):
    """A read-out: dark glass a little below a thin black rim."""
    x0, y0, x1, y1 = q
    slab("Well", x0 - 2, y0 - 2, x1 + 2, y1 + 2, Z + 0.004, 0.02, slot, 0)
    slab("Glass", x0, y0, x1, y1, Z + 0.012, 0.02, lcd, 0)
    w = 4
    for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w), (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
        slab("Rim", *a, Z + 0.045, 0.06, rim, 0.014, 3)


def lamp_window(q):
    """A big display: dark glass a little below a black frame."""
    x0, y0, x1, y1 = q
    slab("Window well", x0 - 3, y0 - 3, x1 + 3, y1 + 3, Z + 0.004, 0.02, slot, 0)
    slab("Window glass", x0, y0, x1, y1, Z + 0.016, 0.02, lens, 0)
    w = 6
    for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w), (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
        slab("Window frame", *a, Z + 0.075, 0.09, rim, 0.02, 4)


def screw(px, py, r=0.075):
    x, y = wx(px), wy(py, Z)
    lathe("Screw", x, y, Z, [(0, r, 0), (0.02, r, 0), (0.035, 0.8 * r, 0), (0.04, 0.5 * r, 0), (0.04, 0.01, 0)], steel, seg=48)
    box("Screw slot", (x, y, Z + 0.04), (1.5 * r, 0.22 * r, 0.02), slot, 0)


def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    o = bpy.context.object
    o.name = name
    o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
    o.data.energy, o.data.color = power, color
    o.data.shape = "RECTANGLE"
    o.data.size, o.data.size_y = size, height


# ---- the instrument -------------------------------------------------------------------------------------------------
slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, base, 0)
panel_m = grain(projected(material("Panel", PANEL, 0.0, 0.70, 0.0, 0.14), "print_%s.png" % G.slug(PAGE), 0, 0, G.W, G.H, Z, top_only=PANEL),
                300.0, 0.04)
slab("Panel", G.CHEEK - 2, -60, G.W - G.CHEEK + 2, G.H + 90, Z, 0.30, panel_m, 0.02, 3)
smoked = projected(material("Smoked strip", srgb(G.GLASS), 0.0, 0.16, 0.0, 0.12), "print_%s.png" % G.slug(PAGE), 0, 0, G.W, G.H, Z + 0.004,
                   top_only=srgb(G.GLASS))
slab("Strip", G.CHEEK, 4, G.W - G.CHEEK, 60, Z + 0.004, 0.02, smoked, 0)
wood = rosewood()
slab("Cheek L", -80, -90, G.CHEEK, G.H + 140, Z + 0.34, 0.9, wood, 0.06, 8)
slab("Cheek R", G.W - G.CHEEK, -90, G.W + 80, G.H + 140, Z + 0.34, 0.9, wood, 0.06, 8)
for i, cell in G.cells(PAGE):
    p = G.parts(cell)
    slider(*p["slider"])
    window(p["window"])
for q in G.glasses(PAGE):
    lamp_window(q)
if G.keys(PAGE):
    # a key's face is printed where it lies on the screen, so its picture is projected at the key's own height
    face = projected(material("Key face", srgb(G.KEYWALL), 0.0, 0.40, 0.0, 0.3), ("lit_%s.png" if LIT else "print_%s.png") % G.slug(PAGE), 0, 0, G.W, G.H, Z + G.KEY_Z,
                     top_only=srgb(G.KEYWALL), emit=0.55 if LIT else 0.0)
    for _, _, _, (x0, y0, x1, y1), _, _ in G.keys(PAGE):
        slab("Key well", x0 - 3, y0 - 3, x1 + 3, y1 + 3, Z + 0.006, 0.02, slot, 0)
        slab("Key", x0, y0, x1, y1, Z + G.KEY_Z, G.KEY_Z, face, 0.018, 4)

area("Key softbox", (-8, 6, 15), 1150, (1.0, 0.98, 0.95), 9, 6)
area("Front fill", (2, -12, 9), 420, (1.0, 0.99, 0.97), 14, 4)
area("Right edge", (12, 2, 7), 380, (0.80, 0.90, 1.0), 4, 8)
area("Back strip", (0, 10, 7), 340, (1.0, 0.95, 0.88), 13, 1.2)

bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
cam = bpy.context.object
cam.data.type = "ORTHO"
cam.data.ortho_scale = G.W / G.PPU
cam.data.clip_end = 500
scene.camera = cam

scene.render.filepath = str(OUT / (("draft" if DRAFT else "plate") + ("lit" if LIT else "") + "_%s.png" % G.slug(PAGE)))
bpy.ops.render.render(write_still=True)
