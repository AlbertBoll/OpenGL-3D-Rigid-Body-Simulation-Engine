"""Read a static GEngine project into an in-memory Cycles scene in native Y-up metres."""
import hashlib
import json
import math
import struct
from collections import Counter
from functools import lru_cache
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector


class Nodes:
    """Build native Cycles inputs, keeping authored values visible on their sockets."""
    def __init__(self, tree):
        self.tree = tree

    def connect(self, target, value):
        if isinstance(value, bpy.types.NodeSocket):
            self.tree.links.new(value, target)
        else:
            target.default_value = value

    def new(self, kind):
        return self.tree.nodes.new("ShaderNode" + kind)

    def operation(self, operation, a, b=None, vector=False):
        node = self.new("VectorMath" if vector else "Math")
        node.operation = operation
        self.connect(node.inputs[0], a)
        if b is not None:
            self.connect(node.inputs["Scale"] if operation == "SCALE" else node.inputs[1], b)
        return node.outputs[1 if operation == "DOT_PRODUCT" else 0]

    def vector(self, op, a, b=None):
        return self.operation(op, a, b, vector=True)

    def attribute_world(self, name):
        attr = self.new("Attribute")
        attr.attribute_name = name
        transform = self.new("VectorTransform")
        transform.vector_type = "VECTOR"
        transform.convert_from = "OBJECT"
        transform.convert_to = "WORLD"
        self.connect(transform.inputs[0], attr.outputs["Vector"])
        return transform.outputs[0]

    def perturbed_normal(self, color, convention, strength, normal):
        # Same per-fragment orthonormalization and handedness test as getNormalFromMap.
        tangent = self.attribute_world("geT")
        tangent = self.vector("NORMALIZE", self.vector("SUBTRACT", tangent,
                              self.vector("SCALE", normal, self.vector("DOT_PRODUCT", normal, tangent))))
        bitangent = self.vector("CROSS_PRODUCT", normal, tangent)
        sign = self.operation("SIGN", self.vector("DOT_PRODUCT", bitangent, self.attribute_world("geB")))
        components = self.new("SeparateXYZ")
        self.connect(components.inputs[0], self.vector("SUBTRACT", self.vector("SCALE", color, 2), (1, 1, 1)))
        x, y, z = components.outputs
        xy = self.vector("ADD", self.vector("SCALE", tangent, x),
                         self.vector("SCALE", bitangent, self.operation("MULTIPLY", y, sign)))
        if convention == "NegativeY":
            xy = self.vector("SUBTRACT", self.vector("SCALE", tangent, self.operation("MULTIPLY", x, 2)), xy)
        return self.vector("NORMALIZE", self.vector("ADD", self.vector("SCALE", xy, strength),
                                                    self.vector("SCALE", normal, z)))


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def transform(t):
    x, y, z, w = t["rotationXYZW"]
    return Matrix.LocRotScale(Vector(t["position"]), Quaternion((w, x, y, z)).normalized(), Vector(t["scale"]))


def mesh_data(name, pos, indices, uv, normals=None, tangent=None):
    mesh = bpy.data.meshes.new(name)
    pos = np.ascontiguousarray(pos, dtype="f4")
    indices = np.ascontiguousarray(indices, dtype="i4").ravel()
    if len(indices) % 3 or indices.min() < 0 or indices.max() >= len(pos):
        raise ValueError(f"Invalid triangle indices in {name}")
    mesh.vertices.add(len(pos))
    mesh.vertices.foreach_set("co", pos.ravel())
    mesh.loops.add(len(indices))
    mesh.loops.foreach_set("vertex_index", indices)
    mesh.polygons.add(len(indices) // 3)
    mesh.polygons.foreach_set("loop_start", np.arange(0, len(indices), 3, dtype="i4"))
    mesh.update(calc_edges=True)
    if normals is not None:
        mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), dtype=bool))
        mesh.normals_split_custom_set_from_vertices(normals)
    if uv is not None:
        mesh.uv_layers.new(name="UV0").uv.foreach_set("vector", np.asarray(uv[indices], dtype="f4").ravel())
    if tangent is not None and normals is not None:
        bitangent = np.cross(normals, tangent[:, :3]) * tangent[:, 3:]
        for attr, value in (("geT", tangent[:, :3]), ("geB", bitangent)):
            mesh.attributes.new(attr, "FLOAT_VECTOR", "POINT").data.foreach_set("vector", np.ascontiguousarray(value).ravel())
    return mesh


def procedural(g):
    x, y, z = (g.get(k, 1) / 2 for k in ("width", "height", "depth"))
    if g["kind"] == "Plane":
        quads = [[(-x,0,z), (x,0,z), (x,0,-z), (-x,0,-z)]]
    elif g["kind"] == "Box":
        quads = [[(x,-y,z),(x,-y,-z),(x,y,-z),(x,y,z)], [(-x,-y,-z),(-x,-y,z),(-x,y,z),(-x,y,-z)],
                 [(-x,y,z),(x,y,z),(x,y,-z),(-x,y,-z)], [(-x,-y,-z),(x,-y,-z),(x,-y,z),(-x,-y,z)],
                 [(-x,-y,z),(x,-y,z),(x,y,z),(-x,y,z)], [(x,-y,-z),(-x,-y,-z),(-x,y,-z),(x,y,-z)]]
    else:
        raise ValueError("Unsupported procedural bake contributor: " + g["kind"])
    indices = np.array([0,1,2,0,2,3]) + 4 * np.arange(len(quads))[:, None]
    uv = np.tile([[0,0],[1,0],[1,1],[0,1]], (len(quads),1)) * g.get("uvTiling", [1,1])
    return mesh_data(g["kind"], np.reshape(quads, (-1,3)), indices, uv)


class Snapshot:
    # Consumers opting into instancing must address draws by owner and slot,
    # never by the identity of the shared Blender mesh.
    share_primitives = False

    def __init__(self, descriptor, scene_file):
        self.root = descriptor.resolve().parent
        self.inputs, self.assets, self.counts = {}, {}, Counter()
        self.excluded = {}
        self.scene = bpy.context.scene
        self.project = self.document(descriptor)
        self.doc = self.document(scene_file)
        if self.project["format"] != "GEngineProject" or self.doc["format"] != "GEngineScene":
            raise ValueError("Expected a GEngine project and scene")
        self.entities = {e["id"]:e for e in self.doc["entities"]}
        self.cameras = []
        self.geometry = []

    def bind(self, path):
        path = path.resolve()
        name = path.relative_to(self.root).as_posix()
        if name not in self.inputs:
            self.inputs[name] = digest(path)
        return path

    def path(self, uri):
        if not uri.startswith("project://Assets/"):
            raise ValueError(f"Unsupported project reference {uri}")
        return self.bind(self.root / uri[10:])

    @lru_cache(None)
    def document(self, path):
        return json.loads(self.bind(path).read_bytes())

    def asset(self, ref):
        path = self.path(ref["uri"])
        data = self.document(path)
        if data["id"] != ref["id"]:
            raise ValueError(f"Asset ID mismatch at {path}")
        self.assets[ref["uri"]] = data["id"]
        return path, data

    @lru_cache(None)
    def texture_image(self, source, color_space):
        image = bpy.data.images.load(str(self.path(source)),check_existing=False)
        image.colorspace_settings.name = "sRGB" if color_space.upper()=="SRGB" else "Non-Color"
        image.alpha_mode = "CHANNEL_PACKED"
        return image

    @lru_cache(None)
    def world(self, key):
        e = self.entities[key]
        local = transform(e["transform"])
        return self.world(e["parent"]) @ local if e["parent"] else local

    @lru_cache(None)
    def movable(self, key):
        e = self.entities[key]
        return (e.get("body", {}).get("motion") in ("Dynamic","Kinematic") or "skinnedMesh" in e or
                bool(e.get("parent") and self.movable(e["parent"])))

    def object(self, name, data, matrix):
        obj = bpy.data.objects.new(name, data)
        self.scene.collection.objects.link(obj)
        obj.matrix_world = matrix
        return obj

    @lru_cache(None)
    def model(self, uri, asset_id):
        path, model = self.asset(dict(uri=uri, id=asset_id))
        source = self.bind(path.parent / "Source" / model["primary"])
        raw = source.read_bytes()
        if source.suffix.lower() == ".glb":
            magic, rev, length, size, kind = struct.unpack_from("<4sIIII", raw)
            if (magic,rev,length,kind) != (b"glTF",2,len(raw),0x4E4F534A):
                raise ValueError(f"Invalid GLB: {source}")
            gltf = json.loads(raw[20:20+size])
            buffers = [memoryview(raw)[28+size:]]
        elif source.suffix.lower() == ".gltf":
            gltf = json.loads(raw)
            buffers = [self.bind(source.parent / b["uri"]).read_bytes() for b in gltf["buffers"]]
        else:
            raise ValueError(f"Unsupported model decoder: {source}")
        if gltf.get("skins"):
            return None

        def array(i):
            a = gltf["accessors"][i]
            if "sparse" in a or a.get("normalized"):
                raise ValueError(f"Unsupported accessor encoding in {source}")
            b = gltf["bufferViews"][a["bufferView"]]
            dtype = np.dtype({5126:"<f4",5125:"<u4",5123:"<u2",5121:"u1"}[a["componentType"]])
            width = {"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]]
            return np.ndarray((a["count"],width), dtype=dtype, buffer=buffers[b["buffer"]],
                              offset=b.get("byteOffset",0)+a.get("byteOffset",0),
                              strides=(b.get("byteStride",width*dtype.itemsize),dtype.itemsize))

        @lru_cache(None)
        def node_world(i):
            n = model["nodes"][i]
            m = Matrix(np.array(n["localMatrix"]).reshape(4,4,order="F"))
            return m if n["parent"] is None else node_world(n["parent"]) @ m

        defaults = {(b["node"],b["mesh"],b["primitive"]):b for b in model.get("defaultBindings",())}
        parts = []
        shared = {}
        for i,node in enumerate(model["nodes"]):
            for j in node["meshes"]:
                for k,prim in enumerate(gltf["meshes"][j]["primitives"]):
                    if prim.get("mode",4) != 4:
                        raise ValueError(f"Non-triangle primitive in {source}")
                    slot = model["meshes"][j]["primitives"][k]
                    mesh = shared.get((j, k))
                    if mesh is None:
                        a = {n:array(v) for n,v in prim["attributes"].items() if n in ("POSITION","NORMAL","TEXCOORD_0","TANGENT")}
                        indices = array(prim["indices"]) if "indices" in prim else np.arange(len(a["POSITION"]))
                        if indices.size != slot["indexCount"]:
                            raise ValueError(f"Mesh descriptor disagrees with source: {source}")
                        uv = a.get("TEXCOORD_0")
                        if uv is not None:
                            uv = uv.copy()
                            uv[:,1] = 1 - uv[:,1]
                        mesh = mesh_data(node["name"], a["POSITION"], indices, uv, a.get("NORMAL"), a.get("TANGENT"))
                        if self.share_primitives:
                            shared[j, k] = mesh
                    key = (i,j,k)
                    parts.append((key, mesh, node_world(i), defaults.get(key, model["materials"][slot["slot"]])))
        self.counts["uniqueModels"] += 1
        return parts

    @lru_cache(None)
    def material(self, uri, asset_id):
        _, m = self.asset(dict(uri=uri,id=asset_id))
        if m.get("mapping","UV") != "UV":
            raise ValueError(f"Unsupported material mapping in {uri}")
        mat = bpy.data.materials.new(m["name"])
        mat.use_nodes = True
        tree = mat.node_tree
        shader = tree.nodes.get("Principled BSDF")
        links = tree.links.new
        sockets = {}
        for role, ref in m.get("bindings",{}).items():
            if role == "AO":
                continue  # Receiver AO is applied by the engine, once.
            _, tex = self.asset(ref)
            node = tree.nodes.new("ShaderNodeTexImage")
            node.image = self.texture_image(tex["source"],tex["colorSpace"])
            if m.get("uvTiling",[1,1]) != [1,1]:
                scale = tree.nodes.new("ShaderNodeVectorMath")
                scale.operation = "MULTIPLY"
                links(tree.nodes.new("ShaderNodeTexCoord").outputs["UV"], scale.inputs[0])
                scale.inputs[1].default_value = (*m["uvTiling"],1)
                links(scale.outputs[0],node.inputs["Vector"])
            sockets[role] = node.outputs["Color"]
            if role == "BaseColor":
                sockets["alpha"] = node.outputs["Alpha"]
            if role in ("Metallic","Roughness"):
                separate = tree.nodes.new("ShaderNodeSeparateXYZ")
                links(node.outputs["Color"],separate.inputs[0])
                sockets[role] = separate.outputs["RGB".index(ref["channel"])]

        def multiply(sock, value, vector=False):
            node = tree.nodes.new("ShaderNodeVectorMath" if vector else "ShaderNodeMath")
            node.operation = "MULTIPLY"
            links(sock,node.inputs[0])
            node.inputs[1].default_value = value
            return node.outputs[0]

        for role, name, value in (("BaseColor","Base Color",m["baseColor"][:3]),
                                  ("Emissive","Emission Color",m.get("emissive",[0,0,0])),
                                  ("Metallic","Metallic",m.get("metallic",0)),("Roughness","Roughness",m.get("roughness",1))):
            color = isinstance(value,list)
            if role in sockets:
                links(multiply(sockets[role],value,color),shader.inputs[name])
            else:
                shader.inputs[name].default_value = (*value,1) if color else value
        shader.inputs["Emission Strength"].default_value = 1
        if "Normal" in sockets and m.get("normalBasis") == "MeshTangents":
            # The established reference translator uses GEngine's authored
            # tangent and bitangent rather than regenerating them from UVs.
            nodes = Nodes(tree)
            geom = tree.nodes.new("ShaderNodeNewGeometry")
            links(nodes.perturbed_normal(sockets["Normal"],m.get("normalConvention","PositiveY"),
                                         m.get("normalStrength",1),geom.outputs["Normal"]),shader.inputs["Normal"])
        elif "Normal" in sockets:
            color = sockets["Normal"]
            if m.get("normalConvention") == "NegativeY":
                flip = tree.nodes.new("ShaderNodeVectorMath")
                flip.operation = "MULTIPLY_ADD"
                links(color,flip.inputs[0])
                flip.inputs[1].default_value, flip.inputs[2].default_value = (1,-1,1),(0,1,0)
                color = flip.outputs[0]
            normal = tree.nodes.new("ShaderNodeNormalMap")
            normal.inputs["Strength"].default_value = m.get("normalStrength",1)
            links(color,normal.inputs["Color"])
            links(normal.outputs[0],shader.inputs["Normal"])
        alpha = tree.nodes.new("ShaderNodeValue").outputs[0]
        alpha.default_value = 1
        if m["kind"] in ("Masked","Transparent"):
            scalar = m["baseColor"][3] * m.get("opacity",1)
            if "alpha" in sockets:
                alpha = multiply(sockets["alpha"],scalar)
            else:
                alpha.default_value = scalar
            if m["kind"] == "Masked":
                cut = tree.nodes.new("ShaderNodeMath")
                cut.operation = "LESS_THAN"
                links(alpha,cut.inputs[0])
                cut.inputs[1].default_value = m.get("alphaCutoff",.5)
                inv = tree.nodes.new("ShaderNodeMath")
                inv.operation = "SUBTRACT"
                inv.inputs[0].default_value = 1
                links(cut.outputs[0],inv.inputs[1])
                alpha = inv.outputs[0]
        if not m.get("doubleSided",False):
            back = tree.nodes.new("ShaderNodeNewGeometry").outputs["Backfacing"]
            gate = tree.nodes.new("ShaderNodeMixRGB")
            links(back,gate.inputs[0])
            links(alpha,gate.inputs[1])
            gate.inputs[2].default_value = (0,0,0,1)
            alpha = gate.outputs[0]
        links(alpha,shader.inputs["Alpha"])
        self.counts["materials"] += 1
        return mat

    def light(self, entity, matrix):
        cfg = entity["light"]
        if not cfg.get("enabled",True) or not cfg["intensity"]:
            return
        kind = {"Directional":"SUN","Point":"POINT","Spot":"SPOT"}[cfg["kind"]]
        data = bpy.data.lights.new(entity["name"],kind)
        obj = self.object(entity["id"],data,matrix)
        obj.visible_camera = False  # Analytic direct is added at the receiver by the forward pass.
        data.color, data.energy, data.use_shadow = cfg["color"], cfg["intensity"], cfg.get("castShadows",True)
        if kind == "SUN":
            data.angle = math.radians(cfg.get("shadow",{}).get("sourceAngleDegrees",0))
        else:
            if cfg.get("attenuation",{}).get("distance","Current") != "Current":
                raise ValueError("Unsupported authored light falloff")
            data.energy *= 4 * math.pi * 80
            data.shadow_soft_size = 0
            data.use_nodes = True
            tree = data.node_tree
            falloff = tree.nodes.new("ShaderNodeLightFalloff")
            falloff.inputs["Strength"].default_value = 1
            ramp = tree.nodes.new("ShaderNodeMapRange")
            ramp.interpolation_type = "SMOOTHSTEP"
            ramp.inputs["From Min"].default_value = cfg["range"] * cfg.get("attenuation",{}).get("fadeStartFraction",.5)
            ramp.inputs["From Max"].default_value = cfg["range"]
            ramp.inputs["To Min"].default_value, ramp.inputs["To Max"].default_value = 1,0
            tree.links.new(tree.nodes.new("ShaderNodeLightPath").outputs["Ray Length"],ramp.inputs["Value"])
            product = tree.nodes.new("ShaderNodeMath")
            product.operation = "MULTIPLY"
            tree.links.new(falloff.outputs["Linear"],product.inputs[0])
            tree.links.new(ramp.outputs[0],product.inputs[1])
            tree.links.new(product.outputs[0],tree.nodes["Emission"].inputs["Strength"])
            if kind == "SPOT":
                outer,inner = (math.radians(cfg[k]) for k in ("outerDegrees","innerDegrees"))
                data.spot_size = 2*outer
                data.spot_blend = (math.cos(inner)-math.cos(outer))/max(1e-6,1-math.cos(outer))
                # The native spot additionally multiplies by (1-d/range)^2.
                distance = tree.nodes.new("ShaderNodeMapRange")
                distance.inputs["From Max"].default_value = cfg["range"]
                distance.inputs["To Min"].default_value, distance.inputs["To Max"].default_value = 1,0
                tree.links.new(tree.nodes.new("ShaderNodeLightPath").outputs["Ray Length"],distance.inputs["Value"])
                square = tree.nodes.new("ShaderNodeMath")
                square.operation = "MULTIPLY"
                for socket in square.inputs[:2]:
                    tree.links.new(distance.outputs[0],socket)
                scale = tree.nodes.new("ShaderNodeMath")
                scale.operation = "MULTIPLY"
                tree.links.new(product.outputs[0],scale.inputs[0])
                tree.links.new(square.outputs[0],scale.inputs[1])
                tree.links.new(scale.outputs[0],tree.nodes["Emission"].inputs["Strength"])
        self.counts["lights"] += 1

    def sky(self, environments):
        world = self.scene.world = bpy.data.worlds.new("Transport sky")
        world.use_nodes = True
        tree = world.node_tree
        background = tree.nodes["Background"]
        background.inputs["Color"].default_value = (0,0,0,1)
        v = self.doc["view"]
        if not environments or not v.get("iblEnabled",True):
            return  # A screen gradient is not an incident radiance source.
        if len(environments) != 1:
            raise ValueError("Ambiguous active environment")
        _, env = self.asset(environments[0])
        if env.get("orientation") != "YUpLatLong":
            raise ValueError("Expected a native Y-up HDR panorama")
        image = tree.nodes.new("ShaderNodeTexEnvironment")
        image.image = bpy.data.images.load(str(self.path(env["source"])),check_existing=True)
        direction = tree.nodes.new("ShaderNodeTexCoord").outputs["Generated"]
        for axis,angle in (("Y_AXIS",-v.get("skyRotationDegrees",0)),("X_AXIS",90)):
            node = tree.nodes.new("ShaderNodeVectorRotate")
            node.rotation_type = axis
            node.inputs["Angle"].default_value = math.radians(angle)
            tree.links.new(direction,node.inputs["Vector"])
            direction = node.outputs[0]
        tree.links.new(direction,image.inputs["Vector"])
        tree.links.new(image.outputs["Color"],background.inputs["Color"])
        background.inputs["Strength"].default_value = v.get("iblIntensity",1)

    def build(self):
        environments = []
        for e in self.entities.values():
            vis = e.get("visibility",{})
            if not vis.get("enabled",True) or not (vis.get("layers",0xffffffff) & self.doc["view"].get("visibleLayers",0xffffffff)):
                continue
            m = self.world(e["id"])
            if self.movable(e["id"]):
                self.excluded[e["id"]] = "movable"
                continue
            if "camera" in e:
                self.cameras.append((e["name"], e["camera"], m))
            if "environment" in e:
                environments.append(e["environment"])
            if "light" in e:
                self.light(e,m)
            if "installedVisual" in e:
                raise ValueError(f"Unrepresented installed visual on {e['id']}")
            parts = []
            overrides = {}
            if "modelInstance" in e:
                inst = e["modelInstance"]
                if inst.get("nodeEdits"):
                    raise ValueError(f"Unrepresented node edits on {e['id']}")
                ref = inst["model"]
                parts = self.model(ref["uri"],ref["id"])
                if parts is None:
                    self.excluded[e["id"]] = "skinned"
                    continue
                overrides = {(r["node"],r["mesh"],r["primitive"]):r["material"] for r in inst.get("overrides",())}
                self.counts["instances"] += 1
            if "meshRenderer" in e:
                mesh = e["meshRenderer"]
                parts = [(None,procedural(mesh["geometry"]),Matrix.Identity(4),mesh["material"])]
                self.counts["procedural"] += 1
            for key,mesh,local,default in parts:
                ref = overrides.get(key,default)
                mat = self.material(ref["uri"],ref["id"])
                obj = self.object(e["id"],mesh,m @ local)
                if not mesh.materials:
                    mesh.materials.append(mat)
                obj.material_slots[0].link = "OBJECT"
                obj.material_slots[0].material = mat
                self.geometry.append(obj)
                self.counts["triangles"] += len(mesh.polygons)
        self.sky(environments)
        bpy.context.view_layer.update()
