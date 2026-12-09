"""Rebuild the Stage 4D reference plates from the original native and Cycles images."""
import gzip
import json
from pathlib import Path
import sys

OUT = Path(__file__).resolve().parent
ROOT = OUT.parents[2]
RAW = ROOT / "logs/pre_editor/phase-42"
A = RAW / "stage-4a"
C = RAW / "stage-4c"
D = RAW / "stage-4d"
sys.path.insert(0, str(OUT.parent / "stage_4a"))
from make_plates import (CLEAN, EDGES, FIELD, FONTS, REGIONS, Image, ImageDraw, ImageFont,
                         compare, digest, field, np, registration)

BASE = "fd016bd590b9cc5af80cfd8c3e8a61e2033eb190"
CPU_REFERENCE = "Blender Cycles"
NAMES = ("Stage 3E", "Published GEngine", CPU_REFERENCE)
COLORS = ("#eeeee7", "#202625", "#4b6159", "#d6dbd2")
SITES = {"sponza": "Sponza Day", "bistro": "Bistro Interior"}
LATEST = {"sponza": C / "bounds-review-01/wider/views/sponza-on-0-editor.png",
          "bistro": D / "captures/bistro-editor.png"}
PROJECTS = {"sponza": ROOT / "runtime/Stage4C-Sponza-Bounds",
            "bistro": ROOT / "runtime/Stage4C-Integrated-Showcases/Bistro Interior"}
PATCHES = {
    "sponza": [("Courtyard paving", (285,295,445,375), "shaded paving"),
               ("Right vault", (439,127,599,207), "right vault"),
               ("Rear gallery", (213,129,373,209), "rear gallery")],
    "bistro": [("Near floor", (100,350,260,430), "near floor"),
               ("Bar bowl", (224,113,352,177), "bar bowl"),
               ("Ice bucket", (57,164,185,228), "ice bucket"),
               ("Dining tables", (312,200,472,280), None)]}


def read(path):
    return json.loads(path.read_bytes())


def txt(draw, x, y, words, size=20, bold=False, color=COLORS[1]):
    font = ImageFont.truetype(str(FONTS / ("Inter-SemiBold.ttf" if bold else "Inter-Regular.ttf")), size)
    draw.text((x,y), words, font=font, anchor="lt", fill=color)


def recorded(path):
    return dict(path=path.relative_to(ROOT).as_posix(),sha256=digest(path))


def validate(key, manifest):
    title, project = SITES[key], PROJECTS[key]
    baseline = A / "editor" / (key + "-editor.png")
    latest = LATEST[key]
    old, new = [read(p.with_suffix(".json")) for p in (baseline, latest)]
    pins = manifest[key]
    recipe = read(A / key / "recipe.json")
    base_scene = project / "Assets/Scenes" / (title + " - IBL Showcase.gescene")
    scene = project / "Assets/Scenes" / (title + " - Spatial Diffuse.gescene")
    for p, entry in zip((baseline, latest), (old,new)):
        assert digest(p) == entry["imageSHA256"] and entry["exit"] == 0 and not entry.get("forcedClose")
        assert entry["dpi"] == 144 and entry["client"] == [1920,1080]
        assert entry["draws"][-1].split(",")[4:7] == ["1920","1080","4"]
        assert entry["sceneSHA256"] == entry["sceneAfter"] and entry["descriptorSHA256"] == entry["descriptorAfter"]
        assert entry["primary"] == recipe["camera"] == pins["camera"]
    assert old["preferences"] == new["preferences"]
    assert old["executableSHA256"] == read(ROOT / "pre-editor-checkpoints/phase-42-remediation-stage-3e.json")["reviewedReleaseSha256"]
    assert old["sceneSHA256"] == pins["sceneSha256"] == digest(base_scene)
    bounds = read(ROOT / "pre-editor-checkpoints/phase-42-remediation-stage-4c-sponza-bounds.json")
    assert new["executableSHA256"] == bounds["reusedReleaseSha256"]
    document, base_doc = read(scene), read(base_scene)
    if key == "sponza":
        captured = C / "bounds-review-01/wider/capture-inputs/sponza-on-0 - IBL Showcase.gescene"
        assert digest(captured) == new["sceneSHA256"] and read(captured) == document
        assert digest(scene) == bounds["sceneChange"]["new"]
    else:
        assert digest(scene) == new["sceneSHA256"] == read(C / "integrity.json")["captures"][title]["scene"]
    assert document.pop("sceneId") != base_doc.pop("sceneId")
    probe = document["view"].pop("localLightingProbe")
    assert probe["enabled"] and document == base_doc
    capture_env = project / probe["environment"]["uri"][10:]
    check = read(C / "integrity.json")["captures"][title]
    assert digest(capture_env) == check["environment"]
    assert probe["captureRevision"] == check["source"]
    assert any(digest(p) == probe["captureRevision"] for p in capture_env.parent.rglob("*.hdr"))
    expected = {Path(k).as_posix():v for k,v in recipe["inputs"].items()}
    assert expected == pins["files"]
    for path,h in expected.items():
        if digest(project / path) != h:
            raise ValueError(f"Changed Cycles input: {path}")
    ray = A / key / "full.png"
    exr = A / key / "full.exr"
    assert digest(exr) == recipe["passes"]["full"]["sha256"]
    assert digest(ray) == read(A / "raw-replay/result.json")["rawPassDisplaysAndFinalOutputs"][key+"/full.png"]
    images = [field(baseline),field(latest),Image.open(ray).convert("RGB")]
    assert all(im.size == (768,432) for im in images)
    edges = {name:[registration(im,images[2],rect) for rect in EDGES[key]]
             for name,im in zip(NAMES[:2],images[:2])}
    assert all(r["offsetToCycles"] == [0,0] for rows in edges.values() for r in rows), edges
    data = dict(physicalInputCount=len(expected), recipe=recorded(A/key/"recipe.json"), camera=recipe["camera"],
                displayPreferences=old["preferences"], geometry=recipe["counts"], registration=edges,
                native=[dict(**recorded(p),capture=recorded(p.with_suffix(".json")),
                             executableSHA256=e["executableSHA256"],sceneSHA256=e["sceneSHA256"])
                        for p,e in zip((baseline,latest),(old,new))],
                publishedShowcase=recorded(scene), localEnvironment=recorded(capture_env), probe=probe,
                cycles=recorded(ray), linearEXR=recorded(exr), regions={})
    arrays = [np.asarray(im) for im in images]
    for name,rect in {"comparison crop":CLEAN,**REGIONS[key]}.items():
        data["regions"][name] = dict(rect=rect,stage3eVsCycles=compare(arrays[0],arrays[2],rect),
            latestVsCycles=compare(arrays[1],arrays[2],rect),latestVsStage3e=compare(arrays[1],arrays[0],rect))
    return images,data


def full_plate(key, images, data):
    pad, gap, width = 26, 18, 768
    page = Image.new("RGB",(2*pad+3*width+2*gap,1148),COLORS[0])
    d = ImageDraw.Draw(page)
    txt(d,pad,20,SITES[key],36,True)
    camera = "PhysCamera001" if key == "sponza" else "Review camera"
    txt(d,pad,72,f"{camera}  ·  fixed exposure 0 EV  ·  PBR Neutral / sRGB  ·  same geometry, lights and environment",22)
    labels = ("Global lighting", "Approved local lighting", "Six bounces, 96 samples")
    metrics = data["regions"]["comparison crop"]
    pairs = [(0,2,"Stage 3E and Cycles","stage3eVsCycles"),(1,2,"GEngine and Cycles","latestVsCycles"),
             (1,0,"GEngine and Stage 3E","latestVsStage3e")]
    for i,(im,name,note) in enumerate(zip(images,NAMES,labels)):
        x = pad+i*(width+gap)
        txt(d,x,123,name,26,True)
        txt(d,x,159,note,19,color=COLORS[2])
        page.paste(im,(x,192))
        a,b,subtitle,metric = pairs[i]
        txt(d,x,656,subtitle,24,True)
        value = metrics[metric]["meanAbsoluteCodeError"]
        txt(d,x,692,f"Mean absolute RGB difference   {value:.2f} codes",19,color=COLORS[2])
        aa,bb = (np.asarray(images[j].crop(CLEAN),dtype=np.int16) for j in (a,b))
        heat = Image.fromarray(np.minimum(255,4*np.abs(aa-bb)).astype("uint8"))
        page.paste(heat,(x+50,726))
    txt(d,pad,1119,"Difference maps use the same UI-free crop. Each RGB channel shows 4 × its absolute display-code difference. Black = equal. Each channel saturates at 64 codes.",19)
    page.save(OUT/(key+"-comparison.png"))


def close_plate(key, images, data):
    rows=PATCHES[key]
    width, gap, pad = 384,16,22
    page = Image.new("RGB",(2*pad+3*width+2*gap,147+len(rows)*284),COLORS[0])
    d = ImageDraw.Draw(page)
    txt(d,pad,19,SITES[key]+"  /  details",31,True)
    txt(d,pad,64,"Same camera coordinates in each column. Gold outlines mark measured regions.",19)
    for i,name in enumerate(NAMES):
        txt(d,pad+i*(width+gap),110,name,22,True)
    for n,(label,box,region_name) in enumerate(rows):
        y=151+n*284
        txt(d,pad,y,label,22,True)
        for i,im in enumerate(images):
            x=pad+i*(width+gap)
            page.paste(im.crop(box).resize((width,192),Image.Resampling.LANCZOS),(x,y+34))
            if region_name:
                rect=REGIONS[key][region_name]
                scale=width/(box[2]-box[0])
                xx=[x+round((v-box[0])*scale) for v in (rect[0],rect[2])]
                yy=[y+34+round((v-box[1])*scale) for v in (rect[1],rect[3])]
                d.rectangle((xx[0],yy[0],xx[1]-1,yy[1]-1),outline="#edc968",width=2)
        if region_name:
            r=data["regions"][region_name]
            caption=(f"{region_name.capitalize()}  ·  mean absolute error against Cycles    "
                     f"{r['stage3eVsCycles']['meanAbsoluteCodeError']:.2f} → {r['latestVsCycles']['meanAbsoluteCodeError']:.2f} RGB codes")
        else:
            caption="The authored glassware remains opaque in all three views."
        txt(d,pad,y+239,caption,18,color=COLORS[2])
    page.save(OUT/(key+"-details.png"))


if __name__ == "__main__":
    manifest_path=OUT.parent / "stage_4a/reference-inputs.json.gz"
    pins=json.loads(gzip.decompress(manifest_path.read_bytes()))
    report=dict(baseline=BASE, stage3e="096c09ab26885f885942c7b91050c91109ae8c64", referenceManifest=recorded(manifest_path),
                field=FIELD, grid=[768,432], uiFreeCrop=CLEAN, units="8-bit display RGB, each channel",
                heatmap="min(255,4*abs(int16(A)-int16(B))) per channel on the crop", scenes={})
    for key in SITES:
        imgs,info=validate(key,pins)
        report["scenes"][key]=info
        full_plate(key,imgs,info)
        close_plate(key,imgs,info)
    (OUT/"measurements.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
