import sys,struct; from emotes import *
FPS=15
def st(s): b=s.encode('latin1'); return struct.pack('<I',len(b))+b
def redu(ts,Q,tol):  # drop keys that linear interpolation gets right
    keep=[0]; i=0; n=len(ts)
    while i<n-1:
        j=i+1
        while j+1<n and j-i<12:
            k=j+1; f=((ts[i+1:k]-ts[i])/(ts[k]-ts[i]))[:,None]; v=Q[i]*(1-f)+Q[k]*f
            if np.abs(v-Q[i+1:k]).max()>tol: break
            j=k
        keep.append(j); i=j
    return keep
def export(beast,path,clips=None):
    r=Rig(beast); names=[n for n in r.sk.names if n!='Weapon Bone']; T=[];Q={n:[] for n in names};P=[];V=[];keys=[]; t0=0.; rep=[]
    for c in (clips or C).values():
        k=c.bake(r); n=int(round(c.len*FPS)); marks=[(0,'Start')]+([(c.loop[0],'Loop Start'),(c.loop[1],'Loop Stop')] if c.loop else [])+[(c.len,'Stop')]
        for t,m in marks: keys.append((t0+t,c.name.capitalize()+': '+m))
        for t in np.unique(np.concatenate([np.linspace(0,c.len,n+1),[m[0] for m in marks]]).round(4)):
            L=r.solve(c.pose(k,t)); T.append(t0+t); P.append(r.B); V.append(r.P)
            for b in names:
                q=m2q(L[b]); 
                if Q[b] and Q[b][-1]@q<0: q=-q
                Q[b].append(q)
        t0+=c.len+.5
    T=np.array(T); recs=[]; N=len(names)
    recs.append(st('NiSequenceStreamHelper')+st('')+struct.pack('<ii',1,2+N))
    txt=b''.join(struct.pack('<f',t)+st(s) for t,s in keys); recs.append(st('NiTextKeyExtraData')+struct.pack('<iII',2,len(txt)+4,len(keys))+txt)
    for i,b in enumerate(names): recs.append(st('NiStringExtraData')+struct.pack('<iI',3+i if i<N-1 else -1,len(b)+4)+st(b))
    for i,b in enumerate(names): recs.append(st('NiKeyframeController')+struct.pack('<iHffffii',3+N+i if i<N-1 else -1,12,1,0,0,T[-1],-1,2+2*N+i))
    for b in names:
        q=np.array(Q[b]); k=redu(T,q,.0012); d=st('NiKeyframeData')+struct.pack('<II',len(k),1)+np.column_stack([T[k],q[k]]).astype('<f4').tobytes()
        if b in('Bip01','Bip01 Pelvis'): p=np.array(P if b=='Bip01' else V); k=redu(T,p,.04); d+=struct.pack('<II',len(k),1)+np.column_stack([T[k],p[k]]).astype('<f4').tobytes()
        else: d+=struct.pack('<I',0)
        recs.append(d+struct.pack('<I',0))
    b=b'NetImmerse File Format, Version 4.0.0.2\n'+struct.pack('<II',0x04000002,len(recs))+b''.join(recs)+struct.pack('<Ii',1,0)
    open(path,'wb').write(b); print(path,len(b),keys[-1]); Nif(b)
if __name__=='__main__':
    import os
    for d in sys.argv[1:]:
        for f,b in(('xbase_anim',False),('xbase_animkna',True)): os.makedirs(d+'/animations/'+f,exist_ok=True); export(b,d+'/animations/'+f+'/mt_emotes.kf')
