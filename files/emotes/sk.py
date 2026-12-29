from nif import *
np.set_printoptions(precision=2,suppress=True)
def q2m(q): # wxyz
    w,x,y,z=np.asarray(q,float)/np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
class Skel:
    def __init__(s,nif,kf,t=0.0):
        n=load(nif); s.par={}; s.L={}; s.order=[]
        def walk(i,p):
            o=n.r[i]
            if o.t!='NiNode': return
            s.par[o.name]=p; s.order.append(o.name); s.L[o.name]=[o.R.copy(),o.T.copy()]
            for c in o.ch:
                if c>=0: walk(c,o.name)
        walk(n.roots[0],None)
        s.rest={k:[a.copy(),b.copy()] for k,(a,b) in s.L.items()}
        k=kf if isinstance(kf,Nif) else load(kf); names=[r.s for r in k.r if r.t=='NiStringExtraData']; cs=[r for r in k.r if r.t=='NiKeyframeController']; s.kf=dict((a,k.r[c.data]) for a,c in zip(names,cs))
        s.names=names; s.keys=[r for r in k.r if r.t=='NiTextKeyExtraData'][0].k
        s.L=s.at(t)
    def at(s,t):
        L={k:[a.copy(),b.copy()] for k,(a,b) in s.rest.items()}
        for n,d in s.kf.items():
            if n not in L: continue
            if d.rot is not None:
                a=d.rot[1]; i=min(max(np.searchsorted(a[:,0],t+1e-4)-1,0),len(a)-1); j=min(i+1,len(a)-1); f=0 if i==j else np.clip((t-a[i,0])/(a[j,0]-a[i,0]),0,1)
                q0=a[i,1:5];q1=a[j,1:5]; q1=q1 if q0@q1>=0 else -q1; L[n][0]=q2m(q0*(1-f)+q1*f)
            if d.tr is not None:
                a=d.tr[1]; L[n][1]=np.array([np.interp(t,a[:,0],a[:,1+c]) for c in range(3)])
        return L
    def world(s,L=None):
        L=L or s.L; W={}
        for n in s.order:
            R,T=L[n]; p=s.par[n]
            W[n]=(R,T) if p is None else (W[p][0]@R, W[p][0]@T+W[p][1])
        return W
