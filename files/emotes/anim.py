from sk import *
rad=np.radians
def Rx(a): c,s=np.cos(rad(a)),np.sin(rad(a)); return np.array([[1,0,0],[0,c,-s],[0,s,c]])
def Ry(a): c,s=np.cos(rad(a)),np.sin(rad(a)); return np.array([[c,0,s],[0,1,0],[-s,0,c]])
def Rz(a): c,s=np.cos(rad(a)),np.sin(rad(a)); return np.array([[c,-s,0],[s,c,0],[0,0,1]])
def E(e): return Rz(e[2])@Rx(-e[0])@Ry(e[1])   # lean forward, lean right, turn left
def nz(v): v=np.asarray(v,float); return v/(np.linalg.norm(v)+1e-12)
def fr(x,y): x=nz(x); y=np.asarray(y,float); y=nz(y-x*(x@y)); return np.stack([x,y,np.cross(x,y)],1)
def m2q(m):
    K=np.array([[m[0,0]-m[1,1]-m[2,2],0,0,0],[m[0,1]+m[1,0],m[1,1]-m[0,0]-m[2,2],0,0],[m[0,2]+m[2,0],m[1,2]+m[2,1],m[2,2]-m[0,0]-m[1,1],0],[m[2,1]-m[1,2],m[0,2]-m[2,0],m[1,0]-m[0,1],m[0,0]+m[1,1]+m[2,2]]])
    w,v=np.linalg.eigh(K); q=v[:,-1]; return np.array([q[3],q[0],q[1],q[2]])*(1 if q[3]>=0 else -1)
def slerp(a,b,f):
    a,b=m2q(a),m2q(b); d=a@b
    if d<0: b=-b; d=-d
    if d>.9995: q=a+(b-a)*f
    else: o=np.arccos(d); q=(np.sin((1-f)*o)*a+np.sin(f*o)*b)/np.sin(o)
    return q2m(q/np.linalg.norm(q))
FING=['Finger0','Finger01','Finger1','Finger11','Finger2','Finger21']
class Rig:
    def __init__(s,beast):
        s.beast=beast; s.sk=Skel(*(('xbase_animkna.nif','xbase_animkna.kf') if beast else ('xbase_anim.nif','xbase_anim.kf')))
        s.L0=s.sk.L; s.W0=s.sk.world(); W=s.W0
        i=s.idle={'pos':W['Bip01'][1],'root':np.eye(3),'torso':np.zeros(3),'head':np.zeros(3),'shrug':np.zeros(2),'curl':np.zeros(2),'curl2':np.zeros(2),'tail':np.array([9,0,9,0,30,0,45,0.])}
        for a in 'LR':
            for n,(j,k,e) in {'F':('Thigh','Calf','Foot'),'H':('UpperArm','Forearm','Hand')}.items():
                A,B,C=[W['Bip01 %s %s'%(a,q)][1] for q in(j,k,e)]
                p=B-A; d=nz(C-A); i[a+n+'p']=C; i[a+n+'k']=nz(p-d*(p@d)); i[a+n+'r']=W['Bip01 %s %s'%(a,e)][0]
            if beast: i[a+'T']=W['Bip01 %s Toe0'%a][0]
        s.foot0={a:fr([0,0,-1],[-.17 if a=='L' else .22,.98,0]) for a in 'LR'}
        if beast:
            for a in 'LR': y=W['Bip01 %s Toe0'%a][0][:,0]; s.foot0[a]=fr([0,0,-1],y)
    def resolve(s,k):
        k=dict(k)
        if s.beast: k.update(k.pop('beast',{}))
        k.pop('beast',None); r=dict(s.idle)
        for n in('torso','head','shrug','curl','curl2','tail'):
            if n in k: r[n]=np.array(k[n],float)
        if 'tailw' in k: # angles from straight down to straight back in the world, and sideways bend for each part
            w=k['tailw']; b=list(w[4:])+[0]*4; r['tail']=np.array(sum(([w[i],b[i]] for i in range(4)),[]),float)
        if 'pos' in k: r['pos']=np.array(k['pos'],float)
        if 'dpos' in k: r['pos']=s.idle['pos']+k['dpos']
        if 'root' in k: r['root']=E(k['root'])
        # chest frame for hands given relative to the chest
        chest=r['root']@E(r['torso']); W=s.fk_spine(r)
        o=W['Bip01 Spine2'][1]; o0=s.W0['Bip01 Spine2'][1]
        for a in 'LR':
            if a+'F' in k:
                p,x,y,pole=k[a+'F']; R=fr(x,y); p=np.array(p,float); r[a+'Fk']=nz(pole)
                if s.beast:
                    f=max(0,-R[2,0]); f=f*f*(3-2*f); z=s.foot0[a].T@s.W0['Bip01 %s Foot'%a][0]
                    r[a+'Fr']=R@slerp(np.eye(3),z,f) ; r[a+'T']=R@s.foot0[a].T@s.W0['Bip01 %s Toe0'%a][0]; p=p+[0,0,10.1*f]
                else: r[a+'Fr']=R
                r[a+'Fp']=p
            if a+'H' in k:
                h=k[a+'H']; p,x,y,pole=[np.array(q,float) for q in h[:4]]; R=fr(x,y)
                if len(h)>4 and h[4]=='c': # relative to the chest: x right, y forward, z up from the base of the neck
                    p=W['Bip01 Neck'][1]+chest@p; R=chest@R; pole=chest@pole
                r[a+'Hp']=p; r[a+'Hr']=R; r[a+'Hk']=nz(pole)
        return r
    def fk_spine(s,r):
        W={}; W0=s.W0; L0=s.L0; D=r['root']; t=r['torso']; h=r['head']
        W[s.sk.par['Bip01']]=(np.eye(3),np.zeros(3))
        W['Bip01']=(D@W0['Bip01'][0],np.array(r['pos'],float))
        def put(n,DD): p=s.sk.par[n]; R,T=W[p]; W[n]=(DD@W0[n][0],R@L0[n][1]+T)
        put('Bip01 Pelvis',D); put('Bip01 Spine',D); put('Bip01 Spine1',D@E(t*.5)); C=D@E(t); put('Bip01 Spine2',C)
        put('Bip01 Neck',C@E(h*.4)); put('Bip01 Head',C@E(h))
        # the clavicles hang on the neck but follow the chest
        for a,sg,u in(('L',1,0),('R',-1,1)): put('Bip01 %s Clavicle'%a,C@Ry(sg*r['shrug'][u]))
        return W
    def ik(s,A,T,l1,l2,pole):
        d=T-A; n=np.linalg.norm(d); m=min(n,(l1+l2)*.998); u=d/n; T=A+u*m
        c=(l1*l1+m*m-l2*l2)/(2*l1*m); c=np.clip(c,-1,1); p=nz(pole-u*(pole@u)); B=A+u*l1*c+p*l1*np.sqrt(1-c*c)
        h=nz(np.cross(u,p)); x1=nz(B-A); x2=nz(T-B)
        s.short=max(s.short,n-m)
        return np.stack([x1,np.cross(h,x1),h],1),B,np.stack([x2,np.cross(h,x2),h],1),T
    def solve(s,r):
        s.short=0; W=s.fk_spine(r); L0=s.L0
        for a in 'LR':
            for n,(j,k,e) in {'F':('Thigh','Calf','Foot'),'H':('UpperArm','Forearm','Hand')}.items():
                J,K,En=['Bip01 %s %s'%(a,q) for q in(j,k,e)]; PR,PT=W[s.sk.par[J]]; A=PR@L0[J][1]+PT
                R1,B,R2,C=s.ik(A,r[a+n+'p'],np.linalg.norm(L0[K][1]),np.linalg.norm(L0[En][1]),r[a+n+'k'])
                W[J]=(R1,A);W[K]=(R2,B);W[En]=(r[a+n+'r'],C)
        L={}
        for n in s.sk.names:
            if n in W: p=s.sk.par[n]; L[n]=W[p][0].T@W[n][0]
            else: L[n]=L0[n][0]
        for u,a in enumerate('LR'):
            for i,f in enumerate(FING):
                b='Bip01 %s %s'%(a,f); q=r['curl'][u]; fist=np.clip((q-20)/40,0,1)
                L[b]=L0[b][0]@Rz(q*(.45+.35*fist if i<2 else 1)+(r['curl2'][u] if i>3 else 0))
                if i==0: L[b]=Ry((-45 if a=='L' else 45)*fist)@L[b] # the thumb goes over the fingers
            if s.beast: L['Bip01 %s Toe0'%a]=r[a+'Fr'].T@r[a+'T']
        if s.beast:
            p,az='Bip01 Pelvis',0; p=W['Bip01 Pelvis'][0]
            for i,n in enumerate(['Bip01 Tail','Bip01 Tail1','Bip01 Tail2','Bip01 Tail3']):
                az+=r['tail'][2*i+1]; q=rad(az); v=rad(r['tail'][2*i]); X=np.array([np.sin(q)*np.sin(v),-np.cos(q)*np.sin(v),-np.cos(v)]); Z=-np.array([np.cos(q),np.sin(q),0]); M=np.stack([X,np.cross(Z,X),Z],1); L[n]=p.T@M; p=M
        # Bip01 only moves up and down: the game turns its sideways movement into walking. The pelvis under it takes that part.
        b=W['Bip01'][1]; b0=s.W0['Bip01'][1]; s.B=np.array([b0[0],b0[1],b[2]]); s.P=W['Bip01 Pelvis'][1]; s.P=W['Bip01'][0].T@(s.P-s.B)
        return L
    def full(s,L):
        X={n:[a,b] for n,(a,b) in s.L0.items()}
        for n in L: X[n]=[L[n],s.L0[n][1]]
        X['Bip01'][1]=s.B; X['Bip01 Pelvis'][1]=s.P; return s.sk.world(X)
def ease(f,m):
    if m=='lin': return f
    if m=='in': return f*f
    if m=='out': return 1-(1-f)*(1-f)
    return f*f*(3-2*f)
def mix(a,b,f):
    o={}
    for n in a:
        o[n]=slerp(a[n],b[n],f) if a[n].ndim==2 else a[n]*(1-f)+b[n]*f
    return o
LAG={'pos':0,'root':0,'torso':.4,'head':.7,'H':1,'F':0}
class Clip:
    """keys: (time, pose dict[, ease into it]). loop=(start,stop) or None. wob: function(t)->dict of additions"""
    def __init__(s,name,keys,loop=None,lag=.08,wob=None): s.name=name; s.keys=keys; s.loop=loop; s.lag=lag; s.wob=wob; s.len=keys[-1][0]
    def bake(s,rig): return [(k[0],rig.resolve(k[1]),k[2] if len(k)>2 else 's') for k in s.keys]
    def pose(s,bk,t):
        def at(t):
            t=min(max(t,0),s.len)
            for (a,p,_),(b,q,m) in zip(bk,bk[1:]):
                if t<=b: return mix(p,q,ease((t-a)/(b-a),m))
            return bk[-1][1]
        e=min(1,(s.len-t)/.3,t/.3) if s.len>t else 0
        if s.lag==0: r=at(t)
        else:
            c={l:at(t-l*s.lag*max(e,0)) for l in(0,.4,.7,1)}; r={}
            for n in c[0]: r[n]=c[.4 if n=='torso' else .7 if n in('head','tail') else 1 if n[1:2]=='H' or n in('curl','curl2','shrug') else 0][n]
        if s.wob:
            for n,v in s.wob(t).items():
                if n=='rootE': r['root']=E(v)@r['root']
                else: r[n]=r[n]+np.array(v,float)
        return r
