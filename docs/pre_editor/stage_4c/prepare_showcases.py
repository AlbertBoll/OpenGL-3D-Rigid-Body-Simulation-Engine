"""Build the two independent editable Stage 4C projects from the Stage 4A and 4B controls."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct

here=Path(__file__).resolve().parent
root=here.parents[2]
titles={"bistro":"Bistro Interior","sponza":"Sponza Day"}

def digest(path):
    with path.open("rb") as stream:
        h=hashlib.sha256()
        for data in iter(lambda:stream.read(1<<20),b""):
            h.update(data)
        return h.hexdigest()

def save(path,value):
    path.parent.mkdir(exist_ok=True,parents=True)
    with path.open("x",encoding="utf8",newline="\n") as stream:
        json.dump(value,stream,separators=(",",":"),ensure_ascii=False)
        stream.write("\n")

def prepare_cards(source,destination):
    for env_file in (destination/"Assets/Environments").rglob("*.geenvironment"):
        env=json.loads(env_file.read_bytes())
        if env.get("type")!="RadiancePanorama":continue
        card=env_file.with_name("Preview-"+env["revision"]+".bmp")
        if card.exists():continue
        control=source/card.relative_to(destination)
        if control.is_file():
            shutil.copyfile(control,card)
            continue
        # Follow Project::WritePanoramaCard for the two newly packaged local HDRs.
        # Their RGBE writers use Radiance scanlines with literal channel packets.
        import sys
        sys.path.insert(0,"C:/dev/GEngine-LocalProjects/RenderingShowcase-Sources/Tools/python")
        import numpy as np
        hdr=destination/env["source"][10:]
        assert digest(hdr)==env["revision"]
        w,h=env["sourceWidth"],env["sourceHeight"]
        with hdr.open("rb") as f:
            while f.readline().strip():pass
            assert f.readline().split()==[b"-Y",str(h).encode(),b"+X",str(w).encode()]
            pixels=np.empty((h,w,4),dtype="u1")
            for row in pixels:
                assert f.read(4)==bytes([2,2,w>>8,w&255])
                for channel in row.T:
                    x=0
                    while x<w:
                        count=f.read(1)[0]
                        assert 0<count<=128 and x+count<=w
                        channel[x:x+count]=np.frombuffer(f.read(count),"u1")
                        x+=count
        y=(2*(191-np.arange(192))+1)*h//384
        x=(2*np.arange(384)+1)*w//768
        rgb=pixels[y[:,None],x]
        rgb=np.ldexp(rgb[:,:,:3].astype("f4"),rgb[:,:,3:].astype("i")-136)*(rgb[:,:,3:]!=0)
        rgb=rgb/(1+rgb)
        srgb=np.where(rgb<=.0031308,12.92*rgb,1.055*rgb**(1/2.4)-.055)
        bgr=np.rint(np.clip(srgb,0,1)*255).astype("u1")[:,:,::-1].tobytes()
        header=struct.pack("<2sIHHIIIIHHIIIIII",b"BM",54+len(bgr),0,0,54,40,384,192,1,24,0,len(bgr),0,0,0,0)
        card.write_bytes(header+bgr)

def prepare(which,destination,source):
    with gzip.open(here.parent/"stage_4a/reference-inputs.json.gz","rt",encoding="utf8") as stream:
        ref=json.load(stream)[which]
    title=titles[which]
    destination.mkdir(parents=True)
    # Copy editable assets into the Owner's project. Original media can be edited or reimported independently.
    for name,expected in ref["files"].items():
        p=source/name
        if digest(p)!=expected:
            raise ValueError(f"Reference asset changed: {name}")
        dst=destination/name
        dst.parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(p,dst)
    scenes=destination/"Assets/Scenes"
    control=scenes/(title+" - IBL Showcase.gescene")
    doc=json.loads(control.read_bytes())
    if which=="bistro":
        old=root/"runtime/Stage4B-Bistro"
        approved=old/"Assets/Scenes/Bistro Interior - Box Projected Reflections.gescene"
        if digest(approved)!="519091f85f408ef14884ac4106f2a9347401bcf46050d18106f38a3b39e5ea9f":
            raise ValueError("The approved Bistro scene differs from the inspection record")
        shutil.copyfile(approved,scenes/approved.name)
        doc=json.loads(approved.read_bytes())
        probe=doc["view"]["localLightingProbe"]
        env_file=Path(probe["environment"]["uri"][10:])
        panorama=Path(json.loads((old/env_file).read_bytes())["source"][10:])
        if digest(old/panorama)!=probe["captureRevision"]:
            raise ValueError("Bistro room panorama revision mismatch")
        shutil.copytree((old/env_file).parent,(destination/env_file).parent)
        probe["localDiffuse"]=True
    else:
        probe=json.loads((here/"sponza-irradiance.json").read_bytes())
        env_file=Path(probe["environment"]["uri"][10:])
        panorama=env_file.parent/"Source/Sponza paving.hdr"
        if digest(here/"sponza-paving.hdr")!=probe["captureRevision"]:
            raise ValueError("Sponza paving panorama revision mismatch")
        (destination/panorama).parent.mkdir(parents=True)
        shutil.copyfile(here/"sponza-paving.hdr",destination/panorama)
        save(destination/env_file,dict(format="GEngineEnvironment",version=1,id=probe["environment"]["id"],name="Sponza Paving",
            faceSize=256,type="RadiancePanorama",colorSpace="Linear",orientation="YUpLatLong",
            source="project://"+panorama.as_posix(),originalName=panorama.name,revision=probe["captureRevision"],
            sourceWidth=256,sourceHeight=128,irradianceSize=32,specularSize=128,qualityPreset="Low",brdfSize=128,panoramaPreviewWidth=512))
        doc["view"]["localLightingProbe"]=probe
    doc["sceneId"]={"bistro":"4cafe00000000001","sponza":"4cafe00000000002"}[which]
    authored=scenes/(title+" - Spatial Diffuse.gescene")
    save(authored,doc)
    descriptor=json.loads(ref["descriptorUTF8"])
    descriptor.update(name=title+" Stage 4C",projectId={"bistro":"4cbe000000000001","sponza":"4cbe000000000002"}[which],
                      startupScene="project://"+authored.relative_to(destination).as_posix())
    project=destination/(title+" Stage 4C.geproject")
    prepare_cards(source,destination)
    save(project,descriptor)
    return project

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("scene",choices=titles)
    p.add_argument("--destination",type=Path)
    p.add_argument("--source",type=Path,default=root/"runtime/tmp/phase43-reference-02/Showcase")
    a=p.parse_args()
    print(prepare(a.scene,a.destination or root/"runtime/Stage4C-Showcases"/titles[a.scene],a.source))
