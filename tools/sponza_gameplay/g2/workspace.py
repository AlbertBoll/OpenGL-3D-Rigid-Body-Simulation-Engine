"""Reclaim only the closed, regenerable VS 2022 cache of this Editor and compress its local browser index."""
from space import *
import psutil,sqlite3

def closed():
    assert not any((p.info['name'] or '').lower().startswith(('devenv','servicehub','vcpkgsrv','vsintellisense','vscode','code.exe'))
                   for p in psutil.process_iter(['name']))
    return guard()

def check():
    base=safe(ROOT/'.vs/GEngine/v17')
    ipch=safe(base/'ipch/AutoPCH/392bbbe4b6027140/MAIN.ipch')
    db=safe(base/'Browse.VC.db')
    assert list(base.glob('Browse.VC.db*'))==[db]
    assert (ROOT/'GEngineEditor/src/main.cpp').is_file()
    with ipch.open('rb') as fp:head=fp.read(2*MiB)
    assert head.startswith(b'EDG C/C++ version') and str(ROOT/'GEngineEditor/src/main.cpp').upper().encode() in head
    untracked([ipch,db])
    assert sha(ipch)=='98b403e48338a5ca83923adcb12e5b5f3295a3ef1ac37bfd3cc1231f17b8a882'
    assert sha(db)=='85ff2ebef32f8fa8c2d39f87476b6013a81608e11d6972b25d216be1719d092f'
    con=sqlite3.connect(db.as_uri()+'?mode=ro&immutable=1',uri=True)
    try:
        assert any(
            row[1]==str(ROOT/'GEngineEditor/GEngineEditor.vcxproj').upper() for row in con.execute('select * from projects'))
        assert con.execute('pragma quick_check').fetchall()==[('ok',)]
    finally:con.close()
    assert identity(ipch)[0]==1125899907606096 and identity(db)[0]==1407374885166724
    return ipch,db

def apply():
    before=closed()
    f,d=check()
    dest=W/'retire-autopch.json'
    assert not dest.exists()
    key=f.relative_to(ROOT).as_posix()
    kind='VS Editor IntelliSense AutoPCH'
    proof=dict(identity=identity(f),sha256=sha(f),kind=kind)
    size=proof['identity'][-1]
    print(key,size,flush=True)
    assert closed() and proof['identity']==identity(f)
    f.unlink()
    assert not f.exists()
    write(dest,dict(before=before,after=guard(),allocation=size,categories={kind:size},files={key:proof}))
    assert closed() and d.stat().st_nlink==1 and sha(d)=='85ff2ebef32f8fa8c2d39f87476b6013a81608e11d6972b25d216be1719d092f'
    compact_files('vsbrowse',[d])
if __name__=='__main__':
    if sys.argv[1:]==['apply']:apply()
    else:print(closed(),check())
