#!/usr/bin/env python3
"""Render the mobile app icon from the game's own Clonk and Pickaxe models.

Needs Blender as a Python module, numpy and Pillow:

  uv venv --python 3.11 /tmp/icon-venv
  uv pip install --python /tmp/icon-venv/bin/python "bpy==4.5.*" numpy pillow
  /tmp/icon-venv/bin/python tools/icon/render_app_icon.py

Writes the Android launcher icon into android/app/src/main/res and the
iOS/iPadOS icon into ios/Assets.xcassets and the SailfishOS icons into
packaging/icons.

The scene fills an Android adaptive icon canvas (108 dp). Everything that must
stay visible is within the middle 72 dp, which is also what the other systems
get.
"""
import argparse
import json
import math
import pathlib
import subprocess
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from PIL import Image, ImageDraw, ImageFilter

REPO = pathlib.Path(__file__).resolve().parents[2]
CLONK = REPO / "planet/Objects.ocd/Clonk.ocd"
PICKAXE = REPO / "planet/Objects.ocd/Items.ocd/Tools.ocd/Pickaxe.ocd"
SHIRT = np.array([1.0, 0.30, 0.13])  # player colour
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}
SAILFISH_SIZES = (86, 108, 128, 172)


def import_model(ocd, blend):
    subprocess.run([sys.executable, str(REPO / "tools/mesh/ogre_to_blend.py"), "--",
                    "--ocd", str(ocd), "--out", str(blend)], check=True, stdout=subprocess.DEVNULL)


def clonk_texture(path):
    """Merge skin and player colour overlay at 2048 px and add a slight smile."""
    def load(name, mode):
        image = Image.open(CLONK / name).convert(mode).resize((2048, 2048), Image.Resampling.BICUBIC)
        return np.array(image).astype("float32")

    skin, overlay = load("Clonk.jpg", "RGB"), load("Overlay.png", "RGBA")
    alpha = np.clip((overlay[..., 3:] / 255 - 0.08) / 0.2, 0, 1)

    # Bend the painted mouth: the corners go up, the middle slightly down.
    cx, cy, half = 1780, 327, 78
    yy, xx = np.mgrid[cy - 90:cy + 90, cx - 150:cx + 150].astype("float32")
    dx = (xx - cx) / half
    fall = np.clip(1 - np.abs(yy - cy) / 88, 0, 1) ** 0.7 * np.clip(1.9 - np.abs(dx), 0, 0.9) / 0.9
    sy = yy + fall * (np.minimum(dx ** 2, 1.3) * 30 - 9)
    sx = cx + (xx - cx) * (1 - 0.14 * fall)
    y0, x0 = np.floor(sy).astype(int), np.floor(sx).astype(int)
    fy, fx = (sy - y0)[..., None], (sx - x0)[..., None]
    skin[cy - 90:cy + 90, cx - 150:cx + 150] = (
        (skin[y0, x0] * (1 - fx) + skin[y0, x0 + 1] * fx) * (1 - fy)
        + (skin[y0 + 1, x0] * (1 - fx) + skin[y0 + 1, x0 + 1] * fx) * fy)

    tex = np.clip(overlay[..., :3] * 1.12 * SHIRT, 0, 255) * alpha + skin * (1 - alpha)
    tex = tex.astype("float32")

    # Extend the UV islands over the black gaps so that no dark seams show.
    # Hair and boots are dark themselves and stay as they are.
    def morph(mask, op):
        return np.asarray(Image.fromarray((mask * 255).astype("uint8")).filter(op(5))) > 0

    valid = tex.sum(2) > 36
    known, fill = morph(valid, ImageFilter.MinFilter), tex.copy()
    for _ in range(24):
        total, count = np.zeros_like(fill), np.zeros(known.shape, "float32")
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(known, step, axis)
            total += np.roll(fill, step, axis) * near[..., None]
            count += near
        new = ~known & (count > 0)
        fill[new] = total[new] / count[new][:, None]
        known |= new
    use = morph(~valid, ImageFilter.MaxFilter) & known
    use[1200:, 1200:] = use[1400:, :1300] = False
    tex[use] = fill[use]
    Image.fromarray(tex.clip(0, 255).astype("uint8")).save(path)


def set_material(material, image, roughness, metallic=0.0):
    tree = material.node_tree
    tree.nodes.clear()
    out = tree.nodes.new("ShaderNodeOutputMaterial")
    bsdf = tree.nodes.new("ShaderNodeBsdfPrincipled")
    tex = tree.nodes.new("ShaderNodeTexImage")
    boost = tree.nodes.new("ShaderNodeHueSaturation")
    tex.image = bpy.data.images.load(str(image))
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    boost.inputs["Saturation"].default_value = 1.12
    boost.inputs["Value"].default_value = 1.15
    tree.links.new(tex.outputs[0], boost.inputs["Color"])
    tree.links.new(boost.outputs[0], bsdf.inputs[0])
    tree.links.new(bsdf.outputs[0], out.inputs[0])


def pose_clonk(armature):
    def turn(name, axis, degrees):
        bone = armature.pose.bones[name]
        bone.rotation_mode = "QUATERNION"
        rest = bone.bone.matrix_local.to_3x3()
        bone.rotation_quaternion = (
            rest.inverted() @ Matrix.Rotation(math.radians(degrees), 3, axis) @ rest).to_quaternion()

    armature.animation_data_clear()
    armature.rotation_mode = "XYZ"
    armature.rotation_euler = (0, 0, math.radians(28))
    turn("skeleton_head", "Y", -6)
    turn("eye.L", "Z", -12)
    turn("eye.R", "Z", -12)

    # Lower the eyelids a little, using the most closed pose of the blink.
    action = bpy.data.actions["CloseEyes"]
    frames = range(int(action.frame_range[1]) + 1)
    closed = {}
    for curve in action.fcurves:
        if "lid" in curve.data_path and "quaternion" in curve.data_path:
            values = [curve.evaluate(frame) for frame in frames]
            lid = closed.setdefault(curve.data_path.split('"')[1], [1, 0, 0, 0])
            lid[curve.array_index] = max(values, key=abs) if curve.array_index else min(values)
    for name, rotation in closed.items():
        bone = armature.pose.bones[name]
        bone.rotation_mode = "QUATERNION"
        bone.rotation_quaternion = Quaternion().slerp(Quaternion(rotation).normalized(), 0.22)


def render_figure(work, size, samples):
    import_model(CLONK, work / "clonk.blend")
    import_model(PICKAXE, work / "pickaxe.blend")
    clonk_texture(work / "clonk.png")

    bpy.ops.wm.open_mainfile(filepath=str(work / "clonk.blend"))
    scene = bpy.context.scene
    clonk = bpy.data.objects["Clonk"]
    with bpy.data.libraries.load(str(work / "pickaxe.blend")) as (_, target):
        target.objects = ["Pickaxe"]
    pickaxe = target.objects[0]
    scene.collection.objects.link(pickaxe)
    pickaxe.parent = None
    pickaxe.modifiers.clear()

    set_material(clonk.data.materials[0], work / "clonk.png", 0.75)
    set_material(pickaxe.data.materials[0], PICKAXE / "pickaxe.jpg", 0.38, 0.25)
    for obj, levels, kind in ((clonk, 2, "CATMULL_CLARK"), (pickaxe, 1, "SIMPLE")):
        modifier = obj.modifiers.new("smooth", "SUBSURF")
        modifier.subdivision_type = kind
        modifier.levels = modifier.render_levels = levels
        for polygon in obj.data.polygons:
            polygon.use_smooth = True

    pose_clonk(bpy.data.objects["Clonk_Armature"])
    placement = Matrix.Rotation(math.radians(38), 4, "Y") @ Matrix.Rotation(math.radians(80), 4, "Z")
    placement.translation = Vector((2.3, 4.2, 16.2))
    pickaxe.matrix_world = placement @ Matrix.Scale(0.6, 4)

    def light(location, energy, colour, extent):
        data = bpy.data.lights.new("light", "AREA")
        data.energy, data.color, data.size = energy, colour, extent
        obj = bpy.data.objects.new("light", data)
        scene.collection.objects.link(obj)
        obj.location = location
        obj.rotation_euler = (Vector((0, 0, 17)) - Vector(location)).to_track_quat("-Z", "Y").to_euler()

    light((-14, -22, 30), 9000, (1, 0.93, 0.82), 9)   # sun
    light((16, -18, 14), 1300, (0.75, 0.87, 1), 14)   # fill
    light((14, 16, 28), 5000, (0.55, 0.8, 1), 6)      # cool rim
    light((-16, 14, 24), 6000, (1, 0.8, 0.5), 6)      # warm rim
    scene.world = bpy.data.worlds.new("sky")
    scene.world.use_nodes = True
    sky = scene.world.node_tree.nodes["Background"]
    sky.inputs[0].default_value = (0.62, 0.78, 1, 1)
    sky.inputs[1].default_value = 0.55

    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    view = Vector((0, -1, -0.02)).normalized()
    camera.data.lens = 110
    camera.location = Vector((0.9, 0, 16.9)) + view * (16.6 * 110 / 36)
    camera.rotation_euler = (-view).to_track_quat("-Z", "Y").to_euler()

    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.resolution_x = scene.render.resolution_y = size
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = str(work / "figure.png")
    bpy.ops.render.render(write_still=True)
    with Image.open(work / "figure.png") as image:
        return image.convert("RGBA")


def draw_background(size):
    y, x = np.mgrid[0:size, 0:size].astype("float32") / size

    def mix(a, b, t):
        return a + (b - a) * t[..., None]

    top, middle, bottom = (np.array(c, "float32") for c in ((18, 52, 120), (44, 132, 214), (150, 222, 250)))
    t = np.clip((y - 0.12) / 0.76, 0, 1) * 2
    image = np.where((t < 1)[..., None], mix(top, middle, t), mix(middle, bottom, np.clip(t - 1, 0, 1)))
    glow = np.exp(-((x - 0.5) ** 2 + (y - 0.46) ** 2) / 0.045)
    image = mix(image, np.array((255, 240, 190), "float32"), glow * 0.6)
    return Image.fromarray(image.clip(0, 255).astype("uint8")).convert("RGBA")


def add_shadow(figure):
    size = figure.width
    alpha = figure.getchannel("A").resize((size // 4, size // 4))
    alpha = alpha.filter(ImageFilter.GaussianBlur(size * 0.004)).resize((size, size), Image.Resampling.BILINEAR)
    shadow = Image.new("RGBA", figure.size, (8, 24, 60, 0))
    shadow.putalpha(alpha.point(lambda v: v // 2))
    result = Image.new("RGBA", figure.size)
    result.alpha_composite(shadow, (0, round(size * 0.008)))
    result.alpha_composite(figure)
    return result


def export(figure, background):
    def save(image, path, size):
        path.parent.mkdir(parents=True, exist_ok=True)
        image.resize((size, size), Image.Resampling.LANCZOS).save(path, optimize=True)

    def rounded(image, radius):
        scale = 4
        mask = Image.new("L", (image.width * scale // 2,) * 2)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, mask.width - 1, mask.height - 1), mask.width * radius, fill=255)
        image = image.copy()
        image.putalpha(mask.resize(image.size, Image.Resampling.LANCZOS))
        return image

    full = background.copy()
    full.alpha_composite(figure)
    margin = full.width * 18 // 108
    visible = full.crop((margin, margin, full.width - margin, full.height - margin))

    res = REPO / "android/app/src/main/res"
    for density, factor in DENSITIES.items():
        folder = res / f"mipmap-{density}"
        save(figure, folder / "ic_launcher_foreground.png", round(108 * factor))
        save(background.convert("RGB"), folder / "ic_launcher_background.png", round(108 * factor))
        save(rounded(visible, 0.22), folder / "ic_launcher.png", round(48 * factor))
        save(rounded(visible, 0.5), folder / "ic_launcher_round.png", round(48 * factor))

    icons = REPO / "packaging/icons"
    appiconset = REPO / "ios/Assets.xcassets/AppIcon.appiconset"
    save(visible.convert("RGB"), appiconset / "AppIcon.png", 1024)
    (appiconset / "Contents.json").write_text(json.dumps({
        "images": [{"filename": "AppIcon.png", "idiom": "universal", "platform": "ios", "size": "1024x1024"}],
        "info": {"author": "xcode", "version": 1},
    }, indent=2) + "\n")
    for size in SAILFISH_SIZES:
        save(rounded(visible, 0.22), icons / f"sailfishos/{size}x{size}/openclonk.png", size)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--size", type=int, default=1536, help="edge length of the rendered 108 dp canvas")
    parser.add_argument("--samples", type=int, default=128)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        figure = render_figure(pathlib.Path(work), args.size, args.samples)
    export(add_shadow(figure), draw_background(args.size))


if __name__ == "__main__":
    main()
