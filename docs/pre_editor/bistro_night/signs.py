"""Look at the textured emitters from both sides, away from the registered frame."""
from views import *
def stage(tag):
    out=scratch(tag)
    poses={'cafe':read(lab/'choices/poses.json')['cafe']}
    for name,center,options in (
        ('bookshop',[20.23,4.95,-40.9],[[15.65,3.15,-37.1],[16.9,4.43,-38.1],[20.6,3.05,-47.1],[18.22,4.1,-43.9]]),
        ('pharmacy',[17.4,6.5,-54.0],[[15.8,4.1,-48.8],[16.9,5.5,-50.7],[22.81,3.4,-56.86],[21.6,5.8,-55.7]])):
        for index,p in enumerate(options):
            poses[name+str(index)]=aim(p,center,52 if index%2==0 else 46)
    write(out/'poses.json',poses)
def accept(tag,explore,book,pharmacy):
    shots=read(lab/explore/'poses.json')
    main=read(lab/'choices/poses.json')
    main.update(bookshop=shots['bookshop'+book],pharmacy=shots['pharmacy'+pharmacy])
    out=scratch(tag)
    write(out/'poses.json',main)
    other=lab/'rigged'/tag
    other.mkdir()
    write(other/'poses.json',main)
    traversal=read(lab/'traverse/matched.json')
    assert all(main[k]==v for k,v in traversal.items() if k in main)
    write(out/'matched.json',{**main,**traversal})
if __name__=='__main__':
    if len(sys.argv)==2:stage(sys.argv[1])
    else:accept(*sys.argv[1:])
