"""Keep checking poses independent of the solver. The solver never reads a camera."""
from paths import *
def sets():
    poses=read(base_lab/'choices/poses.json')
    tags=['cafe','street','terrace','facade','scooter','glazing','arcade','masonry','lane','stones','metal','roof']
    focus={k:poses[k] for k in tags}
    check={k:poses['cafe'] for k in ['cafe','cammove','camback','move','back','redo','restored']}
    for tag,rows in [('matchD',focus),('editRoute',check)]:
        write(scratch(tag)/'poses.json',rows)
if __name__=='__main__':sets()
