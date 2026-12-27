"""Offline fallback support builder, only for the Gameplay directional field."""
from guard import *
import shutil
V=ROOT/'docs/pre_editor/static_lighting_visibility'
cpp=HERE/'cover.cpp'
G=W/'dgeo'
def run(key):
    buildkey='coverbuild'+key
    label='cover'+key
    refs=[V/f for f in ['geometry.h','proof.cpp','rescue.cpp','ground.inl']]
    pins=read(DAY/'native06/native.json')['pins']
    assert all(sha(p)==pins[p.relative_to(ROOT).as_posix()] for p in refs)
    def prepare(p):
        (p/'pieces.inl').write_text((V/'rescue.cpp').read_text().split('int main(')[0])
        cmd=['cl.exe','/nologo','/O2','/MT','/std:c++20','/EHsc','/fp:precise','/I'+str(build.EXTERNAL),'/I'+str(V),
             '/I'+str(p),str(cpp),'/Fe:cover.exe']
        (p/'compile.cmd').write_text('@call "'+str(build.VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(cmd)+'\n')
    job(buildkey,[os.environ['ComSpec'],'/d','/c','compile.cmd'],[cpp,Path(__file__),build.VC,*refs],before=prepare)
    exe=W/buildkey/'cover.exe'
    table=W/'secondary2/direct.bin'
    points=W/'baseplan/sites.npy'
    assert sha(table)==read(W/'topology/structure.json')['direct'] and sha(points)==read(points.parent/'plan.json')['sites']
    assert sha(G/'world.f32')==read(G/'meta.json')['world']
    job(label,[exe,G/'world.f32',table,points],[cpp,Path(__file__),table,points,G/'world.f32',W/buildkey/'pieces.inl'],
        before=lambda p:shutil.copyfile(W/'secondary2/input.txt',p/'input.txt'))
    print((W/label/'console.log').read_text()[-400:])
    write(W/label/'outputs.json',{p.name:sha(p) for p in (W/label).iterdir() if p.is_file()})
if __name__=='__main__':run(sys.argv[1])
