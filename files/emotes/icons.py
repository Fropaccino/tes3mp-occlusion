"""The pictures on the emote wheel: a small figure in the pose of each emote, drawn as simple shapes.
MORROWIND_BSA=".../Morrowind.bsa" python3 icons.py <folder>   writes one <emote>.png each
"""
import sys
from emotes import *
from PIL import Image,ImageDraw,ImageFilter
SIZE=96; SS=6
# emote: (seconds into it, the side it's seen from (0 front, 90 its right), how much from the top of the figure (0 = all of it))
ALL={
 'mtwave':(.72,0,66),'mtbow':(1.6,75,0),'mtcheer':(1.42,10,76),'mtclap':(.98,50,62),'mtdance':(.97,15,0),'mtlaugh':(2.4,75,66),
 'mtpoint':(2.,70,66),'mtsit':(5.,25,0),'mtchair':(5.,65,0),'mtrelax':(5.,75,0),'mtlie':(6.,80,0),'mtkneel':(5.,60,0),
 'mtpray':(5.,75,0),'mtarms':(5.,15,62),'mtsalute':(1.2,20,62),'mtshrug':(1.,0,62),'mtfacepalm':(.8,25,62),'mtpushups':(2.4,80,0),
 'idle2':(9.,20,0),'idle3':(32.6,-20,62),'idle4':(38.,20,62),'idle5':(42.8,20,62),'idle6':(51.6,20,62),'idle7':(67.5,30,62),'idle8':(73.5,20,62),'idle9':(77.8,20,66)}
# the idles that look different for women, and for Khajiit and Argonians
FEMALE={'idle4':(3.3,20,66),'idle5':(7.2,0,66)}
BEAST={'idle2':(5.2,-35,62),'idle6':(26.3,10,66),'idle9':(45.4,20,66)}
LIGHT,DARK=np.array([250,226,172.]),np.array([176,134,74.])
# the ones by dubiousNPC, from their file (dubious.py). A 'f' at the end also draws the thumb and first finger
DUBIOUS={'mtdwave':(.75,10,70),'mtdhello':(.9,20,66),'mtdtiphat':(.95,25,62),'mtdsalute':(.95,20,62),'mtdrespect':(1.0,35,62),
 'mtdbow':(1.6,70,0),'mtddeepbow':(1.55,85,0),'mtdflourish':(1.75,70,0),'mtdcurtsy':(1.75,40,0),
 'mtdshrug':(.95,5,66),'mtdthumbsup':(1.1,55,62,'f'),'mtdgo':(.95,15,66,'f'),'mtdexplain':(.9,60,62,'f'),'mtdscold':(1.5,-25,66,'f'),
 'mtddismiss':(1.0,40,66),'mtdno':(.75,55,62),'mtdenough':(.85,10,66),'mtdsigh':(.95,15,66),'mtdfacepalm':(.95,45,66),'mtdheadshake':(1.6,20,66),'mtddespair':(1.2,20,62)}
def figure(W,yaw,crop,fingers=''):
    a=np.radians(180+yaw); c,s=np.cos(a),np.sin(a); t=np.radians(6)
    V=np.array([[1,0,0],[0,np.cos(t),-np.sin(t)],[0,np.sin(t),np.cos(t)]])@np.array([[c,-s,0],[s,c,0],[0,0,1]])
    J=lambda n:V@W['Bip01 '+n][1]
    on=lambda n,p:V@(W['Bip01 '+n][0]@np.array(p,float)+W['Bip01 '+n][1])
    parts=[]   # (depth, [(point, radius)...]) each part is the hull of its circles
    def part(*q,depth=0): parts.append((np.mean([p[1] for p,_ in q])+depth,[((p[0],p[2]),r) for p,r in q]))
    for a in 'LR':
        th,ca,fo=J(a+' Thigh'),J(a+' Calf'),J(a+' Foot')
        toe=V@(W['Bip01 %s Foot'%a][1]+W['Bip01 %s Foot'%a][0]@np.array([4.,11.,0]))
        part((th,8.2),(ca,5.6)); part((ca,5.4),(fo,3.7)); part((fo,3.7),(toe,3.0))
        ua,fa,ha=J(a+' UpperArm'),J(a+' Forearm'),J(a+' Hand'); tip=on(a+' Hand',(7.5,0,0))
        part((ua,5.8),(fa,4.3),depth=-1); part((fa,4.2),(ha,3.1),depth=-2); part((ha,3.2),(tip,3.0),depth=-2.5)
        if fingers and a=='R':
            for f,l,r in(('Finger0',6.,1.5),('Finger1',8.,1.4)):
                q=W['Bip01 R '+f]; q1=W['Bip01 R %s1'%f]; end=V@(q1[1]+q1[0]@np.array([l*.55,0,0])); part((V@q[1],r),(V@q1[1],r),(end,r),depth=-2.7)
    ch=[V@(W['Bip01 Spine2'][1]*.35+W['Bip01 %s UpperArm'%a][1]*.65) for a in 'LR']; pe=[J(a+' Thigh') for a in 'LR']; mid=J('Spine1')
    part((ch[0],7.5),(ch[1],7.5),(mid,9)); part((mid,9),(pe[0],8.2),(pe[1],8.2))
    he=J('Head'); up=V@(W['Bip01 Head'][0]@np.array([1.,0,0])); part((J('Neck'),4.),(he+up*2,4.2)); part((he+up*4,6.6),(he+up*8.5,7.0),depth=-.5)
    parts.sort(key=lambda p:-p[0])
    P=np.concatenate([[(x-r,y-r),(x+r,y+r)] for _,q in parts for (x,y),r in q]); lo,hi=P.min(0),P.max(0)
    if crop: h=max(crop,hi[0]-lo[0]+2); mx=(lo[0]+hi[0])/2; my=hi[1]-h/2+1
    else: h=max((hi-lo).max(),84)+3; mx,my=(lo+hi)/2
    n=SIZE*SS; k=n/h*.93; at=lambda p:(n/2+(p[0]-mx)*k,n/2-(p[1]-my)*k)
    def hull(d,q,grow,fill):
        q=[(np.array(at(p)),r*k+grow) for p,r in q]; pts=[]
        for c0,r in q: pts+=[tuple(c0+r*np.array([np.cos(u),np.sin(u)])) for u in np.linspace(0,TP,40,endpoint=False)]
        d.polygon(convex(pts),fill=fill)
    im=Image.new('L',(n,n)); near=[p[0] for p in parts]; span=max(near[0]-near[-1],1)
    shade=np.zeros((n,n),np.float32); mask=Image.new('L',(n,n))
    for z,q in parts:
        d=ImageDraw.Draw(mask); hull(d,q,1.5*SS,0); hull(d,q,0,255)          # a gap around what is in front
        m=Image.new('L',(n,n)); hull(ImageDraw.Draw(m),q,0,255); shade[np.asarray(m)>0]=.45+.55*(near[0]-z)/span
    m=np.asarray(mask,np.float32)/255
    g=np.linspace(1.08,.86,n,dtype=np.float32)[:,None]
    rgb=np.clip((DARK+(LIGHT-DARK)*np.clip(shade,0,1)[...,None])*g[...,None],0,255)
    small=lambda v:np.asarray(Image.fromarray(v.astype(np.float32),'F').resize((SIZE,SIZE),Image.BOX))
    cov=small(m); col=np.stack([small(rgb[...,i]*m) for i in range(3)],-1)
    edge=np.asarray(Image.fromarray((np.clip(cov*1.6,0,1)*255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.2)),np.float32)/255*.8
    al=np.maximum(cov,edge); out=np.dstack([col/np.maximum(al,1e-3)[...,None],al*255])
    if crop:                                                                   # fades out at the bottom instead of a hard cut
        out[...,3]*=np.clip((SIZE-1-np.arange(SIZE))/14.,0,1)[:,None]
    return Image.fromarray(np.clip(out,0,255).astype(np.uint8),'RGBA')
def convex(p):
    p=sorted(set(p)); out=[]
    for seq in(p,p[::-1]):
        h=[]
        for q in seq:
            while len(h)>1 and (h[-1][0]-h[-2][0])*(q[1]-h[-2][1])-(h[-1][1]-h[-2][1])*(q[0]-h[-2][0])<=0: h.pop()
            h.append(q)
        out+=h[:-1]
    return out
def idle(sk,t,yaw,crop,fingers=''): return figure(sk.world(sk.at(t)),yaw,crop,fingers)
def draw(rig,name,t,yaw,crop):
    if name not in C: return idle(rig.sk,t,yaw,crop)
    c=C[name]; return figure(rig.full(rig.solve(c.pose(c.bake(rig),t))),yaw,crop)
if __name__=='__main__':
    import os
    rig=Rig(False); os.makedirs(sys.argv[1],exist_ok=True)
    for n,q in ALL.items(): draw(rig,n,*q).save(sys.argv[1]+'/'+n+'.png')
    here=os.path.dirname(os.path.abspath(__file__)); kf=Nif(open(here+'/../vfs/animations/xbase_anim/mt_emotes_dubious.kf','rb').read())
    sk=Skel('xbase_anim.nif',kf); start={k.split(':')[0].lower():t for t,k in sk.keys if k.endswith('Start')}
    for n,q in DUBIOUS.items(): idle(sk,start[n]+q[0],*q[1:]).save(sys.argv[1]+'/'+n+'.png')
    for q,sk in((FEMALE,Skel('xbase_anim_female.nif','xbase_anim_female.kf')),(BEAST,Rig(True).sk)):
        for n,v in q.items(): idle(sk,*v).save(sys.argv[1]+'/'+n+('_female' if q is FEMALE else '_beast')+'.png')
