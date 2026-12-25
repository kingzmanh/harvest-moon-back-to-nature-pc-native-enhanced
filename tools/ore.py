"""What he finds in the mines, as he holds it up: ores, a purse of coins, the power berry, the recipe (used by wild.py)

Each has the shape, the size and the colours of the game's own picture of it. Everything is made in the plane of that picture (x to
the right, y up, z away from the eye) and then turned to where the camera sees it so.
"""
import math
import numpy as np
from math import sin,cos,pi,radians
import crops as K
from crops import Mesh,lathe,tube,leaf,unit,SKIN,STALK,LEAF,rgb
from veg import face,done,piece
from scipy.spatial import ConvexHull
def V(*p): return np.array(p,float)
def sm(a,b,x): x=np.clip((x-a)/(b-a),0,1); return x*x*(3-2*x)
def mix(a,b,t): t=np.asarray(t,float)[...,None]; return np.asarray(a)*(1-t)+np.asarray(b)*t
def noise(P,f,seed):      # soft noise in space, 0..1
    r=np.random.RandomState(seed); G=r.rand(32,32,32); Q=np.asarray(P)*f+r.rand(3)*9+64; i=np.floor(Q).astype(int); u=Q-i; u=u*u*(3-2*u); o=0
    for a in (0,1):
        for b in (0,1):
            for c in (0,1): o=o+G[(i[...,0]+a)%32,(i[...,1]+b)%32,(i[...,2]+c)%32]*np.where(a,u[...,0],1-u[...,0])*np.where(b,u[...,1],1-u[...,1])*np.where(c,u[...,2],1-u[...,2])
    return o
def fbm(P,f,seed,k=4): return sum(noise(P,f*2**i,seed+i)/2**i for i in range(k))/sum(1/2**i for i in range(k))
def ico(n):
    g=(1+5**.5)/2; P=[unit(p) for p in ((-1,g,0),(1,g,0),(-1,-g,0),(1,-g,0),(0,-1,g),(0,1,g),(0,-1,-g),(0,1,-g),(g,0,-1),(g,0,1),(-g,0,-1),(-g,0,1))]
    F=[(0,11,5),(0,5,1),(0,1,7),(0,7,10),(0,10,11),(1,5,9),(5,11,4),(11,10,2),(10,7,6),(7,1,8),(3,9,4),(3,4,2),(3,2,6),(3,6,8),(3,8,9),(4,9,5),(2,4,11),(6,2,10),(8,6,7),(9,8,1)]
    for _ in range(n):
        m={}; G=[]
        def mid(a,b):
            k=(min(a,b),max(a,b))
            if k not in m: m[k]=len(P); P.append(unit(P[a]+P[b]))
            return m[k]
        for a,b,c in F: x,y,z=mid(a,b),mid(b,c),mid(c,a); G+=[(a,x,z),(b,y,x),(c,z,y),(x,y,z)]
        F=G
    return np.array(P),np.array(F)
ICO={n:ico(n) for n in (3,4,5)}
def corner_normals(P,F):
    T=P[F]; n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); N=np.zeros_like(P)
    for i in range(3): np.add.at(N,F[:,i],n)
    return N/(np.linalg.norm(N,axis=1,keepdims=True)+1e-9)
def put(m,P,N,C,F,shine,what=SKIN,no=.5):
    A=np.zeros((len(P),6)); A[:,1]=what; A[:,2]=.5; A[:,3]=.5; A[:,4]=no; A[:,5]=shine if np.isscalar(shine) else np.asarray(shine); m.add(P,N,np.clip(C,0,1),A,F)
def star(m,cen,shape,col,shine=.3,n=4,broken=0,inside=(.4,.4,.4),seed=1):
    """a body that is seen whole from its middle; shape(D): the points for these directions; col(P,N): colours. broken: in so many pieces, closed"""
    D,F=ICO[n]; cen=np.asarray(cen,float); P=shape(D); s=1 if ((np.cross(P[F][:,1]-P[F][:,0],P[F][:,2]-P[F][:,0])*P[F].mean(1)).sum()>0) else -1; F=F if s>0 else F[:,::-1]; N=corner_normals(P,F); C=col(P,N); sh=shine(P,N) if callable(shine) else shine
    if not broken: put(m,P+cen,N,C,F,sh); return
    r=np.random.RandomState(seed); S=[unit((cos(i*2.4)*math.sqrt(1-y*y),y,sin(i*2.4)*math.sqrt(1-y*y))) for i,y in enumerate(np.linspace(.8,-.8,broken))]; S=np.array(S)+r.uniform(-.2,.2,(broken,3)); own=(D[F].mean(1)@S.T).argmax(1)
    for k in range(broken):
        f=F[own==k]
        if not len(f): continue
        piece(m); u,j=np.unique(f,return_inverse=True); put(m,P[u]+cen,N[u],C[u],j.reshape(-1,3),sh if np.isscalar(sh) else sh[u])
        e={}
        for t in f:
            for a,b in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])): e[(a,b)]=1
        for a,b in e:
            if (b,a) in e: continue
            q=np.array([P[b],P[a],P[a]*.55+V(0,0,0),P[b]*.55]); q2=np.concatenate([q,[V(0,0,0)]])+cen; n_=np.cross(q[1]-q[0],-q[0]); n_/=np.linalg.norm(n_)+1e-9; g=.86+.28*noise(q2,.9,5); put(m,q2,np.tile(n_,(5,1)),np.asarray(inside)*g[:,None],np.array([(0,1,2),(0,2,3),(3,2,4)]),.10,STALK)
def cut_stone(R,k,seed,soft=10.,rough=.03,f=.5,sx=(1,1,1),planes=None):
    """a stone with flat breaks: so many cuts round a ball of this size; soft: how sharp its edges are"""
    r=np.random.RandomState(seed); n=np.array([unit(q) for q in r.normal(size=(k,3))]) if planes is None else np.array([unit(p[:3]) for p in planes]); d=r.uniform(.78,1.0,k) if planes is None else np.array([p[3] for p in planes])
    def shape(D):
        q=np.maximum(D@n.T,1e-3)/d; g=(np.concatenate([q,np.full((len(D),1),1/1.16)],1)**soft).sum(1)**(1/soft); return D/g[:,None]*R*np.asarray(sx)*(1+rough*(2*fbm(D*R+seed,f,seed+3)-1))[:,None]
    return shape
def solid(m,pts,col,shine=.8,cut=9,inset=0,no=.5):
    """the convex body round these points, with flat faces; each face in small triangles, so that col(P,N) can shade it"""
    H=ConvexHull(np.asarray(pts,float)); X=H.points; mid=X.mean(0)
    for f,eq in zip(H.simplices,H.equations):
        a,b,c=X[f]; n=eq[:3]
        if np.cross(b-a,c-a)@n<0: b,c=c,b
        k=max(1,min(cut,int(max(np.linalg.norm(b-a),np.linalg.norm(c-a),np.linalg.norm(c-b))/1.1)+1)); P=[];F=[];ix={}
        for i in range(k+1):
            for j in range(k+1-i): ix[i,j]=len(P); P.append(a+(b-a)*i/k+(c-a)*j/k)
        for i in range(k):
            for j in range(k-i):
                F.append((ix[i,j],ix[i+1,j],ix[i,j+1]))
                if i+j<k-1: F.append((ix[i+1,j],ix[i+1,j+1],ix[i,j+1]))
        P=np.array(P); N=np.tile(n,(len(P),1)); put(m,P,N,col(P,N),np.array(F),shine,no=no)
def bevel(F_,k=.10):        # the corners of every face, drawn in a little: their hull has narrow slanting edges
    return [p+(np.mean(f,0)-p)*k for f in F_ for p in np.asarray(f,float)]
# ---- the finds
def mystrile(m,broken):       # a lump of blue blocks with deep cracks
    c=rgb('0b2f66','1858b0','2a7de8','8cc4ff')
    B=[((3.6,16.2,.5),5.6),((-6.0,15.4,1),4.9),((-6.6,9.2,.5),5.2),((-1.6,11.2,-3.2),5.2),((6.2,11.0,.6),5.6),((-1.4,4.6,.2),4.8),((4.6,5.6,-.8),5.2),((2.6,9.6,-4.6),4.0),((-4.2,12.8,-3.4),3.6),((0,11,5),7.2),((8.6,14.0,-1.2),3.2),((-3.6,6.4,-3.0),3.4)]
    for i,(p,R) in enumerate(B):
        if broken: piece(m)
        p=V(*p); g=np.random.RandomState(40+i).uniform(-.10,.12)
        def col(P,N,p=p,g=g,i=i):
            W=P+p; near=np.min([np.linalg.norm(W-V(*o),axis=1)-R2 for j,(o,R2) in enumerate(B) if j!=i],0); out=np.linalg.norm((W-V(0,10.8,0))/V(11,10.8,9),axis=1); q=mix(c[0],c[1],sm(.45,.88,out+g)); f=np.clip(N@unit((-.45,.75,-.5)),0,1); q=mix(q,c[2],.80*sm(.30,.85,f)); q=mix(q,c[3],.45*sm(.86,.99,f)+.25*sm(.70,.80,noise(W,1.6,8)))
            return mix(q,V(.02,.07,.17),.88*sm(1.5,-.5,near))*(.86+.28*fbm(W,1.1,i+2))[:,None]
        star(m,p,cut_stone(R*1.03,12,50+i,soft=70,rough=.035,f=.6),col,.42,3 if broken else 4)
def orichalcum(m,broken):     # pale crystals that stand in a bunch
    c=rgb('6f6e7c','a9a8b6','d6d5e0','ffffff'); T=[(-3.2,19.2,-.6,3.0),(1.6,21.2,2.2,3.5),(4.6,17.2,2.6,3.0),(-8.0,14.9,.4,2.7),(-5.4,14.6,-2.2,2.6),(8.2,15.0,.2,2.8),(6.4,12.6,-3.0,2.8),(-1.2,11.6,-5.2,2.7),(2.6,13.6,-3.6,2.5),(-6.8,17.0,3.2,2.6),(0,16.0,4.6,3.2),(-4.0,8.6,-5.0,2.2),(4.2,8.4,-5.4,2.2)]
    for i,(x,y,z,r) in enumerate(T):
        if broken: piece(m)
        a=V(x*.40,.2+max(0,abs(x)-5)*.25,z*.45); b=V(x,y,z); ax=unit(b-a); u=unit(np.cross(ax,V(.13,.1,1))); v=np.cross(ax,u); L_=np.linalg.norm(b-a); rr=np.random.RandomState(70+i); t0=rr.uniform(0,1); s=1-min(.40,r*1.25/L_); P=[]
        for k in range(6):
            h=t0+k*pi/3+rr.uniform(-.13,.13); e=u*cos(h)+v*sin(h); P+=[a+e*r*.66,a+ax*L_*(s+rr.uniform(-.05,.05))+e*r]
        P+=[b,b+(u*cos(t0)+v*sin(t0))*r*.16]
        own=rr.uniform(.80,1.08)
        def col(Q,N,a=a,ax=ax,L_=L_,own=own):
            t=((Q-a)@ax)/L_; q=mix(c[0],c[1],sm(.0,.45,t)); q=mix(q,c[2],sm(.40,.80,t)); f=np.clip(N@unit((-.5,.6,-.55)),0,1); q=mix(q,c[3],np.clip(.75*sm(.80,1,t)+.35*sm(.55,.95,f),0,1)); return q*(.90+.18*fbm(Q*V(1.8,.35,1.8),.7,i+3))[:,None]*(own*(.66+.44*sm(-.5,.75,N@unit((-.75,.25,-.45)))))[:,None]
        solid(m,P,col,.95,7,no=.5)
    base=lambda P,N:mix(c[0],c[1],fbm(P,.8,9))*.92
    if broken: piece(m)
    star(m,(0,3.0,0),cut_stone(5.6,16,91,soft=18,sx=(1,.55,.9)),base,.4,3)
def adamantite(m,broken):     # one large stone, cut like a double pyramid
    T,B,Lf,Rt,Fr,Bk=V(0,21,0),V(.2,0,.4),V(-10,10.0,-1.2),V(10,11.6,1.0),V(1.6,5.0,-9.0),V(-1.6,15.0,9.0); fs=[(T,Lf,Fr),(T,Fr,Rt),(T,Rt,Bk),(T,Bk,Lf),(B,Lf,Fr),(B,Fr,Rt),(B,Rt,Bk),(B,Bk,Lf)]
    c=rgb('17443f','3f9f86','5fe3c0','b8fbff','ffffff')
    def col(P,N):
        up=N[:,1]>0; q=np.where((up)[:,None],mix(c[1],c[2],sm(-.5,.5,-N[:,0])),mix(c[0],c[1],.45*sm(-.2,.8,-N[:,0])))
        flat=np.max([abs(N@unit(np.cross(b-a,d-a))) for a,b,d in fs],0); edge=flat<.985; front=edge&(np.abs(N[:,0])<.45)&up&(N[:,2]<0); q=mix(q,c[3],np.where(front,.95,np.where(edge,.55,0)))
        # cut stones let light through: a paler heart, and streaks of light from the faces behind
        d=np.hypot(P[:,0]*.8,P[:,1]-10); q=mix(q,c[3],.22*sm(7,0,d)*up); k=P[:,0]*.55+P[:,1]*.9; q=mix(q,c[4],.16*sm(.80,.97,np.sin(k*.9+N[:,0]*5)))
        return q*(.95+.10*noise(P,.5,4))[:,None]
    if not broken: solid(m,bevel(fs,.085),col,.18,16); return
    mid=V(0,10.5,0)
    for a,b,d in fs: piece(m); solid(m,bevel([(a,b,d),(mid,a,b),(mid,b,d),(mid,d,a)],.05),col,.18,9)
def nugget(host,edge,metal,glint):
    """the rough stone with the metal in it: the same stone for copper, silver and gold, as in the game"""
    planes=[(-1,.05,-.1,.96),(-.7,.8,-.1,.98),(0,1,0,1.0),(.75,.75,0,.92),(1,.25,0,.94),(1,-.35,0,1.04),(.55,-1,0,.95),(-.35,-1,0,.99),(-.85,-.62,0,.95),(0,.1,-1,.74),(.45,.35,-1,.76),(-.5,.3,-1,.78),(.2,-.5,-1,.80),(-.4,-.6,-1,.84),(0,0,1,.8),(.5,.4,.8,.85),(-.5,-.4,.8,.85)]
    spots=[(-3.2,14.6,2.5),(-1.6,12.6,1.7),(1.9,13.8,2.1),(2.6,11.2,1.8),(.4,7.2,2.3),(4.3,6.2,1.7),(-1.2,3.6,1.6),(-6.4,8.6,1.2),(6.6,12.8,1.2),(-5.8,17.0,1.1),(3.6,17.6,1.2),(-4.6,5.2,.9),(8.0,8.8,.9),(1.2,17.8,.8),(-8.2,12.6,.9)]
    def make(m,broken):
        cen=V(0,10.6,0); stone=cut_stone(10.75,len(planes),31,soft=34,rough=.10,f=.42,sx=(1,1,.85),planes=planes); r=np.random.RandomState(77); X=np.array([q for q in spots]); back=np.array([(-x,21-y,k) for x,y,k in spots[:9]])
        def bare(P):          # 0..1: how much metal shows here
            q=np.zeros(len(P)); w=P+(np.stack([fbm(P,.9,s_,3) for s_ in (81,82,83)],1)-.5)*3.4
            for front,L_ in ((True,X),(False,back)):
                for x,y,k in L_: d=np.hypot((w[:,0]-x)/1.25,w[:,1]+10.6-y)/k; q=np.maximum(q,np.where((P[:,2]<0)==front,1-d,-1))
            return q
        cells=np.random.RandomState(12).uniform(-11,11,(420,3)); own=np.random.RandomState(13).uniform(0,1,420); lean=np.random.RandomState(14).normal(size=(420,3))
        def cell(P): d=((P[:,None]-cells[None])**2).sum(2); j=d.argmin(1); return j
        def shape(D):
            P=stone(D); q=bare(P); j=cell(P); up=sm(-.05,.18,q)*(.045+.085*own[j]+.012*(P*lean[j]).sum(1).clip(-4,4)); return P*(1+.060*(fbm(P,1.1,17,3)-.5)+up)[:,None]
        def col(P,N):
            n=fbm(P,.55,21); g=noise(P,2.6,23); q=mix(np.asarray(host)*.50,np.asarray(host)*.90,sm(.30,.62,n)); q=mix(q,np.asarray(host)*1.15,.6*sm(.60,.85,g)); out=np.hypot(P[:,0],P[:,1])/10.8; q=mix(q,edge,.75*sm(.86,1.0,out+.10*(n-.5))*sm(.35,.6,noise(P,.6,25)))
            v=sm(.040,.0,np.abs(noise(P,.42,27)-.5))*sm(.35,.6,n); b=bare(P); q=mix(q,np.asarray(host)*.30,.75*sm(-.42,-.05,b)*(1-sm(-.05,.05,b))); f=np.clip(N@unit((-.4,.6,-.65)),0,1); j=cell(P); k=mix(np.asarray(metal)*.55,metal,sm(.05,.65,f*.75+.35*own[j])); k=mix(k,glint,.90*sm(.55,.95,f*.8+.25*own[j]))
            return mix(mix(q,np.asarray(metal)*.9,.55*v),k,sm(-.05,.06,b))
        star(m,cen,shape,col,lambda P,N:.15+.85*sm(-.05,.06,bare(P)),4 if broken else 5,7 if broken else 0,np.asarray(host)*.75)
    return make
def junk(m,broken):           # three plain round stones
    c=rgb('4a4a54','6d6e79','93929e','66706c')
    for i,(p,R,s) in enumerate((((3.2,14.4,1.4),6.9,(1,.98,.9)),((-5.2,9.4,.2),6.9,(1,.93,.9)),((6.0,5.7,-1.8),5.8,(1,1,.9)))):
        def col(P,N,i=i): n=fbm(P+i*20,.45,41); g=noise(P+i*20,3.0,43); q=mix(c[0],c[1],sm(.25,.55,n)); q=mix(q,c[2],.75*sm(.45,.75,n)*sm(-.2,.9,N@unit((-.35,.6,-.7)))); q=mix(q,c[3],.5*sm(.6,.8,noise(P+i*20,.35,45))); return q*(.88+.24*g)[:,None]
        if broken and i==1: pass
        star(m,p,cut_stone(R*1.02,13,80+i,soft=20,rough=.07,f=.45,sx=s),col,.16,4,3 if broken else 0,c[1],i)
def disc(m,cen,ax,r,h,seed):   # one coin: its rim stands up, its edge is milled, something is stamped on it
    c=rgb('8a5a08','d79a18','ffd23c','fff2a0'); ax=unit(ax); pr=[(h,.02),(h,r*.30),(h*1.12,r*.42),(h*.98,r*.52),(h*.94,r*.76),(h*1.35,r*.84),(h*1.35,r*.95),(h*1.0,r),(-h*1.0,r),(-h*1.35,r*.95),(-h*1.35,r*.84),(-h*.9,r*.74),(-h*.9,.02)]
    def col(t,th): q=c[2] if t<.52 or t>.7 else c[1]; k=.5+.5*sin(th*26) if .50<t<.72 else 1.; a=.5+.5*sin(th*5) if .12<t<.30 else .5; return mix(mix(c[0],q,.45+.55*k),c[3],.35*a*(t<.5))
    lathe(m,cen,ax,pr,col,nt=34,shine=1.,bend=0,what=SKIN)
def purse(m,broken):          # a pale purse with a black clasp, wide open, full of coins
    c=rgb('8d8a72','cfccb0','e9e6cc','f6f4e2'); bk=rgb('101010','3a3a3c')
    def cloth(P,N,seam=0): n=fbm(P,.5,51); w=noise(P*V(1,1,1),3.4,53); q=mix(c[0],c[1],sm(-.75,.25,N@unit((-.2,.7,-.5)))); q=mix(q,c[2],sm(.15,.75,N@unit((-.35,.65,-.6)))); return q*(.90+.10*n+.10*w)[:,None]
    fold=lambda D:np.sin(np.arctan2(D[:,2],D[:,0])*13+2.2*np.sin(D[:,1]*3))
    if broken: piece(m)
    def low(D):               # the bag: full below, drawn in at the clasp
        y=np.clip(D[:,1],-1,.30); w=1-.16*sm(-.10,.30,y)+.030*fold(D)*sm(-.8,.1,y); return np.stack([D[:,0]/np.maximum(np.sqrt(1-D[:,1]**2),1e-3)*np.sqrt(np.maximum(1-(y/1.0)**2,0))*8.9*w*np.where(D[:,1]>.30,np.maximum(np.sqrt(np.maximum(1-D[:,1]**2,0))/.954,0),1),y*6.6+6.4-6.2,D[:,2]/np.maximum(np.sqrt(1-D[:,1]**2),1e-3)*np.sqrt(np.maximum(1-(y/1.0)**2,0))*6.4*w*np.where(D[:,1]>.30,np.maximum(np.sqrt(np.maximum(1-D[:,1]**2,0))/.954,0),1)],1)
    star(m,(0,6.2,0),low,lambda P,N:np.where((P[:,1]>2.0)[:,None],V(.10,.07,.04),cloth(P,N)),.10,4)
    if broken: piece(m)
    def lid(D): X=D*V(8.7,6.2,3.2); X[:,2]+=1.7*(D[:,0]**2)-.10*X[:,1]; X[:,1]-=1.1*(np.abs(D[:,0])**3)*(D[:,1]>-.3); return X*(1+.022*np.sin(np.arctan2(D[:,1],D[:,0])*15))[:,None]
    star(m,(.2,14.9,4.4),lid,cloth,.10,4)
    # the clasp: a black rim round the bag, another along the lid, two hinges, a pin on top of the lid's edge
    ring=[V(7.7*cos(a),8.45+.25*sin(a),5.5*sin(a)) for a in np.linspace(0,2*pi,41)]; tube(m,ring,.52,.52,bk[0],bk[1],0,n=8,what=SKIN,shine=.9)
    arc=[V(7.8*cos(a),9.6+6.5*sin(a)**.8*(.9),3.6-1.0*sin(a)) for a in np.linspace(.02,pi-.02,31)]
    for s in (-1,1): star(m,(s*7.8,9.3,1.6),lambda D:D*V(1.7,1.35,2.3),lambda P,N:mix(bk[0],bk[1],sm(.2,.9,N[:,1])),.9,3)
    r=np.random.RandomState(9); k=0
    for x,y,z,a,b in ((-3.6,9.6,-2.2,-.35,-.5),(.4,9.4,-3.2,.1,-.7),(3.8,9.7,-1.8,.4,-.45),(-1.6,10.4,-1.0,.2,-.6),(2.2,10.9,-.6,-.2,-.8),(-4.2,11.0,.6,-.5,-.5),(4.4,11.4,.8,.5,-.6),(-2.2,12.3,.6,-.2,-.9),(1.0,12.6,1.0,.25,-1.0),(-.4,14.1,1.8,-.1,-1.2),(3.0,13.4,1.7,.4,-1.1),(-3.6,13.6,1.9,-.45,-1.1),(1.2,10.0,-3.9,-.1,-.5),(0,8.8,1.5,0,0)):
        if broken and k%2==0 and k<10: piece(m)
        disc(m,V(x,y,z),V(a,1,b),2.55 if k<13 else 6.6,.30,k); k+=1
    if broken: piece(m)
    disc(m,V(.9,6.3,-6.9),V(-.22,.42,-1),2.35,.30,31)
def berry(m,broken):          # the power berry: a round red fruit that narrows to its tip, with a hollow on top for its stalk
    c=rgb('6a1a0c','c8371a','ee5128','f58a52','ffd8a6'); cen=V(0,8.45,0); a=radians(17); T=np.array([[1,0,0],[0,cos(a),sin(a)],[0,-sin(a),cos(a)]])       # its top leans to us, so that one sees the hollow
    def upright(D):
        x,y,z=D.T; h=np.sqrt(np.maximum(1-y*y,1e-9)); az=np.arctan2(z,x); lobe=1+.026*np.cos(az*5+.6)*sm(-.4,.7,y); w=9.35*lobe*(1-.20*sm(0,-1,y)); Y=np.where(y>0,7.4*y,10.4*y+2.0*np.abs(y)**3-1.9*np.abs(y)**6)-5.2*np.exp(-(h/.40)**2)*(y>0)+.35*np.cos(az*5+.6)*sm(.45,.9,y)*sm(0,.3,h)
        return np.stack([x*w,Y,z*w*.96],1)
    shape=lambda D:upright(D)@T.T
    def col(P,N):
        U=P@T; az=np.arctan2(U[:,2],U[:,0]); h=np.hypot(U[:,0],U[:,2])/9.4; f=np.clip(N@unit((-.10,.10,-1)),0,1); q=mix(c[1],c[2],sm(.20,.80,f)); q=mix(q,c[3],.62*sm(.80,1.0,f)); q=mix(q,c[0],.55*sm(-6.0,-10.8,U[:,1]))
        streak=noise(np.stack([np.cos(az)*7,U[:,1]*.10,np.sin(az)*7],1),1.0,64); q=mix(q,c[3],.26*sm(.55,.85,streak)*sm(.95,.4,h)); hole=np.exp(-(h/.30)**2)*(U[:,1]>0); q=mix(q,rgb('7c8a2c')[0],.75*hole); q=q*(1-.35*np.exp(-(h/.16)**2)*(U[:,1]>0))[:,None]
        return mix(q*(.94+.12*fbm(P,.6,63))[:,None],c[4],.42*sm(.86,.96,noise(P,1.7,61))*sm(.25,.6,h))
    star(m,cen,shape,col,.50,5,6 if broken else 0,(1.,.70,.46),4)
    if broken: piece(m)
    g=rgb('2c5a1a','4c8a2a','74bf3c','2f6b34'); t=cen+T@V(0,2.2,0); up=V(-.10,1,-.10); tube(m,[t,t+up*2.4,t+up*4.8+V(-.25,0,-.3),t+up*6.3+V(-.7,0,-.5),t+up*7.4+V(-1.4,-.1,-.6)],.95,.80,g[0],g[1],0,n=11,what=STALK)
    for at,az,ln,wd,e0,e1,a_,b_ in ((t+up*4.9+V(.3,0,-1.2),0,8.8,2.2,30,-22,g[1],g[2]),(t+up*4.6+V(0,0,-1.0),180,3.4,1.5,46,6,g[0],g[1])):          # its leaves stand before it, turned to us
        q=Mesh(); leaf(q,(0,0,0),az,ln,wd,e0,e1,'oval',a_,b_,nu=19,nv=9,flex=0,shine=.35,fold=.20); w=radians(-58); M=np.array([[1,0,0],[0,cos(w),sin(w)],[0,-sin(w),cos(w)]]); X_,N,C,A,F=q.done(); m.add(X_@M+at,N@M,C,A,F)
def recipe(m,broken):         # a sheet of paper with writing on it, seen from the side
    L_,T,Rr,B=V(-15.4,12.8,-1),V(1.2,18.6,9),V(15.6,8.0,1),V(-1.0,2.2,-9); n=118; u=np.linspace(0,1,n); U,W=np.meshgrid(u,u,indexing='ij'); r=np.random.RandomState(3)
    P=(L_[None,None]*((1-U)*(1-W))[...,None]+T*(U*(1-W))[...,None]+Rr*(U*W)[...,None]+B*((1-U)*W)[...,None]); lift=1.1*(np.sin(U*pi*1.1+.4)*np.sin(W*3.4+.3)-.4)+1.9*np.maximum(0,(U+(1-W)-1.72)/.28)**2+1.5*np.maximum(0,((1-U)+W-1.75)/.25)**2; P=P+V(-.02,.84,-.54)*lift[...,None]
    paper=rgb('f4f1e6','c9c6ba','2a2a30'); wr=np.zeros((n,n)); rows=9
    for k in range(rows):
        v0=.13+k*.083; x=.09
        while x<(.62 if k in (0,rows-1) else .90):
            w=r.uniform(.05,.15); on=(U>x)&(U<min(x+w,.92)); y=W-v0-.010*np.sin(U*150+k*3)*np.sin(U*61+k); wr=np.maximum(wr,on*(np.abs(y)<(.021 if k==0 else .013))*(.62+.38*(np.sin(U*230+k*7)>-.55))); x+=w+r.uniform(.022,.04)
    q=mix(mix(paper[0],paper[1],.55*fbm(P.reshape(-1,3),.35,71).reshape(n,n)),paper[2],wr*.88); e=np.minimum(np.minimum(U,1-U),np.minimum(W,1-W)); q=mix(q,paper[1],.8*sm(.03,.0,e)); X=P.reshape(-1,3); G=np.array(K.grid(n,n)); N=corner_normals(X,G); N*=np.sign(N@V(0,.8,-.6))[:,None]+1e-9
    dn=V(-.02,-.84,.54)*.55
    def sheet(sel):
        put(m,X,N,q.reshape(-1,3),G[sel],.06,STALK); Y=X[::1]+dn; put(m,Y,-N,np.tile(np.asarray(paper[1])*.62,(len(Y),1)),G[sel][:,::-1],.03,STALK)
        for I in (np.arange(n),np.arange(n)*n,np.arange(n)+n*(n-1),np.arange(n)*n+n-1):
            E=np.concatenate([X[I],Y[I]]); o=E.mean(0)-X.mean(0); put(m,E,np.tile(unit(o),(len(E),1)),np.tile(np.asarray(paper[1])*.55,(len(E),1)),np.array(K.grid(2,n)),.02,STALK)
    if not broken: sheet(np.ones(len(G),bool)); return
    w=(U.ravel()[G].mean(1)*2).astype(int)*2+(W.ravel()[G].mean(1)*2).astype(int)
    for k in range(4): piece(m); s=w==k; f=G[s]; z,j=np.unique(f,return_inverse=True); put(m,X[z],N[z],q.reshape(-1,3)[z],j.reshape(-1,3),.06,STALK)
def thing(f,size=1.):
    def make(broken=False):
        m=Mesh(); f(m,broken); m.p=[x*size for x in m.p]; [q.__setitem__((slice(None),0),0) for q in m.a]; face(m); done(m,broken)
        if not broken: m.fall=lambda:make(True)
        return m
    return make
ORES=[(0x60,'mystrile',thing(mystrile,.90)),(0x61,'orichalcum',thing(orichalcum)),(0x62,'adamantite',thing(adamantite)),(0x63,'recipe',thing(recipe)),(0x66,'coin',thing(purse)),(0x67,'berry',thing(berry)),
 (0x7a,'gold',thing(nugget(*rgb('a8a01e','5d4a44','f4e43c','ffffa8')),.96)),(0x7b,'silver',thing(nugget(*rgb('8c8c88','5a5290','dcdce4','ffffff')),.96)),(0x7c,'copper',thing(nugget(*rgb('a4561c','5a2050','f0a040','fff0a0')),.96)),(0x138,'junk',thing(junk))]
