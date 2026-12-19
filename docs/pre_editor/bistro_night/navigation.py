"""Release performance probe. Drive the Editor free camera and record timings without reading pixels."""
from paths import *

def instrument(s,begin,end):
    # Inject only into the copied host translation unit. The Editor computes
    # the actual snapshot, visibility, AA, picking and rendering normally.
    loader=begin[:begin.index('        const auto* test=')]
    before=loader+r'''
        const auto* test=reading && step>=6 && (step-6)<poses.size()? &poses[step-6]:nullptr;
        const auto tick=SDL_GetPerformanceCounter();
        if(test){
            if(piloting || pane.initialLens.projection!=Projection::Perspective)
                throw std::runtime_error("Expected a free perspective view");
            if(test->name.find("_hold_")==std::string::npos){
                auto lens=pane.initialLens;
                lens.position=test->eye;
                lens.orientation=test->rotation;
                pane.initialLens.verticalFovRadians=lens.verticalFovRadians=glm::radians(test->angle);
                pane.navigationOffset=SetNavigationPose(pane.camera,lens);
                pane.direction=ViewDirection::Free;
                pane.freeView.reset();
            }
        }
'''
    row=end[end.index('                    std::ofstream f("observed.csv"'):end.index('                }\n                if(++step')]
    row=row.replace('<<glGetError()', '<<tick<<\',\'<<SDL_GetPerformanceCounter()')
    after=r'''
            if(reading){
                if(test){
                    const auto w=color->GetWidth(),h=color->GetHeight();
'''+row+r'''
                    if(!f)throw std::runtime_error("Failed to write camera timing row");
                }
                if(++step==14+poses.size())std::ofstream("complete.txt")<<poses.size();
            }
'''
    for key,extra in [('        CameraSnapshotDesc desc=piloting ? s.pilot->view : pane.initialLens;',before),
                      ('            // Only a resolved image belonging',after)]:
        assert s.count(key)==1,key
        s=s.replace(key,extra+key)
    assert 'glGetTextureImage' not in after and 'desc.position=test' not in before
    return s

def route(name,n='20'):
    """Four primary windows plus a close, highly reflective scooter approach."""
    import numpy as np
    from scipy.spatial.transform import Rotation,Slerp
    n=int(n)
    assert n>=8
    out=scratch(name)
    v=read(lab/'ownerRoute/poses.json')
    poses={}
    windows={}
    # Four entry and three exit guard frames separate changes of pose from
    # the timed intervals. Continue movement into and out of a timed window.
    for label,kind,start,end in (
            ('cafe','stationary','cafe','cafe'),
            ('descent','moving','cafe','frontage'),
            ('street','moving','frontage','street'),
            ('terrace','stationary','terrace','terrace'),
            ('turn','moving','pan00','terrace'),
            ('scooter','moving','gateway','scooter')):
        a,b=v[start],v[end]
        move=Slerp([0,1],Rotation.from_quat([a['rotationXYZW'],b['rotationXYZW']]))
        p0,p1=np.array(a['position']),np.array(b['position'])
        # At the terrace, traverse the whole 36 cm glazing track as we turn.
        if label=='turn':p1=np.array(v['pan16']['position'])
        keys=[]
        for i,t in enumerate(np.linspace(0,1,n+7)):
            stage='hold' if kind=='stationary' and i else 'set'
            key=f'{label}_{stage}_{i:04}'
            poses[key]=dict(position=p0+(p1-p0)*t,rotationXYZW=move(t).as_quat(),fov=a['fov'],ev=8)
            keys.append(key)
        windows[label]=dict(kind=kind,all=keys,active=keys[4:-3],start=start,end=end,
            lengthMeters=float(np.linalg.norm(p1-p0)),degrees=float(np.rad2deg((move(0.).inv()*move(1.)).magnitude())))
    write(out/'poses.json',poses)
    write(out/'windows.json',dict(windows=windows,poses=sha(out/'poses.json'),source=sha(__file__)))
    print(name,len(poses),'rendered',n*len(windows),'timed intervals')
if __name__=='__main__':route(*sys.argv[1:])
