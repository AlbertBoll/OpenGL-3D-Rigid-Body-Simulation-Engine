"""Batched Cycles panoramas and the established GEngine diffuse SH convention."""
import math
from pathlib import Path

import bpy
import numpy as np
import OpenImageIO as oiio
from cycles.osl import update_custom_camera_shader
from mathutils import Matrix, Vector

def directions(w,h):
    lon=((np.arange(w)+.5)/w-.5)*2*np.pi
    lat=(np.arange(h)+.5)*np.pi/h
    a,b=np.meshgrid(lon,lat)
    rays=np.stack((np.sin(b)*np.cos(a),np.cos(b),np.sin(b)*np.sin(a)),axis=-1).reshape(-1,3)
    solid=np.repeat(2*np.pi/w * (np.cos(np.arange(h)*np.pi/h)-np.cos(np.arange(1,h+1)*np.pi/h)),w)
    return rays,solid


def basis(v):
    x,y,z=v.T
    return np.stack([np.full_like(x,.2820947918),.4886025119*y,.4886025119*z,.4886025119*x,
                     1.0925484306*x*y,1.0925484306*y*z,.3153915653*(3*z*z-1),
                     1.0925484306*x*z,.5462742153*(x*x-y*y)],axis=1)


def irradiance(rgb,v,omega,normals):
    return np.maximum(0,normals@v.T)@(rgb.reshape(-1,3)*omega[:,None]/np.pi)

COSINE_BANDS = np.array([1.] + [2/3]*3 + [.25]*5)


def projection(w, h):
    rays, solid = directions(w,h)
    return rays, solid, basis(rays).T * solid * COSINE_BANDS[:,None]


class CyclesTransport:
    def __init__(self, scene, scratch):
        self.scene, self.scratch = scene, scratch
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.seed = 42
        scene.cycles.max_bounces = scene.cycles.diffuse_bounces = scene.cycles.glossy_bounces = 6
        scene.cycles.transparent_max_bounces = 16
        scene.cycles.use_denoising = scene.cycles.use_adaptive_sampling = False
        scene.cycles.pixel_filter_type = "BOX"
        scene.cycles.sample_clamp_direct = scene.cycles.sample_clamp_indirect = 0
        scene.render.use_persistent_data = True
        scene.render.resolution_percentage = 100
        scene.render.image_settings.file_format = "OPEN_EXR"
        scene.render.image_settings.color_depth = "32"
        scene.render.image_settings.color_mode = "RGB"
        self.camera = bpy.data.cameras.new("Baked irradiance sampler")
        self.camera.clip_start, self.camera.clip_end = .0001, 1000000
        self.object = bpy.data.objects.new(self.camera.name,self.camera)
        scene.collection.objects.link(self.object)
        scene.camera = self.object
        self.text = bpy.data.texts.new("Irradiance origins")
        self.probe_paths = 0

    def render(self, width, height, samples):
        scene = self.scene
        scene.cycles.samples = samples
        scene.render.resolution_x, scene.render.resolution_y = width,height
        path = self.scratch / "radiance.exr"
        scene.render.filepath = str(path)
        if bpy.ops.render.render(write_still=True) != {"FINISHED"}:
            raise RuntimeError("Cycles render failed")
        image = oiio.ImageInput.open(str(path))
        if not image:
            raise ValueError(f"Unreadable Cycles output: {path}")
        try:
            rgb = image.read_image(oiio.FLOAT)[:,:,:3].copy()
        finally:
            image.close()
        if rgb.shape != (height,width,3) or not np.isfinite(rgb).all() or rgb.min() < -.0001:
            raise ValueError("Invalid scene-linear transport")
        return np.maximum(rgb,0)

    def atlas(self, points, w, h, samples):
        """Each tile is one full sphere. Positions and directions use native world axes."""
        points = np.asarray(points)
        cols = math.ceil(math.sqrt(len(points)*h/w))
        rows = math.ceil(len(points)/cols)
        origins = ",\n".join("point(%.9g, %.9g, %.9g)" % (x,y,-z) for x,y,z in points)
        self.camera.type = "CUSTOM"
        self.object.matrix_world = Matrix.Identity(4)
        self.text.clear()
        self.text.write(f"""
shader irradiance_camera(output point position=0, output vector direction=0, output color throughput=1)
{{
    point origins[{len(points)}] = {{ {origins} }};
    point st = camera_shader_raster_position();
    float tile_x = clamp(st.x, 0, 0.99999994) * {cols};
    float tile_y = clamp(1-st.y, 0, 0.99999994) * {rows};
    int index = int(floor(tile_y)) * {cols} + int(floor(tile_x));
    if (index >= {len(points)}) {{ throughput = 0; return; }}
    float lon = (tile_x-floor(tile_x)-0.5)*M_2PI;
    float lat = (tile_y-floor(tile_y))*M_PI;
    position = origins[index];
    direction = vector(sin(lat)*cos(lon), cos(lat), -sin(lat)*sin(lon));
}}
""")
        self.camera.custom_mode = "INTERNAL"
        self.camera.custom_shader = self.text
        if not update_custom_camera_shader(self.camera, lambda severity,msg: print(severity,msg,flush=True)):
            raise RuntimeError("Failed to compile the offline Cycles atlas camera")
        rgb = self.render(cols*w,rows*h,samples)
        self.probe_paths += len(points)*w*h*samples
        return rgb.reshape(rows,h,cols,w,3).transpose(0,2,1,3,4).reshape(-1,h*w,3)[:len(points)]

    def coefficients(self, points, w=16, h=8, samples=6):
        if not len(points):
            return np.empty((0,9,3))
        _,_,matrix = projection(w,h)
        output = []
        for start in range(0,len(points),256):
            radiance = self.atlas(points[start:start+256],w,h,samples)
            output.append(matrix @ radiance)
        return np.concatenate(output)

    def reference(self, point, normal, bounces, w=64, h=32, samples=32):
        """Independent built-in panorama and direct numerical cosine integration."""
        self.camera.type, self.camera.panorama_type = "PANO", "EQUIRECTANGULAR"
        frame = Matrix(((0,0,-1,0),(0,1,0,0),(1,0,0,0),(0,0,0,1)))
        self.object.matrix_world = Matrix.Translation(Vector(point)) @ frame
        self.scene.cycles.max_bounces = bounces
        try:
            rgb = self.render(w,h,samples)
        finally:
            self.scene.cycles.max_bounces = 6
        rays,solid = directions(w,h)
        return irradiance(rgb,rays,solid,np.array([normal]))[0]
