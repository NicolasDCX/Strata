import numpy as np, sys, os
def load(d,n):
    return np.load(f'{d}/{n}.npy') if os.path.exists(f'{d}/{n}.npy') else np.fromfile(f'{d}/{n}.bin',dtype=np.float32).reshape(-1,3)
def prof(d, n, start, x0=0.0, axis='y', lo=-0.2, hi=0.8, bins=20, w=0.012, stat='mean'):
    s=load(d,start); a=load(d,n); h=np.linalg.norm(a,axis=1)-1; front=s[:,2]>0
    sel=front&(abs(s[:,0 if axis=='y' else 1]-x0)<w); c=s[sel,1 if axis=='y' else 0]; hv=h[sel]
    e=np.linspace(lo,hi,bins+1); f=np.mean if stat=='mean' else np.max
    return (e[:-1]+e[1:])/2, np.array([f(hv[(c>=e[i])&(c<e[i+1])]) if ((c>=e[i])&(c<e[i+1])).any() else np.nan for i in range(bins)])
def row(lbl,v): print(f'{lbl:12s}',' '.join(f'{x*1000:4.0f}' for x in v))
B,O=sys.argv[1],sys.argv[2]; mode=sys.argv[3]
if mode=='brow':
    print('cross-section x=0 vs y (heights x1000)')
    for n in ['brow1','brow2','brow3','blend','carve']:
        for lbl,d in (('blender',B),('ours',O)): y,h=prof(d,n,'start' if d==O else 'start'); row(f'{n} {lbl}',h)
    row('y',y)
    print('along y=0.3 vs x')
    for n in ['brow1','brow3','carve']:
        for lbl,d in (('blender',B),('ours',O)): x,h=prof(d,n,'start',x0=0.3,axis='x',lo=-0.8,hi=0.8); row(f'{n} {lbl}',h)
    row('x',x)
    print('same spot (0,-0.45): centre / max within footprint')
    for n in ['spot%d'%i for i in range(1,7)]:
        out=[]
        for d in (B,O):
            s=load(d,'start'); a=load(d,n); hh=np.linalg.norm(a,axis=1)-1; r=np.hypot(s[:,0],s[:,1]+0.45)
            out.append(f'{hh[(s[:,2]>0)&(r<0.03)].mean()*1000:5.1f} / {hh[(s[:,2]>0)&(r<0.35)].max()*1000:5.1f}')
        print(f'{n}: blender {out[0]}   ours {out[1]}')
    for lbl,d in (('blender',B),('ours',O)): y,h=prof(d,'spot6','start',lo=-0.85,hi=-0.05); row(f'spot6 {lbl}',h)
    row('y',y)
else:
    names={'bump':['warmup','bump1','bump2','bump3'],'carve':['carve1','carve2','carve3','build1','build2']}[mode]
    for n in names:
        if n=='warmup':
            y,h=prof(O,'start','start',lo=-0.4,hi=0.4,stat='max'); row('bump start',h); continue
        for lbl,d in (('blender',B),('ours',O)):
            st='warmup' if d==B else 'start'
            y,h=prof(d,n,st,lo=-0.4,hi=0.4,stat='max' if mode=='bump' else 'mean'); row(f'{n} {lbl}',h)
    row('y',y)
