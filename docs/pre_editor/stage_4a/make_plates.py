"""Make matched Stage 4A plates and region measurements from retained images."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

try:
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
except ImportError:
    sys.path.insert(0, "C:/dev/GEngine-LocalProjects/RenderingShowcase-Sources/Tools/python")
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont


ROOT = Path(__file__).resolve().parents[3]
FONTS = ROOT / "bin/Release/assets/Fonts/Editor"
ARCHIVE = ROOT / "logs/pre_editor/phase-43"
FIELD = (356, 124.6875, 1486, 760.3125)
CLEAN = (5, 48, 673, 428)
REGIONS = {
    "sponza": {"rear gallery": (288, 145, 320, 183), "left column": (63, 231, 100, 303),
               "right vault": (508, 171, 539, 202), "sunlit paving": (334, 332, 391, 345),
               "shaded paving": (345, 352, 394, 367)},
    "bistro": {"near floor": (130, 390, 253, 424), "far left floor": (70, 337, 168, 385),
               "bar bowl": (275, 151, 303, 169), "ice bucket": (109, 186, 136, 218),
               "left plaster": (46, 134, 91, 178)}}
EDGES = {"sponza": [(30, 148, 161, 213), (268, 184, 397, 259), (317, 321, 433, 353)],
         "bistro": [(66, 59, 101, 106), (282, 339, 355, 379), (61, 254, 188, 306)]}


def digest(path):
    with path.open("rb") as stream:
        value = hashlib.sha256()
        for block in iter(lambda: stream.read(1 << 20), b""):
            value.update(block)
    return value.hexdigest()


def field(path):
    with Image.open(path) as image:
        assert image.size == (1920, 1080), path
        return image.convert("RGB").resize((768, 432), Image.Resampling.LANCZOS, box=FIELD)


def recorded_editor(root, key, mode):
    suffix = "" if mode == "combined" else "-" + mode
    matches = []
    for path in sorted(root.glob("*/" + key + suffix + "-editor.png")):
        cap = json.loads(path.with_suffix(".json").read_bytes())
        if mode == "environment" and cap.get("analyticIsolation") != "black-radiance-preserve-authored-energy":
            continue
        assert digest(path) == cap["imageSHA256"] and cap["exit"] == 0 and not cap.get("forcedClose")
        assert cap["sceneSHA256"] == cap["sceneAfter"] and cap["descriptorSHA256"] == cap["descriptorAfter"]
        assert cap["dpi"] == 144 and cap["client"] == [1920, 1080]
        assert cap["draws"][-1].split(",")[4:7] == ["1920", "1080", "4"]
        matches.append((path, cap))
    assert len(matches) == 1, (key, mode, matches)
    path, cap = matches[0]
    return field(path), dict(image=str(path.relative_to(root).as_posix()), sha256=cap["imageSHA256"],
                             scene=cap["sceneSHA256"], descriptor=cap["descriptorSHA256"],
                             executable=cap["executableSHA256"])


def region(rgb, rect):
    l, t, r, b = rect
    return rgb[t:b, l:r]


def compare(a, b, rect):
    diff = np.abs(region(a, rect).astype(np.float32) - region(b, rect))
    return {"meanAbsoluteCodeError": round(float(diff.mean()), 3), "maximumCodeDifference": int(diff.max()),
            "differentPixels": int((diff != 0).any(axis=2).sum())}


def registration(editor, cycles, rect):
    def detail(image):
        gray = image.convert("L")
        return np.asarray(gray, dtype="f") - np.asarray(gray.filter(ImageFilter.GaussianBlur(2)), dtype="f")
    e, c = detail(editor), detail(cycles)
    x, y, u, v = rect
    a = e[y:v, x:u].flatten()
    candidates = []
    for dy in range(-4, 5):
        for dx in range(-4, 5):
            b = c[y+dy:v+dy, x+dx:u+dx].flatten()
            candidates.append((float(np.corrcoef(a, b)[0, 1]), dx, dy))
    correlation, dx, dy = max(candidates)
    return dict(rect=rect, offsetToCycles=[dx, dy], correlation=round(correlation, 3))


def label(draw, xy, words, size, weight="Regular", color="#252a2a"):
    font = ImageFont.truetype(str(FONTS / ("Inter-" + weight + ".ttf")), size)
    draw.text(xy, words, font=font, fill=color, anchor="lt")


def panel(page, image, xy, size):
    page.paste(image.crop(CLEAN).resize(size, Image.Resampling.LANCZOS), xy)


def scene_plate(key, editor, cycles, dst):
    title, camera, note = {
        "sponza": ("Sponza Base", "Day courtyard  /  PhysCamera001",
                   "Compare the sunlit and shaded paving, then the vault at the right."),
        "bistro": ("Bistro", "Dining room  /  Review camera",
                   "Compare the near floor, the left wall and the metal bowl on the bar.")
    }[key]
    page = Image.new("RGB", (1420, 838), "#f6f5ef")
    draw = ImageDraw.Draw(page)
    label(draw, (32, 23), title, 37, "SemiBold")
    label(draw, (32, 75), camera, 21)
    label(draw, (962, 30), "PHASE 42   /   STAGE 4A", 19, "Medium", "#416459")
    label(draw, (962, 62), "Saved camera   ·   0 EV   ·   PBR Neutral", 18)
    draw.line((32, 111, 1388, 111), fill="#c6c9c1", width=1)
    label(draw, (32, 130), "Published Editor", 23, "SemiBold")
    label(draw, (720, 130), "Blender Cycles", 23, "SemiBold")
    label(draw, (32, 162), "Authored lights and global image-based lighting", 17)
    label(draw, (720, 162), "Same rig and HDRI, with six-bounce light transport", 17)
    panel(page, editor["combined"], (32, 190), (668, 380))
    panel(page, cycles["full"], (720, 190), (668, 380))
    label(draw, (32, 592), "Direct lighting", 20, "Medium")
    label(draw, (720, 592), "Environment lighting", 20, "Medium")
    for x, im, caption in ((32, editor["direct"], "Editor"), (376, cycles["direct"], "Cycles"),
                           (720, editor["environment"], "Editor"), (1064, cycles["environment"], "Cycles")):
        label(draw, (x, 623), caption, 16, color="#416459")
        panel(page, im, (x, 646), (324, 184))
    # Carry the reading cue in the PNG's text metadata without covering scene pixels.
    from PIL.PngImagePlugin import PngInfo
    meta = PngInfo()
    meta.add_text("Description", note + " Identical crop and display transform throughout.")
    page.save(dst, pnginfo=meta)


def reuse_plate(editor, archived, cycles, stats, dst):
    page = Image.new("RGB", (1032, 644), "#f6f5ef")
    d = ImageDraw.Draw(page)
    label(d, (24, 22), "Where the local probe helped", 31, "SemiBold")
    label(d, (24, 67), "Bistro dining room   /   fixed camera and exposure", 18)
    for x, name in ((24, "Stage 3E"), (360, "Archived local probe"), (696, "Blender Cycles")):
        label(d, (x, 108), name, 20, "Medium")
    for top, name, area, caption in (
            (148, "near floor", (104, 353, 260, 431), "Near floor"),
            (391, "bar bowl", (241, 133, 319, 172), "Bar bowl")):
        # Make enough context visible to recognize the surface. The outline is
        # the measured rectangle and never enters the numerical comparison.
        for x, picture in ((24, editor), (360, archived), (696, cycles)):
            width, height = 312, 156
            scale = width / (area[2]-area[0])
            page.paste(picture.crop(area).resize((width, height), Image.Resampling.LANCZOS), (x, top))
            l, t, r, b = REGIONS["bistro"][name]
            d.rectangle((x+round((l-area[0])*scale), top+round((t-area[1])*scale),
                         x+round((r-area[0])*scale)-1, top+round((b-area[1])*scale)-1),
                        outline="#e8c46d", width=2)
        m = stats[name]
        label(d, (24, top+170), caption, 20, "SemiBold")
        label(d, (220, top+171), "Mean absolute RGB error against Cycles in the outlined area", 16)
        label(d, (220, top+198), f"Stage 3E  {m['publishedVsCycles']['meanAbsoluteCodeError']:.1f}     /     "
              f"Local probe  {m['probeVsCycles']['meanAbsoluteCodeError']:.1f}     (0–255 codes)", 17, "Medium")
    label(d, (24, 615), "Archived image includes local specular and diffuse. The two contributions are combined here.", 16)
    page.save(dst)


def build(root, out):
    out.mkdir(parents=True, exist_ok=True)
    report = dict(stage3e="096c09ab26885f885942c7b91050c91109ae8c64", field=FIELD, roiCoordinates="768x432 x0,y0,x1,y1 exclusive",
                  clean=CLEAN, rgbUnits="8-bit sRGB code, after shared PBR Neutral", linearUnits="Rec.709 luminance of scene-linear EXR RGB",
                  scenes={})
    for key in REGIONS:
        src = root / key
        recipe = json.loads((src / "recipe.json").read_bytes())
        editor, captures = {}, {}
        for mode in ("combined", "direct", "environment"):
            editor[mode], captures[mode] = recorded_editor(root, key, mode)
        cycles = {k: Image.open(src / (k+".png")).convert("RGB") for k in ("direct", "environment", "full", "zero")}
        assert all(p.size == (768, 432) for p in cycles.values())
        native = {k: np.asarray(v) for k, v in editor.items()}
        ray = {k: np.asarray(v) for k, v in cycles.items()}
        summary = report["scenes"][key] = dict(captures=captures, geometry=recipe["counts"],
                capturesCycles=recipe["passes"], primary=recipe["camera"], environment=recipe["panorama"]["source"],
                view=recipe["view"], registration=[registration(editor["combined"], cycles["full"], rect) for rect in EDGES[key]],
                regions={}, inputFiles=len(recipe["inputs"]))
        with np.load(src / "luminance.npz") as luminance:
            for name, rect in REGIONS[key].items():
                m = summary["regions"][name] = {"rect": rect}
                for k, values in (("editorRGB", native), ("cyclesRGB", ray)):
                    m[k] = {mode: np.round(region(v, rect).mean(axis=(0, 1)), 2).tolist() for mode, v in values.items()}
                m["cyclesLinearY"] = {mode: round(float(region(luminance[mode], rect).mean()), 5) for mode in luminance}
        scene_plate(key, editor, cycles, out / (key + "-comparison.png"))
        if key == "bistro":
            baseline = ARCHIVE / "reference-42-02/verified/Bistro Interior/phase-42.png"
            probe = ARCHIVE / "remediation-01/showcase-ordinary18/ordinary-local.png"
            old_global, local = np.asarray(field(baseline)), field(probe)
            report["archivedBistro"] = dict(baselineSHA256=digest(baseline), probeSHA256=digest(probe),
                publishedVsArchivedGlobal=compare(native["combined"], old_global, CLEAN), regions={})
            stats = report["archivedBistro"]["regions"]
            for name, rect in {"clean field": CLEAN, **REGIONS[key]}.items():
                stats[name] = dict(publishedVsCycles=compare(native["combined"], ray["full"], rect),
                                   probeVsCycles=compare(np.asarray(local), ray["full"], rect),
                                   publishedVsProbe=compare(native["combined"], np.asarray(local), rect))
            reuse_plate(editor["combined"], local, cycles["full"], stats, out / "bistro-probe-detail.png")
    (out / "measurements.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("evidence", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    build(args.evidence, args.out)
