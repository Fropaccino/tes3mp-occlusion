import sys
from view import *; from emotes import *
# preview.py out.png clip bodies times yaws
out,name,bod,ts,ys=sys.argv[1:6]; sc=float(sys.argv[6]) if len(sys.argv)>6 else 2.2; ims=[]
R={'h':None,'f':None,'a':None}
for b in bod:
    r=Rig(b=='a'); B={'h':H,'f':F,'a':A}[b](); c=C[name]; k=c.bake(r)
    for y in ys.split(','):
        for t in ts.split(','):
            L=r.solve(c.pose(k,float(t))); P=B.tris(r.full(L)); im=render(P,float(y),sc=sc); ImageDraw.Draw(im).text((4,4),'%s %s t%s y%s short%.1f minz%.1f'%(name,b,t,y,r.short,P[:,:,2].min())); ims.append(im)
sheet(ims,len(ts.split(','))).save(out)
