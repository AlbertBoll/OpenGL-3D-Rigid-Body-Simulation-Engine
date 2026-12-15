"""One Cycles pixel per incident direction on a receiver's geometric hemisphere."""

import numpy as np
import OpenImageIO as oiio
from cycles.osl import update_custom_camera_shader
from mathutils import Matrix

from transport import COSINE_BANDS, CyclesTransport, basis


def direction_count(samples):
    # Keep the command-line budget of the original 16 x 8 panorama.
    return 128 * samples


def _array(kind, name, values):
    if kind == "float":
        entries = ("%.9g" % x for x in values)
    else:
        entries = ("%s(%.9g,%.9g,%.9g)" % (kind, *v) for v in values)
    return f"{kind} {name}[{len(values)}] = {{ {','.join(entries)} }};"


def _frames(scratch, start, batch, points, normals, tangent, shift):
    """One row per batch, four RGB texels per ray frame. These are floats, never image colors."""
    # Round just like the scalar literals of the small camera.
    frames = np.stack([points, normals, tangent, np.broadcast_to(shift[:, None], points.shape)], axis=1)
    frames = np.fromstring(" ".join("%.9g" % f for f in frames.flat), dtype=np.float32, sep=" ")
    frames = frames.reshape(-1, batch * 4, 3)
    path = scratch / f"frames-{start}.exr"
    writer = oiio.ImageOutput.create(str(path))
    spec = oiio.ImageSpec(batch * 4, len(frames), 3, oiio.FLOAT)
    spec.attribute("compression", "none")
    if not writer or not writer.open(str(path), spec):
        raise RuntimeError("Unable to open Cycles ray frame table")
    try:
        if not writer.write_image(frames):
            raise RuntimeError("Unable to write Cycles ray frames")
    finally:
        if not writer.close():
            raise RuntimeError("Incomplete ray frame table")
    return path


class HemisphereTransport(CyclesTransport):
    def trace(self, points, normals, count, rng):
        return next(self.batches(points, normals, count, rng, len(points)))

    def batches(self, points, normals, count, rng, batch):
        """Share one camera across a block of complete batches. Keep the last partial render exact."""
        if not len(points) or batch < 1:
            raise ValueError(
                "The hemisphere camera requires at least one site and a positive batch size"
            )
        if len(points) % batch:
            last = len(points) // batch * batch
            if last:
                yield from self.batches(points[:last], normals[:last], count, rng, batch)
            yield self.trace(points[last:], normals[last:], count, rng)
            return
        # Randomly shift the spiral per site. Mix equal parts uniform and
        # cosine-weighted hemisphere to keep finite weights even at grazing.
        # For mu = cos(theta), dOmega = dphi dmu and CDF(mu) = (mu+mu^2)/2.
        shift, rotation = rng.random((len(points), 2)).T
        axis = np.eye(3)[np.abs(normals).argmin(axis=1)]
        tangent = np.cross(axis, normals)
        tangent /= np.linalg.norm(tangent, axis=1)[:, None]
        angle = (rotation * 2 * np.pi)[:, None]
        tangent = tangent * np.cos(angle) + np.cross(normals, tangent) * np.sin(angle)

        # Split the golden-angle sequence by column and row. Bound the angles
        # before conversion to OSL float, even on high-count reference runs.
        width = 32
        while width * width < count and count % (2 * width) == 0:
            width *= 2
        height = count // width
        turn = (3 - np.sqrt(5)) / 2
        az_x = (np.arange(width) * turn % 1) * (2 * np.pi)
        az_y = (np.arange(height) * width * turn % 1) * (2 * np.pi)
        cols = int(np.ceil(np.sqrt(batch)))
        rows = (batch + cols - 1) // cols
        streamed = batch < len(points)
        if streamed:
            table = _frames(self.scratch, self.probe_paths, batch, points, normals, tangent, shift)
            declarations = ""
            filename = table.as_posix().replace('"', '\\"')
            read = f"""
    vector sensor;
    getattribute("cam:sensor_size", sensor);
    int row = int(round((sensor[0] - 1.0) * 4.0));
    float frame_y = (row + 0.5) / {len(points) // batch}.0;
    point origin = point(texture("{filename}", (4*site+0.5)/{batch * 4}.0, frame_y, "interp", "closest", "width", 0.0));
    vector g = vector(texture("{filename}", (4*site+1.5)/{batch * 4}.0, frame_y, "interp", "closest", "width", 0.0));
    vector t = vector(texture("{filename}", (4*site+2.5)/{batch * 4}.0, frame_y, "interp", "closest", "width", 0.0));
    float offset = texture("{filename}", (4*site+3.5)/{batch * 4}.0, frame_y, "interp", "closest", "width", 0.0);
"""
        else:
            declarations = f"""
    {_array("point", "origins", points)}
    {_array("vector", "axes", normals)}
    {_array("vector", "tangents", tangent)}
    {_array("float", "shifts", shift)}"""
            read = """
    point origin = origins[site];
    vector g = axes[site], t = tangents[site];
    float offset = shifts[site];"""
        self.camera.type = "CUSTOM"
        self.object.matrix_world = Matrix.Identity(4)
        self.text.clear()
        self.text.write(f"""
shader lightmap_camera(output point position=0, output vector direction=0, output color throughput=1)
{{
    {declarations}
    {_array("float", "az_x", az_x)}
    {_array("float", "az_y", az_y)}
    point st = camera_shader_raster_position();
    int x = int(clamp(st.x, 0, 0.99999994) * {cols * width});
    int y = int(clamp(1-st.y, 0, 0.99999994) * {rows * height});
    int site = (y / {height}) * {cols} + x / {width};
    if (site >= {batch}) {{ throughput = 0; return; }}
    {read}
    x = x % {width};
    y = y % {height};
    float quantile = (y*{width} + x + offset) / {count}.0;
    float mu = 4*quantile / (1 + sqrt(1 + 8*quantile));
    float phi = az_y[y] + az_x[x];
    vector ray = mu*g + sqrt(max(0.0, 1-mu*mu)) * (cos(phi)*t + sin(phi)*cross(g,t));
    position = origin;
    direction = ray;
    position[2] = -position[2];
    direction[2] = -direction[2];
}}
""")
        self.camera.custom_mode = "INTERNAL"
        self.camera.custom_shader = self.text
        if not update_custom_camera_shader(
            self.camera, lambda severity, msg: print(severity, msg, flush=True)
        ):
            raise RuntimeError("Failed to compile the lightmap hemisphere camera")
        for start in range(0, len(points), batch):
            if streamed:
                # The custom camera has no lens. Its unused sensor width is
                # exposed by Cycles as a per-render attribute. Setting an OSL
                # parameter for every row can specialize thousands of JIT
                # shader groups on Windows. Use exact quarter-unit increments.
                self.camera.sensor_fit = "HORIZONTAL"
                width_mm = 1.0 + 0.25 * (start // batch)
                self.camera.sensor_width = width_mm
                if self.camera.sensor_width != width_mm:
                    raise RuntimeError("Unrepresentable camera row")
            rgb = self.render(cols * width, rows * height, 1)
            self.probe_paths += batch * count
            radiance = (
                rgb.reshape(rows, height, cols, width, 3).transpose(0, 2, 1, 3, 4).reshape(-1, count, 3)
            )
            span = slice(start, start + batch)
            yield self._rays(
                normals[span], tangent[span], shift[span], count, az_y, az_x, radiance[:batch]
            )

    @staticmethod
    def _rays(normals, tangent, shift, count, az_y, az_x, radiance):
        # Match the camera in world space. No averaging before visibility,
        # cosine or SH projection. Return the reciprocal density divided by N.
        u = (np.arange(count) + shift[:, None]) / count
        mu = 4 * u / (1 + np.sqrt(1 + 8 * u))
        phi = (az_y[:, None] + az_x).ravel()
        frame = np.stack((tangent, np.cross(normals, tangent), normals), axis=1)
        radius = np.sqrt(1 - mu * mu)
        local = np.stack((radius * np.cos(phi), radius * np.sin(phi), mu), axis=2)
        return local @ frame, radiance, (2 * np.pi / count) / (0.5 + mu)


def project(normals, rays, radiance, solid):
    count = rays.shape[1]
    cosine = np.einsum("bi,bsi->bs", normals, rays)
    incoming = radiance * ((cosine > 0) * solid)[:, :, None]
    weights = basis(rays.reshape(-1, 3)).reshape(len(normals), count, 9)
    sh = weights.transpose(0, 2, 1) @ incoming
    sh *= COSINE_BANDS[:, None]
    # Anchor the convolved SH9 to direct E/pi on the very same incident rays.
    exact = np.einsum("bs,bsi->bi", cosine, incoming) / np.pi
    sh[:, 0] += (exact - np.einsum("bi,bij->bj", basis(normals), sh)) / 0.2820947918
    return sh
