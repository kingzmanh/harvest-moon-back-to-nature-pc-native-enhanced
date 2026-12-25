"""The crops of the field as 3D plants -> assets/field_crops.hmc

Every crop the game grows, at every stage it shows, and what is left of it when the season is over. Each is the same
plant in the same stage as the game's small picture, as wide and as high as that picture (in dots of the picture: x to
the right, y up, z away from the camera; the camera looks down at 26.7 degrees, so a dot of height is seen as 0.898 and
a dot of depth as 0.449), but new: leaves with a bend, a fold, veins and teeth, round fruit, real blossoms.
usage: crops.py [check.png [folder with the game's pictures]]

HMC1: u32 how many; for each u16 code, u8 stage, u8 dry, u32 first index, u32 count, u32 0; u32 corners, u32 indices;
corners of 20 bytes: s16 x y z * 200, u16 bend * 65535 (how far the wind moves it); s8 normal, u8 what (0 leaf, 1 skin, 2 petal, 3 stalk);
u8 r g b open (how much light comes there); u8 along, across, number, shine; u32 indices.
"""
import sys,os,math,struct
import numpy as np
from math import sin,cos,pi,radians
UP,BACK=0.898,0.449
R=np.random.RandomState(1)
def rnd(a,b): return a+(b-a)*R.rand()
def mixc(a,b,t): return np.asarray(a,float)*(1-t)+np.asarray(b,float)*t
def unit(v): v=np.asarray(v,float); return v/(np.linalg.norm(v)+1e-9)
LEAF,SKIN,PETAL,STALK=0,1,2,3
G=((.16,.38,.13),(.36,.60,.22))         # deep and fresh green
class Mesh:
    def __init__(s): s.root=None; s.p=[];s.n=[];s.c=[];s.a=[];s.f=[];s.k=0
    def add(s,P,N,C,A,F):               # A: bend, what, along, across, number, shine
        P=np.asarray(P,float).reshape(-1,3); n=len(P); s.p.append(P); s.n.append(np.asarray(N,float).reshape(-1,3)); s.c.append(np.asarray(C,float).reshape(-1,3)); s.a.append(np.asarray(A,float).reshape(-1,6)); s.f.append(np.asarray(F,int).reshape(-1,3)+s.k); s.k+=n
    def done(s): return [np.concatenate(x) for x in (s.p,s.n,s.c,s.a,s.f)]
def grid(nu,nv,wrap=False):
    F=[]
    for i in range(nu-1):
        for j in range(nv-1): a=i*nv+j; F+=[(a,a+1,a+nv),(a+1,a+nv+1,a+nv)]
    return F
def normals(P,nu,nv,wrap):
    Q=P.reshape(nu,nv,3); du=np.gradient(Q,axis=0); dv=np.gradient(Q,axis=1)
    if wrap: dv[:,0]=dv[:,-1]=(Q[:,1]-Q[:,-2])/2
    n=np.cross(du,dv); l=np.linalg.norm(n,axis=2,keepdims=True); return (n/(l+1e-9)).reshape(-1,3)
def bend_of(y,flex): return np.clip(np.maximum(y,0)/30.,0,1.2)**1.25*flex
SHAPE={ # half width along the leaf, 0..1
 'oval':lambda t:np.sin(pi*np.clip(t,0,1)**.80)**.72*(1-.25*np.clip((t-.72)/.28,0,1)),
 'lance':lambda t:np.sin(pi*np.clip(t,0,1)**.65)**.9,
 'blade':lambda t:(1-t**2.2)*np.minimum(1,.55+t*2.5),
 'spoon':lambda t:np.where(t<.34,.17,.17+.83*np.sin(pi*np.clip((t-.34)/.66,0,1)**.8)**.8),
 'heart':lambda t:np.where(t<.02,.35,np.minimum(1,.62+t*2.4))*np.sqrt(np.clip(1-t**1.9,0,1)),
 'round':lambda t:np.sqrt(np.clip(1-(2*t-1)**2,0,1))**.9,
 'petal':lambda t:np.minimum(1,.30+t*1.15)*np.sqrt(np.clip(1-t**5,0,1)),
 'strap':lambda t:np.minimum(1,.5+t*3)*np.clip((1-t)*4,0,1)**.6}
def leaf(m,p0,az,L,W,e0,e1,shape='oval',c0=G[0],c1=G[1],teeth=0,nteeth=9,lobes=0,nlobes=4,fold=.35,wave=.0,twist=0,flex=1,what=LEAF,shine=.25,nu=13,nv=7,edge=None,jit=.06,bow=1.0,yaw=0):
    """az: the way it goes, 0 to the right, 90 away; e0, e1: how steep at the foot and at the tip"""
    t=np.linspace(0,1,nu); el=np.radians(e0+(e1-e0)*t**bow); a=np.radians(az+yaw*t)
    d=np.stack([np.cos(el)*np.cos(a),np.sin(el),np.cos(el)*np.sin(a)],1); C=np.zeros((nu,3)); C[1:]=np.cumsum((d[1:]+d[:-1])/2*L/(nu-1),0); C+=np.asarray(p0,float)
    side=np.stack([-np.sin(a),0*a,np.cos(a)],1); up=np.cross(side,d); up*=np.sign(up[:,1:2]+1e-6) if e0<89 else 1
    tw=np.radians(twist)*t; s2=side*np.cos(tw)[:,None]+up*np.sin(tw)[:,None]; u2=up*np.cos(tw)[:,None]-side*np.sin(tw)[:,None]
    x=np.linspace(-1,1,nv); w=W*SHAPE[shape](t); no=R.rand(); br=1+rnd(-jit,jit)*2
    P=np.zeros((nu,nv,3)); col=np.zeros((nu,nv,3)); ph=rnd(0,6)
    for j,X in enumerate(x):
        ww=w*(1-lobes*np.abs(np.sin(pi*nlobes*t+(.35 if X<0 else 0)))**1.5*abs(X)**2)
        if teeth: ww=ww*(1+teeth*(np.mod(t*nteeth+(.5 if X<0 else 0),1)-.5)*abs(X)**4)
        P[:,j]=C+s2*(X*ww)[:,None]+u2*(fold*abs(X)**1.4*ww+wave*W*np.sin(t*11+ph+X*2)*abs(X)**2)[:,None]
        for i in range(nu):
            k=np.clip(.15+.75*t[i]+.18*(1-abs(X)),0,1); q=mixc(c0,c1,k)
            if edge is not None: q=mixc(q,edge,max(abs(X)**5*.7,max(0,t[i]-.8)*3.5*.6))
            col[i,j]=q*br
    P=P.reshape(-1,3); A=np.zeros((nu*nv,6)); A[:,0]=bend_of(P[:,1],flex)+np.repeat(t**2*L/90.*flex,nv); A[:,1]=what; A[:,2]=np.repeat(t,nv); A[:,3]=np.tile(x*.5+.5,nu); A[:,4]=no; A[:,5]=shine
    m.add(P,normals(P,nu,nv,False),col.reshape(-1,3),A,grid(nu,nv)); return C
def tube(m,pts,r0,r1,c0,c1,flex=1,n=7,shine=.2,bend=None,what=STALK):
    pts=np.asarray(pts,float); k=len(pts); d=np.gradient(pts,axis=0); d/=np.linalg.norm(d,axis=1,keepdims=True)+1e-9; P=[];C=[]
    ref=np.array([.3,.1,1.]); T=np.linspace(0,1,k)
    for i in range(k):
        a=unit(np.cross(d[i],ref)); b=np.cross(d[i],a); r=r0+(r1-r0)*T[i]
        for j in range(n+1): th=2*pi*j/n; P.append(pts[i]+r*(a*cos(th)+b*sin(th))); C.append(mixc(c0,c1,T[i]))
    P=np.array(P); N=normals(P,k,n+1,True); cen=np.repeat(pts,n+1,0); N*=np.sign((N*(P-cen)).sum(1))[:,None]+1e-9
    A=np.zeros((len(P),6)); A[:,0]=bend_of(P[:,1],flex) if bend is None else bend; A[:,1]=what; A[:,2]=np.repeat(T,n+1); A[:,3]=.5; A[:,4]=R.rand(); A[:,5]=shine
    m.add(P,N,C,A,grid(k,n+1))
def curve(p0,p1,sag=(0,0,0),k=8):
    t=np.linspace(0,1,k)[:,None]; p0,p1=np.asarray(p0,float),np.asarray(p1,float); return p0*(1-t)+p1*t+np.asarray(sag,float)*4*t*(1-t)
def lathe(m,cen,axis,prof,col,bump=None,nt=26,shine=.5,bend=None,bow=None,flex=.6,what=SKIN,along=None):
    """prof: (way along the axis, radius); col(t,th), bump(t,th): how much wider; bow: bends the axis sideways"""
    axis=unit(axis); a=unit(np.cross(axis,(.2,.1,1.) if abs(axis[2])<.9 else (1.,0,0))); b=np.cross(axis,a); prof=np.asarray(prof,float); k=len(prof); T=np.linspace(0,1,k); P=[];C=[]; cen=np.asarray(cen,float)
    for i,(h,r) in enumerate(prof):
        o=cen+axis*h+(np.asarray(bow,float)*(4*T[i]*(1-T[i])) if bow is not None else 0)
        for j in range(nt+1):
            th=2*pi*(j%nt)/nt; rr=r*(1+(bump(T[i],th) if bump else 0)); P.append(o+rr*(a*cos(th)+b*sin(th))); C.append(col(T[i],th))
    P=np.array(P); N=normals(P,k,nt+1,True); mid=np.repeat(np.array([cen+axis*h for h,_ in prof]),nt+1,0); s=np.sign((N*(P-mid)).sum(1)); N*=np.where(s==0,1,s)[:,None]
    for row,sg in ((0,-1),(k-1,1)):
        if prof[row,1]<.3: N[row*(nt+1):(row+1)*(nt+1)]=axis*sg
    A=np.zeros((len(P),6)); A[:,0]=bend_of(np.array([cen[1]+4]),flex)[0] if bend is None else bend; A[:,1]=what; A[:,2]=np.repeat(T,nt+1); A[:,3]=np.tile(np.arange(nt+1)/nt,k); A[:,4]=R.rand(); A[:,5]=shine
    m.add(P,N,C,A,grid(k,nt+1))
def ball(r,h=None,k=15,flat0=0,flat1=0,pw=1.0):      # a profile: round, h from end to end
    h=2*r if h is None else h; t=np.linspace(0,1,k); return [(-h/2+h*(1-cos(pi*q))/2,r*sin(pi*q)**pw) for q in t]
def bend_at(p,flex=1): return float(bend_of(np.array([p[1]]),flex)[0])
def blossom(m,cen,face,n,L,W,cup,c0,c1,eye=None,eyer=.8,shape='petal',flex=1,rows=1,shine=.15,nu=7,nv=5,fold=.25,curl=0,edge=None):
    """petals round a point; face: where it looks; cup: 0 flat open .. 80 nearly shut"""
    cen=np.asarray(cen,float); f=unit(face); a=unit(np.cross(f,(.1,1,.05) if abs(f[1])<.95 else (1,0,0))); b=np.cross(f,a); be=bend_at(cen,flex)
    for r_ in range(rows):
        for i in range(n):
            q=Mesh(); st=R.get_state(); leaf(q,(0,0,0),0,L*(1-.16*r_),W*(1-.10*r_),cup+r_*14+rnd(-4,4),cup+r_*14-curl,shape,c0,c1,fold=fold,what=PETAL,shine=shine,nu=nu,nv=nv,edge=edge,jit=.03)
            P,N,C,A,F=q.done(); th=2*pi*(i+.5*r_)/n+rnd(-.07,.07); e=a*cos(th)+b*sin(th); s=np.cross(f,e)
            T=np.stack([e,f,s],0); A[:,0]=be; m.add(P@T+cen+f*.05*i,N@T,C,A,F)
    if eye is not None: lathe(m,cen+f*eyer*.4,f,ball(eyer,eyer*1.2,7),lambda t,th:mixc(eye,np.asarray(eye)*.75,.5+.5*sin(th*7+t*20)),nt=12,shine=.1,bend=be,what=PETAL)
def spin(n,off=0,j=8): return [off+360*i/n+rnd(-j,j) for i in range(n)]

# ------------------------------------------------------------------------------------------------ the crops
# Placed by what is seen in the game's pictures: x dots from the middle, u dots up, f dots towards the camera from an upright plane.
GU=[0.]
def P(x,u,f=0): y=(u-GU[0]+f*BACK)/UP; return np.array([x,y,-f],float)
def pt(a): return P(*a)
SU=np.array([0,UP,BACK]); SN=np.array([0,BACK,-UP])        # up in the picture; towards the camera
def rgb(*h): return tuple((int(x[0:2],16)/255,int(x[2:4],16)/255,int(x[4:6],16)/255) for x in h)
def L(m,a,b,W,c,arch=0,belly=None,shape='oval',roll=0,dup=True,teeth=0,nteeth=8,lobes=0,nlobes=4,fold=.20,wave=.07,flex=1,what=LEAF,shine=.22,nu=15,nv=7,edge=None,jit=.05,stem=None,df=4.0):
    """a leaf from a to b; W: half its width as seen; arch: how far its middle is lifted; belly: how far it comes forward"""
    if dup:      # another one behind it, so that the plant has depth
        s=lambda q,k:(q[0]*k,q[1]-.8 if q[1]>GU[0]+1.5 else q[1],(q[2] if len(q)>2 else 0)-df)
        dk=[mixc(x,np.asarray(x)*.62,.8) for x in c]; L(m,s(a,1),s(b,.90),W*.88,dk,arch,belly,shape,-roll,False,teeth,nteeth,lobes,nlobes,fold,wave,flex,what,shine,nu,nv,None,jit)
    a=(a[0],a[1],a[2] if len(a)>2 else 0); b=(b[0],b[1],b[2] if len(b)>2 else 0); t=np.linspace(0,1,nu); ln=math.hypot(b[0]-a[0],b[1]-a[1]); bl=ln*.13 if belly is None else belly
    X=a[0]+(b[0]-a[0])*t; U=a[1]+(b[1]-a[1])*t+arch*4*t*(1-t); Fw=a[2]+(b[2]-a[2])*t+bl*4*t*(1-t)
    C=np.array([P(x,u,f) for x,u,f in zip(X,U,Fw)]); dx=np.gradient(X); du=np.gradient(U); l=np.hypot(dx,du)+1e-9; dx/=l; du/=l
    side=np.stack([-du,dx*UP,dx*BACK],1); no=R.rand(); br=1+rnd(-jit,jit)*2; ph=rnd(0,6); w=W*SHAPE[shape](t); x=np.linspace(-1,1,nv); Q=np.zeros((nu,nv,3)); col=np.zeros((nu,nv,3)); ro=math.tan(radians(roll))
    for j,q in enumerate(x):
        ww=w*(1-lobes*np.abs(np.sin(pi*nlobes*t+(.35 if q<0 else 0)))**1.5*abs(q)**2)
        if teeth: ww=ww*(1+teeth*(np.mod(t*nteeth+(.5 if q<0 else 0),1)-.5)*abs(q)**4)
        Q[:,j]=C+side*(q*ww)[:,None]+SN*(-fold*abs(q)**1.05*ww+ro*q*ww+wave*W*np.sin(t*10+ph+q*2)*abs(q)**2)[:,None]
        for i in range(nu):
            k=np.clip(.10+.80*t[i]+.18*(1-abs(q)),0,1); z=mixc(c[0],c[1],k)
            if edge is not None: z=mixc(z,edge,max(abs(q)**4*.7,max(0,t[i]-.8)*3*.6))
            col[i,j]=z*br
    low=Q[:,:,1].min(1); lift=np.maximum(.25-low,0); Q[:,:,1]+=lift[:,None]*(1 if m.root is None else 0)
    Q=Q.reshape(-1,3); A=np.zeros((nu*nv,6)); A[:,0]=bend_of(Q[:,1],flex)+np.repeat(t**2*ln/90.*flex,nv); A[:,1]=what; A[:,2]=np.repeat(t,nv); A[:,3]=np.tile(x*.5+.5,nu); A[:,4]=no; A[:,5]=shine
    N=normals(Q,nu,nv,False); N*=np.sign((N@SN))[:,None]+1e-9; m.add(Q,N,col.reshape(-1,3),A,grid(nu,nv))
    if stem is not None: tube(m,[pt(a)*(1-k)+np.array([stem[0],(stem[1]-GU[0])/UP,0])*k for k in np.linspace(1,0,5)],.4,.3,c[0],c[1],flex,n=6)
def PR(m,a,b,W,c,cx=0,**k):
    for sg in (-1,1):
        q=dict(k); q['roll']=sg*k.get('roll',12); L(m,(cx+sg*a[0],)+tuple(a[1:]),(cx+sg*b[0]+rnd(-.35,.35),b[1]+rnd(-.35,.35))+tuple(b[2:]),W,c,**q)
def T(m,pts,r0,r1,c0,c1=None,k=10,**o):       # a stalk through points of the picture
    p=np.array([pt(a) for a in pts]); d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]; d/=d[-1]; t=np.linspace(0,1,k)
    if len(p)>2:
        q=np.array([np.interp(t,d,p[:,i]) for i in range(3)]).T
        for _ in range(3): q[1:-1]=(q[:-2]+2*q[1:-1]+q[2:])/4
    else: q=np.array([np.interp(t,d,p[:,i]) for i in range(3)]).T
    tube(m,q,r0,r1,c0,c0 if c1 is None else c1,**o)
def up_at(a): return bend_at(pt(a),.6)
def turnip(s):
    m=Mesh(); c=rgb('4a7a3c','78b25a')
    if s==1:
        GU[0]=2.5; T(m,((0,2.5),(0,8.5)),.8,.6,c[0]); PR(m,(.4,7.6),(10.6,6.0),2.5,c,arch=2.6,shape='spoon2',lobes=.15,nlobes=2); PR(m,(.4,8),(6.4,13.4),2.6,c,arch=1.6,shape='spoon2',lobes=.18,nlobes=2)
    else:
        GU[0]=1.0
        def cc(t,th): return mixc((.93,.91,.80),(.66,.70,.56),max(0,min(1,(t-.55)*4)))
        lathe(m,P(0,5.6,0),(0,1,0),ball(6.9,9.6,17,pw=.8),cc,lambda t,th:.015*sin(th*5),nt=36,shine=.4,bend=0)
        L(m,(0,10.5,2),(0,18.6,2),3.0,c,shape='spoon2',lobes=.15,nlobes=3)
        PR(m,(1.4,10.5,2),(7.4,22.8,2),4.4,c,arch=.8,shape='spoon2',lobes=.22,nlobes=2.6,wave=.10,nu=19,nv=9); PR(m,(5.5,18.5,1),(12.2,19.8,1),1.3,mixc2(c,.72),shape='lance'); PR(m,(3.4,10.0,3),(12.8,11.6,4),3.4,c,arch=1.0,shape='spoon2',lobes=.20,nlobes=2.4,wave=.10,nv=9)
    return m
def mixc2(c,k): return [np.asarray(x)*k for x in c]
def potato(s,flowers=True):
    m=Mesh(); GU[0]=-.5; c=rgb('4b7a30','6fae42'); d=mixc2(c,.70); st=rgb('6a7044','7c8450')
    if s==1:
        T(m,((1.2,-.5),(1,6),(0,16)),.6,.4,*st)
        for a,b,W,k,f in (((-.3,14.5),(-5,18.3),1.3,c,0),((-.5,12.5),(-6.2,12.8),1.9,d,-2),((.8,12.5),(5.6,12.6),2.0,d,-2),((-2,9.5),(-9,8.6),1.0,d,-1),((-1,9.6),(-9.2,4),2.3,c,2),((1.5,9.5),(6.3,6.6),2.1,c,1),((.4,7),(-3,.6),2.2,c,3),((3,7.4),(8.6,-.4),2.0,c,3),((.5,11),(-3.6,9.4),1.9,c,2),((1,11),(4,9),1.8,d,0)): L(m,a+(f,),b+(f+1,),W,k,arch=.8,roll=rnd(-14,14))
    else:
        T(m,((0,-.5),(1,12),(2,20)),.7,.5,*st)
        for a,b,W,k,f in (((-2,14),(-7.4,18.4),1.7,d,0),((-3,14.6),(-12,12.8),1.0,d,-1),((-1.5,13),(-12,9.6),3.7,c,1),((2.5,13.6),(9.4,11.4),3.1,c,1),((-1,9),(-10,4.8),2.9,c,3),((2.5,9.6),(10.4,7.8),2.5,d,0),((0,9.5),(-1.8,2.6),3.4,c,4),((1,9.5),(4.4,1.4),2.9,c,4),((4.6,8.4),(11.6,.8),2.4,c,3),((-3,6),(-6,2.6),2.0,c,4),((0,13.5),(0,8),2.6,d,2)): L(m,a+(f,),b+(f+1,),W,k,arch=.9,roll=rnd(-14,14))
        if flowers:
            for x,u in ((-4.2,24.8),(-3.8,20.2),(-.2,23.6),(.8,18.6),(3.8,21.4),(7.0,20.0),(7.6,16.9),(3.2,15.9),(-.9,20.8),(4.6,18.6)): f=2+rnd(-1,2); T(m,((1.6,14),(x,u,f-.6)),.25,.2,*st,k=5,n=5); blossom(m,P(x,u,f),(x*.05+rnd(-.2,.2),.45,-.9),5,2.9,1.6,10,rgb('c9c5b0')[0],(.98,.97,.90),(.80,.72,.14),.62,nu=6)
    return m
def palm(m,foot,p,face,az,size,c,droop=.10,cup=.08,k=1.):
    """a broad leaf with five points, toothed, on its own stalk: from foot to p, where the blade begins; face: where its upper side looks; az: where its tip points"""
    p=np.asarray(p,float); n=unit(face); d=np.array([cos(radians(az)),0,sin(radians(az))]); d=unit(d-n*(d@n)); e=np.cross(n,d); br=k*(1+rnd(-.07,.07)); no=R.rand(); ph=rnd(0,6); be=bend_of(np.array([p[1]]),1)[0]
    mid=np.radians([-124,-60,0,60,124]); cut_=np.radians([-172,-93,-30,30,93,172]); tip=(.74,.92,1.12,.92,.74); val=(.30,.60,.70,.70,.60,.30); nr,nt=12,17
    for l in range(5):
        F=np.r_[np.linspace(cut_[l],mid[l],nt//2+1),np.linspace(mid[l],cut_[l+1],nt//2+1)[1:]]; w=np.r_[np.linspace(0,1,nt//2+1),np.linspace(1,0,nt//2+1)[1:]]; edge=np.r_[[val[l]]*(nt//2),[val[l+1]]*(nt//2+1)]
        rim=edge+(tip[l]-edge)*(w**1.25); rim=rim*(1+.055*(np.arange(nt)%2)*(w<.95)); Q=np.zeros((nr,nt,3)); C=np.zeros((nr,nt,3))
        for a,t in enumerate(np.linspace(0,1,nr)):
            r=t*rim*size; h=size*(cup*np.sin(t*pi*.55)-droop*(t*rim)**2*1.15-.075*t*(w**2)+.035*t*t*np.sin(F*7+ph))      # sunk along the big veins, hanging at the rim
            Q[a]=p+np.outer(r*np.cos(F),d)+np.outer(r*np.sin(F),e)+np.outer(h,n)
            for b in range(nt): C[a,b]=mixc(mixc(c[0],c[1],np.clip(.12+.80*t+.10*np.sin(F[b]*5+ph),0,1))*(.90+.10*np.cos(t*9*pi+w[b]*7)),np.asarray(c[1])*1.30,.40*(w[b]>.98)*(1-.55*t))*br
        Q=Q.reshape(-1,3); N=normals(Q,nr,nt,False); N*=np.sign(N@n)[:,None]+1e-9; N[:nt]=n
        A=np.zeros((len(Q),6)); A[:,0]=be+np.repeat(np.linspace(0,1,nr)**2*size/70.,nt); A[:,1]=LEAF; A[:,2]=np.repeat(np.linspace(0,1,nr),nt); A[:,3]=np.tile(np.r_[np.linspace(0,.5,nt//2+1),np.linspace(.5,1,nt//2+1)[1:]],nr); A[:,4]=no; A[:,5]=.24; m.add(Q,N,C.reshape(-1,3),A,grid(nr,nt))
    f=np.asarray(foot,float); q=np.linspace(0,1,9)[:,None]; tube(m,f*(1-q)+p*q+np.array([0,1,0])*(4*q*(1-q)*1.2)-n*.12*q,.52,.36,np.asarray(c[0])*.95,mixc(c[0],c[1],.8),n=7)
def gherkin(m,pts,r0,small=False):
    """a cucumber through these points, from its stalk on: ribbed, with warts, paler at its end"""
    p=np.array(pts,float); d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]; d/=d[-1]; n=40; q=np.linspace(0,1,n); ax=np.array([np.interp(q,d,p[:,i]) for i in range(3)]).T
    for _ in range(30): ax[1:-1]=(ax[:-2]+2*ax[1:-1]+ax[2:])/4
    r=r0*np.minimum(1,.42+(q*5.5)**.8)*np.sqrt(np.clip(1-np.clip((q-.86)/.1402,0,1)**2.2,0,1))*np.sqrt(np.clip(q/.03,0,1)); d_=np.gradient(ax,axis=0); d_/=np.linalg.norm(d_,axis=1)[:,None]; nt=40; X=[];C=[]
    for i in range(n):
        a_=unit(np.cross(d_[i],(.2,.1,1.))); b_=np.cross(d_[i],a_)
        for j in range(nt+1):
            th=2*pi*(j%nt)/nt; rib=.5+.5*cos(th*9); wart=max(0,cos(th*9))**4*max(0,sin(q[i]*42+(int(th*9/(2*pi)+.5)%2)*pi))**5*(.05<q[i]<.93); X.append(ax[i]+r[i]*(1+.025*rib+.10*wart)*(a_*cos(th)+b_*sin(th)))
            z=mixc((.055,.235,.085),(.13,.40,.13),rib); z=mixc(z,(.60,.74,.34),max(0,min(1,(q[i]-.55)*1.9))*(1-rib)**2*.85); z=mixc(z,(.66,.76,.38),max(0,(q[i]-.90)*7)*.7); C.append(mixc(z,(.62,.76,.40),wart*.55))
    X=np.array(X); N=normals(X,n,nt+1,True); N*=np.sign((N*(X-np.repeat(ax,nt+1,0))).sum(1))[:,None]+1e-9; N[:nt+1]=-d_[0]; N[-nt-1:]=d_[-1]
    A=np.zeros((len(X),6)); A[:,0]=.10; A[:,1]=SKIN; A[:,2]=np.repeat(q,nt+1); A[:,3]=.5; A[:,4]=.4; A[:,5]=.62; m.add(X,N,C,A,grid(n,nt+1))
    if not small: blossom(m,ax[-1]+d_[-1]*.1,d_[-1],5,1.5,.6,55,(.62,.46,.12),(.80,.66,.22),curl=-20,nu=5)
def curl(m,p,az,L_,c):      # a tendril that winds itself up
    a=radians(az); q=np.linspace(0,1,30); w=q*q*13; r=1.15*q*(1.25-q); X=np.array([np.asarray(p,float)+np.array([cos(a),0,sin(a)])*(L_*t+rr*cos(v))+np.array([0,1,0])*(L_*.55*t+rr*sin(v)) for t,v,rr in zip(q,w,r)]); tube(m,X,.20,.12,*c,n=5)
def cuke(s,flower=True):
    """a low bush: broad five-pointed leaves on their own stalks all round, yellow flowers, the cucumbers hanging out of it on the right as in the game"""
    m=Mesh(); GU[0]=0; c=rgb('123c20','469048'); hi=rgb('1c5228','5fae56'); d=rgb('0f301a','347a3c'); st=rgb('3c7a3a','7db35c')
    gold=((.90,.66,.03),(1.,.88,.12),(.80,.52,.05))
    def ring(n,off,r,y,size,tilt,c_,j=7,skip=(),k=1.):
        for q in range(n):
            az=360*(q+off)/n+rnd(-j,j)
            if q in skip: continue
            a=radians(az); o=np.array([cos(a),0,sin(a)]); t=radians(tilt+rnd(-5,5)); palm(m,o*.9+np.array([0,.1,0]),o*r+np.array([X0,y+rnd(-.6,.6),0]),o*sin(t)+np.array([0,cos(t),-.42]),az+rnd(-12,12),size*rnd(.93,1.07),c_,k=k)
    X0=0.
    if s==1: ring(3,.32,3.2,5.4,7.0,20,d,k=.72); ring(5,.1,5.6,8.4,8.6,24,c,k=.90); ring(3,.40,2.0,13.6,7.0,12,hi); curl(m,(2,13,0),30,6,st)
    elif s==2:
        ring(3,.80,3.4,5.0,6.6,22,d,k=.72); ring(5,.55,5.0,8.2,8.2,26,c,k=.90); ring(3,.1,2.2,13.4,6.8,12,hi)
        if flower: tube(m,[(1.2,10,-1),(1.8,15,-3),(1.8,18.2,-4)],.35,.3,*st); blossom(m,(1.8,18.4,-4.2),(.05,.75,-.65),5,3.5,1.8,28,*gold,.8,curl=16); blossom(m,(-5.6,9.6,-6.0),(-.3,.7,-.7),5,2.5,1.3,34,*gold,.6,curl=14)
        curl(m,(-1,14,0),160,5,st)
    else:
        ring(4,.55,4.4,5.4,7.0,24,d,k=.72); ring(6,.05,6.6,10.4,8.6,24,c,skip=(5,),k=.90); ring(4,.62,3.2,16.2,7.6,14,hi); palm(m,(0,.1,0),(-.6,20.0,1.6),(-.05,1,-.5),215,5.8,hi)
        tube(m,[(1,13,-2),(3.0,15.2,-6),(4.2,14.2,-7.6)],.5,.45,*st); gherkin(m,[(4.2,14.2,-7.6),(5.4,10.4,-9.2),(7.6,5.8,-10.2),(11.6,2.1,-10.8)],2.2)
        tube(m,[(0,8,-2),(-1.6,8.4,-8),(-2.6,7.0,-9.6)],.42,.36,*st); gherkin(m,[(-2.6,7.0,-9.6),(-3.2,4.4,-10.6),(-5.2,1.7,-11.4),(-8.8,1.5,-11.8)],1.55,True)
        if flower: blossom(m,(-2.2,15.6,-9.6),(-.1,.6,-.8),5,2.7,1.4,30,*gold,.65,curl=14); tube(m,[(-.6,11,-3),(-1.8,14.4,-8.4),(-2.2,15.4,-9.5)],.28,.25,*st)
        curl(m,(3,19,0),20,6,st)
    return m
def berry(m,p,r,h,tilt=(0,-1,0)):
    red=lambda t,th:mixc(mixc((.98,.62,.32),(.86,.22,.13),min(1,t*2.6)),(.50,.05,.05),max(0,t-.55)*1.8) if (sin(th*9+3*pi*(int(t*11)%2))*sin(t*11*pi)**2)<.82 else np.array([.97,.80,.42])
    prof=[(h*q,r*(sin(pi*min(.5,q*1.9+.05))**.8 if q<.25 else (1-((q-.25)/.75)**2.6)**.62)) for q in np.linspace(0,1,20)]
    lathe(m,p,tilt,prof,red,lambda t,th:-.03*max(0,sin(th*9+3*pi*(int(t*11)%2))),nt=40,shine=.7,bend=bend_at(p,.7)); ax=unit(tilt)
    for i in range(7): leaf(m,np.asarray(p)-ax*.1,i*360/7+rnd(-8,8),r*.8,r*.22,8,-34,'lance',(.20,.44,.14),(.38,.62,.22),nu=6,nv=3,flex=.7)
def strawberry(s):
    m=Mesh(); c=rgb('37702b','5da344'); d=rgb('284e22','427c33'); o=dict(teeth=.50,nteeth=8,fold=.36,nu=17,nv=7)
    if s==1:
        GU[0]=1.2; T(m,((-1,1.2),(-1,9)),.45,.4,*c); L(m,(-1,8.2,1),(-1,15.2,0),2.9,c,**o); PR(m,(.6,10),(8.0,11.8),1.7,c,cx=-1,arch=.4,**o); PR(m,(.6,8.6,1),(11.8,7.8,1),2.1,c,cx=-1,arch=.7,**o); PR(m,(.5,7,2),(5.6,3.0,3),1.9,d,cx=-1,arch=.6,**o); L(m,(-1,6,3),(-1,1.6,3),1.3,d,**o)
    else:
        GU[0]=0; T(m,((0,0),(0,20)),.55,.45,*c)
        for y in (17,12,8): PR(m,(.3,y-1.5,-2),(7.5,y-1,-2),2.6,mixc2(d,.75),arch=1,**o)
        L(m,(0,17.6,2),(0,26.4,0),3.0,c,**o); PR(m,(.5,19.6,1),(8.2,20.6,1),2.2,c,arch=1.2,**o)
        PR(m,(1,14.4,1),(12.8,15.8,1),2.3,c,arch=1.0,**o); PR(m,(1,14,2),(6.4,18.2,0),1.7,d,**o)
        PR(m,(1,10.6,2),(15.2,9.8,2),2.5,c,arch=1.3,**o); PR(m,(1,12,1),(9.8,13.2,1),1.8,d,**o)
        PR(m,(.8,8,3),(9.6,4.8,4),2.3,c,arch=1.0,**o); PR(m,(.8,5.6,3),(5.4,3.0,4),1.6,d,**o); L(m,(0,6.4,4),(0,0.2,4),1.9,c,**o)
        if s==3:
            for p,r,h in ((P(-6.4,12.0,8),4.1,10.3),(P(6.0,12.0,8),4.1,10.3),(P(-.2,17.6,5),2.9,5.6)): T(m,((0,16,3),(p[0]*.6,14 if r>3 else 18.6,5)),.3,.25,*c,k=5); berry(m,p,r,h,(0,-1,.08))
    return m
def cabbage(s):
    m=Mesh(); pale=(.70,.86,.52)
    if s==1:
        GU[0]=2.4; PR(m,(1,6.4),(9.2,8.8),2.3,rgb('3f6438','567f46'),cx=-1,arch=.6,shape='spoon2'); PR(m,(.3,3.6,1),(6.4,15.4,1),2.1,rgb('5c9444','7dbd55'),cx=-1,arch=-.6,shape='spoon2',fold=-.4,edge=pale)
    elif s==2:
        GU[0]=1.4; o=rgb('3c6033','5d8f4c'); q=rgb('456f3a','76aa5c'); cx=-1; bb=dict(shape='round',fold=-.32,wave=.13,nu=17,nv=9)
        lathe(m,P(cx,10.4,2),(0,1,-.15),ball(4.2,8.6,15),lambda t,th:mixc((.34,.55,.27),(.60,.82,.42),t),lambda t,th:.05*sin(th*3+4*t),nt=28,shine=.25,bend=0)
        PR(m,(2.6,5.5,-2),(8.4,16.4,-2),4.0,q,cx=cx,edge=pale,**bb); PR(m,(2.2,6.4,2),(7.4,12.8,3),2.8,o,cx=cx,**bb); PR(m,(2,7.6,2),(11.0,5.6,3),3.4,o,cx=cx,edge=pale,**bb); PR(m,(1,6.4,5),(7.4,2.8,6),3.0,o,cx=cx,edge=pale,**bb); L(m,(cx,9.6,6),(cx,2.0,7),4.6,o,edge=pale,**bb)
    else:
        GU[0]=-.4; a=rgb('4f7d43','7fb25c'); b=rgb('3a5f35','5c8a4a'); bb=dict(shape='round',fold=-.36,wave=.07,nu=19,nv=11,flex=.35,shine=.18)
        def cc(t,th): v=abs(sin(th*4.5+.6*sin(t*9))); return mixc(mixc((.42,.70,.28),(.60,.86,.42),t),(.84,.93,.70),max(0,1-v*5)*.65)
        lathe(m,P(0,10.2,3),(0,1,-.22),ball(6.6,14.0,21),cc,lambda t,th:.03*sin(th*3+4*t)-.02*max(0,1-abs(sin(th*4.5+.6*sin(t*9)))*5),nt=44,shine=.3,bend=0)
        L(m,(0,3,-3),(0,18.8,-3),8.2,a,edge=(.62,.86,.46),**bb); PR(m,(3.4,1.5,0),(8.0,18.2,0),4.6,a,edge=pale,**bb)
        PR(m,(4.0,1.0,2),(13.8,9.0,2),3.9,b,arch=-1.0,edge=(.44,.62,.36),**bb); PR(m,(3.0,-.4,7),(8.4,9.2,7),3.9,a,edge=pale,**bb); L(m,(0,-.4,9),(0,8.0,9),4.8,a,edge=pale,dup=False,**bb)
    return m
def tomato(s):
    m=Mesh(); GU[0]=3; c=rgb('4c7d31','75b047'); d=rgb('2a4a24','3c6430'); st=rgb('5b7a48','7f9a66'); o=dict(lobes=.20,nlobes=2.6,wave=.08,nu=17)
    if s==1: T(m,((0,3),(0,8)),.8,.7,*st); PR(m,(.6,7.6),(12.0,7.4),2.5,c,arch=2.9,shape='spoon2',lobes=.12,nlobes=2.4); return m
    T(m,((0,3),(0,18 if s==2 else 22)),1.0,.6,*st)
    if s==2:
        PR(m,(.8,10.6,2),(13.6,8.0,2),3.5,c,arch=2.2,shape='spoon2',**o); PR(m,(.8,14.8),(9.4,14.6),1.9,d,arch=1.0,**o); PR(m,(.8,16.6,1),(10.6,18.6,1),2.3,c,arch=2.8,shape='spoon2',**o); return m
    PR(m,(.4,14,-3),(9.6,13.4,-3),3.2,d,arch=1,**o); PR(m,(.4,11,2),(13.8,8.6,2),3.0,c,arch=1.6,shape='spoon2',**o); PR(m,(.4,20,-2),(8,18.6,-2),3.0,d,arch=2,**o)
    PR(m,(.2,22.4,2),(9.4,24.4,2),2.6,c,arch=2.0,shape='spoon2',**o); PR(m,(2.4,22.4,3),(9.2,15.8,4),2.7,c,arch=1.6,shape='spoon2',**o)
    red=s==4; r=8.7 if red else 4.7; p=P(.3,12.6 if red else 14.4,7 if red else 5)
    def cc(t,th): return mixc((.95,.36,.20) if red else (.52,.74,.34),(.68,.18,.10) if red else (.30,.50,.20),abs(t-.62)*1.5)
    ax=(0,1,-.10); lathe(m,p,ax,ball(r,r*1.46,19,pw=.82),cc,lambda t,th:.03*cos(th*5)*t**2,nt=44,shine=.85,bend=.12); top=p+unit(ax)*r*.70
    for a in spin(6): leaf(m,top,a,r*.50,r*.13,16,-30,'lance',(.20,.42,.14),(.36,.60,.22),nu=7,nv=3,flex=.4)
    T(m,((0,21),(.3,19.4,5)),.5,.6,*st,k=5); return m
def husk(m,cx,open_):
    c=rgb('3f7040','6da552'); st=rgb('3a6234','4f8044')
    if open_:
        def cc(t,th): return mixc((.96,.80,.18),(.76,.60,.10),.5+.5*cos(th*13)*.7)
        n=64; prof=[(18.5*q,4.9*min(1,(q*2.6+.18)**.8)*min(1,((1.001-q)*4.6)**.5)) for q in np.linspace(0,1,n)]
        lathe(m,P(cx,3.6,3),(0,1,.02),prof,cc,lambda t,th:.07*abs(cos(th*6.5))**.6*abs(sin(t*pi*19))**.6-.04,nt=52,shine=.6,bend=.18)
        for sg in (-1,1): L(m,(cx+sg*.6,.6,7),(cx+sg*6.6,15.8,5),4.0,rgb('48753f','7aa95f'),arch=-1.8,roll=sg*20,fold=-.3,nu=19,nv=9,dup=False,flex=.6,edge=(.44,.70,.34)); L(m,(cx+sg*1.6,2.4,2),(cx+sg*7.4,14.6,1),3.4,mixc2(c,.80),arch=-1.4,roll=sg*24,dup=False,flex=.6)
        L(m,(cx,.2,7.6),(cx,8.4,8),3.4,rgb('48753f','74a259'),dup=False,flex=.6,nv=9,shape='lance')
    else:
        lathe(m,P(cx,4.2,3),(0,1,.02),[(14.6*q,4.5*min(1,(q*3.4+.2)**.8)*min(1,((1.001-q)*1.9)**.75)) for q in np.linspace(0,1,22)],lambda t,th:mixc((.30,.52,.26),(.56,.78,.38),.5+.5*sin(th*9)),lambda t,th:.05*sin(th*9),nt=54,shine=.25,bend=.18,what=STALK)
        PR(m,(.8,4.4,6),(3.4,16.4,5),2.4,c,cx=cx,arch=-.4,dup=False,flex=.6)
def corn(s):
    m=Mesh(); GU[0]=0; c=rgb('3b7f50','5cb267'); d=rgb('274b38','356a48'); st=rgb('3c7548','569a5c'); b=dict(shape='blade',fold=.42,nu=19,nv=5,wave=.05)
    if s==1: PR(m,(.3,.8),(10.2,12.2),1.7,c,arch=-.6,**b); T(m,((0,0),(0,4)),1.1,.8,*rgb('356a48','3f8454')); return m
    if s==2:
        x=1; T(m,((x,0),(x,18)),1.15,.7,*st,n=9); PR(m,(.8,8,2),(14,4.4,3),1.9,c,cx=x,arch=2.6,**b); PR(m,(.8,8.6,-1),(9,9.0,-1),1.3,d,cx=x,arch=.9,**b); PR(m,(.8,12.4,1),(12.4,14.4,1),1.8,c,cx=x,arch=1.0,**b); PR(m,(.4,17,0),(6.2,20.2,0),1.1,rgb('55a05c','7cc062'),cx=x,arch=.2,dup=False,**b); return m
    x=0 if s==3 else 1; T(m,((x,0),(x,21)),1.1,.7,*st,n=9)
    PR(m,(1.4,16.8),(12.2,19.4),1.4,c,cx=x,arch=.3,**b); PR(m,(2,12.2,1),(14,11.8,1),1.9,c,cx=x,arch=1.4,**b); PR(m,(1.6,9.4,1),(13.8,2.6,2),1.6,c,cx=x,arch=1.6,**b); PR(m,(1,8.4,-1),(9.2,8.4,-1),1.6,d,cx=x,arch=1,**b)
    husk(m,x,s==4); t=rgb('a08a4a','cdb76c')
    for a,e in ((0,26.6),(-5,27),(5.2,27),(-5.6,23.6),(5.6,23.6),(-2.4,25.4),(2.6,25.4),(-5.6,20.6),(5.6,20.6))+(((-5.6,17),(5.6,17),(-3,17.4),(3,17.4)) if s==3 else ()): L(m,(x+a*.08,20.6,4),(x+a,e,4+rnd(-1,2)),.55,t,arch=1.2 if e<22 else -.3,shape='strap',what=STALK,nu=9,nv=3,dup=False,roll=0)
    return m
def onion(s):
    m=Mesh(); GU[0]=0; c=rgb('0c3016','235f35'); w=(.72,.80,.66)
    if s==1:
        c=rgb('23602d','357f3c')
        for a in (((-.4,0),(-.4,9),(-2.2,15.2)),((.6,0),(.7,7),(3.8,14.2)),((-.4,6),(-1.6,8),(-4.2,10.2)),((.2,0),(.6,9),(.9,12.4,-2))): T(m,a,.72,.12,*c)
        T(m,((0,0),(0,3)),1.0,.8,w,(.45,.62,.42),k=4); return m
    if s==2:
        for a in (((-.3,5),(-.8,14),(-2,25.4)),((.4,5),(1.8,14),(5.8,24.6)),((-.5,6),(-1.6,12.6),(-5,18.4)),((.5,6),(1.4,12),(3.4,18.8,2)),((0,6),(.2,13),(.4,20,-2)),((.4,5),(1.2,8),(1.8,11.4,2))): T(m,a,1.15,.12,*c)
        T(m,((0,0),(0,4),(0,10)),1.15,1.2,(.88,.92,.84),(.24,.46,.26),n=10); return m
    GU[0]=2.6; x=1.2
    for a in (((.4,7),(-.4,13),(-2.2,21.2)),((1.8,7),(3.2,13),(6.8,20.4)),((.3,7),(-.8,10.4),(-3,14)),((2,7),(3.4,9.6),(5.6,13)),((x,7),(1.4,11),(1.8,14,2)),((x,7),(.6,11),(.4,16.4,-2))): T(m,a,1.15,.12,*c)
    def cc(t,th): return mixc(mixc((.86,.48,.20),(.62,.30,.11),.5+.5*sin(th*13)),(.98,.70,.42),max(0,sin(pi*t)-.7)*1.6)
    lathe(m,P(x,4.6,0),(0,1,0),[(-3+8.0*q,4.3*sin(pi*min(1,q*.93+.03))**.8*(1 if q<.70 else 1-.70*((q-.70)/.30)**.8)) for q in np.linspace(0,1,19)],cc,lambda t,th:.015*sin(th*13),nt=40,shine=.6,bend=0); return m
def onion_dry():
    m=Mesh(); GU[0]=1; c=((.42,.20,.09),(.10,.24,.12)); T(m,((0,1),(0,9)),.85,.8,(.38,.19,.08),(.50,.25,.12))
    for a in (((0,8),(-1.2,14),(-2.6,16.6),(-4,14.8)),((0,8.6),(4,12.6),(7.6,14.8),(9.8,13.0)),((-.4,8),(-4,8.4),(-7.4,5),(-9.4,1.0,2)),((.4,8.6),(5,9.8),(8.6,8.6),(10.6,5.6)),((.6,7.6),(4,6.6),(6,4),(7.6,1.2,2)),((-.3,8),(-2.4,10),(-4,8),(-4.8,4,2))): T(m,a,.75,.35,*c,k=16)
    return m
def tendril(m,pts,c=rgb('8b8a48','cdbd52'),r=.36): T(m,pts,r,.22,*c,k=30,n=6)
def gourd(m,p,r,h,bend=0):
    a,b=rgb('2f3a20','66703f')
    def cc(t,th): k=abs(cos(th*4.5))**.8; return mixc(mixc(a,b,k),(.60,.66,.42),.45*max(0,sin(th*17+9*sin(t*7))*sin(t*23+th*3)-.55)+.25*max(0,t-.75)*k)
    prof=[(h*(-.5+(1-cos(pi*q))/2),r*sin(pi*q)**.62) for q in np.linspace(0,1,23)]
    for i in (0,22): prof[i]=(prof[i][0]*.86,0.02)
    lathe(m,p,(0,1,-.05),prof,cc,lambda t,th:-.115*(1-abs(cos(th*4.5))**.55),nt=54,shine=.4,bend=bend); q=np.array(p)
    tube(m,[q+(0,h*.40,0),q+(.2,h*.50,-.2),q+(.6,h*.50+r*.22,-.5)],r*.17,r*.12,(.62,.56,.24),(.84,.76,.36),n=9,bend=bend)
def pumpkin(s):
    m=Mesh(); GU[0]=-1; c=rgb('46532e','7d9c57'); d=rgb('2a3019','48562e'); st=rgb('5c6a38','7c8a48'); ed=(.17,.18,.10); o=dict(shape='hang',lobes=.10,nlobes=2.6,teeth=.12,nteeth=6,wave=.08,nu=21,nv=9,edge=ed,shine=.12)
    if s==1:
        T(m,((0,-1,-2),(-1,10,-2),(-1,18)),.6,.5,*st); L(m,(0,15.6,0),(15.8,6.6,0),3.7,c,arch=3.2,**o); L(m,(-2,16,-1),(-9,16.4,-1),2.4,d,arch=.6,**o); L(m,(-1,16.4,-1),(3,18.4,-2),2.0,d,**o)
        q=dict(o); q.update(edge=(.36,.46,.24),fold=.10); L(m,(-1.6,17.4,3),(-1.8,-.8,5),8.7,rgb('5a7642','8cb66a'),belly=1.2,shape='disc',nu=25,nv=13,dup=False,**{k:v for k,v in q.items() if k not in('shape','nu','nv')})
        tendril(m,((-2,18),(-3,20),(-1.2,22),(-2.6,24.4))); tendril(m,((1,17),(4,20.4),(7.4,20.6),(6.6,24),(9.6,25.4),(9.6,28))); return m
    hi=s==3; y=0 if not hi else 8
    if hi: gourd(m,P(0,6.2,3),10.0,13.2)
    else: gourd(m,P(1,2.4,6),5.9,7.0)
    T(m,((0,-1,-4),(0,y+9.6)),.7,.5,*st)
    L(m,(.4,y+9.4,1),(-15.4 if hi else -15.2,y+3.6,2),4.0,c,arch=3.6,**o); L(m,(.6,y+9.4,1),(13.9 if hi else 15.0,y+4.6,2),3.9,c,arch=3.4,**o); PR(m,(.4,y+9.4,-1),(6.4,y+11.6,-1),2.5,d,**o); L(m,(0,y+9,-1),(0,y+13.4,-2),2.4,d,**o)
    for sg in (-1,1): L(m,(sg*.8,y+10,4),(sg*6.6,y+5.4 if not hi else y+6,5.5),2.4,c,arch=1,**o)
    tendril(m,((-1,y+10),(-3,y+13),(-1.4,y+14.6),(-2.6,y+16.6))); tendril(m,((1,y+10),(4,y+13),(7.6,y+13),(6.8,y+16.6),(9.6,y+18),(10,y+20.6)) if not hi else ((1,y+10),(4,y+12.4),(7,y+12.6),(6,y+16),(9.4,y+17),(9,y+20))); return m
def pineapple(s):
    m=Mesh(); c=((.02,.20,.12),(.06,.42,.24)); GU[0]=1.4 if s<3 else 0
    def spikes(x,u,n,ln,e0,e1,W=1.0,r=1,f=0,k=1):
        for a in spin(n,rnd(0,90)): leaf(m,P(x,u,f)+np.array([cos(radians(a))*r,0,sin(radians(a))*r]),a,ln*rnd(.85,1.1),W,e0+rnd(-9,9),e1,'blade',mixc2(c,k)[0],mixc2(c,k)[1],fold=.8,teeth=.25,nteeth=8,nu=11,nv=5,flex=.5,edge=(.22,.52,.32),shine=.35)
    def fruit(x,u0,u1,r,f=0):
        n=max(7,int(r*1.8)); h=(u1-u0)/UP; rows=int(h*.72)
        def eye(t,th): u=th*n/(2*pi); v=t*rows; return min(abs(sin(pi*(u+v*.5))),abs(sin(pi*(u-v*.5))))
        def cc(t,th): e=eye(t,th); q=.5+.5*sin(int(t*rows)*5.1+int(th*n/6.283)*3.7); return mixc(mixc((.46,.30,.04),(.90,.70,.06),min(1,e*1.8)),(.99,.88,.14) if q>.4 else (.70,.42,.04),max(0,e-.72)*2.2)
        lathe(m,P(x,u0,f),(0,1,0),[(h*q,r*min(1,(q*4.4+.18)**.55)*min(1,((1.001-q)*4.0+.10)**.5)) for q in np.linspace(0,1,48)],cc,lambda t,th:.11*min(1,eye(t,th)*1.6)-.04,nt=int(n*8),shine=.5,bend=bend_at(P(x,u0+4),.35))
    if s==1: spikes(0,1.4,11,8.2,34,6,1.1,.6); spikes(0,2,9,9.0,60,28,1.1,.5); spikes(0,2.4,6,10.4,80,64,1.0,.3)
    elif s==2: fruit(0,1.4,9.0,2.0); spikes(0,8,9,7.6,20,-6,1.1,.8); spikes(0,8.6,9,9.0,50,24,1.1,.7); spikes(0,9,7,10.4,76,58,1.0,.4)
    else:
        x,u0,u1,r=(1,4,16.4,5.3) if s==3 else (0,3.8,20.4,7.0); fruit(x,u0,u1,r); spikes(x,1.0,11,8.2,58,14,1.4,2.2 if s==3 else 3.0,k=.8); spikes(x,.4,9,7.6,34,4,1.3,2,k=.8); L(m,(x,.4,r+1.5),(x,5.8,r+1.5),2.6,mixc2(c,.7),dup=False)
        for sg in (-1,1): L(m,(x+sg*1,.4,r+1),(x+sg*5.2,6.2,r+.5),1.7,mixc2(c,.85),arch=-.6,dup=False,shape='lance')
        y=u1-.8; spikes(x,y,11,7.4,30,2,1.2,1.4); spikes(x,y+.4,10,9.2,58,32,1.2,1.1); spikes(x,y+.8,8,10.6,80,66,1.1,.6)
    return m
def eggplant(s):
    m=Mesh(); GU[0]=0; c=rgb('4f7d44','72b965'); d=rgb('3d4a30','56713f'); st=rgb('3a3338','4a4a38'); o=dict(nu=15,wave=.05)
    if s==1: T(m,((0,0),(0,8)),.95,.7,*st); PR(m,(.8,6.2,1),(11,2.8,2),2.1,c,arch=1.8,**o); PR(m,(.6,7.4),(9,11.8),2.2,c,arch=.4,**o); return m
    T(m,((0,0),(0,21)),.95,.6,*st)
    PR(m,(.8,6.6,2),(13,3.0,3),2.3,c,arch=1.6,**o); PR(m,(.8,12),(12.2,12.4),2.4,c,arch=.8,**o); PR(m,(.8,10.4,-2),(8,9.8,-2),1.4,d,arch=.4,**o); PR(m,(.8,19),(9,17.4),2.3,c,arch=.6,**o); PR(m,(1.4,20.2),(9,25),1.7,c,arch=.4,**o); PR(m,(.6,20.8,-1),(6,20.6,-1),.9,d,dup=False)
    if s==2: L(m,(0,11.4,4),(0,4.6,6),2.8,c,**o)
    if s==3:
        def cc(t,th): return mixc((.62,.48,.82),(.36,.27,.48),abs(t-.55)*1.7)
        h=20.4; prof=[(-h*q,7.1*(.50+.50*min(1,q*1.75)**1.1)*min(1,((1.001-q)*4.0)**.5)*min(1,(q*12+.15)**.5)) for q in np.linspace(0,1,28)]
        lathe(m,P(1,19.2,6),(0,1,0),prof,cc,nt=40,shine=.9,bend=.2); T(m,((0,20.6),(1,22.6,4),(1,19,6)),.7,.95,*rgb('44384c','54466a'))
        for a in spin(7): leaf(m,P(1,19.6,6),a,6.4,1.7,-14,-82,'lance',(.25,.20,.27),(.33,.28,.36),nu=9,nv=5,flex=.5,shine=.3)
    return m
def carrot(s):
    m=Mesh(); c=rgb('1f5030','3f9150'); o=dict(shape='plume',lobes=.55,nlobes=6,teeth=.35,nteeth=13,nu=41,nv=7,fold=.2,wave=.04)
    if s==1:
        GU[0]=0; T(m,((0,0),(0,6)),.9,.8,(.10,.14,.08),c[0]); L(m,(0,4.6,2),(0,14.4,1),1.9,c,**o); PR(m,(.6,4.6,1),(7.0,11.8,1),1.5,c,arch=-1.4,**o); PR(m,(.6,5.0,0),(4.4,9.4,-1),1.4,mixc2(c,.7),**o); PR(m,(.6,4.8,2),(4.9,5.2,3),1.3,mixc2(c,.8),**o); return m
    GU[0]=2; x=1.2; lathe(m,P(x,4.8,0),(0,1,0),ball(4.1,6.4,15,pw=.8),lambda t,th:mixc((1.,.58,.14),(.84,.38,.06),.35+.3*sin(t*30+sin(th*3))+.4*max(0,.35-t)),lambda t,th:.012*sin(t*40),nt=30,shine=.55,bend=0)
    T(m,((x,7),(x,10.6)),1.2,1.0,(.13,.18,.10),c[0],k=5); L(m,(x,9.8,2),(x,19.6,1),2.0,c,**o); PR(m,(.6,10,1),(6.6,17.4,1),1.5,c,cx=x,arch=-1.0,**o); PR(m,(.6,10.4,0),(3.4,15,-1),1.4,mixc2(c,.7),cx=x,**o); PR(m,(.6,10.2,2),(5.4,11.2,3),1.4,mixc2(c,.8),cx=x,**o); return m
def sweetpotato(s):
    m=Mesh(); c=rgb('55852a','86b63e'); d=rgb('46591f','5c7a2a'); st=rgb('6b7a34','a3bb6a'); o=dict(shape='heart',nu=15,nv=9,wave=.06)
    if s==1:
        GU[0]=2.4; T(m,((2.8,2.4),(-2,7),(-5,12),(-4,15.6)),.55,.35,*st); T(m,((-2,7),(-7,8.6)),.4,.3,*st,k=5); T(m,((0,5.4),(2.6,7.4)),.4,.3,*st,k=5)
        for a,b,W,k,f in (((-3.4,15.8),(-12.2,15.4),1.9,c,0),((-3.6,15.8),(.4,15.4),1.7,c,0),((-4,11.8),(-10.4,11.0),2.1,c,1),((-3.4,11.4),(2.4,10.2),2.4,c,1),((-3,7.8),(-10.2,4.8),2.6,c,3),((1,7.6),(8.2,6.4),2.6,c,3),((-2,7.6),(-3.6,3.6),1.8,c,4),((-1,9.4),(4.4,8.4),1.5,d,0)): L(m,a+(f,),b+(f+1,),W,k,arch=.8,roll=rnd(-12,12),**o)
        return m
    GU[0]=7; pa=rgb('6f9a38','c9d87a'); T(m,((-3.6,12,1),(-5,16),(-6,21)),.6,.4,*st)
    for a,b,W,k,f in (((-5.4,19.4),(-5.2,25.6),3.5,pa,0),((-6.4,19.8),(-12.2,21.6),2.3,pa,1),((-5,17.4),(-.2,18),2.5,rgb('4f7028','7fa540'),2),((-5,15.6),(-12.6,14.4),2.9,pa,2),((-4.8,15.4),(-2.6,13.6),1.8,c,2)): L(m,a+(f,),b+(f+1,),W,k,arch=.4,roll=rnd(-12,12),**o)
    def cc(t,th): return mixc((.66,.10,.42),(.50,.05,.30),.5+.5*sin(t*31+3*sin(th*2)))
    lathe(m,P(-5.0,10.4,2),(8.6,-.4,0),[(8.8*q,3.3*min(1,(q*5+.12)**.55)*(1-q**1.9)**.75) for q in np.linspace(0,1,20)],cc,lambda t,th:.04*sin(th*2+t*9),nt=28,shine=.3,bend=0)
    d=(.05-min(x[:,1].min() for x in m.p))*UP/BACK      # down to the ground, along the line of sight
    for x in m.p: x[:,1]+=d*BACK/UP; x[:,2]-=d
    return m
def spinach(s):
    m=Mesh(); GU[0]=0; c=rgb('356b36','57a14e'); d=rgb('213f22','356a35'); hi=rgb('4c9448','72c863'); o=dict(shape='spoon2',wave=.12,nu=19,nv=9)
    if s==1: L(m,(0,.6,2),(0,12.4,1),2.3,hi,**o); PR(m,(.4,1.2,1),(5.8,9.2,1),2.1,c,arch=-.8,**o); PR(m,(.6,2,2),(7.4,5.6,3),1.4,c,arch=-.4,**o); PR(m,(.3,1,0),(3.2,8.6,-1),1.8,d,**o); return m
    # a round bunch: the stalks stand in a ring on the ground and lean out, the leaves go all round, lower ones outward, the heart upright
    X,Z=1.0,2.2; rib=rgb('4f8a42','86c46c'); earth=(.30,.27,.14); R0=2.9
    def stalk(th,r0,r1,h,w,k=1.):
        a=np.array([cos(th),0,sin(th)]); q=[np.array([X,0,Z])+a*r+np.array([0,y,0]) for r,y in ((r0,.02),(r0*.93,1.2),(r0*.92,3.6),(r0*1.0,7.2),(r0+(r1-r0)*.55,h*.86),(r1,h))]; t=np.linspace(0,1,14); d=np.linspace(0,1,6); q=np.array([[np.interp(v,d,[p[n] for p in q]) for n in range(3)] for v in t])
        z=Mesh(); tube(z,q,w*1.12,w*.72,np.asarray(rib[0])*k,np.asarray(rib[1])*k,n=9); P_,N,C,A,F=z.done(); g=np.clip(1-P_[:,1:2]/2.6,0,1)**1.5; m.add(P_,N,C*(1-.62*g)+np.array(earth)*.62*g,A,F)
    for n in range(11): stalk(2*pi*n/11+.2,R0,4.3,11.6,1.02)
    for n in range(6): stalk(2*pi*n/6,1.3,2.0,12.5,1.0,.8)
    def ring(n,off,r,y,Ln,W,e0,e1,c_,j):
        for q in range(n):
            th=360*(q+off)/n+rnd(-j,j); a=radians(th); leaf(m,(X+r*cos(a),y+rnd(-.5,.5),Z+r*sin(a)),th,Ln*rnd(.93,1.07),W*rnd(.93,1.07),e0+rnd(-4,4),e1+rnd(-6,6),'spoon2',c_[0],c_[1],fold=.30,wave=.10,twist=rnd(-14,14),nu=19,nv=9,shine=.30)
    ring(7,.25,3.3,8.4,13.4,4.3,50,26,(c[0],mixc(c[1],hi[1],.5)),6); ring(6,.25,2.6,10.2,14.4,4.3,66,46,(mixc(c[0],hi[0],.5),hi[1]),6); ring(4,.75,1.2,11.6,14.4,4.1,82,70,(hi[0],rgb('80d06c','80d06c')[0]),6)
    return m
def pepper(s):
    m=Mesh(); c=rgb('084a26','14753a'); d=rgb('06301b','0c4f2a'); st=rgb('10603a','17804a'); o=dict(shape='hang',wave=.08,nu=17,shine=.4)
    if s==1: GU[0]=-3; T(m,((0,-3),(0,6.8)),.95,.8,*st); PR(m,(.4,6.4),(10.4,9.0),1.7,c,arch=1.5,**o); return m
    if s==2:
        GU[0]=-2.6; T(m,((0,-2.6),(0,19)),.95,.7,*st)
        for a,b,W,ar in (((.4,16.4),(9.8,13.8),2.1,2.8),((-.4,13),(-10,11),1.7,2.0),((-.4,6),(-9.8,1.8),2.4,1.8),((.4,6),(9.8,.8),2.9,2.2)): L(m,a+(1,),b+(2,),W,c,arch=ar,roll=rnd(-12,12),**o)
        return m
    GU[0]=0 if s==3 else -2.4; big=s==4; li=rgb('0b5c2b','169245')
    T(m,((4.4,GU[0]),(3.4,8),(5,18),(7.4,23)),.8,.5,*st)
    if not big: LL=(((6.4,23,1),(15.2,22.6,1),2.2,c,.9),((4.6,18.4,1),(-5.8,12.4,2),2.6,c,3.0),((3.8,14.4,3),(-2.4,3.0,5),2.6,li,1.0),((4.8,16,-1),(7.6,14,-1),1.9,d,.6),((4,13,0),(5.4,10,0),1.9,d,.3))
    else: LL=(((6.4,24,1),(15.2,23.6,1),2.3,c,.9),((4.4,19.6,1),(-10.2,20.0,1),2.7,c,1.4),((3.8,16.4,1),(-8,13,2),2.5,c,1.8),((3,17.6,-1),(-4.6,16.8,-1),2.0,d,.8),((3,13.4,3),(-3.4,1.8,5),3.4,li,1.0),((4.4,20,0),(6,18,0),2.6,d,.6))
    for a,b,W,k,ar in LL: L(m,a,b,W,k,arch=ar,roll=rnd(-12,12),**o)
    x,u0,u1,r=(11.6,5.2,15.8,3.9) if not big else (11.0,-2.6,17.6,8.0); h=(u1-u0)/UP; p=P(x,u1,3 if not big else 5)
    def cc(t,th): return mixc((.05,.27,.15),(.12,.48,.26),abs(cos(th*2))**.8)
    lathe(m,p,(0,1,0),[(-h*q,r*min(1,(q*7+.12)**.5)*(1-.16*q)*min(1,((1.001-q)*5)**.5)) for q in np.linspace(0,1,26)],cc,lambda t,th:-.17*(1-abs(cos(th*2))**.5)*(.5+.5*t),nt=48,shine=.9,bend=.25)
    T(m,((7.4,22.6),(x-1.6,20 if not big else 21.6,2),(x-.4,u1-.6,4 if not big else 6)),.5,.95,(.12,.44,.22),(.28,.62,.38)); return m
def lily(m,p,face,r,c0,c1,flex=1):
    blossom(m,p,face,6,r,r*.36,46,c0,c1,None,curl=30,nu=9,nv=5,fold=.3,shape='lance'); f=unit(face); lathe(m,np.asarray(p)-f*.4,f,[(0,.3),(r*.20,r*.13),(r*.44,r*.25)],lambda t,th:mixc((.62,.30,.10),(.80,.52,.12),t),nt=14,shine=.1,bend=bend_at(p),what=PETAL)
def moondrop(s):
    m=Mesh(); GU[0]=0; c=rgb('4a7430','5fa43c'); d=rgb('2c4a1c','3f6a2a'); Y=((.90,.80,.16),(1.,.96,.34)); o=dict(shape='spoon2',fold=-.30,wave=.05)
    if s==1: L(m,(.2,.4),(-8.2,8.2),1.9,c,arch=-.3,**o); L(m,(-.2,.4,1),(8.8,8.2,1),2.6,c,arch=.3,**o); return m
    T(m,((.6,0),(.3,4)),1.3,1.0,*d,k=4)
    if s==2:
        L(m,(-.6,3),(-8.8,11.6),2.4,c,arch=-.9,**o); L(m,(1,3.6),(6.8,12.8),2.7,c,arch=-.3,**o); T(m,((-.6,3),(-1.4,9),(-3,16),(-4.8,18),(-7,16.4,2)),.5,.4,*c,k=16); T(m,((.4,3,2),(1.6,9.4,3)),.4,.35,*c,k=5)
        for a,b,r in (((-6.8,16.6,2),(-8.6,11.4,2),1.6),((2.4,9.6,4),(-.2,4.4,5),1.9)):
            q0,q1=pt(a),pt(b); ln=np.linalg.norm(q1-q0); lathe(m,q0,q1-q0,[(ln*q,r*sin(pi*min(1,q*.92+.05))**.75) for q in np.linspace(0,1,12)],lambda t,th:mixc((.66,.66,.18),mixc(Y[0],Y[1],.5+.5*sin(th*3)),min(1,t*3)),lambda t,th:.05*sin(th*3),nt=18,shine=.2,bend=bend_at(q0),what=PETAL)
    else:
        L(m,(-.6,2.6),(-10.8,13.4),2.6,c,arch=-1.2,**o); L(m,(1,3.4),(5.4,17.2),2.6,c,arch=-.2,**o); T(m,((-.6,2),(-3.4,10),(-7,16.4)),.5,.4,*d); T(m,((.4,2,1),(-.2,9,2)),.5,.4,*d,k=5)
        lily(m,P(-7.7,16.9,3),(-.35,.20,-.92),5.6,*Y); lily(m,P(-.4,11.4,4),(-.62,.18,-.70),5.6,*Y)
    return m
def pinkcat(s):
    m=Mesh(); c=rgb('3f7a30','58a942'); d=rgb('2f5c26','437f34'); o=dict(fold=.2); GU[0]=-1; T(m,((0 if s!=2 else .6,-1),(0 if s!=2 else .6,4.4)),.9,.6,*d); x=-.5 if s==1 else .6 if s==2 else 0
    if s==1: PR(m,(-.3,3.6,1),(5.6,-.6,4),1.7,c,cx=x,arch=.4,**o); PR(m,(-.3,4,0),(8.6,8.8,0),2.1,c,cx=x,**o); return m
    PR(m,(-.3,3.4,2),(6.4,-.8,5),1.7,c,cx=x,arch=.6,**o); PR(m,(-.3,4,1),(10.9,5.8,1),2.0,c,cx=x,arch=.5,**o); PR(m,(.3,3.6,-1),(5,5.6,-1),1.6,d,cx=x,**o)
    P1=((.72,.40,.62),(1.,.70,.96))
    for sg in (-1,1):
        if s==2:
            T(m,((x+sg*1,2.6),(x+sg*1,14),(x+sg*2.6,16.4),(x+sg*4.6,14.2,1)),.5,.38,*c,k=16); q0,q1=P(x+sg*4.4,14.4,1),P(x+sg*6.6,9.2,2); ln=np.linalg.norm(q1-q0); lathe(m,q0,q1-q0,[(ln*q,1.6*sin(pi*min(1,q*.90+.05))**.75) for q in np.linspace(0,1,12)],lambda t,th:mixc((.42,.66,.28),(.68,.88,.42),t+.15*sin(th*3)),lambda t,th:.05*sin(th*3),nt=16,shine=.2,bend=bend_at(q0),what=PETAL)
        else:
            T(m,((sg*1.1,2.6),(sg*1.1,15.6),(sg*2.4,18.2),(sg*4.8,17.2,1)),.5,.4,*c,k=16); q0=P(sg*5.6,17.2,2); q1=P(sg*8.2,8.8,3); ax=unit(q1-q0); ln=np.linalg.norm(q1-q0); be=bend_at(q0)
            lathe(m,q0,ax,[(ln*q,3.5*min(1,(q*3.4+.02)**.55)*(1+.10*q)) for q in np.linspace(0,.80,16)],lambda t,th:mixc(mixc((.96,.62,.88),(1.,.74,.98),.5+.5*sin(th*3)),P1[0],max(0,t-.72)*2.6),lambda t,th:.05*sin(th*6),nt=36,shine=.18,bend=be,what=PETAL)
            blossom(m,q0+ax*ln*.66,ax,6,4.8,2.2,66,mixc(P1[1],P1[0],.4),(.66,.36,.58),None,curl=52,nu=9,nv=7,fold=.3,edge=(.90,.62,.84)); blossom(m,q0,ax,5,2.3,.7,30,*c,shape='lance',nu=5,nv=3)
    return m
def two(m,c,a=(-8,16),b=(6,8.4),h=8,x=-.6):
    GU[0]=0; T(m,((x,0),(x,h+.6)),.85,.7,*rgb('17801f','1a6a2a')); L(m,(x,h),a,1.6,c,arch=-.3); L(m,(x+.3,h-.2),b,1.7,c,arch=.4)
def toy(s):
    m=Mesh(); c=rgb('0a3c1c','1f7a35'); st=rgb('1b8a28','1d6c2c'); GU[0]=0; o=dict(edge=(.12,.52,.20),fold=.35)
    if s==1: two(m,c); return m
    if s==2:
        T(m,((-.6,0),(0,10)),.75,.6,*st); T(m,((-.8,2),(-2.4,6),(-4.4,9.4)),.6,.4,*st); T(m,((0,1.4),(3.2,5.2)),.6,.4,*st,k=6); L(m,(0,9.4),(3.2,15.4),1.5,c,**o); L(m,(-4,9),(-13.8,16.2),1.9,c,arch=.3,**o); L(m,(2.8,5),(12.4,8.2),1.9,c,arch=.2,**o); return m
    T(m,((0,0),(1.8,4),(1.8,9),(.6,14),(0,17.2)),.7,.45,*st,k=14); T(m,((.4,1),(-2.4,2.2),(-5.2,4.6)),.55,.4,*st); T(m,((1.8,7.6),(4.2,10.8)),.5,.4,*st,k=5); T(m,((.8,2),(3.4,3.8)),.5,.4,*st,k=5)
    L(m,(0,16.4),(-5,23.4),1.7,c,**o); L(m,(3.4,10.2),(10.8,16.2),1.8,c,**o); L(m,(-4.6,4.4),(-15.2,6.0),2.0,c,arch=.5,**o); L(m,(2.8,3.8,1),(13,.6,2),1.9,c,arch=.5,**o)
    for x,u,r in ((-2.8,15.2,2.9),(2.8,11.9,1.8),(-6.5,4.8,1.8),(2.5,3.8,2.7)):
        if s==3: x,u=((-1,15.7),(3.4,12),(-5.6,4.8),(3.2,3.8))[int((-2.8,2.8,-6.5,2.5).index(x))]; lathe(m,P(x,u,2),(0,1,-.4),ball(1.0,2.2,9),lambda t,th:mixc((.55,.72,.46),(.95,.95,.90),t),nt=14,shine=.2,bend=bend_at(P(x,u)),what=PETAL)
        else: f=(x*.03,.40,-.90); p=P(x,u,3); blossom(m,p,f,7,r*1.08,r*.50,14,(.84,.85,.80),(1.,1.,.97),rows=3,nu=6,curl=14); blossom(m,p,f,5,r*.62,r*.30,58,(.90,.91,.82),(1.,1.,.95),(.88,.88,.70),r*.18,nu=5)
    return m
def scale(m,cen,r,az,e0,ln,wd,c0,c1,be,edge=None,shape='petal',what=PETAL,nu=9,nv=7):       # a petal that lies on a ball: from e0 degrees, ln long, wd half wide
    t=np.linspace(0,1,nu); x=np.linspace(-1,1,nv); w=SHAPE[shape](t); Q=np.zeros((nu,nv,3)); col=np.zeros((nu,nv,3)); br=rnd(.93,1.07)
    for i in range(nu):
        e=radians(e0+ln*t[i]); o=np.array([cos(e)*cos(radians(az)),sin(e),cos(e)*sin(radians(az))]); sd=np.array([-sin(radians(az)),0,cos(radians(az))])
        for j,q in enumerate(x):
            d=unit(o+sd*math.tan(radians(wd))*w[i]*q); Q[i,j]=cen+d*r*(.965+.075*t[i]-.035*abs(q)**2+.006*sin(q*9)); z=mixc(c0,c1,min(1,.1+t[i])); col[i,j]=(z if edge is None else mixc(z,edge,max(0,t[i]-.72)*1.8))*br
    Q=Q.reshape(-1,3); N=normals(Q,nu,nv,False); N*=np.sign((N*(Q-cen)).sum(1))[:,None]+1e-9; A=np.zeros((nu*nv,6)); A[:,0]=be; A[:,1]=what; A[:,2]=np.repeat(t,nv); A[:,3]=np.tile(x*.5+.5,nu); A[:,4]=R.rand(); A[:,5]=.15; m.add(Q,N,col.reshape(-1,3),A,grid(nu,nv))
def orange(s,dry=False):
    m=Mesh(); c=rgb('0c3a20','1c6a38'); st=rgb('1c5a26','2a8436')
    if s==1: two(m,c,(-7.4,16),(5,8.4)); return m
    GU[0]=1.4; o=dict(shape='lance2',fold=-.35,nu=17); L(m,(-.4,2.4,1),(-12.4,10.4,1),2.3,c,arch=-1.7,**o); L(m,(.4,2.4,1),(9.2,11.4,1),2.3,c,arch=-1.7,**o); PR(m,(.3,2.4,-1),(5,8,-2),1.6,mixc2(c,.7),arch=-.8,dup=False,**o)
    T(m,((0,1.4),(0,14)),1.0,.9,*st); r,u={2:(3.9,17.5),3:(4.7,17.9),4:(6.4,18.2)}[s]; be=up_at((0,u)); cen=P(0,u)
    col={2:((.52,.72,.46),(.66,.88,.62)),3:((.58,.78,.28),(.76,.92,.38)),4:((.84,.38,.01),(.99,.54,.03))}[s]
    if s<4: lathe(m,cen,(0,1,-.12),ball(r,r*2,17),lambda t,th:mixc(mixc(col[0],col[1],.5+.5*abs(sin(th*2.5+t*3))),(.42,.60,.26),max(0,.3-t)*2),lambda t,th:.03*abs(sin(th*2.5+t*3)),nt=34,shine=.25,bend=be,what=PETAL)
    else:
        lathe(m,cen,(0,1,-.12),ball(r*.93,r*1.86,13),lambda t,th:mixc(col[0],col[1],.3+.5*t),nt=24,shine=.1,bend=be,what=PETAL)
        for k in range(8):
            e=-58+17*k; n=max(4,int(13*cos(radians(e+24))+2))
            for a in spin(n,k*180/n,2): scale(m,cen,r,a,e,46,25,mixc(col[0],col[1],.10+.10*k),mixc(col[0],col[1],.85+.02*k),be,(1.,.62,.08))
    if s==3:
        for a in spin(9,8,2): scale(m,cen,r*1.03,a,-78,72,15,*rgb('1c5a26','2c8a3a'),be,None,'lance',STALK)
    if s==4:
        for a in spin(11,8,2): scale(m,cen,r*1.02,a,-80,62,13,*rgb('1c5a26','2c8a3a'),be,None,'lance',STALK)
        if s==4:
            for sg in (-1,1): L(m,(sg*2.4,12.6,1),(sg*9.2,18.4,1),1.2,rgb('1c5a26','2c8a3a'),arch=-1.6,shape='lance',dup=False); L(m,(sg*2,12.2,2),(sg*8.8,14.8,2),1.1,rgb('1c5a26','2c8a3a'),arch=-1,shape='lance',dup=False)
    return m
def orange_dry():
    m=Mesh(); GU[0]=1; c=rgb('1a3c1c','4d5a22'); cen=P(-7,6.2,1)
    lathe(m,cen,(-.6,.5,-.6),ball(4.9,9.4,15),lambda t,th:mixc((.45,.46,.20),(.80,.68,.36),max(0,t-.35)*1.7),lambda t,th:.05*sin(th*7+t*3),nt=36,shine=.1,bend=.05)
    f=unit((-.6,.5,-.6))
    for i in range(3): blossom(m,cen+f*(1.4+i*.9),f,9-i,4.4-i*.8,1.5,58+i*10,(.52,.46,.22),(.78,.66,.36),None,curl=-24,nu=7,nv=5)
    T(m,((-3,7,0),(-1,10.4),(1.6,9.4),(2,5),(1,1.4)),.55,.7,(.42,.44,.18),(.30,.36,.14),k=18); L(m,(1,3,1),(13.2,4.2,2),1.8,c,arch=.2,shape='lance2'); L(m,(1,2.4,2),(8.4,1.8,4),1.6,c,shape='lance2'); L(m,(0,2.4,1),(-4,3.0,0),1.6,mixc2(c,.8)); return m
def magic(s,red=False):
    m=Mesh(); c=rgb('083a1e','0f6a36'); B=((.50,.0,.0),(.96,.05,.04)) if red else ((.02,.02,.42),(.08,.08,.90)); st=rgb('1a5a2c','24763a'); o=dict(shape='lance2',fold=-.35,nu=17)
    if s==1: two(m,c,(-6,15.2),(5.8,8),7.6,.4); return m
    if s==2: GU[0]=1.4; L(m,(1,2.2,1),(-5,14.2,1),2.1,c,arch=-1.6,**o); L(m,(2,2.2,1),(7.9,11.4,1),2.3,c,arch=-1.2,**o); PR(m,(.4,2,-1),(3,8,-2),1.7,mixc2(c,.7),cx=1.4,dup=False,**o); return m
    GU[0]=0; L(m,(1.4,1.2,1),(-6.6,10.4,1),2.6,c,arch=-1.8,**o); L(m,(2,1.2,1),(8.6 if s==3 else 9.6,9.0,1),2.5,c,arch=-1.5,**o); PR(m,(.4,1,3),(3.4,5.4,5),1.8,mixc2(c,.8),cx=1.6,dup=False,**o)
    x=2.2 if s==3 else 3; T(m,((x-.4,.6),(x,8),(x,14.6),(1.2,17.8)),.85,.65,*st,k=14)
    if s==3:
        q0,q1=P(1.0,18.2,1),P(-10.2,11.2,3); f=unit(q1-q0); be=bend_at(q0); ln=np.linalg.norm(q1-q0)
        blossom(m,q0,f,5,ln*1.02,4.0,75,*B,curl=-6,nu=13,nv=7,fold=.5); blossom(m,q0,f,5,ln*.94,3.4,80,mixc(B[0],B[1],.3),B[0],curl=-4,nu=11,nv=7,fold=.5); lathe(m,q0-f*.6,f,[(-.6,.5),(.4,1.3),(1.8,1.7)],lambda t,th:np.array(st[0]),nt=12,shine=.1,bend=be)
    else:
        f=unit((-.42,-.06,-.90)); cen=P(-6.4,11.8,3); be=bend_at(cen); eye=cen+f*.6
        blossom(m,cen,f,5,9.0,5.6,17,*B,rows=2,nu=12,nv=9,fold=.20,curl=22)
        a_=unit(np.cross(f,(0,1,0))); b_=np.cross(f,a_); lathe(m,cen+f*.25,f,[(0,.2),(.25,2.6),(.9,3.2)],lambda t,th:np.asarray(B[0])*.35,nt=20,shine=.05,bend=be,what=PETAL)
        lathe(m,cen+f*1.0,f,ball(1.35,1.8,8),lambda t,th:mixc((1.,.95,.10),(.80,.70,.06),.5+.5*sin(th*6)),nt=14,shine=.2,bend=be,what=PETAL)
        for i in range(12): th=i*2*pi/12; d=a_*cos(th)+b_*sin(th); tube(m,[cen+f*.6+d*.9,cen+f*1.8+d*1.6,cen+f*2.6+d*2.0],.11,.24,(.10,.08,.10),(.92,.86,.20),n=5,bend=be,what=PETAL)
        T(m,((1.2,17.8),(-1,16,0),(-5,12.6,1)),.7,1.0,*st,k=8)
    return m
SHAPE.update({'spoon2':lambda t:np.where(t<.18,.26,.26+.74*np.sin(pi*np.clip((t-.18)/.82,0,1)**.95)**.62),'hang':lambda t:np.minimum(1,.42+t*2.6)*np.sqrt(np.clip(1-t**3.2,0,1)),'disc':lambda t:np.sqrt(np.clip(1-(2*t-1)**2,0,1)),
 'lance2':lambda t:np.sin(pi*np.clip(t,0,1)**.62)**.70*np.where(t<.12,.9,1),'plume':lambda t:np.minimum(1,.40+t*1.6)*np.sqrt(np.clip(1-t**6,0,1))})

def wither(m,down=.80,wide=.98,skin=.86):       # what is left when the season is over: dry, brown, sunk together
    P,N,C,A,F=m.done(); q=R.rand(4)*6; k=np.clip(P[:,1]/22.,0,1)
    P=P.copy(); P[:,1]=P[:,1]*(1-(1-down)*k)+.7*np.sin(P[:,0]*.9+q[0])*np.sin(P[:,2]*1.1+q[1])*k; P[:,0]=P[:,0]*wide+.6*np.sin(P[:,1]*.8+q[2])*k; P[:,2]=P[:,2]*wide+.6*np.sin(P[:,1]*.9+q[3])*k; P[:,1]=np.maximum(P[:,1],.1 if P[:,1].min()>-.6 else -4)
    l=(C@np.array([.35,.5,.15]))[:,None]; T=A[:,4:5]; U=A[:,2:3]; dry=np.array([.46,.38,.17])*(1-T)+np.array([.70,.58,.31])*T; dry=dry*(1-.30*U)+np.array([.36,.20,.09])*.30*U; D=(dry*(.55+.95*l))*.84+C*.16; D=np.where(A[:,1:2]==PETAL,D*.62,D); old=A[:,1:2]==SKIN; C=np.where(old,C*(1-skin)+D*skin,D); A=A.copy(); A[:,5]*=.25; A[:,0]*=.7
    n=np.zeros_like(P); e=np.cross(P[F[:,1]]-P[F[:,0]],P[F[:,2]]-P[F[:,0]])
    for i in range(3): np.add.at(n,F[:,i],e)
    n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-9; n*=np.sign((n*N).sum(1))[:,None]+1e-9; return [P,n,C,A,F]
KINDS=[(0x22,turnip,2),(0x23,potato,2),(0x24,cuke,3),(0x25,strawberry,3),(0x26,cabbage,3),(0x27,tomato,4),(0x28,corn,4),(0x29,onion,3),(0x2a,pumpkin,3),(0x2b,pineapple,4),(0x2c,eggplant,3),(0x2d,carrot,2),(0x2e,sweetpotato,2),(0x2f,spinach,2),(0x30,pepper,4),(0x31,moondrop,3),(0x32,pinkcat,3),(0x34,toy,4),(0x35,orange,4),(0x178,magic,4),(0x179,lambda s:magic(s,True),4)]
DRY=[(0x22,lambda:turnip(2),.74),(0x23,lambda:potato(1),1.03),(0x24,lambda:cuke(2),1.0),(0x25,lambda:strawberry(2),.76),(0x26,lambda:cabbage(3),.84),(0x27,lambda:tomato(2),.74),(0x28,lambda:corn(2),.98),(0x29,onion_dry,1),(0x2a,lambda:pumpkin(2),.98),(0x2b,lambda:pineapple(3),.86),(0x31,lambda:moondrop(2),1.0),(0x32,lambda:pinkcat(2),.80),(0x34,lambda:toy(3),.66),(0x35,orange_dry,1)]
def light(P,N,F):       # how much of the sky each corner sees, past the plant itself
    S=1.0; T=P[F]; B=[(1/3,1/3,1/3),(.7,.15,.15),(.15,.7,.15),(.15,.15,.7)]; Q=np.concatenate([(T*np.array(b)[None,:,None]).sum(1) for b in B]); lo=Q.min(0)-2; n=np.ceil((Q.max(0)+2-lo)/S).astype(int)+1; g=np.zeros(n); i=((Q-lo)/S).astype(int); np.add.at(g,tuple(i.T),1); g=1-np.exp(-g*.30)
    D=[]; k=30
    for j in range(k): y=(j+.5)/k; r=math.sqrt(1-y*y); D.append((r*cos(j*2.39996),y,r*sin(j*2.39996)))
    s=np.zeros(len(P)); w=np.zeros(len(P)); N2=np.where(N[:,1:2]<0,-N,N)
    for d in D:
        c=np.clip((N2@np.array(d)),0,1)*.7+.3; tr=np.ones(len(P)); x=P+N2*.6
        for q in range(1,13):
            y=((x+np.array(d)*q*S*1.15-lo)/S).astype(int); ok=((y>=0)&(y<n)).all(1); v=np.zeros(len(P)); v[ok]=g[tuple(y[ok].T)]; tr*=1-v*.55
        s+=c*tr; w+=c
    o=s/w; gr=np.clip(P[:,1]/9.+.62,.55,1); return np.clip((.30+.95*o)*gr,0,1)
def pack():
    head=[];V=[];I=[];nv=ni=0; M=[]
    L=[(c,s,0,f) for c,f,n in KINDS for s in range(1,n+1)]+[(c,0,1,(f,d)) for c,f,d in DRY]
    for c,s,dry,f in L:
        R.seed(c*37+s*5+dry*1000)
        P,N,C,A,F=(f[0]().done() if c in (0x29,0x35) else wither(f[0](),f[1])) if dry else f(s).done()
        o=light(P,N,F); n=len(P); b=np.zeros(n,dtype=[('p','<i2',3),('b','<u2'),('n','i1',3),('k','u1'),('c','u1',4),('a','u1',4)])
        b['p']=np.clip(np.round(P*200),-32767,32767); b['b']=np.clip(A[:,0]/1.5*65535,0,65535); b['n']=np.round(N*127); b['k']=A[:,1]; b['c'][:,:3]=np.clip(C*255,0,255); b['c'][:,3]=o*255; b['a']=np.clip(A[:,[2,3,4,5]]*255,0,255)
        assert np.abs(P).max()<160,(hex(c),s); head.append(struct.pack('<HBBIII',c,s,dry,ni,F.size,0)); V.append(b.tobytes()); I.append((F+nv).astype('<u4').tobytes()); nv+=n; ni+=F.size; M.append((c,s,dry,P,N,C,A,F,o))
    d=b'HMC1'+struct.pack('<I',len(L))+b''.join(head)+struct.pack('<II',nv,ni)+b''.join(V)+b''.join(I); os.makedirs('assets',exist_ok=True); open('assets/'+os.environ.get('CROPFILE','field_crops.hmc'),'wb').write(d)
    print(len(L),'models,',nv,'corners,',ni//3,'triangles, most',max(len(x[7]) for x in M),', %.1f MB'%(len(d)/1e6)); return M
def picture(M,S=6,W=44,H=40):       # quick look: as the farm's camera sees them
    out=[]; Ln=unit((.60,.75,-.28)) if 0 else unit((-.45,.75,-.45))
    for c,s,dry,P,N,C,A,F,o in M:
        T=P[F]; e=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); ar=np.linalg.norm(e,axis=1)/2; k=np.clip(np.ceil(np.sqrt(ar)*S*1.5),1,30).astype(int); im=np.zeros((H*S,W*S,3)); im[:]=(.55,.44,.24); z=np.full((H*S,W*S),1e9)
        for q in np.unique(k):
            t=np.where(k==q)[0]; u,v=np.meshgrid((np.arange(q)+.5)/q,(np.arange(q)+.5)/q); u,v=u.ravel(),v.ravel(); g=u+v>1; u,v=np.where(g,1-u,u),np.where(g,1-v,v); B=np.stack([1-u-v,u,v],1)
            p=np.einsum('kb,tbc->tkc',B,T[t]).reshape(-1,3); n=np.einsum('kb,tbc->tkc',B,N[F[t]]).reshape(-1,3); cc=np.einsum('kb,tbc->tkc',B,C[F[t]]).reshape(-1,3); oo=np.einsum('kb,tb->tk',B,o[F[t]]).reshape(-1)
            x=((p[:,0]+W/2)*S).astype(int); y=((H-6-5-(p[:,1]*UP+p[:,2]*BACK))*S).astype(int); d=p[:,2]*UP-p[:,1]*BACK; ok=(x>=0)&(x<W*S)&(y>=0)&(y<H*S)
            n=n/(np.linalg.norm(n,axis=1,keepdims=True)+1e-9); toward=n@np.array([0,BACK,-UP]); n=np.where(toward[:,None]<0,-n,n); l=.62+.55*np.clip(n@Ln,0,1); cc=cc*(l*(.35+.65*oo))[:,None]
            r=np.argsort(-d[ok]); yy,xx,dd,c2=y[ok][r],x[ok][r],d[ok][r],cc[ok][r]; near=dd<z[yy,xx]; yy,xx,dd,c2=yy[near],xx[near],dd[near],c2[near]; z[yy,xx]=dd; im[yy,xx]=c2
        out.append(((c,s,dry),(np.clip(im,0,1)*255).astype(np.uint8)))
    return out
if __name__=='__main__':
    M=pack()
    if len(sys.argv)>1:
        from PIL import Image,ImageDraw
        only=set(sys.argv[3].split(',')) if len(sys.argv)>3 else None; K=[x for x in M if not only or '%x'%x[0] in only]; S=6; pics=picture(K,S); n=8 if len(K)<20 else 14; T=Image.new('RGB',(n*44*S,2*40*S*((len(K)+n-1)//n)),(40,40,40)); d=ImageDraw.Draw(T); fo=sys.argv[2] if len(sys.argv)>2 else 'build/crops'
        for i,((c,s,dry),im) in enumerate(pics):
            x,y=i%n*44*S,i//n*2*40*S; f='%s/%x%s_%d.png'%(fo,c,'w' if dry else '',s); T.paste((140,112,61),(x,y,x+44*S,y+40*S))
            if os.path.exists(f): I=Image.open(f); I=I.resize((56*S,48*S),0); T.paste(I,(x-6*S,y-5*S-0),I)
            T.paste(Image.fromarray(im),(x,y+40*S)); d.text((x+3,y+3),'%x %s'%(c,'dry' if dry else s),fill='white')
        T.save(sys.argv[1]); print(T.size)
