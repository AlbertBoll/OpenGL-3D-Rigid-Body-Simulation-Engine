"""Exchange only the prior newly authored G1 preview, with the scene changed last.

Keeps the prior installed versions in the numbered evidence directory. A
mismatched, shared or externally changed input stops before any replacement.
"""
from install import *

def upgrade(previous,latest):
    check(previous.isalnum() and latest.isalnum() and previous!=latest,'Package versions')
    source=WORK/previous
    output=WORK/latest
    check(not any((p.info['name'] or '').lower().startswith('gengineeditor') for p in psutil.process_iter(['name'])),
          'Editor is open')
    pin(source/'manifest.json',read(source/'installed.json')['identity'])
    old,new=[read(p/'manifest.json') for p in (source,output)]
    for k in ('scene','sceneId','shared','geometry'):check(old[k]==new[k],k)
    check(not (output/'installed.json').exists(),'Already installed')
    a,b=old['files'],new['files']
    changes=[ENV/'Source/Moon Court return.hdr',ENV/'Moon Court return.geenvironment',PROBES,SCENE]
    before,after=[ENV/('Preview-'+f[changes[0].as_posix()]+'.bmp') for f in (a,b)]
    check(set(a)-set(b)=={before.as_posix()} and set(b)-set(a)=={after.as_posix()},'Only preview card')
    check({Path(p) for p in a.keys()&b.keys() if a[p]!=b[p]}==set(changes),'Unexpected upgrade')
    install(previous,'installed')
    review(output,new)
    room(3)
    for item in changes+[before]:pin(source/item,a[item.as_posix()])
    backup=output/'previous'
    check(not backup.exists() and not target(after).exists(),'Exclusive new paths')
    backup.mkdir()
    for item in changes+[before]:
        path=target(item)
        with (backup/item.name).open('xb') as dest:dest.write(path.read_bytes())
        pin(backup/item.name,a[item.as_posix()])
    for item in [after]+changes:
        path=target(item)
        data=(output/item).read_bytes()
        if item==after:
            with path.open('xb') as f:f.write(data)
        else:
            tmp=path.with_name('.g1-preview-'+str(time.time_ns())+'.tmp')
            with tmp.open('xb') as f:f.write(data)
            pin(tmp,b[item.as_posix()])
            check(path.stat().st_nlink==1 and path.resolve()==path,item)
            pin(path,a[item.as_posix()])
            os.replace(tmp,path)
        pin(path,b[item.as_posix()])
    review(SHOW,new)
    # Retire only our own previous, no-longer-referenced G1 thumbnail.
    retired=target(before)
    pin(retired,a[before.as_posix()])
    check(retired.stat().st_nlink==1 and retired.resolve()==retired,retired)
    retired.rename(backup/'retired.bmp')
    put(output/'installed.json',dict(root=SHOW,files=len(b),bytes=sum((SHOW/p).stat().st_size for p in b),
       previous=sha(source/'manifest.json'),identity=sha(output/'manifest.json'),diskFree=shutil.disk_usage(ROOT).free))

if __name__=='__main__':upgrade(*sys.argv[1:])
