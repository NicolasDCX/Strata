"""Smooth: bumps, ridge and cross-section heights (x1000) before and after. Usage: compare_smooth.py <blender dir> <our dir>"""
import numpy as np, os, sys
def load(d,n):
    return np.load(f'{d}/{n}.npy') if os.path.exists(f'{d}/{n}.npy') else np.fromfile(f'{d}/{n}.bin',dtype=np.float32).reshape(-1,3)
def H(d,n,s):
    a=load(d,n); return np.linalg.norm(a,axis=1)-1
def at(s,h,x,y,r=0.008):
    m=(s[:,2]>0)&(np.hypot(s[:,0]-x,s[:,1]-y)<r); return h[m].mean()
for d,base in ((sys.argv[1],'warmup'),(sys.argv[2],'start')):
    s=load(d,base); 
    print(d)
    for n in [base,'smooth1','smooth3']:
        h=H(d,n,s)
        bumps=[at(s,h,bx,0)-0.5*(at(s,h,bx-0.075,0)+at(s,h,bx+0.075,0)) for bx in (-0.3,-0.15,0.15,0.3,0.45)]
        ridge=[at(s,h,x,0) for x in (-0.225,0.225,0.375)]
        cross=[at(s,h,0.3,y) for y in (0.0,0.05,0.1,0.15)]
        print(f'  {n:8s} bumps(-0.3,-0.15 | 0.15,0.3,0.45) '+' '.join(f'{b*1000:5.1f}' for b in bumps)+
              f' | ridge between bumps (-0.225 | 0.225,0.375) '+' '.join(f'{r*1000:5.1f}' for r in ridge)+
              ' | cross-section at x=0.3, y 0..0.15 '+' '.join(f'{c*1000:5.1f}' for c in cross))
