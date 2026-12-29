"""The emotes by dubiousNPC (CC0, https://github.com/dubiousNPC/Dubious_animation_Repo, xEmotes1.zip) as one file each for
people and for Khajiit and Argonians. The movements are kept exactly as made, with their own keys. Added: a short way from
the game's standing pose into the first frame and back out of the last one, because the game doesn't blend between animations.
MORROWIND_BSA=".../Morrowind.bsa" python3 dubious.py <unpacked xEmotes1.zip> files/vfs
"""
import sys,struct
from anim import *
from export import st
# our name: (its name, seconds into the first frame, seconds back)
CLIPS={'mtdwave':('salut1',.2,.2),'mtdhello':('salut2',.2,.2),'mtdtiphat':('salut3',.2,.2),'mtdsalute':('salut4',.2,.2),
 'mtdrespect':('bow1',.2,.2),'mtdbow':('bow2',.2,.2),'mtddeepbow':('bow3',.25,.2),'mtdflourish':('bow4',.2,.25),'mtdcurtsy':('bow5',.2,.2),
 'mtdshrug':('shrug1',.2,.2),'mtdthumbsup':('ok1',.2,.2),'mtdgo':('go1',.2,.2),'mtdexplain':('rant1',.2,.2),'mtdscold':('rant2',.2,.2),
 'mtddismiss':('neg1',.2,.2),'mtdno':('neg2',.4,.2),'mtdenough':('neg3',.2,.2),
 'mtdsigh':('palm1',.2,.2),'mtdfacepalm':('palm2',.2,.2),'mtdheadshake':('palm3',.2,.2),'mtddespair':('feel1',.2,.2)}
FILES={False:'xbase_anim/xdbsEmotes1.kf',True:'xbase_animkna/xdbsEmotes1kna.kf'}
def sample(a,t,quat):
    j=int(np.clip(np.searchsorted(a[:,0],t),1,len(a)-1)) if len(a)>1 else 0; i=max(j-1,0)
    if i==j: return a[0,1:].copy()
    f=np.clip((t-a[i,0])/(a[j,0]-a[i,0]),0,1); p,q=a[i,1:],a[j,1:]
    if quat and p@q<0: q=-q
    v=p*(1-f)+q*f; return v/np.linalg.norm(v) if quat else v
def tracks(kf):
    """bone -> (rotation, position, scale) as rows of time and value, all with linear keys"""
    out={}; names=[r.s for r in kf.r if r.t=='NiStringExtraData']; cs=[r for r in kf.r if r.t=='NiKeyframeController']
    for n,c in zip(names,cs):
        d=kf.r[c.data]; r=d.rot
        if r[0]=='xyz': # only on Bip01, which stands still
            assert all(np.ptp(k[1][:,1])<1e-5 for k in r[1]); x,y,z=[np.degrees(k[1][0,1]) for k in r[1]]
            r=np.array([[0,*m2q(Rz(z)@Ry(y)@Rx(x))]])
        else: assert r[0]==1; r=r[1]
        assert d.tr[0] in(1,2); p=d.tr[1][:,:4]; s=d.sc[1][:,:2]
        out[n]=[r.astype(float),p.astype(float),s.astype(float) if np.abs(s[:,1]-1).max()>.01 else None]
    return out
def convert(beast,src,path):
    kf=Nif(open(src+'/'+FILES[beast],'rb').read()); T=tracks(kf); rig=Rig(beast); idle=rig.L0; W=rig.W0
    keys={}
    for t,k in [r for r in kf.r if r.t=='NiTextKeyExtraData'][0].k: n,m=k.split(': '); keys.setdefault(n[6:],[]).append(t)
    if 'Bip01' not in T: T={'Bip01':[np.array([[0,*m2q(idle['Bip01'][0])]]),np.array([[0,*idle['Bip01'][1]]]),None],**T}
    assert np.ptp(T['Bip01'][1][:,1:],axis=0).max()<.01
    text=[]; new={n:[[],[],[]] for n in T}; t0=0.
    for name,(old,lead,out) in CLIPS.items():
        a,b=keys[old]; end=t0+lead+(b-a)+out; text+=[(t0,name.capitalize()+': Start'),(end,name.capitalize()+': Stop')]
        for n,tr in T.items():
            rest=(m2q(idle[n][0]),idle[n][1],np.ones(1))
            for i,k in enumerate(tr):
                if k is None: continue
                mid=k[(k[:,0]>a+1e-3)&(k[:,0]<b-1e-3)]
                rows=[(t0,rest[i]),(t0+lead,sample(k,a,i==0))]+[(t0+lead+q[0]-a,q[1:]) for q in mid]+[(t0+lead+b-a,sample(k,b,i==0)),(end,rest[i])]
                for t,v in rows:
                    v=np.array(v,float)
                    if i==0 and new[n][0] and new[n][0][-1][1:]@v<0: v=-v
                    new[n][i].append(np.array([t,*v]))
        t0=end+.5
    N=len(new); recs=[st('NiSequenceStreamHelper')+st('')+struct.pack('<ii',1,2+N)]
    txt=b''.join(struct.pack('<f',t)+st(s) for t,s in text); recs.append(st('NiTextKeyExtraData')+struct.pack('<iII',2,len(txt)+4,len(text))+txt)
    for i,b in enumerate(new): recs.append(st('NiStringExtraData')+struct.pack('<iI',3+i if i<N-1 else -1,len(b)+4)+st(b))
    for i,b in enumerate(new): recs.append(st('NiKeyframeController')+struct.pack('<iHffffii',3+N+i if i<N-1 else -1,12,1,0,0,text[-1][0],-1,2+2*N+i))
    for b in new:
        d=st('NiKeyframeData')
        for i,k in enumerate(new[b]):
            if k:
                k=np.array(k); same=np.array([False]+[np.abs(k[j-1:j+2,1:]-k[j,1:]).max()<1e-5 for j in range(1,len(k)-1)]+[False]); k=k[~same]
                if np.ptp(k[:,1:],axis=0).max()<1e-5: k=k[:1]
                d+=struct.pack('<II',len(k),1)+k.astype('<f4').tobytes()
            else: d+=struct.pack('<I',0)
        recs.append(d)
    b=b'NetImmerse File Format, Version 4.0.0.2\n'+struct.pack('<II',0x04000002,len(recs))+b''.join(recs)+struct.pack('<Ii',1,0)
    open(path,'wb').write(b); Nif(b); print(path,len(b),len(text)//2,'emotes')
if __name__=='__main__':
    for b,f in((False,'xbase_anim'),(True,'xbase_animkna')): convert(b,sys.argv[1],sys.argv[2]+'/animations/'+f+'/mt_emotes_dubious.kf')
