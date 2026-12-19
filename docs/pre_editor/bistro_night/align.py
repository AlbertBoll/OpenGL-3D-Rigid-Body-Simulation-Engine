"""Estimate one pinhole camera from fixture positions, surface landmarks and image contours."""
import os
os.environ['OPENBLAS_NUM_THREADS']='1'
from paths import *
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates, maximum_filter
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation
from transfer import filmic,display,gl
def pinhole(a):
    return dict(position=a[:3],rotationXYZW=Rotation.from_euler('YX',a[3:5],degrees=True).as_quat(),fov=a[5],ev=8)
def project(P,a):
    t=(P-a[:3])@Rotation.from_euler('YX',a[3:5],degrees=True).as_matrix()
    return [600.,337.5]-337.5*t[...,:2]*[1,-1]/(t[...,2:3]*np.tan(np.deg2rad(a[5]/2)))
def align(tag):
    out=scratch(tag)
    cams=read(lab/'fit1/poses.json')
    start=cams['cafe']
    angles=Rotation.from_quat(start['rotationXYZW']).as_euler('YXZ',degrees=True)
    a0=np.array(start['position']+list(angles[:2])+[start['fov']])
    fit=read(lab/'fit1/fit.json')
    points=np.array(fit['points'])
    goal=np.array(fit['goal'])
    base=display(gl(lab/'viewB/cafe.fp16'),filmic,8).resize((1200,675),Image.Resampling.LANCZOS)
    def luma(h):return np.array(h.convert('RGB'),'f')@np.array([.2126,.7152,.0722],'f')
    source=luma(base)
    ref=luma(Image.open(target))
    depth=np.memmap(lab/'depthB/cafe.depth','<f4','r').reshape(675,1200,2)[:,:,0]
    rot=Rotation.from_quat(start['rotationXYZW']).as_matrix()
    f=337.5/np.tan(np.radians(start['fov']/2))
    def err(a):
        return np.linalg.norm(project(points,a)-goal,axis=1)
    def report(a):
        return dict(pose=a,median=np.median(err(a)),landmarks=err(a),rms=np.mean(err(a)**2)**.5)
    trial=report(a0)
    results=[trial]
    print('Start',a0,trial['median'],trial['rms'])
    a=a0.copy()
    for sigma in [2.2,1.5,1.,.7,.48]:
        def gradient(q):
            return np.stack([gaussian_filter(q,sigma,d) for d in [(0,1),(1,0)]],axis=0)*sigma
        gx=gradient(source)
        gy=gradient(ref)
        length=np.linalg.norm(gx,axis=0)
        # Balanced support across the frame. Resolve occlusion edges
        # on the near surface and ignore the unstable foreground.
        scale=max(3,int(3*sigma))
        mask=(length==maximum_filter(length,size=scale))&(length>=4)
        v,u=np.nonzero(mask&(depth>4))
        from scipy.ndimage import minimum_filter
        z=minimum_filter(np.where(depth>0,depth,1000),size=3)[v,u,None]
        P=a0[:3]+z*(np.stack([u+.5-600,337.5-v-.5,np.full(len(u),-f)],axis=1)@rot.T)/f
        alpha=5.
        normal=gx[:,v,u]
        normal/=np.sqrt(np.sum(normal**2,axis=0)+alpha**2)
        gy=gy/np.sqrt(np.sum(gy**2,axis=0)+alpha**2)
        def delta(x):
            uv=(project(P,x)-.5).T[::-1]
            g=np.stack([map_coordinates(t,uv,order=1,mode='nearest') for t in gy])
            return np.concatenate([(g-normal).ravel(),.38*(project(points,x)-goal).ravel()])
        opt=least_squares(delta,a,loss='cauchy',f_scale=.43,max_nfev=40,x_scale='jac')
        a=opt.x
        results.append(dict(sigma=sigma,count=len(u),cost=opt.cost,**report(a)))
        print(round(sigma,2),len(u),np.round(a,5),np.round([np.median(err(a)),results[-1]['rms']],3))
    cams['cafe']=pinhole(a)
    write(out/'fit.json',dict(data=results,initial='fit1',source='viewB',depth='depthB'))
    write(out/'poses.json',cams)
if __name__=='__main__':align(sys.argv[1])
