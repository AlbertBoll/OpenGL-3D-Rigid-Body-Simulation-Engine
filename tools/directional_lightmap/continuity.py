"""Reconstruct across visible, incident sheet boundaries in the delivered atlas."""
import math
import numpy as np
from mathutils import Vector


def boundary(chart):
    """Identify edges with only one incident face in this projected sheet."""
    _, vi = np.unique(np.round(chart.xyz.reshape(-1,3),5),axis=0,return_inverse=True)
    vi = vi.reshape(-1,3)
    edges = np.stack((vi, np.roll(vi,-1,axis=1)),axis=-1).reshape(-1,2)
    _, first, counts = np.unique(np.sort(edges,axis=1),axis=0,return_index=True,return_counts=True)
    return np.divmod(first[counts==1],3)


def edge_segments(geo, starts, patches, chart_ids, ends, snap):
    records = {}
    cos_smooth = math.cos(math.radians(30))
    tolerance = geo.epsilon
    two_sided = [o.material_slots[0].material["twoSided"] for o in snap.geometry]
    for chart_id,p in enumerate(patches,1):
        c = p.chart
        faces, corners = boundary(c)
        for f,k in zip(faces,corners):
            tri = c.xyz[f]
            a,b = tri[k],tri[(k+1)%3]
            line = b-a
            length = np.linalg.norm(line)
            if length <= 2*tolerance:
                continue
            direction = line/length
            mid = .5*(a+b)
            normal = c.normals[f]
            inward = np.cross(normal,direction)
            if (tri[(k+2)%3]-mid) @ inward < 0:
                inward = -inward
            source_face = starts[c.draw]+c.faces[f]
            # Require an incident edge on the same surface, with triangles on
            # opposite sides. A parallel wall, silhouette or sharp corner is not a join.
            for _,other_n,other_face,_ in geo.tree.find_nearest_range(Vector(mid), tolerance):
                if other_face == source_face:
                    continue
                other_n = np.asarray(other_n)
                dot = other_n @ normal
                other_draw = np.searchsorted(ends,other_face,side="right")
                if dot < 0 and two_sided[other_draw]:
                    other_n = -other_n
                    back = 1
                else:
                    back = 0
                if other_n @ normal < cos_smooth:
                    continue
                other = geo.vertices[geo.faces[other_face]].astype(float)
                if (other.mean(0)-mid) @ inward >= 0:
                    continue
                along = (other-a) @ direction
                on_line = np.linalg.norm(other-a-along[:,None]*direction,axis=1) <= tolerance
                if on_line.sum() != 2:
                    continue
                lower,upper = max(0.,min(along[on_line])), min(length,max(along[on_line]))
                if upper-lower <= 2*tolerance:
                    continue
                u,v = a+lower*direction, a+upper*direction
                if tuple(u)>tuple(v):
                    u,v = v,u
                neighbor = int(chart_ids[other_face,back])
                if neighbor == chart_id:
                    continue
                key = (min(chart_id,neighbor),max(chart_id,neighbor),tuple(np.round(np.r_[u,v],5)))
                mean = normal+other_n
                mean /= np.linalg.norm(mean)
                records[key] = (chart_id,neighbor,u,v,mean,bool(c.draw!=other_draw))
    return records.values()


def taps(p, point, nearest):
    c = p.chart
    if c.size == (1,1):
        x,y = c.offset
        return np.repeat(nearest[y,x],4), np.array([1.,0.,0.,0.])
    uv = point[list(c.axes)]*p.density+c.offset-c.origin-.5
    i,j = np.floor(uv).astype(int)
    x,y = uv-[i,j]
    return nearest[j:j+2,i:i+2].ravel(), np.array([(1-x)*(1-y), x*(1-y), (1-x)*y, x*y])


def reconstruct(geo, starts, ends, snap, patches, ids, nearest, xyz, ns, values):
    """Relax compatible bilinear footprints towards one another, symmetrically.

    Do not replace an entire band of a fine chart with a coarse neighbour.
    Restrict each constraint to local, same-side, visible support on BOTH sheets.
    """
    from transport import basis
    records, pairs, weights = [], [], []
    fade = np.zeros(len(values), dtype="f4")
    blocked = distant = contrast = 0
    for a,b,u,v,n,cross in edge_segments(geo, starts, patches, ids, ends, snap):
        pa, pb = patches[a-1], patches[b-1] if b else None
        records.append((a,b,(u+v)*.5,n,cross))
        length = np.linalg.norm(v-u)
        steps = max(1, math.ceil(length*max(pa.density, pb.density if pb else 0)))
        for point in u+((np.arange(steps)+.5)/steps)[:,None]*(v-u):
            i,w = taps(pa,point,nearest)
            if not b:
                # This is a real missing neighbour. The shader also checks
                # whether the actual provider agrees at this receiver normal.
                dist = np.linalg.norm(xyz[i]-point,axis=1)
                ramp = np.clip(1.5-dist*max(pa.density,2.),0.,1.)
                np.maximum.at(fade,i,ramp*ramp*(3-2*ramp))
                continue
            j,z = taps(pb,point,nearest)
            indices, coeff = np.r_[i,j], np.r_[w,-z]
            # A grazing tap on a curved moulding may fail even when the
            # dominant samples agree. Never transfer that tap across the seam.
            delta = xyz[indices]-point
            valid = ((np.linalg.norm(delta,axis=1)<=.45) & (ns[indices]@n>=.94) &
                     (np.abs(delta@n)<=.035) & (abs(coeff)>1.e-4))
            coeff[~valid] = 0
            if min(coeff[:4].sum(),-coeff[4:].sum())<.65:
                distant += 1
                continue
            active = np.unique(indices[valid])
            # Check the direct segment across the join, not just two legs
            # ending at a shared edge. A thin lip can separate those legs.
            air = xyz[active]+.002*ns[active]
            if not (all(geo.clear(point+.002*n,x) for x in air) and
                    all(geo.clear(x,y) for k,x in enumerate(air) for y in air[k+1:])):
                blocked += 1
                continue
            coeff[:4] /= coeff[:4].sum()
            coeff[4:] /= -coeff[4:].sum()
            sh = basis(n[None])[0]
            q = values[indices].reshape(-1,9,3) @ np.array([.2126,.7152,.0722])
            left, right = np.array([coeff[:4] @ q[:4], -coeff[4:] @ q[4:]]) @ sh
            if abs(left-right)>.025+.4*max(0,min(left,right)):
                contrast += 1
                continue
            pairs.append(indices)
            weights.append(coeff)
    if pairs:
        # Normalized simultaneous updates keep a sample incident to many
        # segments from accumulating the full correction once per segment.
        ix, w = np.asarray(pairs), np.asarray(weights)
        mass = np.bincount(ix.ravel(), abs(w).ravel(), minlength=len(values))
        for _ in range(4):
            residual = np.einsum("ij,ijk->ik",w,values[ix])
            delta = np.zeros_like(values)
            for j in range(8):
                np.add.at(delta, ix[:,j], w[:,j,None]*residual)
            values -= .5*delta / np.maximum(1.,mass[:,None])
    atlas = np.zeros((*nearest.shape,28), dtype="f4")
    assigned = nearest>=0
    atlas[assigned,:27] = values[nearest[assigned]]
    atlas[assigned,27] = fade[nearest[assigned]]
    return atlas, records, dict(accepted=len(pairs), distanceOrNormal=distant, occluded=blocked,
                                lightingBreak=contrast, boundarySites=int(np.count_nonzero(fade)))


def measure_edges(atlas, rows, records, detailed, *, mip_base=None):
    """Bilinear lookup from each delivered half-float mip at the shared midpoint."""
    from bake import AXES, basis
    result = dict(chartPairs=sum(bool(b) for _,b,*_ in records), fallbackPairs=sum(b==0 for _,b,*_ in records),
                  crossDrawPairs=sum(cross for *_,cross in records), levels=[])
    def sample(chart, point, level, tex):
        axis,density,x,y = rows[chart-1]
        # A point address has a vanishing gradient at all viewing distances.
        # Its L1/L2 storage is never sampled by textureGrad.
        if density <= 1.e-11:
            return base[int(y),int(x)]
        uv = (point[list(AXES[axis])]*density+[x,y])/(2**level)-.5
        i,j = np.floor(uv).astype(int)
        fx,fy = uv-[i,j]
        h,w=tex.shape[:2]
        x0,x1=np.clip([i,i+1],0,w-1)
        y0,y1=np.clip([j,j+1],0,h-1)
        return ((1-fx)*(1-fy)*tex[y0,x0] + fx*(1-fy)*tex[y0,x1] +
                (1-fx)*fy*tex[y1,x0] + fx*fy*tex[y1,x1])
    def summary(values):
        return np.percentile(values,[10,50,95,100]).tolist() if values else []
    previous = None
    for level in range(3):
        tex = atlas.astype("<f2").astype("f4")
        if level == 0:
            base = tex
        jumps, residual, readings = [], [], []
        categories = {"coarseCoarse":[], "mixed":[], "detailedDetailed":[]}
        for a,b,point,normal,_ in records:
            first = sample(a,point,level,tex)
            if b == 0:
                residual.append(float(1-first[27]))
            else:
                second = sample(b,point,level,tex)
                sh = basis(normal[None,:])[0]
                def lum(row):
                    return max(0.,float(np.maximum(sh@row[:27].reshape(9,3),0) @ [.2126,.7152,.0722]))
                x,y = lum(first),lum(second)
                readings.extend((x,y))
                jumps.append(abs(x-y))
                kind = "mixed" if detailed[a]!=detailed[b] else ("detailedDetailed" if detailed[a] else "coarseCoarse")
                categories[kind].append(abs(x-y))
        transitions = [] if previous is None else list(abs(np.asarray(readings)-previous))
        previous = np.asarray(readings)
        result["levels"].append(dict(lod=level, chartIrradianceJumpP10P50P95Max=summary(jumps),
                                      byKind={k:dict(n=len(v),jump=summary(v)) for k,v in categories.items()},
                                      changeFromPreviousMip=summary(transitions),
                                      mappedFractionAtFallbackEdgeP10P50P95Max=summary(residual)))
        if level<2:
            if level == 0 and mip_base is not None:
                atlas = mip_base
            h,w,_ = atlas.shape
            atlas = atlas.reshape(h//2,2,w//2,2,28).mean((1,3))
    return result
