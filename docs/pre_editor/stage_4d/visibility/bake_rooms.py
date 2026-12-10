"""Bake bounded diffuse irradiance with the Stage 4D daylight rigs. Run inside Blender."""
from pathlib import Path
import hashlib
import json
import sys

import bpy
import numpy as np
import OpenImageIO as oiio
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(HERE.parents[1] / "stage_4c"))
from bake_irradiance import coefficients, directions, irradiance

ROOMS = {
    "sponza": dict(origin=[10.35, 8.05, -.55], minimum=[8.05, 5.30, -6.02],
                   maximum=[11.81, 10.36, 6.05], blendDistance=.38),
    "bistro": dict(origin=[1.85, 3.65, 6.35], minimum=[-.91, 3.38, 2.54],
                   maximum=[4.78, 5.36, 8.36], blendDistance=.30),
}

def digest(path):
    with path.open("rb") as stream:
        h = hashlib.sha256()
        for block in iter(lambda: stream.read(1 << 20), b""):
            h.update(block)
        return h.hexdigest()

def bake(site, out):
    room = ROOMS[site]
    source = Path(bpy.data.filepath)
    pin = json.loads((ROOT / "logs/pre_editor/phase-42/daylight" / site / "editable-blender.json").read_bytes())
    assert source.samefile(ROOT / pin["file"]) and digest(source) == pin["sha256"]
    scene = bpy.context.scene
    assert scene.render.engine == "CYCLES" and scene.cycles.max_bounces == 6
    assert all(Path(bpy.path.abspath(im.filepath)).is_file() for im in bpy.data.images if im.source=="FILE" and im.filepath)
    out.mkdir(exist_ok=True, parents=True)
    exr = out / (site + "-room.exr")
    if exr.exists():
        raise FileExistsError(exr)
    camera = bpy.data.cameras.new("Room radiance")
    camera.type, camera.panorama_type, camera.clip_start = "PANO", "EQUIRECTANGULAR", .005
    obj = bpy.data.objects.new(camera.name, camera)
    scene.collection.objects.link(obj)
    basis = Matrix(((0,0,-1,0),(0,1,0,0),(1,0,0,0),(0,0,0,1)))
    obj.matrix_world = Matrix.Translation(Vector(room["origin"])) @ basis
    scene.camera = obj
    scene.view_layers[0].use_pass_position = True
    scene.cycles.samples = 32
    scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 256, 128
    scene.render.image_settings.color_depth = "32"
    scene.render.filepath = str(exr)
    bpy.ops.render.render(write_still=True)
    im = oiio.ImageInput.open(str(exr))
    names = list(im.spec().channelnames)
    pixels = im.read_image(oiio.FLOAT)
    im.close()
    def layer(label, channels):
        return pixels[:,:,[names.index("ViewLayer."+label+"."+c) for c in channels]]
    rgb = layer("Combined", "RGB")
    pos = layer("Position", "XYZ")
    dirs, solid = directions(256,128)
    delta = pos - np.array(room["origin"])
    hit = (np.linalg.norm(pos,axis=2) > .001) & (np.linalg.norm(delta,axis=2) > .005)
    observed = delta / np.maximum(np.linalg.norm(delta,axis=2,keepdims=True),1.e-12)
    orientation = float(np.median((observed[hit]*dirs.reshape(128,256,3)[hit]).sum(1)))
    assert orientation > .998 and np.isfinite(rgb).all() and rgb.min() >= 0
    # At covered surfaces the reflected energy from other surfaces can dominate
    # the sky. Split those contributions before comparing with visibility alone.
    n = np.array([[-1,0,0] if site == "sponza" else [.079,-.977,-.196]],dtype=float)
    n /= np.linalg.norm(n)
    sky = np.logical_not(hit)
    sky_fraction = float((np.maximum(0,dirs@n[0])*solid)@sky.ravel()/np.pi)
    data = dict(room, irradianceSH9=coefficients(rgb,dirs,solid).astype("f4").ravel().tolist())
    record = dict(room=data, sourceBlend=pin["sha256"], panorama=digest(exr), samples=32,
                  bounces=6, directionCosine=orientation, normal=n[0].tolist(),
                  fullIrradiance=irradiance(rgb,dirs,solid,n)[0].tolist(),
                  directSkyIrradiance=irradiance(rgb*sky[:,:,None],dirs,solid,n)[0].tolist(),
                  cosineVisibleSky=sky_fraction)
    with (out/(site+"-room.json")).open("x",encoding="utf8") as f:
        json.dump(record,f,indent=2)

if __name__ == "__main__":
    site, folder = sys.argv[-2:]
    bake(site, Path(folder).resolve())
