"""The weed of the game's own 32x26 picture as a 3D plant -> src/port/weed_shape.h

Its ten leaves were traced from the picture, each a rib with a left and a right edge, in dots of the picture (0,0 = its
left top corner). From these come the length, the bend and the width of every leaf; the teeth of the edges are new. The
farm's camera never turns, so each point gets the depth its leaf has there, and the height that brings it back to the
same dot: the plant has the shape and size of the picture.
usage: weed_shape.py <picture.raw> <check.png>     (32x26 dots of 15 bits, 0 = hole)
"""
import struct,sys,math
import numpy as np
from PIL import Image
DOT=11.6; UP,BACK=0.898,0.449        # world units of a dot; how much of a height, of a way back, one sees
ROOT=(15.7,18.0)                      # where it grows out of the ground
# name, order (0 = in front), depth at foot and tip (+ = behind), rib, left edge, right edge; both edges from foot to tip
L=[
('back', 8,(12,125),[(16.3,12.0),(16.7,7.5),(17.7,4.3),(19.4,.7)],
 [(15.0,10.8),(14.3,9.2),(14.0,7.6),(15.0,6.2),(14.5,4.6),(15.3,3.6),(14.8,2.0),(16.6,1.9),(16.9,1.0),(18.2,1.1)],
 [(18.0,10.4),(17.9,8.8),(19.1,7.7),(18.9,6.2),(20.2,5.3),(19.9,4.2),(21.2,3.4),(20.7,2.4),(21.1,1.2)]),
('back left', 9,(10,125),[(16.0,11.4),(12.6,5.9),(9.6,3.6),(4.9,2.1)],
 [(13.2,9.2),(12.2,7.5),(10.0,7.0),(10.4,5.9),(8.8,5.4),(9.1,4.3),(6.9,3.9),(7.1,3.1)],
 [(15.6,8.2),(15.0,6.3),(14.2,5.6),(14.1,4.0),(12.9,3.9),(13.0,2.9),(11.2,2.8),(10.9,1.8),(8.4,2.2)]),
('left', 5,(6,35),[(16.1,11.3),(10.5,9.8),(5.4,10.0),(.9,11.8)],
 [(14.6,12.1),(12.8,11.9),(11.2,12.3),(9.4,11.8),(8.0,12.3),(6.2,11.8),(4.6,12.2),(2.8,11.8)],
 [(14.4,9.0),(13.0,8.0),(11.2,7.9),(10.6,6.9),(8.8,7.4),(6.9,6.8),(6.6,7.8),(4.0,7.8),(4.2,8.7),(2.8,8.9),(2.7,9.9),(1.5,10.3)]),
('front left', 6,(-2,-66),[(15.8,11.8),(9.6,13.9),(5.2,16.0),(1.0,19.0)],
 [(13.0,14.6),(11.2,15.0),(10.9,16.4),(9.9,16.6),(9.9,18.1),(8.6,18.0),(8.4,19.1),(7.0,18.6),(6.3,20.2),(5.2,21.0),(4.8,18.4),(3.2,18.2),(2.2,18.5)],
 [(12.4,11.8),(10.6,11.7),(8.8,12.1),(7.0,11.7),(4.9,12.0),(5.2,13.5),(3.0,13.9),(3.3,14.8),(1.9,15.1),(2.2,16.4),(.9,17.0)]),
('front', 3,(-8,-160),[(16.0,12.0),(13.4,17.6),(12.7,21.3),(11.5,25.1)],
 [(13.0,14.8),(11.9,16.6),(9.9,17.8),(10.5,19.3),(9.8,20.8),(10.4,21.7),(9.8,23.0),(10.9,23.3),(10.8,24.6)],
 [(15.6,15.2),(15.0,17.2),(15.2,18.5),(16.3,19.0),(15.6,20.3),(16.2,21.8),(14.9,21.9),(15.1,23.0),(13.9,23.1),(13.9,24.1),(12.3,24.3)]),
('front right', 1,(-14,-140),[(16.9,11.5),(18.1,15.6),(19.2,19.2),(20.6,23.2)],
 [(16.0,13.0),(14.9,14.6),(15.1,15.7),(13.9,17.2),(15.0,18.0),(14.9,19.6),(16.3,19.4),(16.2,21.0),(17.8,20.7),(17.9,22.1),(19.0,21.9),(19.2,23.1)],
 [(19.0,12.6),(20.8,13.0),(20.7,14.0),(22.1,14.3),(21.5,15.6),(22.2,16.8),(21.5,17.6),(22.1,18.9),(20.9,19.6),(21.2,21.2),(20.8,21.9),(21.1,23.0)]),
('low right', 4,(-6,-118),[(18.0,11.9),(23.0,15.6),(24.6,19.2),(26.6,23.2)],
 [(20.4,14.2),(21.6,15.8),(21.3,17.4),(22.0,18.5),(21.2,20.0),(22.2,20.1),(22.1,21.1),(23.8,20.9),(24.1,22.1),(25.0,22.0),(25.2,23.1)],
 [(22.2,12.8),(24.6,13.2),(24.6,14.4),(25.9,14.7),(25.3,15.9),(26.1,16.9),(25.8,17.7),(27.2,18.2),(26.7,19.6),(27.2,20.9),(26.8,21.8),(27.2,23.0)]),
('right', 2,(-4,-24),[(16.6,11.5),(22.4,11.8),(27.0,13.2),(30.9,16.0)],
 [(18.8,9.8),(20.6,10.2),(22.4,9.8),(24.1,10.0),(24.3,10.9),(26.9,10.8),(27.2,11.9),(29.0,11.9),(29.2,12.9),(31.0,13.0),(30.9,14.4)],
 [(18.6,12.8),(20.4,12.7),(22.2,13.3),(24.0,12.9),(25.0,14.2),(26.4,14.0),(26.6,15.1),(28.2,14.9),(28.1,16.0),(29.6,15.9)]),
('back right', 7,(8,95),[(16.4,11.6),(21.0,7.6),(25.0,6.4),(31.1,6.9)],
 [(17.9,8.4),(19.0,7.6),(19.1,6.0),(21.0,6.0),(21.0,4.9),(22.9,5.1),(23.1,3.9),(26.0,4.0),(26.3,5.0),(29.0,4.9),(29.1,5.9)],
 [(19.0,10.8),(21.0,10.0),(22.9,10.4),(24.9,9.8),(24.8,9.0),(26.1,8.9),(26.0,7.4),(28.0,7.3)]),
('heart', 0,(-22,-52),[(16.7,11.2),(14.4,12.6),(12.7,14.2),(11.6,16.2)],
 [(16.4,12.6),(15.2,13.0),(15.0,14.1),(13.9,14.0),(14.0,15.1),(12.9,15.2),(12.8,16.1)],
 [(15.0,11.4),(13.6,11.8),(12.4,11.9),(12.2,12.7),(11.0,12.8),(11.2,14.2),(10.8,15.2)]),
]
def rd(f): return np.array([[(c&31)*255/31,(c>>5&31)*255/31,(c>>10&31)*255/31,c!=0] for c in struct.unpack('<832H',open(f,'rb').read())]).reshape(26,32,4)
green=rd(sys.argv[1]); solid=green[:,:,3]>0
def curve(p,n):         # through all the points
    p=np.array(p,float); q=np.vstack([2*p[0]-p[1],p,2*p[-1]-p[-2]]); o=[]
    for i in range(len(p)-1):
        for k in range(n):
            t=k/n; a,b,c,d=q[i:i+4]; o.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return np.array(o+[p[-1]])
def model(leaf):        # rows of (x, y, t, across): per side from the foot to the tip, edge + how far along the rib
    name,order,(g0,g1),rib,le,re=leaf; R=curve(rib,24); s=np.r_[0,np.cumsum(np.hypot(*np.diff(R,axis=0).T))]; s/=s[-1]
    at=lambda t:np.array([np.interp(t,s,R[:,0]),np.interp(t,s,R[:,1])]); out=[]
    dirs=np.gradient(R,axis=0); length=np.hypot(*np.diff(R,axis=0).T).sum()
    def normal(t,side):
        d=np.array([np.interp(t,s,dirs[:,0]),np.interp(t,s,dirs[:,1])]); d/=np.hypot(*d); return np.array([d[1],-d[0]])*(-side),d
    for side,e in((-1,le),(1,re)):
        # how wide it is there: smooth, through the outer points of the traced edge
        e=np.array(e,float); T=np.array([s[np.argmin(np.hypot(*(R-p).T))] for p in e]); D=np.array([np.hypot(*(R-p).T).min() for p in e]); q=np.linspace(0,1,101); w=[]
        if np.dot(e[len(e)//2]-at(T[len(e)//2]),normal(T[len(e)//2],side)[0])<0: flip=-1
        else: flip=1
        for t in q:
            g=np.exp(-(T-t)**2/(2*.10**2))*np.exp(D*.5); w.append((g*D).sum()/(g.sum()+1e-9))
        w=np.array(w)*np.clip((1-q)/.32,0,1)**.7; near=np.clip((.66-q)/.30,0,1); near=near*near*(3-2*near); w=np.maximum(w,near*np.minimum(q*length*.50+.35,4.2)) if name!='heart' else w*np.clip(q/.17+.16,0,1)     # in the middle they are one: each reaches under the next
        n=max(5,round(length/2.0)); P=[np.array(rib[0],float)]; Q=[0.]
        for i in range(n):                   # each tooth: out of the notch, over a round back, to a point that looks to the tip
            for f,k,lean in((.0,1.03,0),(.30,1.10,.03),(.55,1.14,.08),(.80,1.17,.20)):
                t=.05+(i+f)*.92/n; m,d=normal(t,side); wd=np.interp(t,q,w); c=min(1,max(0,(t-.36)/.24)); P.append(at(t)+m*flip*wd*(1.08+(k-1.08)*c)+d*lean*c); Q.append(t)
        P.append(np.array(rib[-1],float)); Q.append(1.); out.append((side,np.array(P),np.array(Q)))
    def place(x,y,t,a=0):
        r=at(t); g=(g0+(g1-g0)*t**.8)-.5*(y-r[1])*DOT/BACK*(.3 if name in('front','front right','low right','back','heart') else 1)
        g+=-9*math.sin(math.pi*min(abs(a),1)**.8)*min(1,6*t)*min(1,4*(1-t))+3      # each half is a little round, the rib lies in a fold
        h=((ROOT[1]-y)*DOT-g*BACK)/UP; return ((x-ROOT[0])*DOT,h,g)
    return name,order,out,at,place
M=[model(l) for l in L]
# triangles: corners (x,y,t,across,leaf)
tri=[]
for li,(name,order,sides,at,place) in enumerate(M):
    for side,P,Q in sides:
        for i in range(len(P)-1):
            for a0,a1 in((0,.34),(.34,.68),(.68,1)):
                c=lambda k,a:(*(at(Q[k])*(1-a)+P[k]*a),Q[k],a*side,li)
                q=[c(i,a0),c(i,a1),c(i+1,a1),c(i+1,a0)]
                for t in((q[0],q[1],q[2]),(q[0],q[2],q[3])):
                    ar=(t[1][0]-t[0][0])*(t[2][1]-t[0][1])-(t[2][0]-t[0][0])*(t[1][1]-t[0][1])
                    if abs(ar)>1e-4: tri.append(t)
def world(c): return M[c[4]][4](c[0],c[1],c[2],c[3])
Z=16; W,H=32*Z,26*Z
def raster(depth):      # which leaf each point shows, with its place on the leaf
    zb=np.full((H,W),1e9); who=np.full((H,W),-1); ta=np.zeros((H,W,2))
    for t in tri:
        p=np.array([[c[0]*Z,c[1]*Z] for c in t]); x0,y0=np.maximum(np.floor(p.min(0)).astype(int),0); x1,y1=np.ceil(p.max(0)).astype(int); x1=min(x1,W);y1=min(y1,H)
        if x0>=x1 or y0>=y1: continue
        X,Y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5); d=(p[1,0]-p[0,0])*(p[2,1]-p[0,1])-(p[2,0]-p[0,0])*(p[1,1]-p[0,1])
        b=((X-p[0,0])*(p[2,1]-p[0,1])-(p[2,0]-p[0,0])*(Y-p[0,1]))/d; c=((p[1,0]-p[0,0])*(Y-p[0,1])-(X-p[0,0])*(p[1,1]-p[0,1]))/d; a=1-b-c
        z=[(lambda w:w[2]*.897-w[1]*.448)(world(q)) for q in t] if depth else [M[t[0][4]][1]+0.]*3
        zz=a*z[0]+b*z[1]+c*z[2]; S=np.s_[y0:y1,x0:x1]; ok=(a>=-1e-6)&(b>=-1e-6)&(c>=-1e-6)&(zz<zb[S])
        zb[S]=np.where(ok,zz,zb[S]); who[S]=np.where(ok,t[0][4],who[S])
        for k,j in((0,2),(1,3)): ta[S][:,:,k][ok]=(a*t[0][j]+b*t[1][j]+c*t[2][j])[ok]
    return who,ta
who,ta=raster(False); real,_=raster(True)
big=np.kron(solid,np.ones((Z,Z)))>0; print('covers', round(((who>=0)&big).sum()/((who>=0)|big).sum(),3),'depth agrees',round((who==real).mean(),3))
for i,m in enumerate(M): print('%-12s seen %.3f, right %.3f'%(m[0],(who==i).mean(),((who==i)&(real==i)).sum()/max((who==i).sum(),1)))
# where a leaf lies under another one less light comes to it
ORD=np.array([m[1] for m in M]+[99]); top=ORD[real]
def shade(li,x,y):
    o=0
    for r,k in((.6,.5),(1.3,.3),(2.2,.2)):
        X,Y=int(x*Z),int((y-.45*r)*Z); d=int(r*Z); c=top[max(Y-d,0):max(Y+d,1),max(X-d,0):max(X+d,1)]
        if c.size: o+=k*(c<ORD[li]).mean()
    return 1-min(1,1.1*o)
V=[]; I={}; idx=[]
for t in tri:
    for c in t:
        k=tuple(round(q,4) for q in c)
        if k not in I: I[k]=len(V); V.append((*world(c),c[2],c[3],c[4],shade(c[4],c[0],c[1])))
        idx.append(I[k])
print(len(V),'corners',len(idx)//3,'triangles; heights',round(min(v[1] for v in V)),round(max(v[1] for v in V)),'back',round(min(v[2] for v in V)),round(max(v[2] for v in V)))
with open('src/port/weed_shape.h','w',newline='\n') as f:
    f.write('/* made by tools/weed_shape.py: the shape of the weed of the game.\n * right, up, back; along and across the leaf in 1/1000; leaf; light that comes there in 1/1000 */\n#define WEED_LEAVES %d\nstatic const short weed_at[%d][7] = {\n'%(len(M),len(V)))
    for n,v in enumerate(V): f.write('{%d,%d,%d,%d,%d,%d,%d},'%(round(v[0]*10),round(max(v[1],2)*10),round(v[2]*10),round(v[3]*1000),round(v[4]*1000),v[5],round(v[6]*1000))+('\n' if n%8==7 else ''))
    f.write('};\nstatic const unsigned short weed_corner[%d] = {\n'%len(idx)); f.write(''.join('%d,'%q+('\n' if n%32==31 else '') for n,q in enumerate(idx))); f.write('};\n')
old=np.kron(np.where(solid[...,None],green[:,:,:3],(190,165,90)),np.ones((Z,Z,1))); e=(real!=np.roll(real,1,0))|(real!=np.roll(real,1,1)); line=old.copy(); line[e]=(255,0,0)
Image.fromarray(np.clip(np.hstack([old,line])*1.2,0,255).astype('uint8')).save(sys.argv[2])
