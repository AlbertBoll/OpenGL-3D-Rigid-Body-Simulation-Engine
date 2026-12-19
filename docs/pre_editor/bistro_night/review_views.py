"""Scene camera bookmarks and independent moving-camera probes."""
from views import *
def routes(tag,ev=8.):
    controls=read(base_lab/'routeC/poses.json')
    cams=dict(cafe=controls['match'])
    for name in ('frontage','masonry','arch','street','terrace','glazing','scooter','gateway','lane','courtyard','roof','flowers'):
        cams[name]=controls[name]
    cams['paving']=aim([-14.4,1.62,-1.5],[-12,.35,-5.5],52)
    cams['stones']=aim([-12,1.10,-3],[-13,.12,-5],48)
    cams['canopy']=aim([-6.2,1.96,-4.33],[-2.52,3.55,-4.28],54)
    cams['facade']=aim([-5.44,5.2,12.6],[2.9,7.8,16.2],45)
    cams['arcade']=aim([.12,2.2,16.3],[6.,2.25,13.85],60)
    cams['metal']=aim([-9.45,1.87,1.97],[-7.33,1.70,.57],34)
    for x in cams.values():x['ev']=float(ev)
    out=scratch(tag)
    write(out/'poses.json',cams)
    if not variant and (base_lab/'rigged').is_dir():
        p=base_lab/'rigged'/tag
        p.mkdir()
        write(p/'poses.json',cams)
if __name__=='__main__':routes(*sys.argv[1:])
