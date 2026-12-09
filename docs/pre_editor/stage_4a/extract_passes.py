"""Read Cycles' scene-linear EXRs with Blender's bundled OpenImageIO."""
import hashlib
import json
from pathlib import Path
import sys

import numpy as np
import OpenImageIO as oiio


def read_passes(folder, name):
    path = folder / (name + ".exr")
    recipe = json.loads((folder / "recipe.json").read_bytes())
    assert hashlib.sha256(path.read_bytes()).hexdigest() == recipe["passes"][name]["sha256"]
    image = oiio.ImageInput.open(str(path))
    channels = list(image.spec().channelnames)
    array = image.read_image(oiio.FLOAT)
    image.close()
    assert array.shape[:2] == (432, 768)

    def rgb(layer):
        data = array[:, :, [channels.index("ViewLayer." + layer + "." + c) for c in "RGB"]]
        assert np.isfinite(data).all(), layer
        return data
    return rgb


def display(rgb):
    # Analytic Stage 3E display compute shader, 0 EV, then IEC sRGB. Both
    # linear inputs and passes are kept independently of this presentation.
    rgb = np.maximum(rgb, 0)
    black = rgb.min(axis=2, keepdims=True)
    rgb -= np.where(black < .08, black - 6.25 * black**2, .04)
    peak = rgb.max(axis=2, keepdims=True)
    shoulder = 1 - .0576 / np.maximum(peak - .52, .24)
    saturation = 1 / (1 + .15 * (peak - shoulder))
    rgb = np.where(peak < .76, rgb, rgb * (shoulder * saturation / np.maximum(peak, .76))
                   + shoulder * (1 - saturation))
    rgb = np.where(rgb <= .0031308, 12.92 * rgb, 1.055 * np.maximum(rgb, 0)**(1/2.4) - .055)
    return np.uint8(np.rint(255 * np.clip(rgb, 0, 1)))


for argument in sys.argv[sys.argv.index("--") + 1:]:
    folder = Path(argument)
    zero, full = read_passes(folder, "zero"), read_passes(folder, "full")
    env = zero("Combined_Environment")
    layers = dict(full=full("Combined"), noisy=full("Noisy Image"), zero=zero("Combined"),
                  environment=env, direct=zero("Combined") - env,
                  diffuse=full("DiffInd") * full("DiffCol"), glossy=full("GlossInd") * full("GlossCol"))
    # Per-pixel linear Y for region statistics. The EXRs retain scene-linear RGB.
    np.savez_compressed(folder / "luminance.npz", **{k: np.einsum("ijk,k->ij", v, [.2126, .7152, .0722])
                        .astype(np.float32) for k, v in layers.items()})
    for name in ("full", "zero", "direct", "environment"):
        data = display(layers[name])
        target = oiio.ImageOutput.create(str(folder / (name + ".png")))
        spec = oiio.ImageSpec(768, 432, 3, oiio.UINT8)
        spec.attribute("oiio:ColorSpace", "sRGB")
        target.open(str(folder / (name + ".png")), spec)
        assert target.write_image(np.ascontiguousarray(data))
        target.close()
