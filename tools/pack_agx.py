"""Repack the external Blender 4.5.17 AgX Base sRGB cube for RuntimeAssets.

The original offline recipe uses the formation data from github.com/EaryChow/AgX.
Blender credits Troy Sobotka, Zijun Eary Zhou, Mark Faderbauer and Sakari Kapanen.
"""
import argparse
from array import array
from hashlib import sha256
from pathlib import Path
import sys


DEST = (Path(__file__).resolve().parents[1] /
        "GEngine/include/GEngine/Assets/Textures/AgX_Base_sRGB.rgb32f")
CONFIG_SHA = "eaeb3b633cfc1ab190e0e7e1c9d6155ef43a08bb3b2e94fd5db7060bbfe59416"
CUBE_SHA = "02f4d185608daa67fda01a1a48529bbc1533c8afdc826cde5c78f2eb5bb1b839"
PACKED_SHA = "f0439de7028238b6e30043b64411f68395bc46e27c952c38a80583fa4c5f8ee8"


def checked(path, expected):
    data = path.read_bytes()
    if sha256(data).hexdigest() != expected:
        raise ValueError(f"Unexpected SHA-256 for {path}. Check the Blender 4.5.17 installation.")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("blender", type=Path, help="Directory containing blender.exe and 4.5/")
    config = parser.parse_args().blender / "4.5/datafiles/colormanagement"
    checked(config / "config.ocio", CONFIG_SHA)
    cube = checked(config / "luts/AgX_Base_sRGB.cube", CUBE_SHA)
    rows = cube.decode("ascii").split("LUT_3D_SIZE 57", 1)[1].split()
    data = array("f", map(float, rows))
    if sys.byteorder != "little":
        data.byteswap()
    payload = data.tobytes()
    if sha256(payload).hexdigest() != PACKED_SHA:
        raise ValueError("Packed AgX table differs from the reviewed Release")
    if DEST.exists():
        if DEST.read_bytes() != payload:
            raise FileExistsError(f"Preserving a different local file at {DEST}")
    else:
        with DEST.open("xb") as output:
            output.write(payload)
    print(f"{PACKED_SHA}  {DEST}")


if __name__ == "__main__":
    main()
