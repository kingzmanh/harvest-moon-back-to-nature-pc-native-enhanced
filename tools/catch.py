"""The fish he catches, as he holds them over his head -> assets/catch.hmc (same layout as pick_ups.hmc, see crops.py)

Each is traced from the game's own picture of it: the same size, bend and colours, only round, with scales, fins and an eye.
Stage 1 is the game's first picture; stage 2 the second one (the three common fish beat their tail; the others have only one).
Made in the plane of the picture (x to the right, y up, z away from the eye), then turned to where the camera sees it so.
Third number of a corner (along): how near the tail it is, 0 head .. 1 tail; the game swings it by that.
usage: catch.py [check.png [codes]]
"""
import sys,math,struct
import numpy as np
from math import sin,cos,pi
from scipy.interpolate import PchipInterpolator,CubicSpline
import crops as K
from crops import Mesh,lathe,tube,unit,SKIN,PETAL,STALK,rgb
from veg import face,done,light,way
from ore import fbm
def sm(a,b,x): x=np.clip((np.asarray(x,float)-a)/(b-a),0,1); return x*x*(3-2*x)
def mix(a,b,t): t=np.asarray(t,float)[...,None]; return np.asarray(a,float)*(1-t)+np.asarray(b,float)*t
def line(p,n):            # a smooth line through points, n of them, evenly
    p=np.asarray(p,float)
    if len(p)==1: return np.repeat(p,n,0)
    d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1)+1e-6)]; d/=d[-1]; return PchipInterpolator(d,p,axis=0)(np.linspace(0,1,n))
def scales(a,b):          # a along, b across, one scale each: 0 in its middle .. 1 at its rim, and its number
    best=np.full(a.shape,1e9); val=np.ones(a.shape); num=np.zeros(a.shape)
    for dj in (-1,0,1,2):
        j=np.floor(b)+dj; o=.5*np.mod(j,2)
        for di in (-1,0,1,2):
            i=np.floor(a-o)+di; ca=i+o; d=np.hypot((a-ca)*.92,(b-j)*.86); ok=(d<.86)&(ca<best); best=np.where(ok,ca,best); val=np.where(ok,d/.86,val); num=np.where(ok,np.mod(i*7.13+j*3.77,1),num)
    return val,num
class Body:
    """pairs: (back, belly) from the nose to the root of the tail; deep: thickness against height"""
    def __init__(s,pairs,deep=.55,nose=.5,tail=1.,nk=132,nf=62,nb=16):
        p=np.asarray(pairs,float); mid=p.mean(1); d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(mid,axis=0),axis=1))]; s.len=d[-1]; d/=d[-1]; s.up=PchipInterpolator(d,p[:,0],axis=0); s.dn=PchipInterpolator(d,p[:,1],axis=0); s.deep=deep; s.nk,s.nf,s.nb=nk,nf,nb; s.nose=nose; s.tail=tail; s.root=None
    def at(s,t,v,out=0.):    # a point on the side we see; v: -1 belly .. 1 back
        t=np.asarray(t,float); v=np.asarray(v,float); u,d=s.up(t),s.dn(t); c=(u+d)/2; a=(u-d)/2; z=-np.linalg.norm(a,axis=-1)*s.deep*np.sqrt(np.clip(1-v*v,0,1))-out; q=c+a*v[...,None]; return np.concatenate([q,z[...,None]],-1)
    def add(s,m,col,shine=.8,lump=None):
        T=np.linspace(0,1,s.nk); T=T+.0; th=np.r_[np.linspace(0,pi,s.nf),np.linspace(pi,2*pi,s.nb)[1:]]; nt=len(th); u,d=s.up(T),s.dn(T); c=(u+d)/2; a=(u-d)/2
        cap=np.ones(s.nk); e=s.nose*np.linalg.norm(a[0])/s.len+1e-6; w=np.minimum(T/(e*1.6),1); cap*=np.sqrt(np.clip(1-(1-w)**2,0,1));
        if s.tail<1: w=np.minimum((1-T)/(1-s.tail),1); cap*=np.sqrt(np.clip(1-(1-w)**2,0,1))
        C=np.concatenate([c,np.zeros((s.nk,1))],1); A=np.concatenate([a,np.zeros((s.nk,1))],1)*cap[:,None]; h=np.linalg.norm(A,axis=1)*(1-.86*sm(.80,1,T)*(s.tail==1))      # thin where the tail begins
        V=np.cos(th)[None].repeat(s.nk,0); TT=T[:,None].repeat(nt,1); W=th[None].repeat(s.nk,0); l=lump(TT,V,W) if lump else np.zeros_like(TT)
        P=C[:,None]+A[:,None]*(np.cos(th)*1)[None,:,None]*(1+l[...,None])+np.array([0,0,-1.])*(h[:,None]*s.deep*np.sin(th)[None]*(1+l))[...,None]
        X=P.reshape(-1,3); N=K.normals(X,s.nk,nt,True); o=X-np.repeat(C,nt,0); N*=np.sign((N*o).sum(1))[:,None]+1e-9; ax=unit(C[0]-C[3]); N[:nt]=ax; N[-nt:]=unit(C[-1]-C[-4])
        col_=col(TT,V,W,P); col_=mix(col_,s.root,.80*sm(.90,1,TT)) if s.root is not None else col_; col_=np.clip(col_,0,1).reshape(-1,3); Q=np.zeros((len(X),6)); Q[:,1]=SKIN; Q[:,2]=TT.ravel()*.85; Q[:,3]=np.tile(th/(2*pi),s.nk); Q[:,4]=.5; Q[:,5]=shine; m.add(X,N,col_,Q,K.grid(s.nk,nt))
FINS=[]
def fin(m,base,tip,c0,c1,edge=None,rays=9,z=(0,0),along=(.5,.5),bulge=.5,cut=.10,nu=11,nv=None,shine=.35,fill=1.,deep=None):
    """a fin: from its root (points) to its rim (points), with rays; z: how far behind the middle, at the root and at the rim"""
    nv=nv or rays*5+1; b=line(base,nv); t=line(tip,nv); x=np.linspace(0,1,nv); ray=.5+.5*np.cos(x*rays*2*pi); u=np.linspace(0,1,nu)
    deep=(1.2 if abs(z[0])<=.65 else 0) if deep is None else deep; w=b[-1]-b[0]; w=np.array([-w[1],w[0]])/(np.linalg.norm(w)+1e-9); w=w*(1 if (b.mean(0)-t.mean(0))@w>0 else -1)      # its root goes this deep into the body
    if deep: u=np.r_[-1.,-.5,u]; nu+=2
    P=np.zeros((nu,nv,3)); C=np.zeros((nu,nv,3)); FINS.append((b,b+w*deep+(b.mean(0)-b)*.38) if deep else None)
    for i,k in enumerate(u):
        g=max(-k,0.); k=max(k,0.); e=k*(1-cut*(1-ray)*k); P[i,:,:2]=b*(1-e)[:,None]+t*e[:,None]+(w*deep+(b.mean(0)-b)*.38)*g; P[i,:,2]=z[0]+(z[1]-z[0])*k-bulge*np.sin(k*pi*.5)*np.sin(x*pi)-.10*ray*(1-k); q=mix(c0,c1,sm(0,1,k)*np.ones(nv)); q=q*(.80+.34*ray)[:,None]
        if edge is not None: q=mix(q,edge,sm(.55,1,k)*np.ones(nv)*.85)
        C[i]=q
    X=P.reshape(-1,3); N=K.normals(X,nu,nv,False); N*=np.where(N[:,2]>0,-1,1)[:,None]; A=np.zeros((len(X),6)); A[:,1]=PETAL; A[:,2]=np.repeat(along[0]+(along[1]-along[0])*np.maximum(u,0),nv); A[:,3]=.5; A[:,4]=.5; A[:,5]=shine; m.add(X,N,np.clip(C,0,1).reshape(-1,3),A,K.grid(nu,nv))
def eye(m,p,r,ring,black=(.03,.03,.04),dark=None,look=(-.12,.16,-1.),pupil=.55,glint=True,flat=.55):
    n0=len(m.a); d=unit(look); n=13; nt=24; P=[];C=[];N=[]; a=unit(np.cross(d,(0,1,0))); b=np.cross(a,d); dark=dark if dark is not None else np.asarray(ring)*.45; g=np.array([-.34,.36])
    for i in range(n):
        q=i/(n-1)*pi/2*1.02
        for j in range(nt+1):
            h=2*pi*j/nt; s=sin(q); P.append(np.asarray(p)+r*(a*s*cos(h)+b*s*sin(h)+d*flat*cos(q))); N.append(unit(a*s*cos(h)+b*s*sin(h)+d*cos(q)*1.4)); k=s
            c=mix(black,ring,sm(pupil-.06,pupil+.06,k)); c=mix(c,dark,sm(.80,.97,k)*.9); C.append(c)
    P=np.array(P); A=np.zeros((len(P),6)); A[:,1]=SKIN; A[:,2]=.08; A[:,3]=.5; A[:,4]=.5; A[:,5]=1.; m.add(P,np.array(N),np.array(C),A,K.grid(n,nt+1))
    if glint:     # the light in it
        o=np.asarray(p)+r*(a*g[0]*-1+b*g[1]+d*(flat*.98+.03)); Q=[o]+[o+r*.17*(a*cos(h)+b*sin(h)) for h in np.linspace(0,2*pi,11)[:-1]]; A=np.zeros((11,6)); A[:,1]=STALK; A[:,2]=.08; A[:,3]=.5; A[:,4]=.5; m.add(np.array(Q),np.tile(d,(11,1)),np.full((11,3),1.),A,[(0,i+1,(i+1)%10+1) for i in range(10)])
def seat(m,e,r,ring,part=None,lift=1.,**kw):
    """an eye that sits in the skin: turned the way the skin faces, half sunk, a dark crease and a soft rim of skin round it"""
    from scipy.interpolate import LinearNDInterpolator
    e=np.asarray(e[:2],float); best=None
    for i in range(len(m.p)) if part is None else [part%len(m.p)]:
        d=np.linalg.norm(m.p[i][:,:2]-e,axis=1); ok=(d<max(2.6*r,1.6))&(m.n[i][:,2]<-.08*np.linalg.norm(m.n[i],axis=1))
        if best is None or ok.sum()>best[1].sum(): best=(i,ok)
    i,ok=best; P,N,C=m.p[i][ok],m.n[i][ok],m.c[i][ok]; d=np.linalg.norm(P[:,:2]-e,axis=1); w=np.exp(-(d/(.9*r))**2); N=N/(np.linalg.norm(N,axis=1)[:,None]+1e-9); n=unit((N*w[:,None]).sum(0)); n=unit(n*.75+np.array([0,0,-.25])); o=np.array([*e,(P[:,2]*w).sum()/w.sum()])
    a=unit(np.cross(n,(0,1,0))); b=np.cross(a,n); f=LinearNDInterpolator(P[:,:2],np.c_[P[:,2],C,N]); far=np.linalg.norm(P[:,None,:2]-e,axis=2)[:,0]
    def on(x,y):
        q=f(x,y); bad=np.isnan(q[...,0])
        if bad.any(): k=((P[:,0]-np.asarray(x)[bad][:,None])**2+(P[:,1]-np.asarray(y)[bad][:,None])**2).argmin(1); q[bad]=np.c_[P[k,2],C[k],N[k]]
        return q
    o[2]=on(np.array([e[0]]),np.array([e[1]]))[0,0]; ks=np.array([.84,.86,.90,.95,1.02,1.12,1.25,1.42,1.65]); up=np.array([.05,.17,.205,.20,.165*lift,.11*lift**2,.06*lift**2,.025*lift**2,-.02])*r; sh=np.array([.18,.26,.48,.80,.98,1.05,1.03,1.,1.]); nt=40; h=np.linspace(0,2*pi,nt+1); X=np.zeros((len(ks),nt+1,3)); Q=np.zeros_like(X); R=np.zeros_like(X)
    for j,k in enumerate(ks):
        lid=1-(.17*np.clip(np.sin(h),0,1)**1.5+.05*np.clip(-np.sin(h),0,1))*(1-sm(1.0,1.5,k)); c=o+r*k*lid[:,None]*(np.cos(h)[:,None]*a+np.sin(h)[:,None]*b); q=on(c[:,0],c[:,1]); c=c.copy(); t=float(sm(1.06,1.6,k)); c[:,2]=np.minimum(c[:,2],q[:,0]+.02)*(1-t)+q[:,0]*t; X[j]=c+n*up[j]; Q[j]=q[:,1:4]*sh[j]*(1-.55*(1-lift)*(1-sm(1.15,1.6,k))); R[j]=q[:,4:]
    G=K.normals(X.reshape(-1,3),len(ks),nt+1,True); G*=np.where(G[:,2]>0,-1,1)[:,None]; w=np.repeat(sm(1.05-.2*(1-lift),1.40-.38*(1-lift),ks),nt+1)[:,None]; G=G/np.linalg.norm(G,axis=1)[:,None]*(1-w)+R.reshape(-1,3)*w; A=np.zeros((X[...,0].size,6)); A[:,1]=SKIN; A[:,2]=.06; A[:,3]=.5; A[:,4]=.5; A[:,5]=.04*(1-w[:,0])+m.a[i][ok][:,5].mean()*w[:,0]
    kw.setdefault('flat',.34); n1=len(m.p); eye(m,o+n*-.05*r,r,ring,look=n,**kw); [c.__imul__((1-.42*sm(.05,.95,((q-o)@b)/r))[:,None]) for q,c in zip(m.p[n1:],m.c[n1:]) if len(q)>20]; m.a[n1][:,5]=.18; m.add(X.reshape(-1,3),G,np.clip(Q.reshape(-1,3),0,1),A,K.grid(len(ks),nt+1))
def cord(m,p,r0,r1,c0,c1,along=.05,shine=.5,k=22,n=9,what=SKIN):
    L=way(*p); n0=len(m.a); tube(m,[L(t) for t in np.linspace(0,1,k)],r0,r1,c0,c1,n=n,shine=shine,bend=0,what=what); m.a[n0][:,2]=along
def fish_skin(back,mid,flank,belly,sheen=None,sheen_at=(.25,.0,.25,.5),n=(30,11),rim=.22,gill=.24,mouth=None,spots=None,head=None,headto=.20,seam=.18,seed=1,breaks=(.80,.42,.02,-.55),dirt=.10):
    """colours from the back to the belly; sheen: a bright place (t, v, how long, how high); head: another colour for it"""
    def col(t,v,w,P):
        X=P.reshape(-1,3); f=fbm(X,.55,seed).reshape(t.shape); q=v+.16*(f-.5)
        c=mix(mix(mix(belly,flank,sm(breaks[3],breaks[2],q)),mid,sm(breaks[2],breaks[1],q)),back,sm(breaks[1],breaks[0],q))
        if head is not None: c=mix(c,mix(head,np.asarray(head)*.80,sm(.3,1,v)),(1-sm(headto*.7,headto*1.45,t+.10*v))*.92)
        if sheen is not None: g=np.exp(-((t-sheen_at[0])/sheen_at[2])**2-((v-sheen_at[1])/sheen_at[3])**2); c=mix(c,sheen,.95*g)
        d,no=scales(t*n[0],w/pi*n[1]); on=sm(gill,gill+.05,t)*(1-sm(.95,1,t)*.5)*sm(-1,-.75,v)
        c=c*(1-on*(rim*sm(.62,.98,d))+on*.13*(no-.5)+on*.10*(1-sm(.1,.6,d)))[...,None]
        c=c*(1-seam*on*np.exp(-((v-.12-.10*np.sin(t*3))/.055)**2))[...,None]           # the line along its side
        ga=gill-.052*(1-np.clip(v+.05,-1,1)**2*1.35)+.050; c=c*(1-.50*np.exp(-((t-ga)/.0085)**2)*sm(-.95,-.6,v)*(1-sm(.62,.9,v)))[...,None]; c=c*(1+.10*np.exp(-((t-ga+.022)/.012)**2)*(1-v*v))[...,None]
        c=c*(1-.18*np.exp(-((t-ga*.66)/.007)**2)*sm(-.8,-.4,v)*(1-sm(.25,.5,v)))[...,None]
        if mouth is not None: tm,vm,ln=mouth; c=c*(1-.70*np.exp(-((v-vm-1.2*(t/ln)*-.25)/.075)**2)*(1-sm(ln*.8,ln,t)))[...,None]
        if spots is not None: c=spots(c,t,v,P,f)
        return c*(1-dirt+2*dirt*f)[...,None]
    return col
# --------------------------------------------------------------------------------- the three common ones
def large(m,pose):
    back,mid,fl,be,sh=rgb('2447bd','4f7fe2','8fc3f0','93a9a2','c4fbff'); g0,g1,dk=rgb('6b7a7c','8ea5a4','454d52')
    if pose==0: b=Body([((15.4,13.2),(15.2,11.6)),((14.3,15.0),(13.6,8.8)),((11.6,16.1),(11.4,6.9)),((8,16.2),(8.4,5.3)),((4,16.8),(4.4,4.2)),((0,17.1),(.4,5.2)),((-3.9,17.8),(-3.6,8.2)),((-6.6,19.2),(-7.2,13.0)),((-8.0,21.0),(-9.8,16.6)),((-8.9,22.6),(-11.8,18.8))]); t=((-8.5,23.0),(-12.2,18.2)),((-8.8,26.1),(-10.6,23.2),(-12.2,21.2),(-15.7,21.8),(-13.3,18.2),(-12.2,17.6)); d=((-.6,16.7),(3.7,16.4)),((.2,19.2),(1.6,19.0),(2.9,17.8)); f=((-.4,5.0),(3.6,4.4)),((.6,2.2),(1.6,0),(2.5,.2),(3.4,2.6)); e=(12.0,13.4)
    else: b=Body([((15.2,9.1),(14.6,7.2)),((13.7,10.5),(13.2,5.4)),((10.4,13.0),(10.5,4.1)),((6.2,15.5),(6.8,3.3)),((2,17.1),(2.4,4.1)),((-2,17.2),(-1.4,6.0)),((-5.8,17.3),(-5.0,9.0)),((-8.6,18.1),(-7.8,12.2)),((-10.8,18.8),(-10.6,13.2))]); t=((-10.2,19.0),(-10.0,12.8)),((-13.8,22.1),(-13.4,19.2),(-13.0,15.6),(-14.9,12.2),(-14.8,10.0),(-11.6,11.6)); d=((-.2,16.6),(4.4,15.8)),((1.6,18.2),(2.6,19.2),(4.0,17.2)); f=((-.2,5.0),(3.4,3.8)),((.2,2.6),(1.2,0),(2.0,.3),(3.0,3.0)); e=(12.4,7.3)
    fin(m,*t,g1,g0,dk,rays=11,along=(.85,1),z=(0,.4)); fin(m,*d,back,mid,g0,rays=7,along=(.4,.5)); fin(m,*f,g0,g1,None,rays=6,along=(.4,.5),z=(.3,.0))
    stem(b,mix(g1,mid,.35)).add(m,fish_skin(back,mid,fl,be,sh,(.27,.12,.21,.55),n=(27,12),gill=.27,mouth=(0,-.35,.07),seed=3))
    p=b.at(np.array([.34,.36,.34]),np.array([-.18,-.32,-.46]),.0); q=b.at(np.array([.50,.53,.47]),np.array([-.18,-.42,-.62]),.9); fin(m,p[:,:2],q[:,:2],mix(fl,g1,.4),g1,g0,rays=6,z=(p[1,2]-.05,q[1,2]-.2),along=(.3,.4),bulge=.3)
    seat(m,e,1.15,rgb('d8dfc6')[0])
def stem(b,c): b.root=np.asarray(c,float); return b
def e_at(b,e,sink=.25):       # on the skin over a place in the picture
    T,V=np.meshgrid(np.linspace(0,.6,121),np.linspace(-.98,.98,99)); P=b.at(T,V); i=np.hypot(P[...,0]-e[0],P[...,1]-e[1]).argmin(); p=P.reshape(-1,3)[i].copy(); p[2]+=sink; return p
def medium(m,pose):
    back,mid,fl,be,ye=rgb('7c3208','a96a34','c9a45e','b3b186','eada84'); g0,g1,dk=rgb('8b5a30','b08048','5e3420')
    if pose==0: b=Body([((-12.5,9.9),(-12.4,8.8)),((-11.2,11.1),(-11.0,6.9)),((-8,11.2),(-8.6,4.9)),((-4,11.7),(-5,3.3)),((0,12.4),(-1.0,3.5)),((3,13.0),(2.4,5.2)),((5.1,13.7),(5.8,8.2)),((6.8,15.6),(8.2,12.0)),((7.8,16.8),(9.9,13.8))]); t=((7.4,16.4),(9.9,13.2)),((7.9,19.2),(8.8,17.2),(10.4,16.4),(12.6,15.9),(11.2,14.2),(10.4,13.2)); d=((-3.4,11.3),(1.6,12.2)),((-1.2,14.1),(-.2,13.4),(1.2,12.6)); f=((-2.7,3.6),(.6,3.8)),((-2.3,1.4),(-1.3,0),(-.4,.6),(.5,1.8)); e=(-10.0,9.3)
    else: b=Body([((-13.1,2.7),(-13.0,.6)),((-11.8,4.9),(-11.2,0)),((-9.2,8.0),(-7.8,.8)),((-6,10.2),(-4.6,1.7)),((-2.5,11.1),(-1,3.3)),((1,11.1),(1.4,4.8)),((4,11.1),(3.9,6.9)),((6.5,11.2),(6.6,7.7)),((8.4,11.5),(8.4,8.4))]); t=((8,11.6),(8,7.8)),((10.8,12.2),(13.2,13.1),(10.6,9.8),(9.8,8.0),(8.8,3.9),(7.0,5.2)); d=((-6,9.6),(-2.4,10.8)),((-5.0,12.2),(-3.6,12.0),(-2.8,11.6)); f=((-4.4,2.4),(-1.8,3.2)),((-3.8,1.2),(-2.9,0),(-2.2,.2),(-1.9,2.2)); e=(-10.8,3.4)
    fin(m,*t,g1,g0,dk,rays=10,along=(.85,1),z=(0,.4)); fin(m,*d,back,g0,None,rays=6,along=(.4,.5)); fin(m,*f,*rgb('8a8262','6f6b50'),None,rays=5,along=(.4,.5),z=(.3,0))
    stem(b,g1).add(m,fish_skin(back,mid,fl,be,None,n=(25,11),gill=.27,mouth=(0,-.30,.07),head=ye,headto=.26,seed=7,breaks=(.86,.50,.10,-.45)))
    p=b.at(np.array([.33,.35,.33]),np.array([-.22,-.36,-.50]),.0); q=b.at(np.array([.49,.51,.45]),np.array([-.22,-.46,-.66]),.7); fin(m,p[:,:2],q[:,:2],ye,g1,None,rays=5,z=(p[1,2]-.05,q[1,2]-.2),along=(.3,.4),bulge=.25)
    seat(m,e,.92,rgb('f6efc0')[0])
def small(m,pose):
    back,mid,fl,be,sh=rgb('587f40','84c46a','b4d8a2','ac9a9c','c8f4aa'); g0,g1,dk=rgb('6f9156','8cae72','5a6848'); pk,p2=rgb('98888a','7c7078')
    if pose==0: b=Body([((-10.0,8.9),(-10.0,7.7)),((-8.8,10.0),(-9.0,5.5)),((-6,9.8),(-6.6,3.9)),((-3,9.2),(-3.6,3.0)),((0,9.1),(0,3.2)),((2.6,9.2),(2.6,4.8)),((5.0,9.1),(5.0,6.2))],nk=110); t=((4.4,9.2),(4.9,6.0)),((4.8,11.1),(6.4,9.7),(8.0,8.6),(10.1,7.6),(8.0,6.0),(6.0,5.9)); d=((-2.8,8.8),(-.4,8.8)),((-1.9,10.0),(-1.2,10.1)); f=((-4.2,3.4),(-1.8,3.3)),((-3.6,1.8),(-2.8,0),(-1.9,.3),(-1.0,1.6)); a=((1.6,4.6),(3.8,5.5)),((2.2,3.0),(3.0,3.1),(4.1,4.4)); e=(-8.3,8.2)
    else: b=Body([((-10.1,6.0),(-10.1,4.6)),((-8.8,7.2),(-8.4,3.3)),((-6,8.5),(-5.6,3.0)),((-2,9.1),(-2.6,3.0)),((1.5,8.9),(1.0,3.8)),((4,8.1),(3.8,4.7)),((6.2,7.4),(6.0,5.1))],nk=110); t=((5.7,7.6),(5.6,4.7)),((8.4,8.1),(10.1,8.1),(8.6,6.6),(7.4,5.2),(6.9,1.9),(5.0,2.4)); d=((-4.6,8.4),(-1.0,8.8)),((-4.0,11.1),(-2.8,10.4),(-1.2,9.7)); f=((-2.4,3.2),(-.6,3.4)),((-2.0,1.4),(-1.6,0),(-1.0,.3),(-.8,1.8)); a=((.6,4.0),(2.6,4.4)),((1.1,3.0),(1.9,3.1),(2.8,3.9)); e=(-8.6,5.5)
    fin(m,*t,g1,g0,dk,rays=8,along=(.85,1),z=(0,.3),nu=9); fin(m,*d,g0,pk,None,rays=5,along=(.4,.5),nu=8); fin(m,*f,pk,p2,None,rays=4,along=(.4,.5),z=(.2,0),nu=8); fin(m,*a,pk,p2,None,rays=4,along=(.7,.75),z=(.1,0),nu=7)
    stem(b,g1).add(m,fish_skin(back,mid,fl,be,sh,(.34,.30,.26,.40),n=(22,9),gill=.27,mouth=(0,-.30,.07),seed=11,breaks=(.92,.60,.10,-.40)))
    p=b.at(np.array([.33,.35,.33]),np.array([-.12,-.28,-.42]),.0); q=b.at(np.array([.49,.51,.45]),np.array([-.14,-.40,-.60]),.45); fin(m,p[:,:2],q[:,:2],fl,pk,None,rays=4,z=(p[1,2]-.05,q[1,2]-.1),along=(.3,.4),bulge=.2,nu=8)
    seat(m,e,.78,rgb('eef0d2')[0])
# --------------------------------------------------------------------------------- the rare ones
def bone(m,pose):
    w,g,dk,sh=rgb('f4f2e4','cfccba','8e8c84','fffff4'); r=np.random.RandomState(5)
    a=np.array([-6.6,12.9,.2]); z=np.array([5.4,5.3,.2]); d=unit(z-a); nn=np.array([-d[1],d[0],0]); L_=np.linalg.norm(z-a)
    # the back bone, joint by joint
    k=121; pr=[(L_*t,.74*(1-.35*t)*(1+.42*abs(cos(t*pi*9))**3)) for t in np.linspace(0,1,k)]; lathe(m,a,d,pr,lambda t,th:mix(w,dk,.65*float(1-abs(cos(t*pi*9)))**3+.12*sin(th*3)**2),nt=16,shine=.35,bend=0,what=STALK); m.a[-1][:,2]=.3+.6*m.a[-1][:,2]
    # the ribs, curved back towards the tail, on both sides
    for i,(t,u,lo) in enumerate(((.13,2.4,5.2),(.27,3.3,5.0),(.41,3.8,4.7),(.55,4.0,4.1),(.69,3.5,3.3),(.83,2.5,2.3))):
        o=a+d*L_*t
        for sg,ln in ((1,u),(-1,lo)):
            for zz in (-1,1): cord(m,(o,o+nn*sg*ln*.45+d*.35+(0,0,zz*1.1),o+nn*sg*ln*.8+d*1.2+(0,0,zz*1.35),o+nn*sg*ln+d*2.0+(0,0,zz*1.0)),.42,.17,w,g,along=.3+.6*t,shine=.25,k=12,n=7,what=STALK)
    # the skull: with the hole of the eye, the gill bones and the jaw with its little teeth
    b=Body([((-14.8,16.6),(-15.0,14.2)),((-13.4,17.7),(-14.2,12.4)),((-11,18.1),(-12.2,11.8)),((-8.4,17.9),(-9.0,11.4)),((-6.4,16.8),(-6.8,11.9)),((-5.0,15.2),(-5.4,13.2))],deep=.62,tail=.86,nk=100)
    c0=np.array([-10.0,16.1]); c1=np.array([-6.9,14.0])
    def col(t,v,w_,P):
        X=P[...,:2]; f=fbm(P.reshape(-1,3),.8,5).reshape(t.shape); q=mix(w,g,.75*sm(.45,.8,f)); q=mix(q,sh,.7*np.exp(-((X[...,0]+11)/2.6)**2-((X[...,1]-13.8)/1.7)**2)); front=P[...,2]<.2
        e=np.hypot((X[...,0]-c0[0])/1.75,(X[...,1]-c0[1])/1.30); q=mix(q,(.17,.16,.17),(1-sm(.78,1.02,e))*front); q=mix(q,sh,np.exp(-((e-1.25)/.16)**2)*.7*front)
        for cx,rad in ((-15.2,7.1),(-15.0,8.5)): q=mix(q,dk,.75*np.exp(-((np.hypot(X[...,0]-cx,X[...,1]-14.7)-rad)/.20)**2)*sm(11.9,12.8,X[...,1])*(1-sm(16,17,X[...,1])))
        j=X[...,1]-(13.1+.12*(X[...,0]+14.5)); in_=(1-sm(-10.6,-10.0,X[...,0])); q=mix(q,(.22,.20,.20),in_*np.exp(-(j/.33)**2)); tooth=in_*sm(.05,.2,np.abs(j))*(1-sm(.55,.75,np.abs(j)))*(np.abs(np.mod(X[...,0]*1.5,1)-.5)*2); q=mix(q,sh,.6*tooth); return mix(q,dk,.55*sm(.70,1.,np.abs(v)))
    def lump(t,v,w_): return np.zeros_like(t)
    b.add(m,col,shine=.35)
    blue,b2,ink=rgb('2a6696','1d4c74','0a1220'); fin(m,((4.6,6.2),(4.7,4.0)),((14.9,6.1),(12.2,4.9),(9.6,3.4),(7.4,1.6),(6.2,.1),(4.9,0)),blue,b2,ink,rays=12,along=(.9,1),z=(.2,.6),cut=.07,deep=0)
def carp(m,pose):
    back,mid,fl,be,sh=rgb('2f3534','6b6a5c','a3a297','c6c5b6','ecead6'); f0,f1,dk=rgb('565b56','474e4f','2c3132')
    b=Body([((-9.0,25.1),(-11.0,25.0)),((-7.5,23.8),(-12.4,23.0)),((-6.0,21.0),(-13.0,20.2)),((-4.9,18.2),(-12.7,16.8)),((-3.2,14.8),(-10.4,13.8)),((-.9,11.9),(-9.2,10.0)),((1.6,9.0),(-7.6,6.6)),((3.9,6.2),(-3.8,3.6)),((5.8,4.6),(.6,2.3)),((6.8,3.6),(3.8,1.7))],deep=.62,nk=150)
    fin(m,((6.6,4.0),(3.9,1.6)),((14.9,7.1),(13.0,5.2),(10.0,3.4),(8.6,1.9),(6.4,1.0),(4.4,0)),f0,f1,dk,rays=12,along=(.85,1),z=(0,.5))
    fin(m,((-2.6,13.2),(2.6,7.6)),((-.6,13.2),(1.3,12.4),(2.2,11.0),(3.0,8.4)),f0,f1,dk,rays=11,along=(.4,.6))
    fin(m,((-7.6,8.2),(-4.6,5.0)),((-8.2,5.2),(-7.8,3.2),(-6.4,1.9),(-4.8,3.4)),f0,f1,dk,rays=7,along=(.6,.65),z=(-.6,-1.2)); fin(m,((-2.2,3.6),(1.2,2.6)),((-2.2,1.6),(-1.6,0),(.6,.8),(1.4,1.6)),f0,f1,dk,rays=6,along=(.75,.8),z=(-.2,-.4))
    stem(b,f0).add(m,fish_skin(back,mid,fl,be,sh,(.66,-.10,.30,.45),n=(26,9.5),rim=.36,gill=.27,mouth=(0,-.1,.045),head=rgb('7c7866')[0],headto=.24,seed=13,breaks=(.88,.45,.0,-.60)))
    fin(m,((-10.6,15.4),(-9.0,10.6)),((-13.8,15.2),(-15.1,12.8),(-15.0,10.8),(-13.2,9.0),(-11.4,10.4)),f0,f1,dk,rays=9,along=(.3,.4),z=(-1.4,-2.4))
    # two whiskers on each side, as on a real carp: a short one on the upper lip, a longer one at the corner of the mouth; thick where they grow, fine at the end
    h,w=rgb('7e7a68','c4bea4'); T,V=np.meshgrid(np.linspace(0,.2,161),np.linspace(-.98,.6,161)); Q=b.at(T,V)
    def on(q,x,y,up): x+=q[0]; y+=q[1]; d=np.hypot(Q[...,0]-x,Q[...,1]-y); return (x,y,(Q[...,2][d<max(.12,d.min()+.05)].min() if up<9 else 0)+up)       # so high over the skin (z is negative towards the eye)
    lip=b.at(np.array([.020]),np.array([.0]))[0]; o=b.at(np.array([.064]),np.array([-.40]))[0]
    A=[on(o,.55,-.05,.45),on(o,.10,.12,.05),on(o,-.45,.18,-.28),on(o,-1.05,-.10,-.38)]; z=A[-1][2]; A+=[(o[0]-1.75,o[1]-.70,z+.10),(o[0]-2.25,o[1]-1.6,z+.15),(o[0]-2.45,o[1]-2.6,z+.1),(o[0]-2.90,o[1]-3.4,z)]
    B=[on(lip,.40,-.05,.40),on(lip,.05,.0,.0),on(lip,-.40,.02,-.22),on(lip,-.80,-.04,-.30)]; z=B[-1][2]; B+=[(lip[0]-1.20,lip[1]-.22,z+.04),(lip[0]-1.50,lip[1]-.55,z+.06)]
    keep=K.R.get_state()
    for s in (1,-1): cord(m,[(x,y,z*s) for x,y,z in A],.38,.09,h,w,k=36,n=11); cord(m,[(x,y,z*s) for x,y,z in B],.25,.08,h,w,k=28,n=11)
    K.R.set_state(keep); K.R.rand(2)          # so that the fish after it stay exactly as they were
    seat(m,(-9.4,21.4),1.0,rgb('d9c98e')[0])
def char(m,pose):
    back,mid,fl,be,sh=rgb('4c4a34','8b8058','c6b27a','d9cc98','f2ecc4'); f0,f1,dk=rgb('5b4f42','463c36','2c2622'); r=np.random.RandomState(4); S=[(.27+.66*((i+.5)/40)+r.uniform(-.006,.006),(-.40,.35,-.05,.62)[i%4]+r.uniform(-.10,.10),r.uniform(.34,.52)) for i in range(40)]
    b=Body([((-9.7,23.1),(-11.8,23.0)),((-8.6,21.8),(-12.5,20.6)),((-6.3,19.4),(-11.6,17.2)),((-4.0,16.2),(-10.2,13.8)),((-1.9,13.2),(-8.2,10.9)),((.3,10.7),(-5.6,8.4)),((2.7,8.3),(-2.8,5.6)),((4.8,6.7),(.4,3.8)),((6.5,5.5),(3.8,2.8))],deep=.62,nk=150)
    def spots(c,t,v,P,f):
        pk=rgb('f0906c')[0]
        for i,(a,h,s) in enumerate(S): p=b.at(np.array([a]),np.array([h]))[0]; e=np.linalg.norm(P-p,axis=-1)/s; c=mix(c,pk if i%5==2 else sh,(.70 if i%5==2 else .60)*(1-sm(.45,1,e)))
        p=b.at(np.array([.60]),np.array([.10]))[0]; return mix(c,pk,1-sm(.4,1,np.hypot(P[...,0]+2,P[...,1]-9.6)/.72)*1.)
    fin(m,((6.3,5.8),(3.6,2.6)),((12.7,4.9),(11.0,3.8),(9.0,2.4),(7.6,.2),(5.8,0),(4.4,1.8)),f0,f1,dk,rays=11,along=(.85,1),z=(0,.5)); fin(m,((-.8,11.6),(2.8,7.9)),((.8,12.3),(3.4,12.0),(3.7,10.0),(3.1,8.6)),f0,f1,dk,rays=8,along=(.55,.65))
    fin(m,((-5.6,9.2),(-2.6,5.2)),((-5.9,6.8),(-5.4,4.9),(-3.9,3.8),(-2.4,4.6)),f0,f1,rgb('d8cfb4')[0],rays=7,along=(.6,.65),z=(-.4,-1.0)); fin(m,((-1.2,4.8),(1.6,3.2)),((-1.2,3.2),(-.2,1.9),(1.2,2.2)),f0,f1,rgb('d8cfb4')[0],rays=5,along=(.75,.8),z=(-.2,-.5))
    stem(b,f0).add(m,fish_skin(back,mid,fl,be,sh,(.5,-.05,.5,.34),n=(52,17),rim=.12,gill=.22,mouth=(0,-.15,.075),spots=spots,seed=17,breaks=(.90,.52,.12,-.70),dirt=.13));
    p=b.at(np.array([.25,.27,.26]),np.array([-.40,-.55,-.70]),.0); q=b.at(np.array([.38,.40,.35]),np.array([-.70,-.86,-.96]),.8); fin(m,p[:,:2],q[:,:2],f0,f1,rgb('d8cfb4')[0],rays=6,z=(p[1,2]-.05,q[1,2]-.2),along=(.3,.4),bulge=.25); seat(m,(-9.9,21.3),.85,rgb('e6d68c')[0])
def catfish(m,pose):
    top,hd,side,pale,be=rgb('3a3a3c','5c5c60','6a6c70','a5a7a0','cfcfc4'); f0,f1,dk=rgb('5d5d60','484849','2b2b2d'); mo=lambda x:19.6-1.5*np.cos(np.clip(x-.4,-7,7)/6.4*pi/2)*-1-1.9
    b=Body([((1.4,29.1),(-2.4,29.0)),((4.7,27.4),(-5.0,27.2)),((6.2,24.4),(-6.4,24.2)),((7.4,20.2),(-6.0,20.2)),((7.6,15.2),(-3.8,15.0)),((6.5,10.8),(-2.4,10.2)),((4.7,6.8),(-1.8,6.4)),((2.6,3.9),(-2.6,3.8)),((.8,2.6),(-3.0,2.9)),((-.9,1.5),(-3.1,2.3))],deep=.72,nose=.9,nk=150,nf=70)
    def col(t,v,w,P):
        x,y=P[...,0],P[...,1]; f=fbm(P.reshape(-1,3),.40,21,5).reshape(t.shape); g=fbm(P.reshape(-1,3),1.3,23).reshape(t.shape); m_=mo(x); c=mix(hd,top,sm(.42,.68,f)*.8); c=mix(c,side,.6*sm(23.5,20.5,y)*0+.5*(1-sm(19.5,23.5,y)))
        in_=(1-np.abs(v)**2.2); low=1-sm(-.25,.35,y-m_); ce=mix(pale,be,sm(.35,.75,f)*.7+.5*(1-sm(3,8,y))); ce=ce*(1-.10*sm(.55,.75,g))[...,None]; edge=sm(.96,.52,np.abs(v+.06)); c=mix(c,mix(side,ce,edge),low*sm(0,.25,in_))
        c=c*(1-.72*np.exp(-((y-m_)/.26)**2)*(1-sm(5.2,6.2,np.abs(x-.5))))[...,None]; c=mix(c,mix(hd,pale,.45),.8*np.exp(-((y-m_-.62)/.30)**2)*(1-sm(4.6,5.8,np.abs(x-.5))))      # its wide mouth and the lip over it
        return c*(.90+.2*g)[...,None]
    cord(m,((-4.8,26.3,-.6),(-6.6,26.0,-1.4),(-7.3,24.2,-1.6),(-7.2,22.4,-1.4)),.36,.20,hd,pale); cord(m,((-5.2,21.4,-2.6),(-7.4,22.6,-3.0),(-9.2,21.2,-3.0),(-10.5,19.0,-2.6)),.52,.24,side,rgb('b2b2a8')[0]); cord(m,((4.0,26.2,-1.6),(6.2,26.2,-2.0),(7.4,24.9,-2.0),(8.4,23.1,-1.8)),.44,.22,hd,side)
    fin(m,((6.4,18.9),(7.0,15.6)),((9.0,18.8),(10.6,17.2),(10.2,15.8),(8.8,14.9)),f0,f1,dk,rays=8,along=(.3,.4),z=(-.4,.2)); fin(m,((-4.6,18.6),(-3.6,15.6)),((-6.6,18.4),(-7.7,17.0),(-7.4,15.3),(-5.6,14.9)),f0,f1,dk,rays=7,along=(.3,.4),z=(-.4,.2))
    fin(m,((6.4,11.2),(1.0,2.4)),((7.2,10.4),(6.4,7.6),(4.4,4.4),(1.6,1.6)),f0,f1,dk,rays=22,along=(.6,.95),z=(.4,.8),bulge=.1,nu=7)
    fin(m,((-.9,1.7),(-3.2,2.5)),((.7,.6),(.2,-.9),(-1.3,-2.0),(-3.3,-2.2),(-5.0,-1.2),(-5.6,.4),(-4.9,1.9)),mix(f0,pale,.25),f1,dk,rays=11,along=(.95,1),z=(0,.4),cut=.09)       # its round tail
    b.add(m,col,shine=1.)
    for x in (-3.3,3.1): seat(m,(x,26.4),.78,rgb('b7b299')[0])
def squid(m,pose):
    w,p0,gr,g2,sh=rgb('f7f5e6','d9d9cb','a6aca4','6f7170','ffffff'); r=np.random.RandomState(8)
    b=Body([((-4.0,11.2),(-5.0,8.4)),((-2.4,13.0),(-4.3,6.4)),((.2,13.9),(-2.2,4.9)),((3.2,12.4),(1.2,3.8)),((6.0,10.2),(4.2,2.3)),((8.6,7.7),(7.0,1.5)),((10.8,5.4),(9.8,1.1)),((12.8,3.4),(12.0,.7)),((14.4,1.3),(13.8,.4))],deep=.80,nose=.4,tail=.95,nk=130)
    def col(t,v,w_,P):
        f=fbm(P.reshape(-1,3),.5,31).reshape(t.shape); g=fbm(P.reshape(-1,3),2.2,33,2).reshape(t.shape); c=mix(w,p0,.45*f+.5*sm(.35,1,np.abs(v+.05))); c=mix(c,sh,.8*np.exp(-((v-.22)/.35)**2)*sm(.1,.3,t)); c=mix(c,rgb('c98f86')[0],.42*sm(.60,.78,g)*sm(-.1,.7,v)); return mix(c,g2,.5*(1-sm(.0,.05,t))+.45*sm(.86,1.,np.abs(v)))
    # its two fins, a wide arrow head
    fin(m,((8.0,7.6),(13.6,1.6)),((10.6,7.4),(12.6,7.0),(13.6,4.4),(14.6,1.4)),p0,w,gr,rays=12,along=(.8,1),z=(.4,.2),bulge=.5); fin(m,((8.0,2.0),(13.6,1.0)),((8.6,.9),(11.6,.0),(13.6,-.1),(14.8,.4)),p0,w,gr,rays=9,along=(.8,1),z=(.4,.0),bulge=.4)
    # the head and its arms
    for k,(p,r0) in enumerate((((( -5.6,12.6,.4),(-8.0,14.0,.6),(-11.2,14.6,.2),(-14.0,15.4,.0),(-14.6,17.2,0)),.95),(((-6.0,11.0,-.4),(-8.6,10.6,-1.0),(-11.6,10.4,-1.0),(-14.7,10.7,-.6)),.88),(((-5.6,13.0,.8),(-6.6,15.2,1.0),(-7.4,17.4,.8),(-8.4,20.1,.6)),.78),(((-4.8,13.2,.6),(-4.6,15.0,.6),(-3.6,16.4,.4),(-1.6,16.6,.2)),.70),(((-6.0,12.0,-1.4),(-8.6,12.8,-2.2),(-10.4,14.2,-2.2),(-11.6,14.4,-2.0)),.85),(((-6.0,11.6,-1.4),(-8.2,11.6,-2.4),(-10.2,11.8,-2.6),(-11.8,11.2,-2.4)),.75),(((-5.8,10.2,-.6),(-6.6,9.4,-.8),(-6.0,8.6,-.6)),.6),(((-6.0,12.8,-1.0),(-8.6,13.6,-1.4),(-9.8,15.4,-1.2),(-9.4,15.9,-1)),.62))):
        L=way(*p); N_=46; ln=sum(np.linalg.norm(L(i/20)-L((i+1)/20)) for i in range(20)); n0=len(m.a)
        tube(m,[L(t) for t in np.linspace(0,1,N_)],r0,.24,mix(p0,gr,.35),mix(gr,g2,.35),n=11,shine=.8,bend=0,what=SKIN); m.a[n0][:,2]=.10
        for q in np.linspace(.18,.92,int(ln/.75)):         # the suckers
            o=L(q)+np.array([0,-.25,-1.])*(r0+(.24-r0)*q)*.92; lathe(m,o,(0,-.25,-1.),[(0,.27*(1.25-q)),(.13,.25*(1.25-q)),(.10,.12*(1.25-q)),(.02,.02)],lambda t,th:mix(sh,gr,sm(.55,.9,t)),nt=9,shine=.5,bend=0,what=STALK); m.a[-1][:,2]=.10
    lathe(m,(-3.4,9.9,-.1),(-1.,.62,0),[(-.4,.1),(0,2.4),(1.0,2.65),(2.2,2.3),(3.0,1.7),(3.6,.9),(3.8,.05)],lambda t,th:mix(p0,gr,.5+.3*sin(th*2)),nt=30,shine=.9,bend=0,what=SKIN); m.a[-1][:,2]=.05
    b.add(m,col,shine=1.); seat(m,(-5.3,11.3),1.0,part=-2,ring=rgb('c9ccb8')[0],dark=rgb('4a4c4e')[0],pupil=.66)
def angler(m,pose):
    """half way between the real fish and the game's picture: a deep sea angler's body, jaw, fans and rod, but painted and simple as the others:
    big dark and light patches, red lips, the back fin dark, the tail light brown, a yellow light"""
    from skimage import measure
    from scipy.ndimage import map_coordinates as mc
    k0,k1,k2,k3,k4=rgb('17110b','35261a','574431','7d6540','b89d64'); red,rd=rgb('c23026','5a1012'); tan,td=rgb('97784a','5f4a2e'); an=-.43
    smin=lambda a,b,k:(lambda h:b+(a-b)*h-k*h*(1-h))(np.clip(.5+.5*(b-a)/k,0,1)); smax=lambda a,b,k:-smin(-a,-b,k)
    up=[(-6.2,4.2,3.9),(-8.3,6.2,3.6),(-10.3,7.9,2.4),(-11.4,8.7,1.0),(-11.7,8.9,0)]; lo=[(-6.2,4.2,3.9),(-8.2,3.4,3.8),(-10.6,3.8,2.8),(-12.1,4.9,1.2),(-12.5,5.3,0)]
    both=lambda q:line([(x,y,-z) for x,y,z in q]+[(x,y,z) for x,y,z in q[-2::-1]],61); U,L=both(up),both(lo)
    st=.20; gx,gy,gz=np.arange(-14.4,11.6,st),np.arange(-1.0,14.8,st),np.arange(-6.2,6.21,st); G=np.stack(np.meshgrid(gx,gy,gz,indexing='ij'),-1).reshape(-1,3).astype(np.float32)
    def ball(c,r,ang=0.):
        q=G-np.array(c,np.float32); c_,s_=cos(ang),sin(ang); q=np.stack([q[:,0]*c_+q[:,1]*s_,-q[:,0]*s_+q[:,1]*c_,q[:,2]],1); r=np.array(r,np.float32); k=np.linalg.norm(q/r,axis=1); return k*(k-1)/(np.linalg.norm(q/(r*r),axis=1)+1e-6)
    def rope(p,r):
        d=np.full(len(G),1e9,np.float32)
        for i in range(len(p)-1):
            a_,b_=p[i],p[i+1]; ab=b_-a_; h=np.clip(((G-a_)@ab)/(ab@ab+1e-9),0,1); d=np.minimum(d,np.linalg.norm(G-a_-h[:,None]*ab,axis=1)-(r[i]*(1-h)+r[i+1]*h))
        return d
    d=ball((-2.0,6.5,0),(8.4,6.4,5.2)); d=smin(d,ball((-3.6,8.6,0),(6.9,4.7,4.5),.12),1.2); d=smin(d,rope(line([(0,6.9,0),(4.4,7.6,0),(8.6,7.8,0)],7),np.linspace(4.9,1.35,7)),1.8); d=smin(d,ball((-8.6,3.6,0),(3.9,2.4,3.6),-.22),1.1)
    d=smax(d,-ball((-10.0,6.3,0),(4.5,1.55,3.35),an),.3); d=smax(d,-ball((-12.4,7.2,0),(2.4,1.4,4.2),an),.35)
    rr=np.interp(np.linspace(0,1,61),[0,.15,.5,.85,1],[.34,.46,.50,.46,.34]); d=smin(d,rope(U[::3],rr[::3]),.35); d=smin(d,rope(L[::3],rr[::3]*1.1),.40)
    d=d-.14*(fbm(G.astype(float),.8,61,2)-.5)
    B=d.reshape(len(gx),len(gy),len(gz)).astype(np.float32); V,F,_,_=measure.marching_cubes(B,0.,spacing=(st,)*3); F=F[:,::-1]; g=np.gradient(B,st); N=unit(np.stack([mc(q,(V/st).T,order=1,mode='nearest') for q in g],1)); V=V+[gx[0],gy[0],gz[0]]
    x,y,z=V.T; f=fbm(V,.50,41,4); g_=fbm(V,1.4,43,3); X_=x+1.5*(f-.5)+.9*(g_-.5); Y_=y+1.4*(g_-.5)
    c=mix(k1,k2,sm(.36,.62,f))
    for (cx,cy),(rx,ry),h in [((-3.7,7.6),(1.5,2.9),1.),((-.8,6.4),(1.0,1.9),.9),((.8,4.6),(1.3,1.2),.9),((2.8,3.4),(1.2,1.3),1.),((-1.0,9.2),(2.6,1.0),.6),((4.4,8.2),(2.6,.9),.75),((3.0,11.0),(2.2,1.0),.85),((-3.2,1.8),(1.6,.8),.7),((-9.2,10.2),(1.2,.8),.45)]:
        e=np.exp(-((X_-cx)/rx)**2-((Y_-cy)/ry)**2); c=mix(c,mix(k3,k4,sm(.5,1.,e*h)),sm(.25,.55,e)*h)
    for (cx,cy),(rx,ry),h in [((-4.6,12.4),(3.0,1.1),.9),((2.4,6.4),(2.6,.7),.75),((5.2,9.8),(2.0,.7),.8),((-5.6,2.0),(.6,1.6),.7),((1.6,1.0),(2.8,.8),.7)]: c=mix(c,k0,h*sm(.25,.65,np.exp(-((X_-cx)/rx)**2-((Y_-cy)/ry)**2)))
    c=mix(c,k0,.70*sm(10.9,13.2,Y_)); c=mix(c,k0,.6*(1-sm(.2,2.2,Y_)))
    ga=np.hypot(x+10.4,(y-6.4)*.9); c=c*(1-.42*np.exp(-((ga-8.6)/.16)**2)*(np.abs(z)>1.5)*sm(2.2,3.6,y)*(1-sm(9.0,10.4,y)))[:,None]          # the edge of its gills
    near=lambda ln:np.min(np.linalg.norm(V[:,None]-ln[None,::3],axis=2),axis=1); ld=np.minimum(near(U),near(L)); X1=(x+10.0)*cos(an)+(y-6.3)*sin(an); Y1=-(x+10.0)*sin(an)+(y-6.3)*cos(an); inn=((X1/4.75)**2+(Y1/1.75)**2+(z/3.5)**2)<1.30
    c=mix(c,mix(red,rd,sm(-10.5,-5.5,x)),inn*1.); lip=1-sm(.74,.86,ld); c=mix(c,k0,.6*np.exp(-((ld-.92)/.10)**2)*~inn); c=mix(c,mix(k2,red,.22)*(1+.4*(g_-.5))[:,None],lip*.9)
    A=np.zeros((len(V),6)); A[:,1]=SKIN; A[:,2]=np.where(x<-1,.05,np.clip((x+3)/13,0,1)**1.4*.85); A[:,3]=.5; A[:,4]=.5; A[:,5]=.62; m.add(V,N,np.clip(c,0,1),A,F)
    cord(m,((-5.6,3.9,0),(-7.6,4.5,0),(-9.4,4.7,0),(-10.6,5.1,0)),1.0,.55,rd,red,along=.05,shine=1.,k=12,n=16,what=SKIN); m.p[-1][:,2]*=2.2        # its tongue
    iv,ro,ti=rgb('efe9d2','b79c72','fffef4'); mid=np.array([-9.0,6.0,0])
    for ln,sg,n in ((U,-1,13),(L,1,13)):        # a few short teeth
        for i in range(n):
            t=(i+.5+(.25 if sg>0 else 0))/(n+.25); o=np.array([np.interp(t,np.linspace(0,1,61),ln[:,k]) for k in range(3)]); e=abs(t-.5)*2; h=(.62+.38*(1-e*e))*(1. if i%2 else 1.25); d0=unit(np.array([-.42,sg*.92,0])+unit(mid-o)*.12); o=o+d0*.36; n0=len(m.a); cord(m,(o,o+d0*h*.5,o+d0*h),.27,.05,mix(ro,iv,.6),ti,along=.05,shine=1.,k=8,n=9,what=STALK)
    fin(m,((3.0,12.6),(7.8,9.6)),((4.0,14.3),(7.0,15.2),(10.2,15.9),(13.2,16.1),(13.5,13.8),(12.2,11.6)),k1,mix(k1,k2,.7),k0,rays=11,along=(.5,.85),z=(0,.3),cut=.16)
    fin(m,((8.2,9.2),(8.0,6.3)),((11.4,10.7),(13.3,9.0),(13.6,6.9),(12.6,5.0),(10.8,3.7)),td,tan,k1,rays=10,along=(.85,1),z=(0,.3),cut=.14)
    fin(m,((3.4,2.9),(7.0,5.2)),((4.6,.7),(6.8,1.0),(8.6,2.4),(8.8,4.0)),k1,k2,k0,rays=7,along=(.5,.65),z=(0,.3),cut=.16)
    fin(m,((-.4,7.4),(.0,5.0)),((2.4,8.4),(3.9,6.9),(3.9,5.0),(2.4,3.5)),k2,tan,k2,rays=8,along=(.3,.45),z=(-5.0,-5.7),cut=.15,bulge=.35)
    cord(m,((-6.4,12.0,-.6),(-7.4,13.6,-.9),(-9.4,14.4,-1.1),(-11.6,13.9,-1.2),(-12.8,12.6,-1.2)),.40,.24,k1,k3,k=30); lathe(m,(-13.0,11.0,-1.2),(.12,1,0),[(1.7*(1-cos(pi*q))/2,.82*sin(pi*q)) for q in np.linspace(0,1,17)],lambda t,th:mix((.93,.86,.05),(1.,.98,.42),t),nt=20,shine=1.,bend=0,what=STALK); m.a[-1][:,2]=.02
    seat(m,(-6.9,10.2),1.0,part=0,lift=.3,ring=rgb('d8d2bc')[0],dark=rgb('a88a54')[0],pupil=.50)
def bream(m,pose):
    back,mid,fl,be,sh=rgb('8e3a3e','c4545c','dc6a72','ef7c7c','ffb0a4'); f0,f1,dk=rgb('d23c30','f0503e','7c2422'); r=np.random.RandomState(12); S=[(r.uniform(.22,.85),r.uniform(.25,.92),r.uniform(.22,.36)) for _ in range(34)]
    b=Body([((-10.0,24.1),(-12.1,22.4)),((-7.2,24.4),(-12.4,19.6)),((-3.6,24.1),(-12.1,16.4)),((-.2,21.9),(-10.8,13.2)),((3.0,18.4),(-8.8,9.8)),((5.2,14.4),(-6.8,7.0)),((6.2,10.4),(-4.0,5.0)),((6.1,7.4),(.4,4.1)),((6.0,5.4),(3.8,3.9))],deep=.48,nose=.35,nk=140,nf=70)
    def spots(c,t,v,P,f):
        for a,h,s in S: e=np.linalg.norm(P-b.at(np.array([a]),np.array([h]))[0],axis=-1)/s; c=mix(c,(.35,.80,.86),.75*(1-sm(.4,1,e)))
        c=mix(c,(.16,.68,.62),.9*np.exp(-((np.hypot(P[...,0]+5.0,P[...,1]-20.9)-2.55)/.24)**2)*sm(21.4,22.6,P[...,1])); l=np.hypot(P[...,0]+11.0,P[...,1]-22.3); return mix(c,f0,.80*np.exp(-((v+.28-1.2*(t/.085)*.25)/.42)**2)*(1-sm(.05,.115,t)))
    fin(m,((6.0,5.8),(3.6,3.8)),((13.2,4.9),(10.4,3.7),(7.4,2.6),(6.2,.0),(4.2,1.2)),f1,f0,dk,rays=11,along=(.85,1),z=(0,.4)); fin(m,((1.6,19.6),(4.6,15.0),(6.0,10.6),(5.8,6.4)),((3.7,19.4),(5.4,17.6),(7.7,15.2),(9.0,12.6),(9.2,9.4),(8.8,7.2),(6.8,5.8)),f0,f1,dk,rays=17,along=(.3,.7),cut=.22)
    fin(m,((-4.6,6.4),(.9,4.4)),((-4.4,3.4),(-3.6,2.8),(-.8,2.8),(.4,3.6)),f0,f1,dk,rays=8,along=(.7,.75),z=(-.2,-.4)); fin(m,((-10.4,13.6),(-7.2,8.2)),((-12.4,12.4),(-13.1,9.4),(-12.2,6.8),(-10.0,7.6),(-7.8,7.6)),f0,rgb('b8302c')[0],dk,rays=9,along=(.4,.5),z=(-.6,-1.6))
    stem(b,f1).add(m,fish_skin(back,mid,fl,be,sh,(.42,-.42,.24,.36),n=(25,14),rim=.20,gill=.35,mouth=(0,-.28,.085),spots=spots,seed=19,breaks=(.92,.50,.02,-.50)))
    p=np.array([(-6.9,14.6),(-6.4,12.8),(-5.6,11.2)]); q=np.array([(-1.6,13.8),(.8,11.6),(1.1,10.2),(-.6,9.6),(-3.0,9.9)]); z=b.at(np.array([.42]),np.array([-.2]))[0,2]; fin(m,p,q,f1,f0,dk,rays=10,z=(z+.1,z-.9),along=(.4,.5),bulge=.5)
    seat(m,(-5.1,20.9),1.6,rgb('dccb7c')[0],dark=rgb('98964a')[0],pupil=.50)
CATCH=[(0xa1,'large',large),(0xa2,'medium',medium),(0xa3,'small',small),(0xec,'bone',bone),(0xed,'carp',carp),(0xee,'char',char),(0xef,'catfish',catfish),(0xf0,'squid',squid),(0xf1,'angler',angler),(0xf2,'bream',bream)]
def build(f,pose):
    m=Mesh(); f(m,pose); [q.__setitem__((slice(None),0),0) for q in m.a]; face(m); done(m,False); X,N,C,A,F=m.done(); return X,N,C,A,F,light(X,N,F,1)
def pack(only=None,name='assets/catch.hmc'):
    head=[];V=[];I=[];nv=ni=0;M=[]
    for c,_,f in CATCH:
        if only and '%x'%c not in only: continue
        for s in (1,2):
            if s==2 and c>0xa3: head.append(struct.pack('<HBBIII',c,2,0,*last,0)); continue
            X,N,C,A,F,o=build(f,s-1); n=len(X); b=np.zeros(n,dtype=[('p','<i2',3),('b','<u2'),('n','i1',3),('k','u1'),('c','u1',4),('a','u1',4)])
            b['p']=np.round(X*200); b['n']=np.round(N*127); b['k']=A[:,1]; b['c'][:,:3]=np.clip(C*255,0,255); b['c'][:,3]=o*255; b['a']=np.clip(A[:,[2,3,4,5]]*255,0,255)
            last=(ni,F.size); head.append(struct.pack('<HBBIII',c,s,0,ni,F.size,0)); V.append(b.tobytes()); I.append((F+nv).astype('<u4').tobytes()); nv+=n; ni+=F.size; M.append((c,s,0,X,N,C,A,F,o))
    d=b'HMC1'+struct.pack('<I',len(head))+b''.join(head)+struct.pack('<II',nv,ni)+b''.join(V)+b''.join(I)
    if not only: open(name,'wb').write(d)
    print(len(M),'fish,',nv,'corners,',ni//3,'triangles, %.2f MB'%(len(d)/1e6)); return M
if __name__=='__main__':
    only=set(sys.argv[2].split(',')) if len(sys.argv)>2 else None; M=pack(only)
    if len(sys.argv)>1:
        from PIL import Image
        S=10; W=36; H=42; pics=K.picture(M,S,W,H); n=min(5,len(M)); T=Image.new('RGB',(n*W*S,(len(M)+n-1)//n*2*H*S),(40,40,40))
        for i,((c,s,_),im) in enumerate(pics):
            I=Image.open(f'build/catch_{c:x}_{s-1}.png').convert('RGBA'); I=I.crop(I.getbbox()); old=np.array(I)[:,:,3]>0; bg=np.abs(im.astype(int)-np.array([140,112,61])).max(2)>3; new=bg.reshape(H,S,W,S).mean((1,3))>.5
            g,x,y=max(((np.logical_and(new[y:y+old.shape[0],x:x+old.shape[1]],old).sum()*2/(new.sum()+old.sum()),x,y) for y in range(H-old.shape[0]+1) for x in range(W-old.shape[1]+1))); print(hex(c),s,'covers %.2f'%g,'foot',(W/2-x,H-11-y),'size new',np.ptp(np.argwhere(new),0)+1,'old',old.shape)
            X,Y=i%n*W*S,i//n*2*H*S; T.paste((140,112,61),(X,Y,X+W*S,Y+H*S)); z=I.resize((I.width*S,I.height*S),0); T.paste(z,(X+x*S,Y+y*S),z); T.paste(Image.fromarray(im),(X,Y+H*S))
        T.save(sys.argv[1]); print(T.size)
