"""A dedicated 1920x1080 workspace. Does not change the normal Editor profile."""
from paths import *
import psutil
def profile(reset=False,owner=False):
    room(1 if owner else 3)
    if any((p.info['name'] or '').lower()=='gengineeditor.exe' for p in psutil.process_iter(['name'])):
        raise RuntimeError("The Editor is already open")
    base=lab/('ReviewHome' if owner else 'Home')
    prefs=base/'AppData/Local/GEngine/Editor'
    for p in (prefs,base/'Temp',base/'AppData/Roaming'):
        assert p.resolve()==p
        p.mkdir(parents=True,exist_ok=True)
    for k in ('imgui.ini','scene-views.txt','display.txt','ui-scale.txt'):
        f=lab.parent/'renderer-perf/remedy/original'/k
        if f.exists() and (reset or not (prefs/k).exists()):shutil.copyfile(f,prefs/k)
    e={k:v for k,v in env(base/'Temp').items() if not k.upper().startswith(('SLV_','RESIDENCY_STUDY_','BISTRO_DATA'))}
    e.update(USERPROFILE=str(base),LOCALAPPDATA=str(base/'AppData/Local'),APPDATA=str(base/'AppData/Roaming'))
    return e,prefs
