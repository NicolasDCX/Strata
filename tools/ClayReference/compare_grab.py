"""Grab: motion of the grabbed vertex and displacement by distance, per stroke. Usage: compare_grab.py <dir> <pristine name>"""
import numpy as np, os, sys
def load(d,n):
    return np.load(f'{d}/{n}.npy') if os.path.exists(f'{d}/{n}.npy') else np.fromfile(f'{d}/{n}.bin',dtype=np.float32).reshape(-1,3)
d=sys.argv[1]; base=sys.argv[2]
prev=load(d,base)
for n,g,drag in (('pull',(0.85,0.0),(0.2,0)),('reverse',(-0.85,0.0),(0.1,0)),('lift',(0.0,0.85),(0,0.2))):
    a=load(d,n); disp=a-prev; prev=a
    gp=np.array([g[0],g[1],np.sqrt(max(0,1-g[0]**2-g[1]**2))])
    s=load(d,base); dist=np.linalg.norm(s-gp,axis=1)
    mag=np.linalg.norm(disp,axis=1); moved=mag>1e-6
    i=np.argmin(dist)
    rows=[]
    for r in (0.0,0.05,0.1,0.15,0.2,0.25,0.3,0.35,0.4,0.45):
        m=(abs(dist-r)<0.012); rows.append(f'{mag[m].mean()*1000:4.0f}' if m.any() else '   -')
    print(f'{n:8s} grabbed vertex moved {disp[i]*1000} (x1000); expected drag {drag}; reach {dist[moved].max():.3f}; |disp| by distance 0..0.45:',' '.join(rows))
