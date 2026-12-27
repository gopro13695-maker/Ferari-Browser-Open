"""Offline export from Mascot/Runtime-source.blend (coral). Leaves the source .blend untouched."""
from pathlib import Path
from math import radians
import bpy

out = Path(__file__).resolve().parents[1] / "assets" / "helly"
out.mkdir(exist_ok=True)
scene = bpy.context.scene
root = bpy.data.objects["Helly | Move"]
bpy.data.objects["Floor"].hide_render = True
scene.render.film_transparent = True
scene.render.use_compositing = False
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.render.image_settings.color_depth = "8"
scene.render.image_settings.compression = 85
scene.camera.data.ortho_scale = 3.78
scene.render.resolution_x = scene.render.resolution_y = 196
scene.render.resolution_percentage = 100
scene.render.engine = "CYCLES"
scene.cycles.samples = 18
scene.cycles.use_denoising = True
scene.cycles.seed = 21
scene.render.use_persistent_data = True
scene.render.threads_mode = "FIXED"
scene.render.threads = 3
for i in range(-8, 9):
    root.rotation_euler = (radians(-abs(i)*.45), radians(i*.55), radians(i*2.7))
    scene.render.filepath = str(out / f"pose{i + 8:02}.png")
    bpy.ops.render.render(write_still=True)

