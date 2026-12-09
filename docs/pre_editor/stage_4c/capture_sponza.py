"""Capture static, scene-linear incident light at the audited Sponza receivers with Blender 4.5."""
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector
import numpy as np
import OpenImageIO as oiio


def main():
    # Reuse the verified camera, all project material overrides, light rig and HDR orientation.
    reference = Path(__file__).resolve().parents[1] / "stage_4a/cycles_reference.py"
    setup = reference.read_text(encoding="utf8").split("for name, bounces, samples in ", 1)[0]
    scope = {"__file__": str(reference)}
    exec(compile(setup, str(reference), "exec"), scope)
    scene, out, layer = (scope[n] for n in ("scene", "out", "layer"))
    camera = scene.camera
    camera_matrix = camera.matrix_world.copy()
    deps = bpy.context.evaluated_depsgraph_get()
    def ray(origin, direction):
        return scene.ray_cast(deps, origin, Vector(direction).normalized())
    def camera_hit(x, y):
        scale = math.tan(math.radians(scope["primary"]["camera"]["verticalFovDegrees"]) / 2)
        d = Vector(((2*x/768-1)*scale*768/432, (1-2*y/432)*scale, -1))
        d = camera_matrix.to_quaternion() @ d
        hit, p, n, _, obj, _ = ray(camera_matrix.translation, d)
        if not hit:
            raise ValueError("Audited pixel misses the scene")
        if n.dot(d)>0:
            n.negate()
        return {"pixel":[x,y],"position":list(p),"normal":list(n),"surface":obj.name}
    regions = {"shade":(369,359),"vault":(524,186),"sun":(363,338),"gallery":(304,164)}
    hits = {name: camera_hit(*xy) for name,xy in regions.items()}
    # Sample in free space adjacent to each audited surface, on its camera-visible side.
    sites = {name: Vector(hit["position"]) + .40 * Vector(hit["normal"]) for name,hit in hits.items()}
    sites["shade-hold"] = Vector(hits["shade"]["position"]) + .12 * Vector(hits["shade"]["normal"])
    sites["vault-hold"] = Vector(hits["vault"]["position"]) + .12 * Vector(hits["vault"]["normal"])
    axis = np.arange(256) + .5
    y = 1 - 2*axis/len(axis)
    phi = axis*np.pi*(3-math.sqrt(5))
    directions = np.stack([np.sqrt(1-y*y)*np.cos(phi),y,np.sqrt(1-y*y)*np.sin(phi)],axis=-1)
    visibility = {}
    for name, p in sites.items():
        normal = np.array(hits[name.split("-")[0]]["normal"])
        weights = np.maximum(0, directions @ normal)
        unblocked = [not ray(p, d)[0] for d in directions]
        axes = {}
        for label,direction in zip(("x+","x-","y+","y-","z+","z-"),np.concatenate([np.eye(3)[[i]]*s for i in range(3) for s in (1,-1)])):
            hit, q, _, _, obj, _ = ray(p, direction)
            axes[label] = [float((p-q).length),obj.name] if hit else None
        visibility[name] = dict(position=list(p), sphere=sum(unblocked)/len(unblocked),
                                cosine=float(weights@unblocked/weights.sum()),axisHits=axes)
    import json
    (out/"coverage.json").write_text(json.dumps(dict(regions=hits,sites=visibility,rays=len(axis)),indent=2))
    if "--survey" in user_flags:
        return
    # Camera misses must see the irradiance-source sky, with its lighting gain, even behind a hidden backdrop.
    world = scene.world.node_tree
    world.links.new(world.nodes["Background"].outputs[0],world.nodes["World Output"].inputs["Surface"])
    camera.data.type = "PANO"
    camera.data.panorama_type = "EQUIRECTANGULAR"
    camera.data.clip_start = .005
    # Panorama centre is camera -Z; right is +X and zenith +Y. Map these to world +X,+Z,+Y.
    basis = Matrix(((0,0,-1,0),(0,1,0,0),(1,0,0,0),(0,0,0,1)))
    scene.render.resolution_x,scene.render.resolution_y = 256,128
    scene.cycles.max_bounces = scene.cycles.diffuse_bounces = scene.cycles.glossy_bounces = 5
    scene.cycles.samples = 32
    scene.cycles.use_denoising = False
    scene.render.image_settings.color_depth = "32"
    layer.use_pass_position = True
    for name in ("shade","vault","shade-hold","vault-hold"):
        camera.matrix_world = Matrix.Translation(sites[name]) @ basis
        scene.render.filepath = str(out/(name+".exr"))
        bpy.ops.render.render(write_still=True)
        inp = oiio.ImageInput.open(scene.render.filepath)
        data = inp.read_image(oiio.FLOAT)
        channels = list(inp.spec().channelnames)
        inp.close()
        rgb = data[:,:,[channels.index("ViewLayer.Combined."+c) for c in "RGB"]]
        pos = data[:,:,[channels.index("ViewLayer.Position."+c) for c in "XYZ"]]
        # Check the panorama handedness against actual first-hit geometry, independently of the sky.
        delta = pos - np.array(sites[name])
        v = np.arange(128)[:,None]
        u = np.arange(256)[None,:]
        a,b = ((u+.5)/256-.5)*2*math.pi,(v+.5)/128*math.pi
        rays = np.stack(np.broadcast_arrays(np.sin(b)*np.cos(a),np.cos(b),np.sin(b)*np.sin(a)),axis=-1)
        mask = (np.linalg.norm(pos,axis=-1)>.001) & (np.linalg.norm(delta,axis=-1)>.005)
        observed = delta / np.maximum(np.linalg.norm(delta,axis=-1,keepdims=True),1e-12)
        # Verify cardinal directions using first-hit positions. Retain the exact transform used.
        transforms = [(sign,shift) for sign in (1,-1) for shift in (0,64,128,192)]
        def orient(image, sign, shift):
            return np.roll(image[:,::sign],shift,axis=1)
        def agreement(t):
            check=orient(mask,*t)
            return float(np.median(np.sum(rays[check]*orient(observed,*t)[check],axis=-1)))
        transform=max(transforms,key=agreement)
        cosine=agreement(transform)
        assert cosine>.998,(name,cosine)
        rgb=orient(rgb,*transform)
        assert np.all(np.isfinite(rgb)) and np.min(rgb)>=0
        np.save(out/(name+".npy"),rgb)
        (out/(name+"-orientation.json")).write_text(json.dumps(dict(horizontalTransform=transform,medianCosine=cosine)))
        print("Measured",name,sites[name][:],cosine,flush=True)


user_flags = set(sys.argv[sys.argv.index("--")+1:])
if "--survey" in sys.argv:
    sys.argv.remove("--survey")
main()
