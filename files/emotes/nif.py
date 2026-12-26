import struct, numpy as np
class R: pass
class Nif:
    def __init__(s,b):
        s.b=b; s.p=b.index(b'\n')+1; assert s.u32()==0x04000002; n=s.u32(); s.r=[]
        for i in range(n):
            t=s.st(); o=R(); o.t=t; o.i=i; getattr(s,t)(o); s.r.append(o)
        s.roots=[s.i32() for _ in range(s.u32())]
    def f(s,fmt):
        v=struct.unpack_from('<'+fmt,s.b,s.p); s.p+=struct.calcsize('<'+fmt); return v
    def u32(s): return s.f('I')[0]
    def i32(s): return s.f('i')[0]
    def u16(s): return s.f('H')[0]
    def fl(s): return s.f('f')[0]
    def arr(s,n,dt='<f4'):
        a=np.frombuffer(s.b,dt,n,s.p); s.p+=a.nbytes; return a
    def st(s): n=s.u32(); v=s.b[s.p:s.p+n].decode('latin1'); s.p+=n; return v
    def refs(s): return [s.i32() for _ in range(s.u32())]
    def net(s,o): o.name=s.st(); o.extra=s.i32(); o.ctrl=s.i32()
    def av(s,o):
        s.net(o); o.flags=s.u16(); o.T=s.arr(3).astype(float); o.R=s.arr(9).reshape(3,3).astype(float); o.S=s.fl(); s.arr(3); o.props=s.refs()
        if s.u32(): s.u32(); s.arr(15)
    def NiNode(s,o): s.av(o); o.ch=s.refs(); s.refs()
    RootCollisionNode=NiBSAnimationNode=NiBSParticleNode=NiNode
    def NiTriShape(s,o): s.av(o); o.data=s.i32(); o.skin=s.i32()
    def NiTriShapeData(s,o):
        n=s.u16(); o.v=s.arr(3*n).reshape(-1,3) if s.u32() else None
        if s.u32(): s.arr(3*n)
        s.arr(4)
        if s.u32(): s.arr(4*n)
        k=s.u16()&0x3f; h=s.u32(); s.arr(2*n*k)
        m=s.u16(); s.u32(); o.tri=s.arr(3*m,'<u2').reshape(-1,3)
        for _ in range(s.u16()): s.arr(s.u16(),'<u2')
    def NiSkinInstance(s,o): o.data=s.i32(); o.root=s.i32(); o.bones=s.refs()
    def NiSkinData(s,o):
        o.R=s.arr(9).reshape(3,3); o.T=s.arr(3); o.S=s.fl(); n=s.u32(); s.i32(); o.b=[]
        for _ in range(n):
            Rm=s.arr(9).reshape(3,3); T=s.arr(3); S=s.fl(); s.arr(4); m=s.u16(); a=s.arr(m,np.dtype([('i','<u2'),('w','<f4')])); o.b.append((Rm,T,S,a))
    def NiKeyframeController(s,o): o.next=s.i32(); o.flags=s.u16(); o.v=s.f('ffff'); o.target=s.i32(); o.data=s.i32()
    def NiGeomMorpherController(s,o): o.next=s.i32(); s.u16(); s.f('ffff'); s.i32(); s.i32(); s.f('B')
    def NiMorphData(s,o):
        n=s.u32(); v=s.u32(); s.f('B')
        for _ in range(n):
            k=s.u32(); t=s.u32(); s.arr(k*{0:2,1:2,2:4,3:5,5:2}[t]); s.arr(3*v)
    def keys(s,o,d,quat=False):
        n=s.u32()
        if not n: return None
        t=s.u32()
        if quat and t==4:
            s.fl(); return ('xyz',[s.keys(o,1) for _ in range(3)])
        w=d if quat or t in(1,5) else {2:d*3,3:d+3}[t]
        if quat and t==3: w=d+3
        a=s.arr(n*(w+1)).reshape(n,w+1); return (t,a)
    def NiKeyframeData(s,o): o.rot=s.keys(o,4,True); o.tr=s.keys(o,3); o.sc=s.keys(o,1)
    def NiStringExtraData(s,o): o.next=s.i32(); s.u32(); o.s=s.st()
    def NiTextKeyExtraData(s,o): o.next=s.i32(); s.u32(); o.k=[(s.fl(),s.st()) for _ in range(s.u32())]
    def NiVertWeightsExtraData(s,o): o.next=s.i32(); s.u32(); s.arr(s.u16())
    NiSequenceStreamHelper=net
    def NiMaterialProperty(s,o): s.net(o); s.u16(); s.arr(14)
    def NiVertexColorProperty(s,o): s.net(o); s.u16(); s.f('II')
    def NiZBufferProperty(s,o): s.net(o); s.u16()
    NiSpecularProperty=NiDitherProperty=NiShadeProperty=NiWireframeProperty=NiZBufferProperty
    def NiAlphaProperty(s,o): s.net(o); s.u16(); s.f('B')
    def NiSourceTexture(s,o):
        s.net(o)
        if s.f('B')[0]: o.file=s.st()
        else:
            s.f('B'); s.i32()
        s.f('III'); s.f('B')
    def NiTexturingProperty(s,o):
        s.net(o); s.u16(); s.u32()
        for i in range(s.u32()):
            if s.u32():
                s.i32(); s.f('III'); s.f('hhH')
                if i==5: s.arr(6)
import os
_bsa=None
def load(n):
    global _bsa
    from bsa import BSA
    if _bsa is None: _bsa=BSA(os.environ['MORROWIND_BSA'])
    k=[x for x in ('meshes\\'+n,'meshes\\b\\'+n) if x in _bsa.d][0]
    return Nif(_bsa.get(k))
