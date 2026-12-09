"""Blender 4.5 background recipe for the two RenderingShowcase reference views."""
import argparse
from collections import Counter
import gzip
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector
import numpy as np


ROOT = Path(__file__).resolve().parents[3]
TITLES = {"sponza": "Sponza Day", "bistro": "Bistro Interior"}
parser = argparse.ArgumentParser()
parser.add_argument("scene", choices=TITLES)
parser.add_argument("out", type=Path)
parser.add_argument("--project", type=Path, default=ROOT / "runtime/tmp/phase43-reference-02/Showcase")
args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
project = args.project.resolve()
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=False)
with gzip.open(Path(__file__).with_name("reference-inputs.json.gz"), "rt", encoding="utf8") as stream:
    expected = {str(Path(p)): h for p, h in json.load(stream)[args.scene]["files"].items()}
pins = {}
counts = Counter()
materials = {}
geometry = {}
lights = []


def bind(path, data=None):
    name = str(path.relative_to(project))
    if name not in pins:
        if data is None:
            with path.open("rb") as stream:
                digest = hashlib.sha256()
                for block in iter(lambda: stream.read(1 << 20), b""):
                    digest.update(block)
        else:
            digest = hashlib.sha256(data)
        assert digest.hexdigest() == expected[name], name
        pins[name] = digest.hexdigest()
    return path


def document(path):
    data = path.read_bytes()
    bind(path, data)
    return json.loads(data)


def resolve(uri):
    assert uri.startswith("project://Assets/") and ".." not in Path(uri[10:]).parts
    return project / uri[10:]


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


def material(uri):
    if uri in materials:
        return materials[uri]
    m = document(resolve(uri))
    assert m.get("mapping", "UV") == "UV" and m.get("uvTiling", [1, 1]) == [1, 1]
    assert m.get("dielectricReflectance", [.04] * 3) == [.04] * 3
    mat = bpy.data.materials.new(m["name"])
    materials[uri] = mat
    mat.use_nodes = True
    tree = mat.node_tree
    nodes = Nodes(tree)
    shader = tree.nodes.get("Principled BSDF")
    shader.inputs["IOR"].default_value = 1.5
    geom = nodes.new("NewGeometry")
    images = {}
    values = {}
    alpha = None
    for role, ref in m["bindings"].items():
        texture = document(resolve(ref["uri"]))
        path = bind(resolve(texture["source"]))
        assert texture["orientation"] == "TopLeft" and "sampler" not in ref
        if role == "AO":
            # The IBL interior material overrides explicitly neutralize authored AO.
            assert m.get("aoStrength", 1) == 0
            continue
        if path not in images:
            image = bpy.data.images.load(str(path), check_existing=True)
            image.colorspace_settings.name = "sRGB" if texture["colorSpace"].upper() == "SRGB" else "Non-Color"
            image.alpha_mode = "CHANNEL_PACKED"
            tex = nodes.new("TexImage")
            tex.image = image
            images[path] = tex
        tex = images[path]
        if role in ("Roughness", "Metallic"):
            separate = nodes.new("SeparateXYZ")
            nodes.connect(separate.inputs[0], tex.outputs["Color"])
            values[role] = separate.outputs["RGB".index(ref["channel"])]
        else:
            values[role] = tex.outputs["Color"]
        if role == "BaseColor":
            alpha = tex.outputs["Alpha"]
    for role in ("Roughness", "Metallic"):
        factor = m[role.lower()]
        value = values.get(role, factor)
        if role in values and factor != 1:
            value = nodes.operation("MULTIPLY", value, factor)
        nodes.connect(shader.inputs[role], value)
    for role, socket, factor in (("BaseColor", "Base Color", m["baseColor"][:3]),
                                 ("Emissive", "Emission Color", m["emissive"])):
        value = values.get(role)
        if value is None:
            value = (*factor, 1)
        elif factor != [1, 1, 1]:
            value = nodes.vector("MULTIPLY", value, factor)
        nodes.connect(shader.inputs[socket], value)
    shader.inputs["Emission Strength"].default_value = 1
    if "Normal" in values:
        assert m["normalBasis"] == "MeshTangents"
        nodes.connect(shader.inputs["Normal"], nodes.perturbed_normal(values["Normal"], m["normalConvention"],
                      m.get("normalStrength", 1), geom.outputs["Normal"]))
    coverage = 1
    if m["kind"] in ("Masked", "Transparent"):
        factor = m["baseColor"][3] * m.get("opacity", 1)
        coverage = factor if alpha is None else nodes.operation("MULTIPLY", alpha, factor)
        if m["kind"] == "Masked":
            coverage = nodes.operation("SUBTRACT", 1, nodes.operation("LESS_THAN", coverage, m.get("alphaCutoff", .5)))
    if not m.get("doubleSided", False):
        coverage = nodes.operation("MULTIPLY", coverage, nodes.operation("SUBTRACT", 1, geom.outputs["Backfacing"]))
    nodes.connect(shader.inputs["Alpha"], coverage)
    return mat


def primitives(model_path):
    model = document(model_path)
    assert len(model["nodes"]) == len(model["meshes"]) == 1
    assert model["nodes"][0]["localMatrix"] == [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    glb = model_path.parent / "Source" / model["primary"]
    data = glb.read_bytes()
    bind(glb, data)
    magic, revision, size, json_size, chunk = struct.unpack_from("<4sIIII", data)
    assert (magic, revision, size, chunk) == (b"glTF", 2, len(data), 0x4e4f534a)
    doc = json.loads(data[20:20 + json_size])
    start = 28 + json_size
    assert data[start-4:start] == b"BIN\0"

    def array(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        dtype = np.dtype({5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]])
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        offset = start + view.get("byteOffset", 0) + a.get("byteOffset", 0)
        assert view["buffer"] == 0 and "sparse" not in a
        return np.ndarray((a["count"], width), dtype=dtype, buffer=data, offset=offset,
                          strides=(view.get("byteStride", width * dtype.itemsize), dtype.itemsize))

    meshes = []
    for prim in doc["meshes"][0]["primitives"]:
        assert prim.get("mode", 4) == 4
        attrs = prim["attributes"]
        pos, normal, uv, tangent = [array(attrs[k]) for k in ("POSITION", "NORMAL", "TEXCOORD_0", "TANGENT")]
        indices = array(prim["indices"]).ravel().astype(np.int32)
        mesh = bpy.data.meshes.new(model["displayName"])
        mesh.vertices.add(len(pos))
        mesh.vertices.foreach_set("co", pos.ravel())
        mesh.loops.add(len(indices))
        mesh.loops.foreach_set("vertex_index", indices)
        mesh.polygons.add(len(indices) // 3)
        mesh.polygons.foreach_set("loop_start", np.arange(0, len(indices), 3, dtype=np.int32))
        mesh.polygons.foreach_set("use_smooth", np.ones(len(indices) // 3, dtype=bool))
        mesh.update(calc_edges=True)
        mesh.normals_split_custom_set_from_vertices(normal)
        uv = uv[indices]
        uv[:, 1] = 1 - uv[:, 1]  # Blender image origin is bottom-left.
        mesh.uv_layers.new(name="UV0").uv.foreach_set("vector", uv.ravel())
        for name, values in (("geT", tangent[:, :3]), ("geB", np.cross(normal, tangent[:, :3]) * tangent[:, 3:4])):
            mesh.attributes.new(name, "FLOAT_VECTOR", "POINT").data.foreach_set("vector", values.ravel())
        meshes.append(mesh)
    bindings = {b["primitive"]: b["uri"] for b in model["defaultBindings"] if b["node"] == b["mesh"] == 0}
    assert len(bindings) == len(meshes)
    return meshes, bindings


def add_object(name, data, transform):
    obj = bpy.data.objects.new(name, data)
    scene.collection.objects.link(obj)
    obj.matrix_world = transform
    return obj


def add_light(e, transform):
    light = e["light"]
    if not light["enabled"] or not light["intensity"]:
        return
    kind = {"Directional": "SUN", "Point": "POINT"}[light["kind"]]
    data = bpy.data.lights.new(e["name"], kind)
    obj = add_object(e["name"], data, transform)
    data.use_shadow = light["castShadows"]
    data.color = light["color"]
    data.energy = light["intensity"]
    if kind == "SUN":
        data.angle = 0
    else:
        # Native irradiance is 80 I / d with a smooth finite window. Cycles'
        # point power spreads over 4 pi, and Linear falloff cancels one 1/d.
        data.energy *= 4 * math.pi * 80
        data.shadow_soft_size = 0
        data.use_nodes = True
        nodes = Nodes(data.node_tree)
        emission = data.node_tree.nodes.get("Emission")
        falloff = nodes.new("LightFalloff")
        falloff.inputs["Strength"].default_value = 1
        window = nodes.new("MapRange")
        window.interpolation_type = "SMOOTHSTEP"
        nodes.connect(window.inputs["Value"], nodes.new("LightPath").outputs["Ray Length"])
        window.inputs["From Min"].default_value = light["range"] * .5
        window.inputs["From Max"].default_value = light["range"]
        window.inputs["To Min"].default_value = 1
        window.inputs["To Max"].default_value = 0
        nodes.connect(emission.inputs["Strength"], nodes.operation("MULTIPLY", falloff.outputs["Linear"], window.outputs[0]))
    lights.append(dict(name=e["name"], kind=kind, config=light, translatedPower=data.energy))


def world_environment(path, view):
    env = document(path)
    path = bind(resolve(env["source"]))
    assert env["type"] == "RadiancePanorama" and env["orientation"] == "YUpLatLong"
    scene.world = bpy.data.worlds.new(env["name"])
    scene.world.use_nodes = True
    nodes = Nodes(scene.world.node_tree)
    # Geometry keeps native world axes. Map (x,y,z) to Cycles' (x,-z,y)
    # after the same yaw lookup as environmentDirection in the receiver.
    texcoord = nodes.new("TexCoord")
    direction = texcoord.outputs["Generated"]
    for axis, angle in (("Y_AXIS", -view["skyRotationDegrees"]), ("X_AXIS", 90)):
        rotation = nodes.new("VectorRotate")
        rotation.rotation_type = axis
        rotation.inputs["Angle"].default_value = math.radians(angle)
        nodes.connect(rotation.inputs["Vector"], direction)
        direction = rotation.outputs["Vector"]
    texture = nodes.new("TexEnvironment")
    texture.image = bpy.data.images.load(str(path))
    nodes.connect(texture.inputs["Vector"], direction)
    surface = scene.world.node_tree.nodes["Background"]
    nodes.connect(surface.inputs["Color"], texture.outputs["Color"])
    surface.inputs["Strength"].default_value = view["iblIntensity"]
    background = nodes.new("Background")
    if view["skyVisible"]:
        nodes.connect(background.inputs["Color"], texture.outputs["Color"])
        background.inputs["Strength"].default_value = view["skyIntensity"]
    else:
        # Match the Editor's separate sRGB screen-space gradient on camera misses.
        separate = nodes.new("SeparateXYZ")
        nodes.connect(separate.inputs[0], texcoord.outputs["Window"])
        blend = nodes.new("MixRGB")
        nodes.connect(blend.inputs[0], separate.outputs["Y"])
        for idx, name in ((1, "gradientBottom"), (2, "gradientTop")):
            blend.inputs[idx].default_value = (*view[name], 1)
        color = nodes.vector("SCALE", nodes.vector("ADD", blend.outputs[0], (.055,) * 3), 1 / 1.055)
        decode = nodes.new("Gamma")
        nodes.connect(decode.inputs["Color"], color)
        decode.inputs["Gamma"].default_value = 2.4
        nodes.connect(background.inputs["Color"], decode.outputs[0])
    mix = nodes.new("MixShader")
    nodes.connect(mix.inputs[0], nodes.new("LightPath").outputs["Is Camera Ray"])
    nodes.connect(mix.inputs[1], surface.outputs[0])
    nodes.connect(mix.inputs[2], background.outputs[0])
    nodes.connect(scene.world.node_tree.nodes["World Output"].inputs["Surface"], mix.outputs[0])
    scene.world.lightgroup = "Environment"
    return env


bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
title = TITLES[args.scene]
doc = document(project / "Assets/Scenes" / (title + " - IBL Showcase.gescene"))
entities = {e["id"]: e for e in doc["entities"]}
transforms = {}


def world(e):
    if e["id"] not in transforms:
        t = e["transform"]
        x, y, z, w = t["rotationXYZW"]
        matrix = Matrix.LocRotScale(Vector(t["position"]), Quaternion((w, x, y, z)).normalized(), Vector(t["scale"]))
        transforms[e["id"]] = world(entities[e["parent"]]) @ matrix if e.get("parent") else matrix
    return transforms[e["id"]]


layer = scene.view_layers[0]
layer.lightgroups.add(name="Environment")
for e in entities.values():
    assert e.get("visibility", {}).get("enabled", True)
    xform = world(e)
    if "modelInstance" in e:
        instance = e["modelInstance"]
        assert not instance["nodeEdits"]
        model = resolve(instance["model"]["uri"])
        if model not in geometry:
            geometry[model] = primitives(model)
        meshes, defaults = geometry[model]
        bindings = defaults.copy()
        for o in instance["overrides"]:
            assert o["node"] == o["mesh"] == 0
            bindings[o["primitive"]] = o["material"]["uri"]
        counts["instances"] += 1
        for p, mesh in enumerate(meshes):
            obj = add_object(e["name"], mesh, xform)
            mat = material(bindings[p])
            if not mesh.materials:
                mesh.materials.append(mat)
            obj.material_slots[0].link = "OBJECT"
            obj.material_slots[0].material = mat
            counts["triangles"] += len(mesh.polygons)
            counts["boundPrimitives"] += 1
    if e.get("camera", {}).get("primary"):
        primary = e
        cam = bpy.data.cameras.new(e["name"])
        cam.sensor_fit = "VERTICAL"
        cam.sensor_height = 24
        lens = e["camera"]
        cam.lens = 12 / math.tan(math.radians(lens["verticalFovDegrees"]) / 2)
        cam.clip_start, cam.clip_end = lens["nearPlane"], lens["farPlane"]
        scene.camera = add_object(e["name"], cam, xform)
    if "light" in e:
        add_light(e, xform)
    if "environment" in e:
        env = world_environment(resolve(e["environment"]["uri"]), doc["view"])
    assert "meshRenderer" not in e

counts.update(uniqueModels=len(geometry), materials=len(materials), contributingLights=len(lights))
assert pins == expected, "Consumed assets differ from the recorded reference closure"
assert (counts["instances"], counts["triangles"]) == {"sponza": (115, 3747018), "bistro": (1186, 1046609)}[args.scene]
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.seed = 42
scene.cycles.use_adaptive_sampling = False
scene.cycles.transparent_max_bounces = 16
scene.cycles.sample_clamp_direct = scene.cycles.sample_clamp_indirect = 0
scene.cycles.blur_glossy = 0
scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = 768, 432, 100
scene.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"
scene.render.image_settings.color_depth = "16"
scene.render.image_settings.exr_codec = "ZIP"
scene.render.use_persistent_data = True
scene.view_settings.view_transform = "Khronos PBR Neutral"
scene.view_settings.exposure = 0
scene.view_settings.gamma = 1
layer.use_pass_diffuse_indirect = layer.use_pass_glossy_indirect = True
layer.use_pass_diffuse_color = layer.use_pass_glossy_color = True
layer.use_pass_emit = layer.use_pass_environment = True
layer.cycles.denoising_store_passes = True
recipe = dict(blender=bpy.app.version_string, build=bpy.app.build_hash.decode(), scene=title, counts=counts,
              camera=primary, view=doc["view"], panorama=env, lights=lights, inputs=pins, seed=42,
              resolution=[768, 432], device="CPU", exposureEV=0, maxTransparentBounces=16, passes={})
for name, bounces, samples in (("zero", 0, 64), ("full", 6, 96)):
    scene.cycles.max_bounces = bounces
    scene.cycles.diffuse_bounces = scene.cycles.glossy_bounces = bounces
    scene.cycles.samples = samples
    scene.cycles.use_denoising = name == "full"
    scene.cycles.denoiser = "OPENIMAGEDENOISE"
    scene.render.filepath = str(out / (name + ".exr"))
    bpy.ops.render.render(write_still=True)
    recipe["passes"][name] = dict(maxBounces=bounces, samples=samples, denoised=scene.cycles.use_denoising,
                                  sha256=hashlib.sha256(Path(scene.render.filepath).read_bytes()).hexdigest())
    (out / "recipe.json").write_text(json.dumps(recipe, indent=2))
