"""Offline two-sided triangle visibility and deterministic, scene-wide receiver witnesses."""
from functools import lru_cache
import math

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def sphere(count):
    i = np.arange(count) + .5
    y = 1-2*i/count
    phi = math.pi*(3-math.sqrt(5))*i
    r = np.sqrt(1-y*y)
    return np.column_stack((r*np.cos(phi),y,r*np.sin(phi)))


AXES = sphere(10)


class Geometry:
    def __init__(self, snapshot):
        vertices, faces, sizes, offset = [], [], [], 0

        @lru_cache(None)
        def topology(mesh):
            v = np.empty(3*len(mesh.vertices),dtype="f4")
            indices = np.empty(len(mesh.loops),dtype="i4")
            mesh.vertices.foreach_get("co",v)
            mesh.loops.foreach_get("vertex_index",indices)
            return v.reshape(-1,3),indices.reshape(-1,3)

        for obj in snapshot.geometry:
            v,f = topology(obj.data)
            m = np.asarray(obj.matrix_world,dtype="f4")
            vertices.append(v @ m[:3,:3].T + m[:3,3])
            faces.append((f if np.linalg.det(m[:3,:3]) > 0 else f[:,::-1]) + offset)
            sizes.append(len(f))
            offset += len(v)
        topology.cache_clear()
        if not faces:
            raise ValueError("The snapshot has no static triangle contributors")
        self.vertices, self.faces = np.concatenate(vertices),np.concatenate(faces)
        del vertices,faces
        self.lo, self.hi = self.vertices.min(axis=0).astype(float),self.vertices.max(axis=0).astype(float)
        self.epsilon = max(.0002, np.max(np.abs(self.vertices))*4*np.finfo("f4").eps)
        self.reach = max(1,np.linalg.norm(self.hi-self.lo)*1.02)
        areas = []
        for start in range(0,len(self.faces),65536):
            tri = self.vertices[self.faces[start:start+65536]]
            areas.append(np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)*.5)
        area = np.concatenate(areas).astype("f8")
        self.cumulative_area = np.cumsum(area)
        if self.cumulative_area[-1] <= 0:
            raise ValueError("The snapshot has zero receiver surface area")
        # Preserve small instanced surfaces as well as broad architectural
        # faces. Each primitive still samples triangles by world-space area.
        first = np.cumsum([0,*sizes[:-1]])
        part_area = np.add.reduceat(area,first)
        positive = part_area > 0
        weight = (.45*part_area/area.sum() + .4*np.sqrt(part_area)/np.sqrt(part_area).sum()
                  + .15*positive/positive.sum())
        density = np.divide(weight,part_area,out=np.zeros_like(weight),where=positive)
        self.balanced_area = np.cumsum(area*np.repeat(density,sizes))

        # Construct a native BVH without millions of Python triangle/vertex objects.
        mesh = bpy.data.meshes.new("Offline connectivity triangles")
        mesh.vertices.add(len(self.vertices))
        mesh.vertices.foreach_set("co",self.vertices.ravel())
        flat = self.faces.ravel()
        mesh.loops.add(len(flat))
        mesh.loops.foreach_set("vertex_index",flat)
        mesh.polygons.add(len(self.faces))
        mesh.polygons.foreach_set("loop_start",np.arange(0,len(flat),3,dtype="i4"))
        mesh.update(calc_edges=True)
        obj = bpy.data.objects.new(mesh.name,mesh)
        snapshot.scene.collection.objects.link(obj)
        graph = bpy.context.evaluated_depsgraph_get()
        self.tree = BVHTree.FromObject(obj,graph,deform=False)
        bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.meshes.remove(mesh)

    def hit(self, p, direction, limit=None):
        return self.tree.ray_cast(Vector(p), Vector(direction), self.reach if limit is None else limit)

    def clear(self, a, b):
        ray = np.asarray(b)-a
        length = np.linalg.norm(ray)
        if length <= self.epsilon:
            return True
        return self.hit(a,ray/length,length-self.epsilon)[0] is None

    def valid_air(self, p):
        # A closed solid presents its back faces in every direction. Open sheets
        # can legitimately be reached from either side and still block segments.
        back = 0
        for direction in AXES:
            pos,n,_,dist = self.hit(p,direction)
            if pos is None:
                continue
            if dist < 3*self.epsilon:
                return False
            back += float(n.dot(Vector(direction))) > 1e-5
        return back < len(AXES)*.75

    def surface_samples(self, count, seed, balanced=False):
        rng = np.random.default_rng(seed)
        cdf = self.balanced_area if balanced else self.cumulative_area
        draw = (np.arange(count)+rng.random(count))*(cdf[-1]/count)
        triangles = self.vertices[self.faces[np.searchsorted(cdf,draw,side="right")]].astype(float)
        a,b,c = triangles.transpose(1,0,2)
        normal = np.cross(b-a,c-a)
        normal /= np.linalg.norm(normal,axis=1)[:,None]
        u = np.sqrt(rng.random((count,1)))
        v = rng.random((count,1))
        return a*(1-u)+u*((1-v)*b+v*c) + normal*self.epsilon*5, normal

    def camera_samples(self, cameras, width=24, height=14):
        samples = []
        for name,cam,frame in cameras:
            if cam["projection"] != "Perspective":
                continue
            m = np.asarray(frame)
            slope = np.tan(np.radians(cam["verticalFovDegrees"])*.5)
            for y in range(height):
                for x in range(width):
                    ray = m[:3,:3] @ np.array([((x+.5)/width*2-1)*16/9*slope,(1-(y+.5)/height*2)*slope,-1])
                    hit,n,_,_ = self.hit(m[:3,3],ray,min(cam["farPlane"],self.reach*2))
                    if hit is None:
                        continue
                    n = np.asarray(n).copy()
                    if n@ray > 0:
                        n = -n
                    samples.append((name,np.asarray(hit)+5*self.epsilon*n,n))
        return samples

    def moments(self, points):
        # 4x4 octahedral tiles. Rescale distances by the scene diagonal so
        # even the squared second moment stays representable in binary16.
        dirs = sphere(128)
        uv = dirs[:,:2]/np.sum(abs(dirs),axis=1)[:,None]
        lower = dirs[:,2]<0
        uv[lower] = (1-np.abs(uv[lower,::-1])) * np.where(uv[lower]>=0,1,-1)
        xy = np.clip(((uv*.5+.5)*4).astype(int),0,3)
        sector = xy[:,1]*4+xy[:,0]
        counts = np.bincount(sector,minlength=16)
        result = np.empty((len(points),16,2),dtype="<f2")
        for i,p in enumerate(points):
            d = np.array([self.hit(p,v)[3] for v in dirs],dtype=float)
            d = np.where(np.isnan(d),1,d/self.reach)
            result[i,:,0] = np.bincount(sector,weights=d,minlength=16)/counts
            result[i,:,1] = np.bincount(sector,weights=d*d,minlength=16)/counts
        return result
