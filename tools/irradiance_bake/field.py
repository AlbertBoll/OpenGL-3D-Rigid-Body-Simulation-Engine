"""Budgeted offline field placement, reconstruction checks and same-side connectivity."""
from collections import Counter, defaultdict
from itertools import product
from itertools import islice

import numpy as np

from transport import basis


OFFSETS = tuple(product((0,1),repeat=3))
NEIGHBOURS = tuple(product((-1,0,1),repeat=3))
NORMALS = np.vstack((np.eye(3),-np.eye(3)))
LOBE = basis(NORMALS)
ERROR_LIMIT = .22
MAX_DEPTH = 3


class Field:
    def __init__(self, geo, solver, limit):
        self.geo, self.solver, self.limit = geo,solver,limit
        self.step = max(.5,float(np.max(geo.hi-geo.lo))/8)
        # Include both sides of boundary surfaces in the receiver domain.
        self.origin = geo.lo - .06*self.step
        self.dims = np.maximum(1,np.ceil((geo.hi+.06*self.step-self.origin)/self.step).astype(int))
        self.train, self.normals = geo.surface_samples(12288,4181,balanced=True)
        self.by_cell = defaultdict(list)
        for level in range(MAX_DEPTH+1):
            for i,xyz in enumerate(self.keys(self.train,level)):
                self.by_cell[(level,*xyz)].append(i)
        self.cells = defaultdict(list)
        self.storage = np.empty((limit,3),dtype="<f4")
        self.scout_sh = np.empty((limit,9,3),dtype="f4")
        self.owners, self.roles = [],[]
        self.splits = set()
        self.stats = Counter()
        self.history = []
        self.sh = None

    @property
    def points(self):
        return self.storage[:len(self.owners)]

    def keys(self, points, level):
        return np.floor((points-self.origin)/(self.step/(2**level))).astype(int)

    def candidate(self, key):
        level,*xyz = key
        width = self.step / 2**level
        center = self.origin + (np.array(xyz)+.5)*width
        witnesses = self.by_cell.get(key,())
        witnesses = sorted(witnesses,key=lambda i:np.linalg.norm(self.train[i]-center))[:12]
        if self.geo.valid_air(center):
            if not witnesses or any(self.geo.clear(self.train[i],center) and
                                    (center-self.train[i])@self.normals[i] >= 0 for i in witnesses):
                return center,0
        # Start from a front-side surface witness and stop before the first wall.
        for i in witnesses:
            a,n = self.train[i],self.normals[i]
            ray = center-a
            length = np.linalg.norm(ray)
            if length < self.geo.epsilon:
                continue
            if ray@n < 0:
                ray = n
                length = .18*width
            else:
                ray /= length
            dist = self.geo.hit(a,ray,length)[3]
            advance = min(.24*width, length if dist is None else .45*dist)
            p = a + ray*advance
            if (np.array_equal(self.keys(p,level),xyz) and self.geo.clear(a,p) and self.geo.valid_air(p)):
                return p,1
        return None

    def append(self,key,point,sh,role):
        index = len(self.points)
        self.cells[key].append(index)
        self.storage[index] = point
        self.scout_sh[index] = sh
        self.owners.append(key)
        self.roles.append(role)

    def build(self):
        roots = []
        for xyz in product(*(range(n) for n in self.dims)):
            key = (0,*xyz)
            candidate = self.candidate(key)
            if candidate is None:
                self.stats["invalidBaseCells"] += 1
            else:
                roots.append((key,*candidate))
        if not roots or len(roots)>self.limit:
            raise ValueError(f"The coarse field needs {len(roots)} probes, budget {self.limit}")
        coeff = self.solver.coefficients([p for _,p,_ in roots])
        for (key,p,role),sh in zip(roots,coeff):
            self.append(key,p,sh,role)
        frontier = [key for key,_,_ in roots]
        # Missing visibility is a reconstruction failure. Rank it before
        # lower residuals, while reserving capacity for disconnected air pockets.
        refinement_cap = max(len(roots),self.limit*2//5)
        for level in range(1,MAX_DEPTH+1):
            level_cap = len(roots)+(refinement_cap-len(roots))*level//MAX_DEPTH
            trials = []
            for parent in frontier:
                if not self.by_cell.get(parent):
                    continue
                for off in OFFSETS:
                    xyz = 2*np.array(parent[1:])+off
                    key = (level,*xyz)
                    proposed = self.candidate(key)
                    if proposed is not None:
                        trials.append((parent,key,*proposed))
            grouped = defaultdict(list)
            if not trials:
                break
            pilot = self.solver.coefficients([trial[2] for trial in trials])
            for (parent,key,point,role),sh in zip(trials,pilot):
                j = self.cells[parent][0]
                actual, estimate = np.maximum(0,LOBE@sh),np.maximum(0,LOBE@self.scout_sh[j])
                rms = np.sqrt(np.mean((actual-estimate)**2))
                error = rms / (.075+np.sqrt(np.mean(actual**2))+np.sqrt(np.mean(estimate**2)))
                cut = not self.geo.clear(self.points[j],point)
                grouped[parent].append((key,point,sh,role,float(error),cut))
            ranked = []
            for parent,children in grouped.items():
                score = max(error + float(cut) for _,_,_,_,error,cut in children)
                ranked.append((score,parent,children))
            frontier = []
            for score,parent,children in sorted(ranked,key=lambda item:(-item[0],item[1])):
                if score < ERROR_LIMIT:
                    self.stats["belowErrorCells"] += 1
                    continue
                if len(self.points)+len(children) > level_cap:
                    self.stats["refinementBudgetRefusals"] += 1
                    continue
                self.splits.add(parent)
                self.history.append([*map(int,parent),max(c[4] for c in children),sum(c[5] for c in children)])
                for key,point,sh,role,_,_ in children:
                    self.append(key,point,sh,role)
                    frontier.append(key)
            self.stats["scoutProbes"] += len(trials)
            if not frontier:
                break
        self.add_surface_samples()
        solved = self.solver.coefficients(self.points,w=24,h=12,samples=16)
        if not np.isfinite(solved).all() or np.max(abs(solved))>np.finfo("f2").max:
            raise ValueError("The bake exceeds the finite RGB SH9 storage range")
        self.sh = solved.astype("<f2")

    def leaf(self,p):
        for level in range(MAX_DEPTH+1):
            key = (level,*self.keys(p,level))
            if key not in self.splits:
                return key
        return key

    def candidates(self,p,coarse=False):
        leaf = self.leaf(p)
        choices = set()
        for level in range(0 if coarse else leaf[0],-1,-1):
            _,x,y,z = (level,*self.keys(p,level))
            for dx,dy,dz in NEIGHBOURS:
                choices.update(self.cells.get((level,x+dx,y+dy,z+dz),()))
        if coarse:
            choices = {i for i in choices if self.roles[i] in (0,1)}
        ids = np.array(sorted(choices),dtype=np.int32)
        offsets = self.storage[ids]-p
        return ids[np.argsort(np.einsum("ij,ij->i",offsets,offsets),kind="stable")]

    def gather(self,p,n,visible=True,coarse=False):
        result = []
        for i in self.candidates(p,coarse):
            offset = self.points[i]-p
            if visible and (offset@n < -self.geo.epsilon or not self.geo.clear(p,self.points[i])):
                continue
            d2 = offset@offset
            result.append((i,1/max(self.geo.epsilon**2,d2)))
            if len(result) == 8:
                break
        return result

    def surface_candidates(self):
        # A centre probe can see a receiver and still carry the wrong light for
        # the underside of a sheet. Sample both air sides without using cameras.
        spacing = min(self.step/4, .55*np.sqrt(self.geo.cumulative_area[-1]/self.limit))
        spacing = max(spacing,12*self.geo.epsilon)
        rng = np.random.default_rng(727)
        seen = set()
        for i in rng.permutation(len(self.train)):
            for sign in (1,-1):
                n = self.normals[i]*sign
                p = self.train[i]+(sign-1)*5*self.geo.epsilon*self.normals[i]
                axis = np.argmax(np.abs(n))
                key = (*np.floor((p-self.origin)/spacing).astype(int),axis,n[axis]>0)
                if key in seen:
                    continue
                # Put the probe in air but keep it close enough to represent
                # this side. Never move one through an intervening triangle.
                limit = .18*spacing
                hit = self.geo.hit(p,n,limit)[3]
                q = p+n*(limit if hit is None else .4*hit)
                if not self.geo.clear(p,q) or not self.geo.valid_air(q):
                    continue
                xyz = self.keys(q,0)
                if np.any(xyz<0) or np.any(xyz>=self.dims):
                    continue
                seen.add(key)
                yield p,n,q

    def add_surface_samples(self):
        samples = list(self.surface_candidates())
        scout = self.solver.coefficients([q for _,_,q in samples],w=12,h=6,samples=6)
        self.stats["surfaceScoutProbes"] = len(samples)
        pending = list(range(len(samples)))
        available = self.limit-len(self.points)
        # Re-evaluate errors against each newly admitted batch. Distribute
        # additions across cells before spending another probe on a dense cell.
        for pass_index in range(3):
            ranked = defaultdict(list)
            for i in pending:
                p,n,q = samples[i]
                prediction = self.evaluate(p,n)
                truth = np.maximum(0,basis(n[None,:])[0]@scout[i])
                if prediction is None:
                    error = 1.0
                else:
                    rms = np.sqrt(np.mean((prediction-truth)**2))
                    error = rms/(.04+np.sqrt(np.mean(prediction**2))+np.sqrt(np.mean(truth**2)))
                if error > ERROR_LIMIT:
                    key = tuple(self.keys(q,2))
                    ranked[key].append((float(error),i,prediction is None))
            if pass_index==0:
                self.stats["surfaceCandidatesOverErrorOrUncovered"] = sum(map(len,ranked.values()))
            budget = min(available, max(available//2,1)) if pass_index<2 else available
            ordered = []
            for rows in ranked.values():
                for rank,(error,i,missing) in enumerate(sorted(rows,reverse=True)):
                    ordered.append((rank,-error,i,missing))
            ordered.sort()
            for _,_,i,missing in ordered[:budget]:
                q = samples[i][2]
                self.append(self.leaf(q),q,scout[i],2 if missing else 3)
            available -= min(budget,len(ordered))
            pending = [i for _,_,i,_ in ordered[budget:]]
            if not available or not pending:
                break
        self.stats["remainingSurfaceRequestsAtLastAllocation"] = len(pending)

    def evaluate(self,p,n,visible=True,coarse=False):
        gather = self.gather(p,n,visible,coarse)
        if not gather:
            return None
        ids,weights = zip(*gather)
        data = self.scout_sh if self.sh is None else self.sh
        sh = np.average(data[list(ids)].astype(float),axis=0,weights=weights)
        return np.maximum(0,basis(np.array([n]))[0]@sh)

    def arrays(self):
        links = np.full((len(self.points),8),-1,dtype="<i4")
        for i,p in enumerate(self.points):
            connected = (j for j in self.candidates(p) if j!=i and self.geo.clear(p,self.points[j]))
            adjacent = list(islice(connected,8))
            links[i,:len(adjacent)] = adjacent
        return dict(position=np.asarray(self.points,dtype="<f4"),cell=np.asarray(self.owners,dtype="<i4"),
                    role=np.array(self.roles,dtype="u1"),sh9=self.sh,visibleNeighbours=links,
                    distanceMoments=self.geo.moments(self.points),split=np.asarray(sorted(self.splits),dtype="<i4").reshape(-1,4),
                    origin=self.origin.astype("<f8"),baseCellMetres=np.float64(self.step),
                    baseDimensions=self.dims.astype("<i4"),distanceScaleMetres=np.float64(self.geo.reach))
