from sk import *
from PIL import Image,ImageDraw
SLOT={'upper leg':('Left Upper Leg','Right Upper Leg'),'knee':('Left Knee','Right Knee'),'ankle':('Left Ankle','Right Ankle'),'foot':('Left Foot','Right Foot'),'upper arm':('Left Upper Arm','Right Upper Arm'),'forearm':('Left Forearm','Right Forearm'),'wrist':('Left Wrist','Right Wrist'),'neck':('Neck',),'groin':('Groin',)}
def shapes(n):
    out=[]
    def walk(i,M):
        o=n.r[i]
        if o.t not in('NiNode','NiTriShape'): return
        W=np.eye(4); W[:3,:3]=o.R*o.S; W[:3,3]=o.T; W=M@W
        if o.t=='NiNode':
            for c in o.ch:
                if c>=0: walk(c,W)
        else: out.append((o,W))
    walk(n.roots[0],np.eye(4)); return out
class Body:
    def __init__(b,pre,head,hair):
        b.skin=[];b.rigid=[]
        import nif; load(pre+'_skins.nif'); exists=lambda f: 'meshes\\b\\'+f in nif._bsa.d
        n=load(pre+'_skins.nif')
        for o,M in shapes(n):
            if o.skin<0 or o.name.lower().startswith('tri shadow') or 'hadow' in o.name: continue
            si=n.r[o.skin]; sd=n.r[si.data]; d=n.r[o.data]; bs=[]
            for bi,(Rm,T,S,a) in zip(si.bones,sd.b): bs.append((n.r[bi].name,Rm*S,T,a['i'].astype(int),a['w']))
            b.skin.append((d.v,d.tri.astype(int),bs,o.name))
        L=[(k,pre+'_'+k+'.nif') for k in SLOT if exists(pre+'_'+k+'.nif')]+[('h',head),('h',hair)]
        for k,f in L:
            n=load(f)
            for o,M in shapes(n):
                d=n.r[o.data]; v=d.v@M[:3,:3].T+M[:3,3]
                for s in (SLOT.get(k) or ('Head',)): b.rigid.append((v*([-1,1,1] if 'Left' in s else [1,1,1]),d.tri.astype(int),s))
    def tris(b,W):
        out=[]
        for v,t,bs,nm in b.skin:
            p=np.zeros_like(v,dtype=float)
            for n,R,T,i,w in bs: p[i]+=w[:,None]*((v[i]@R.T+T)@W[n][0].T+W[n][1])
            out.append(p[t])
        for v,t,s in b.rigid: out.append((v@W[s][0].T+W[s][1])[t])
        return np.concatenate(out)
def render(P,yaw=0,size=(260,330),sc=2.2,cz=60,pitch=8):
    c,s=np.cos(np.radians(yaw)),np.sin(np.radians(yaw)); Rz=np.array([[c,-s,0],[s,c,0],[0,0,1]])
    a=np.radians(pitch); Rx=np.array([[1,0,0],[0,np.cos(a),-np.sin(a)],[0,np.sin(a),np.cos(a)]])  # cam looks along +y after rot
    Q=(P-[0,0,cz])@(Rx@Rz).T
    im=Image.new('RGB',size,(70,80,95)); d=ImageDraw.Draw(im)
    def scr(v): return size[0]/2+v[...,0]*sc, size[1]/2-v[...,2]*sc
    for g in range(-60,61,20):
        for e in(np.array([[g,-60,0],[g,60,0]]),np.array([[-60,g,0],[60,g,0]])):
            x,y=scr((e-[0,0,cz])@(Rx@Rz).T); d.line([(x[0],y[0]),(x[1],y[1])],fill=(100,110,125))
    N=np.cross(Q[:,1]-Q[:,0],Q[:,2]-Q[:,0]); N/=np.linalg.norm(N,axis=1)[:,None]+1e-9
    f=N[:,1]<0; Q=Q[f];N=N[f];Pz=P[f][:,:,2].mean(1); l=np.clip(.35+.65*(N@np.array([-.4,-.7,.6])),.15,1)
    o=np.argsort(-Q[:,:,1].mean(1)); X,Y=scr(Q)
    for i in o:
        k=l[i]; col=(int(225*k),int(180*k),int(150*k)) if Pz[i]>-1.0 else (int(230*k),40,40)
        d.polygon([(X[i,j],Y[i,j]) for j in range(3)],fill=col)
    return im
H=lambda:Body('b_n_breton_m','b_n_breton_m_head_01.nif','b_n_breton_m_hair_00.nif')
F=lambda:Body('b_n_breton_f','b_n_breton_f_head_01.nif','b_n_breton_f_hair_01.nif')
A=lambda:Body('b_n_argonian_m','b_n_argonian_m_head_01.nif','b_n_argonian_m_hair01.nif')
def sheet(ims,cols):
    w,h=ims[0].size; S=Image.new('RGB',(w*cols,h*((len(ims)+cols-1)//cols)))
    for i,m in enumerate(ims): S.paste(m,(i%cols*w,i//cols*h))
    return S
