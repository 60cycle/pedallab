"""The studio the pedal is rendered in: world, floor, softbox and lights, the camera, render(),
and the preview art's greybox look."""
import math
import os

import bpy
from mathutils import Vector

from .geometry import assign
from .layout import mm
from .materials import mat_floor

STAGE_Y = 125 * mm      # the floor, the softbox and the lights are placed about this point
HDRI = "studio.exr"
REFLECT_STRENGTH = 0.9
SOFTBOX = 0.79          # overhead reflection softbox brightness
WORLD_ROT = 320         # HDRI rotation (deg): puts the bright windows top-left


def use_gpu():
    """OptiX (or CUDA) on the NVIDIA card when available, else CPU."""
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = kind
            prefs.get_devices()
            devs = [d for d in prefs.devices if d.type == kind]
            if devs:
                for d in prefs.devices:
                    d.use = d.type == kind
                return "GPU"
        except TypeError:
            continue
    return "CPU"


def stage():
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = use_gpu()
    sc.cycles.samples = 96
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "AgX"
    sc.render.film_transparent = False

    # world: Blender's studio HDRI. Strong in reflections (the chrome mirrors the studio's
    # softboxes), weak for diffuse light so the key softbox does the shaping.
    w = bpy.data.worlds.new("studio")
    sc.world = w
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", HDRI))
    tcw = nt.nodes.new("ShaderNodeTexCoord")
    mpw = nt.nodes.new("ShaderNodeMapping")
    mpw.inputs["Rotation"].default_value = (0, 0, math.radians(WORLD_ROT))
    nt.links.new(tcw.outputs["Generated"], mpw.inputs["Vector"])
    nt.links.new(mpw.outputs["Vector"], env.inputs["Vector"])
    desat = nt.nodes.new("ShaderNodeHueSaturation")
    desat.inputs["Saturation"].default_value = 0.0
    nt.links.new(env.outputs["Color"], desat.inputs["Color"])
    bg_soft = nt.nodes["Background"]
    bg_soft.inputs["Strength"].default_value = 0.39
    bg_refl = nt.nodes.new("ShaderNodeBackground")
    bg_refl.inputs["Strength"].default_value = REFLECT_STRENGTH
    nt.links.new(desat.outputs["Color"], bg_soft.inputs["Color"])
    nt.links.new(desat.outputs["Color"], bg_refl.inputs["Color"])
    lp = nt.nodes.new("ShaderNodeLightPath")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lp.outputs["Is Glossy Ray"], mix.inputs[0])
    nt.links.new(bg_soft.outputs[0], mix.inputs[1])
    nt.links.new(bg_refl.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], nt.nodes["World Output"].inputs["Surface"])

    floor_mat = mat_floor()
    bpy.ops.mesh.primitive_plane_add(size=4, location=(0, STAGE_Y, 0))
    floor = bpy.context.object
    floor.name = "floor"
    assign(floor, floor_mat)

    target = Vector((0, STAGE_Y, 0.035))

    # overhead softbox seen only in reflections: looking straight down, the flat chrome
    # top mirrors whatever is above the camera. Radial falloff gives a natural gradient.
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=(0.10, STAGE_Y + 0.21, 0.9))
    card = bpy.context.object
    card.name = "overhead_softbox"
    card.scale = (0.45, 0.60, 1.0)
    card.rotation_euler = (math.pi, 0, 0)
    card.visible_camera = card.visible_diffuse = card.visible_shadow = False
    cm = bpy.data.materials.new("softbox")
    nt = cm.node_tree
    nt.nodes.remove(nt.nodes["Principled BSDF"])
    em = nt.nodes.new("ShaderNodeEmission")
    grad = nt.nodes.new("ShaderNodeTexGradient")
    grad.gradient_type = "SPHERICAL"
    tcc = nt.nodes.new("ShaderNodeTexCoord")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.105, 0.115, 0.14, 1)
    ramp.color_ramp.elements[1].position = 0.8
    ramp.color_ramp.elements[1].color = (SOFTBOX, SOFTBOX, SOFTBOX, 1)
    nt.links.new(tcc.outputs["Object"], grad.inputs["Vector"])
    nt.links.new(grad.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    nt.links.new(em.outputs["Emission"], nt.nodes["Material Output"].inputs["Surface"])
    assign(card, cm)

    def area(name, loc, size, power, cam_visible=True):
        d = bpy.data.lights.new(name, "AREA")
        d.size = size
        d.energy = power
        ob = bpy.data.objects.new(name, d)
        bpy.context.collection.objects.link(ob)
        ob.location = loc
        ob.rotation_euler = (target - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        ob.visible_camera = cam_visible
        ob.visible_glossy = False      # chrome reflects only the room, not the softbox

        return d

    area("window", (-0.48, 0.37, 0.39), 0.24, 7, False).color = (1, 0.75, 0.51)
    rim = area("strip", (0.25, 0.29, 0.23), 0.065, 2.5, False)
    rim.shape, rim.size_y = "RECTANGLE", 0.35
    rim.color = (0.44, 0.69, 1)
    area("bounce", (-0.12, -0.25, 0.43), 0.42, 1.55, False).color = (0.88, 0.91, 1)
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.filter_size = 1.0


def camera(layout):
    """The editor's view: the whole casting, nearly straight down."""
    target, distance = layout.target, layout.camera_distance
    cam_d = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cam_d)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    sc = bpy.context.scene
    el = math.radians(87)
    cam.location = target + Vector((0, -math.cos(el), math.sin(el))) * distance
    cam_d.lens = 200
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = distance * 36 / 200
    cam_d.sensor_fit = "VERTICAL"     # framing follows the height; width just adds floor
    cam_d.sensor_height = 36
    sc.render.resolution_x, sc.render.resolution_y = layout.frame_size
    sc.render.resolution_x += layout.extra_width
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    return cam


def render(path):
    sc = bpy.context.scene
    sc.render.filepath = path
    sc.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)


def greybox_tone(ob):
    """Flat grey for the dev look: the brightness of the object's base colour, spread out."""
    mat = ob.active_material
    if mat is None or not mat.use_nodes:
        return 0.5
    if mat.name.startswith("led"):
        return 0.95
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf is None or bsdf.inputs["Base Color"].is_linked:   # textured: casting, chrome, rubber
        return {"base_wrinkle": 0.22, "chrome": 0.78, "rubber": 0.12, "floor": 0.55}.get(mat.name, 0.5)
    r, g, b, _ = bsdf.inputs["Base Color"].default_value
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    return 0.3 + 0.65 * min(1.0, lum ** 0.5)


def workbench():
    """Switch the scene to Workbench, which renders in seconds instead of minutes: greybox, each
    object a flat grey from its material's brightness (dark deck and knobs, light print and
    chrome), outlined, so every control reads at the editor's size."""
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.view_settings.view_transform = "Standard"   # AgX (for Cycles) washes these out
    sh = sc.display.shading
    sh.type = "SOLID"
    sh.show_object_outline = True
    sh.object_outline_color = (0.05, 0.05, 0.06)
    sh.light = "FLAT"
    sh.color_type = "OBJECT"
    sh.show_cavity = True
    sh.cavity_type = "SCREEN"
    sh.curvature_ridge_factor, sh.curvature_valley_factor = 0.6, 1.5
    for ob in bpy.data.objects:
        ob.color = (*([greybox_tone(ob)] * 3), 1.0)
    if "overhead_softbox" in bpy.data.objects:   # reflection-only card above the pedal
        bpy.data.objects["overhead_softbox"].hide_render = True
    w = bpy.data.worlds.new("workbench")
    w.color = (0.8, 0.8, 0.78)
    sc.world = w
