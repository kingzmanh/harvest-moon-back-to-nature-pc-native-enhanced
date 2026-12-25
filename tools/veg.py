"""The vegetables and fruits of the field as he holds them over his head, whole and in pieces (used by wild.py)

Each has the shape, the lean and the size of the game's own picture of it and the colours of the plant on the field.
"""
import math
import numpy as np
from math import sin,cos,pi,radians
import crops as K
from crops import Mesh,lathe,leaf,tube,blossom,mixc,unit,UP,BACK,LEAF,SKIN,STALK,R,rgb,rnd
def smooth(a,b,x): x=min(max((x-a)/(b-a),0),1); return x*x*(3-2*x)
def piece(m): m.cut=getattr(m,'cut',[])+[m.k]
def wob(seed,n=6):
    r=np.random.RandomState(seed); q=[(r.randint(1,6),r.uniform(1,8),r.uniform(0,6.3),r.uniform(0,6.3),1/(1+.35*i)) for i in range(n)]; s=sum(x[4] for x in q)
    return lambda t,th:sum(a*sin(k*th+p)*cos(f*t+g) for k,f,p,g,a in q)/s
def grain(seed,a,b):
    r=np.random.RandomState(seed); g=r.rand(b+1,a)
    def f(t,th):
        x=(th/(2*pi)%1)*a; y=min(max(t,0),.9999)*b; i,j=int(x)%a,int(y); u,v=x-int(x),y-j; u,v=u*u*(3-2*u),v*v*(3-2*v); k=(i+1)%a
        return (g[j,i]*(1-u)+g[j,k]*u)*(1-v)+(g[j+1,i]*(1-u)+g[j+1,k]*u)*v
    return f
class Solid:
    """a body round a line in the upright plane: line(t) a point, rad(t) how thick, bump(t,th) how much more, col(t,th); flat: how deep against its width"""
    def __init__(s,line,rad,col,bump=None,shine=.4,nk=40,nt=48,flat=1.):
        s.line=line; s.rad=rad; s.col=col; s.bump=bump or (lambda t,th:0); s.shine=shine; s.nk=nk; s.nt=nt; s.flat=flat
    def frame(s,t):
        e=1e-3; d=unit(np.asarray(s.line(min(t+e,1)),float)-np.asarray(s.line(max(t-e,0)),float)); return d,np.array([d[1],-d[0],0.]),np.array([0,0,1.])
    def at(s,t,th):
        d,a,b=s.frame(t); return np.asarray(s.line(t),float)+s.rad(t)*(1+s.bump(t,th))*(a*cos(th)+b*s.flat*sin(th))
    def patch(s,m,t0,t1,h0,h1,nk,nt):
        u=lambda t:math.acos(max(-1,min(1,1-2*t)))/pi; T=(1-np.cos(np.pi*np.linspace(u(t0),u(t1),nk)))/2; T[0]=t0; T[-1]=t1; H=np.linspace(h0,h1,nt); F=[s.frame(t) for t in T]; L=[np.asarray(s.line(t),float) for t in T]; Q=[];C=[]
        for t,(d,a,b),l in zip(T,F,L):
            r=s.rad(t)
            for h in H: Q.append(l+r*(1+s.bump(t,h))*(a*cos(h)+b*s.flat*sin(h))); C.append(s.col(t,h))
        Q=np.array(Q); N=K.normals(Q,nk,nt,abs(h1-h0-2*pi)<1e-6); o=Q-np.repeat(np.array(L),nt,0); N*=np.sign((N*o).sum(1))[:,None]+1e-9
        if t0<1e-6: N[:nt]=-F[0][0]
        if t1>1-1e-6: N[-nt:]=F[-1][0]
        A=np.zeros((len(Q),6)); A[:,1]=SKIN; A[:,2]=np.repeat(T,nt); A[:,3]=np.tile(H/(2*pi)%1.0001,nk); A[:,4]=.5; A[:,5]=s.shine; m.add(Q,N,np.array(C),A,K.grid(nk,nt))
    def flesh(s,m,Q,n,C,g):
        A=np.zeros((len(Q),6)); A[:,1]=STALK; A[:,3]=.5; A[:,4]=.5; A[:,5]=.35; m.add(np.array(Q),np.tile(unit(n),(len(Q),1)),np.array(C),A,g)
    def whole(s,m): s.patch(m,0,1,0,2*pi,s.nk,s.nt+1)
    def wedges(s,m,n,inside,off=.3):       # like the parts of an orange; inside(r,t,h): the colour of the cut
        for k in range(n):
            piece(m); h0,h1=off+k*2*pi/n,off+(k+1)*2*pi/n; s.patch(m,0,1,h0,h1,s.nk,max(6,s.nt//n+1))
            for h,sg in ((h0,-1),(h1,1)):
                Q=[];C=[]; nr=11
                for t in (1-np.cos(np.pi*np.linspace(0,1,s.nk)))/2:
                    e=s.at(t,h); l=np.asarray(s.line(t),float)
                    for r in np.linspace(0,1,nr): Q.append(l+(e-l)*r); C.append(inside(r,t,h))
                d,a,b=s.frame(.5); s.flesh(m,Q,(-a*sin(h)+b*cos(h))*sg,C,K.grid(s.nk,nr))
    def chunks(s,m,cuts,inside):           # cut across; inside(r,h)
        c=[0]+list(cuts)+[1]
        for i in range(len(c)-1):
            piece(m); s.patch(m,c[i],c[i+1],0,2*pi,max(7,int(s.nk*(c[i+1]-c[i]))+2),s.nt+1)
            for t,sg in ((c[i],-1),(c[i+1],1)):
                if t in (0,1): continue
                Q=[];C=[]; nr=9; l=np.asarray(s.line(t),float)
                for r in np.linspace(0,1,nr):
                    for h in np.linspace(0,2*pi,s.nt+1): Q.append(l+(s.at(t,h)-l)*r+s.frame(t)[0]*sg*.25*(1-r*r)); C.append(inside(r,h))
                s.flesh(m,Q,s.frame(t)[0]*sg,C,K.grid(nr,s.nt+1))
def way(*p):          # a smooth line through points
    p=np.array([(a[0],a[1],a[2] if len(a)>2 else 0) for a in p],float); d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]; d/=d[-1]; q=np.linspace(0,1,81); X=np.array([np.interp(q,d,p[:,i]) for i in range(3)]).T
    for _ in range(60): X[1:-1]=(X[:-2]+2*X[1:-1]+X[2:])/4
    return lambda t:np.array([np.interp(t,q,X[:,i]) for i in range(3)])
def caps(t,a,b):      # rounded off at both ends: over the first a, the last b
    q=1.
    if t<a: q=math.sqrt(max(0,1-(1-t/a)**2))
    if t>1-b: q=min(q,math.sqrt(max(0,1-(1-(1-t)/b)**2)))
    return q
def round_(r,h,y=0,pw=1.):    # a ball that stands upright: line and thickness
    return (lambda t:(0,y+h*(1-cos(pi*t))/2,0)),(lambda t:r*max(sin(pi*t),0)**pw)
def spin_(m,deg):     # lean over to the left, in the plane of the picture
    a=radians(deg); M=np.array([[cos(a),sin(a),0],[-sin(a),cos(a),0],[0,0,1]])
    m.p=[x@M for x in m.p]; m.n=[x@M for x in m.n]
def face(m):          # from the upright plane to the plane of the picture
    M=np.array([[1,0,0],[0,UP,BACK],[0,-BACK,UP]]); m.p=[x@M for x in m.p]; m.n=[x@M for x in m.n]
def done(m,broken):
    P=np.concatenate(m.p); x=(P[:,0].min()+P[:,0].max())/2
    if broken: o=np.array([x,P[:,1].min()-.05,(P[:,2].min()+P[:,2].max())/2])
    else: o=np.array([x,0,0])+np.array([0,UP,BACK])*(P@np.array([0,UP,BACK])).min()        # the middle of its lower edge as one sees it
    m.p=[q-o for q in m.p]; return m
def thing(f,lean=0,flat=False):
    """f(m, broken) makes it upright; lean: degrees to the left; flat: it lies in the plane of the picture"""
    def make(broken=False):
        m=Mesh(); f(m,broken); [q.__setitem__((slice(None),0),0) for q in m.a]
        if lean: spin_(m,lean)
        if flat: face(m)
        done(m,broken)
        if not broken: m.fall=lambda:make(True)
        return m
    return make
def parts(m,start,n):        # the last things that were added, in n pieces
    ks=np.cumsum([0]+[len(q) for q in m.p]); c=len(m.p)-start; m.cut=getattr(m,'cut',[])+[int(ks[start+i*c//n]) for i in range(n)]
def layers(c0,c1,rim,k=7,mid=None):
    def f(r,t,h=0): q=mixc(c0,c1,.5+.5*sin(r*k*2*pi)); q=mixc(q,mid,.8*smooth(.22,.08,r)) if mid is not None else q; return mixc(q,rim,smooth(.90,1,r))
    return f
def disc(c0,c1,rim,core=None,n=0,edge=.88):
    def f(r,h):
        q=mixc(c1,c0,smooth(.2,.75,r)); q=mixc(q,core,.8*smooth(.30,.16,r)) if core is not None else q
        if n: q=np.asarray(q)*(1-.10*max(0,cos(h*n))**4*smooth(.2,.5,r)*(1-smooth(.75,.85,r)))
        return mixc(q,rim,smooth(edge,1,r))
    return f
# ---------------------------------------------------------------------------------------------- the things
def turnip(m,br):
    w=wob(3); g=grain(4,60,30); c=rgb('4a7a3c','78b25a'); line,rad=round_(9.0,11.6,1.6,.82)
    def col(t,th): q=mixc((.80,.79,.72),(.95,.93,.84),smooth(.05,.5,t)); q=mixc(q,(.62,.72,.46),.8*smooth(.80,.97,t+.03*w(t,th))); q=mixc(q,(.52,.58,.44),.7*smooth(.16,.02,t)); return np.asarray(q)*(.95+.07*g(t,th)-.05*max(0,sin(t*46+w(t,th)*2))**6)
    s=Solid(line,rad,col,lambda t,th:.018*sin(th*5)+.012*w(t,th),.40,34,54)
    if br: s.wedges(m,4,lambda r,t,h:mixc(mixc((.99,.99,.95),(.90,.92,.86),.5+.5*sin(r*26)),(.90,.87,.74),smooth(.92,1,r)))
    else: s.whole(m)
    if br: piece(m)
    tube(m,[(0,2.2,0),(.1,1.0,0),(.5,.1,-.1),(1.0,-1.0,-.2)],.95,.10,(.62,.66,.50),(.44,.50,.36),n=9)
    k=len(m.p); o=dict(shape='spoon2',lobes=.22,nlobes=2.6,wave=.10,nu=21,nv=9,shine=.22)
    for az,L_,W,e0,e1,q in ((172,14.6,3.7,62,-26,1),(8,14.6,3.7,60,-24,1),(140,12.5,3.3,70,2,.86),(38,12.5,3.3,72,0,.86),(90,10.5,3.2,80,32,.80),(222,9.0,2.7,58,-20,.94),(318,9.0,2.7,60,-18,.94),(268,6.6,2.4,64,-10,1.04)): leaf(m,(cos(radians(az))*1.1,12.4,sin(radians(az))*1.1),az,L_,W,e0,e1,c0=np.asarray(c[0])*q,c1=np.asarray(c[1])*q,**o)
    if br: parts(m,k,8)
def potato(m,br):
    w=wob(13,7); g=grain(14,70,40); g2=grain(15,26,16); r=np.random.RandomState(8); E=[(r.uniform(.2,.8),r.uniform(0,2*pi)) for _ in range(9)]+[(.62,4.1),(.40,5.2),(.70,5.6)]
    def eye(t,th): return max(1-math.hypot((t-a)/.055,math.remainder(th-b,2*pi)/.26) for a,b in E)
    def col(t,th): e=eye(t,th); q=mixc(rgb('8a7c42')[0],rgb('b8a964')[0],smooth(.2,.8,.5+.5*w(t,th)+.4*(g2(t,th)-.5))); q=mixc(q,rgb('5e5230')[0],.55*smooth(.0,.7,e)); return np.asarray(q)*(.88+.20*g(t,th))*(1-.25*smooth(.84,.95,g(t*.99,th+1)))
    line=lambda t:(-9.9*cos(pi*t),9.0-1.3*cos(pi*t)*-1,0); s=Solid(line,lambda t:9.0*max(sin(pi*t),0)**.94,col,lambda t,th:.06*w(t,th)+.03*(g2(t,th)-.5)-.07*smooth(0,.8,eye(t,th)),.10,44,60,.94)
    if br: s.wedges(m,4,lambda r,t,h:mixc(np.asarray((.97,.90,.62))*(.95+.07*sin(r*14+t*9)),(.62,.53,.30),smooth(.93,1,r)))
    else: s.whole(m)
def cucumber(m,br):
    q9=9
    def rib(th): return .5+.5*cos(th*q9)
    def wart(t,th): return max(0,cos(th*q9))**4*max(0,sin(t*40+(int(th*q9/(2*pi)+.5)%2)*pi))**5*(.06<t<.93)
    def col(t,th): z=mixc((.055,.235,.085),(.13,.40,.13),rib(th)); z=mixc(z,(.60,.74,.34),max(0,min(1,(t-.50)*1.9))*(1-rib(th))**2*.85); z=mixc(z,(.66,.76,.38),max(0,(t-.90)*7)*.7); z=mixc(z,(.42,.60,.26),.5*smooth(.10,.0,t)); return mixc(z,(.62,.76,.40),wart(t,th)*.55)
    line=way((-5.0,20.2),(-4.6,15),(-2.6,9.8),(1.2,5.0),(6.0,1.9)); s=Solid(line,lambda t:2.6*min(1,.42+(t*5.5)**.8)*math.sqrt(max(0,1-max(0,(t-.86)/.14)**2.2))*math.sqrt(min(1,t/.03)),col,lambda t,th:.025*rib(th)+.09*wart(t,th),.62,44,45)
    if br: s.chunks(m,(.34,.68),disc((.80,.90,.60),(.90,.95,.76),(.10,.32,.11),n=3))
    else: s.whole(m)
    k=len(m.p); g=rgb('3c7a3a','6fa750'); tube(m,[(-5.0,19.6,0),(-5.2,21.4,0),(-5.0,22.8,0),(-3.6,24.6,.2),(-3.4,26.6,.4)],.62,.32,*g,n=8); tube(m,[(-5.1,22.4,0),(-6.4,23.4,-.2),(-7.4,23.2,-.4)],.40,.22,*g,n=7)
    if br: parts(m,k,1)
def strawberry(m,br):
    g=rgb('2f6a26','58a63e')
    for n,(p,d,r,h) in enumerate((((-3.0,17.0,.6),(-.80,-.60,0),4.5,10.6),((3.0,17.2,.8),(.80,-.60,0),4.5,10.6),((.6,12.8,-2.0),(.05,-1,0),4.9,12.4))):
        d=unit(d); p=np.array(p); a0=n*1.3
        def seed(t,th): return (sin(th*9+a0+3*pi*(int(t*11)%2))*sin(t*11*pi)**2)>.80 and .08<t<.94
        def col(t,th): return np.array([.97,.80,.42]) if seed(t,th) else mixc(mixc((.99,.60,.30),(.88,.17,.10),min(1,t*3.0)),(.56,.04,.05),max(0,t-.5)*1.5)
        s=Solid(lambda t:p+d*h*t,lambda t:r*((sin(pi*min(.5,t*1.9+.02))**.8) if t<.25 else max(0,1-((t-.25)/.75)**2.6)**.62),col,lambda t,th:-.03 if seed(t,th) else 0,.72,26,46)
        if br: s.wedges(m,2,lambda r_,t,h_:mixc(mixc((.99,.93,.86),(.97,.62,.50),smooth(.10,.65,r_)),(.80,.12,.08),smooth(.86,1,r_)),n*.9); piece(m)
        else: s.whole(m)
        R.seed(77+n); blossom(m,p-d*.15,-d,8,r*1.50,r*.40,6,*g,shape='lance',shine=.2,nu=10,nv=5,fold=.30,curl=52); tube(m,[p,p-d*1.4+np.array([0,.4,0]),(p*(.35,.0,.3)+np.array([0,19.4,0]))],.42,.34,*g,n=7)
def cabbage(m,br):
    a=rgb('4f7d43','86ba62'); b=rgb('3a5f35','649650'); pale=(.72,.88,.54)
    def vein(t,th): return max(0,1-abs(sin(th*4.5+.6*sin(t*9)))*5)
    def col(t,th): return mixc(mixc((.42,.70,.28),(.62,.88,.44),t),(.86,.95,.72),vein(t,th)*.65)
    line,rad=round_(8.4,15.4,1.0,.84); s=Solid(line,rad,col,lambda t,th:.03*sin(th*3+4*t)-.02*vein(t,th),.30,32,48)
    if br: s.wedges(m,3,lambda r,t,h:mixc(mixc((.97,.98,.84),(.72,.86,.48),(.5+.5*sin(r*40+3*sin(t*7)))*.9),(.52,.76,.34),smooth(.90,1,r)))
    else: s.whole(m)
    k=len(m.p); o=dict(shape='round',wave=.05,nu=25,nv=13,shine=.18); low=(.50,.70,.38)
    for i,(az,c,L_,W,e1,fo) in enumerate(((58,b,21,9.0,136,.42),(122,b,21,9.0,136,.42),(186,a,20.5,8.6,132,.42),(-6,a,20.5,8.6,132,.42),(234,mixc2(a,.94),15.0,8.4,100,.42),(306,a,14.6,8.4,98,.42),(168,b,16.0,5.6,66,.30),(12,b,16.0,5.6,66,.30),(270,b,10.4,6.4,82,.40))): rr=1.6+.18*i; leaf(m,(cos(radians(az))*rr,.7-.07*i,sin(radians(az))*rr),az,L_,W,0,e1,c0=c[0],c1=c[1],edge=pale if i in (4,5) else low,fold=fo,**o)
    if br: parts(m,k,9)
def tomato(m,br):
    def col(t,th): q=mixc((.97,.34,.17),(.70,.15,.08),abs(t-.60)*1.5); return mixc(q,(.80,.50,.16),.5*smooth(.90,1,t))
    line=lambda t:(0,16.6*(1-cos(pi*t))/2-1.5*smooth(.86,1,t),0); s=Solid(line,lambda t:9.9*max(sin(pi*t),0)**.80,col,lambda t,th:.028*cos(th*5)*(.3+.7*t),.88,36,55)
    def inside(r,t,h):
        q=mixc((.95,.50,.32),(.90,.28,.17),r); j=smooth(.22,.32,r)*(1-smooth(.74,.82,r))*smooth(.16,.26,t)*(1-smooth(.72,.82,t)); q=mixc(q,(.86,.52,.16),.85*j); sd=max(0,sin(r*30)*sin(t*24+h*3)); return mixc(q,(.98,.90,.56),j*smooth(.55,.8,sd))
    if br: s.wedges(m,4,inside,.5); piece(m)
    else: s.whole(m)
    g=((.16,.40,.12),(.36,.62,.22)); R.seed(5); top=np.array([0,15.6,0]); [leaf(m,top,az,7.6,1.6,30,-52,'lance',*g,nu=11,nv=5,what=LEAF) for az in range(12,372,60)]; tube(m,[(0,15.0,0),(.1,16.6,0),(.7,18.0,-.3)],.75,.62,*g,n=9)
def corn(m,br):
    q=13
    def col(t,th): return mixc(mixc((.99,.84,.20),(.78,.58,.08),.5+.5*cos(th*q)*.8),(.70,.48,.06),.5*max(0,-sin(t*pi*19+.0))**2)
    s=Solid(lambda t:(0,3+20.0*t,0),lambda t:5.4*caps(t,.10,.30)*(.86+.14*min(1,t*3)),col,lambda t,th:.07*abs(cos(th*q/2))**.6*abs(sin(t*pi*19))**.6-.04,.62,66,53)
    if br: s.chunks(m,(.36,.68),disc((.96,.84,.40),(.90,.84,.66),(.86,.66,.12),core=(.80,.74,.58)))
    else: s.whole(m)
    k=len(m.p); c=rgb('48753f','86b766'); d=rgb('3a6234','6b9a52'); o=dict(shape='oval',fold=.55,wave=.03,nu=23,nv=11,shine=.18,bow=.62)
    for n,(az,L_,W,e0,e1,cc) in enumerate(((90,23,7.0,28,101,d),(170,21,7.0,26,101,c),(30,20,6.8,26,99,c),(222,17.0,6.8,24,103,c),(322,15.4,6.8,24,97,c),(272,12.0,5.6,24,99,mixc2(c,1.06)))): leaf(m,(cos(radians(az))*(1.6+.15*n),.9,sin(radians(az))*(1.6+.15*n)),az,L_,W,e0,e1,c0=cc[0],c1=cc[1],edge=(.60,.78,.44),**o)
    tube(m,[(0,-1.4,0),(0,.4,0),(0,2.4,0)],1.5,1.7,*rgb('5a7f42','7da25a'),n=11)
    if br: parts(m,k,7)
def mixc2(c,k): return [np.clip(np.asarray(x)*k,0,1) for x in c]
def onion(m,br):
    w=wob(33); g=grain(34,46,3)
    def col(t,th): q=mixc(mixc((.80,.42,.16),(.56,.25,.08),.5+.5*sin(th*15+1.5*w(t,th))),(.98,.66,.34),.55*max(0,sin(pi*t)-.5)); q=mixc(q,(.42,.19,.07),.55*smooth(.20,.0,t)); return np.asarray(mixc(q,(.80,.62,.36),.8*smooth(.88,1,t)))*(.90+.18*g(t,th))
    line=lambda t:(.25*t*t,14.2*t,0); s=Solid(line,lambda t:7.0*(max(0,sin(pi*min(1,t/.80*.96+.02)))**.72 if t<.62 else np.interp(t,[.62,.70,.78,.86,.93,1.0],[7.0*sin(pi*.764)**.72/7.0,.55,.33,.19,.13,.09])),col,lambda t,th:.015*sin(th*15),.62,40,54)
    if br: s.wedges(m,4,layers((.99,.98,.94),(.84,.88,.74),(.66,.34,.12),5))
    else: s.whole(m)
    k=len(m.p); r=np.random.RandomState(4)
    for i in range(9): a=i*.7; tube(m,[(cos(a)*.7,.5,sin(a)*.7),(cos(a)*1.1,-.3,sin(a)*1.1),(cos(a)*(1.5+r.rand()),-.9-r.rand()*.5,sin(a)*1.5)],.16,.07,(.70,.58,.38),(.62,.50,.32),n=5)
    if br: parts(m,k,1)
def pumpkin(m,br):
    a,b=rgb('2f3a20','66703f'); w=wob(43)
    def seg(th): return abs(cos(th*4.5))
    def col(t,th): k=seg(th)**.8; return mixc(mixc(a,b,k),(.62,.68,.42),.45*max(0,sin(th*17+9*sin(t*7))*sin(t*23+th*3)-.55)+.25*smooth(.80,1,t)*k)
    line=lambda t:(0,15.4*(1-cos(pi*t))/2-1.6*smooth(.80,1,t)+1.0*smooth(.2,0,t),0); s=Solid(line,lambda t:10.2*max(sin(pi*t),0)**.64,col,lambda t,th:-.115*(1-seg(th)**.55)+.012*w(t,th),.42,34,81)
    def inside(r,t,h): q=mixc((.90,.55,.10),(1.,.66,.14),smooth(.5,.8,r)); h_=smooth(.62,.50,r)*smooth(.14,.26,t)*(1-smooth(.74,.86,t)); q=mixc(q,(.74,.40,.06),.8*h_); return mixc(mixc(q,(.98,.92,.72),h_*smooth(.45,.75,sin(r*26)*sin(t*22+h))),(.26,.32,.16),smooth(.93,1,r))
    if br: s.wedges(m,5,inside,.35); piece(m)
    else: s.whole(m)
    tube(m,[(0,13.0,0),(.2,14.6,-.1),(.9,16.2,-.4),(2.0,17.2,-.7)],1.75,1.30,(.60,.54,.22),(.86,.78,.38),n=10)
def pineapple(m,br):
    r0=7.1; n=13; rows=13; h=18.6
    def eye(t,th): u=th*n/(2*pi); v=t*rows; return min(abs(sin(pi*(u+v*.5))),abs(sin(pi*(u-v*.5))))
    def col(t,th): e=eye(t,th); q=.5+.5*sin(int(t*rows)*5.1+int(th*n/6.283)*3.7); return mixc(mixc((.46,.30,.04),(.90,.70,.06),min(1,e*1.8)),(.99,.88,.14) if q>.4 else (.70,.42,.04),max(0,e-.72)*2.2)
    s=Solid(lambda t:(0,h*t,0),lambda t:r0*caps(t,.30,.34),col,lambda t,th:.11*min(1,eye(t,th)*1.6)-.04,.50,84,104)
    if br: s.chunks(m,(.34,.68),disc((.99,.88,.34),(.99,.92,.52),(.62,.40,.05),core=(.96,.94,.74),n=13))
    else: s.whole(m)
    k=len(m.p); c=((.02,.20,.12),(.06,.44,.25)); R.seed(6)
    for q,ln,e0,e1,rr in ((11,8.6,34,0,1.7),(10,10.4,58,30,1.3),(8,11.6,80,62,.7)):
        for i in range(q): az=360*i/q+rnd(-14,14)+ln*9; leaf(m,(cos(radians(az))*rr,h-1.0+(1.7-rr)*.5,sin(radians(az))*rr),az,ln*rnd(.86,1.1),1.25,e0+rnd(-8,8),e1,'blade',*c,fold=.8,teeth=.25,nteeth=8,nu=13,nv=5,edge=(.22,.54,.33),shine=.35)
    if br: parts(m,k,2)
def eggplant(m,br):
    def col(t,th): return mixc((.62,.47,.82),(.36,.26,.50),abs(t-.58)*1.7)
    line=way((0,21),(0,15),(.3,8),(.8,0)); s=Solid(line,lambda t:7.1*(.44+.56*smooth(-.05,.72,t))*caps(t,.10,.36),col,None,.92,38,50)
    if br: s.chunks(m,(.36,.68),disc((.93,.91,.74),(.97,.95,.82),(.42,.30,.56),n=5)); piece(m)
    else: s.whole(m)
    R.seed(9); g=(rgb('352b3a')[0],rgb('5a4a62')[0]); [leaf(m,(0,20.9,0),i*360/7+20,7.6,1.7,-6,-86,'lance',*g,nu=11,nv=5,shine=.3) for i in range(7)]; lathe(m,(0,19.9,0),(0,1,0),[(0,3.1),(.7,2.7),(1.4,1.6),(1.7,.2)],lambda t,th:mixc(g[1],g[0],t),nt=26,shine=.3,bend=0,what=STALK); tube(m,[(0,20.8,0),(0,23,0),(-.5,25.2,0)],1.05,1.25,*g,n=10)
def carrot(m,br):
    w=wob(53); r=np.random.RandomState(3); ring=[(r.uniform(.05,.92),r.uniform(0,6.28),r.uniform(.5,1.3)) for _ in range(34)]
    def groove(t,th): return max([0]+[(1-abs(t-a)/.010)*(1-abs(math.remainder(th-b,2*pi))/e) for a,b,e in ring if abs(t-a)<.010 and abs(math.remainder(th-b,2*pi))<e])
    def col(t,th): q=mixc((1.,.58,.14),(.88,.40,.05),.45+.45*w(t,th)); q=mixc(q,(.62,.24,.03),.75*groove(t,th)); return mixc(q,(.42,.44,.16),.75*smooth(.955,1,t))
    line=way((.6,0),(.2,5),(0,18.2)); s=Solid(line,lambda t:4.2*(.10+.90*min(1,(t*1.12)**.72))*caps(t,.03,.14),col,lambda t,th:.02*w(t,th)-.05*groove(t,th),.50,90,40)
    if br: s.chunks(m,(.36,.68),disc((1.,.60,.16),(1.,.72,.28),(.88,.42,.06),core=(1.,.80,.36)))
    else: s.whole(m)
    k=len(m.p); g=rgb('1c4c2c','3f9150'); R.seed(8); o=dict(shape='plume',lobes=.55,nlobes=6,teeth=.35,nteeth=13,nu=41,nv=7,fold=.25,wave=.05,shine=.2)
    tube(m,[(0,17.4,0),(0,18.6,0),(0,19.8,0)],1.35,1.0,(.16,.24,.10),g[0],n=9)
    for az,L_,W,e0,e1 in ((178,13.6,1.9,58,14),(14,13.0,1.9,82,58),(100,12.4,1.8,84,74),(222,8.6,1.6,66,30),(318,8.4,1.6,70,36),(150,11.0,1.7,76,48)): leaf(m,(cos(radians(az))*.4,18.6,sin(radians(az))*.4),az,L_,W*1.3,e0,e1,c0=g[0],c1=g[1],**o)
    if br: parts(m,k,4)
def sweetpotato(m,br):
    w=wob(63,7); g=grain(64,40,50); r=np.random.RandomState(12); dots=[(r.uniform(.12,.9),r.uniform(0,6.28)) for _ in range(12)]
    def dent(t,th): return max(0,max(1-math.hypot((t-a)/.018,math.remainder(th-b,2*pi)/.42) for a,b in dots))
    def col(t,th): q=mixc((.70,.10,.43),(.50,.05,.30),.5+.45*w(t,th)); q=mixc(q,(.32,.03,.24),.7*dent(t,th)+.5*smooth(.10,.0,t)+.5*smooth(.90,1,t)); return np.asarray(q)*(.88+.20*g(t,th))
    line=way((0,0),(.5,7),(-.3,17),(0,26.4)); s=Solid(line,lambda t:4.7*(max(0,sin(pi*t**.96))**.80)*(1-.0*t)+.18*smooth(0,.05,t)*(1-smooth(.95,1,t)),col,lambda t,th:.07*w(t,th)-.06*dent(t,th),.30,56,44)
    if br: s.chunks(m,(.34,.66),disc((.98,.86,.48),(.99,.91,.62),(.62,.10,.38),n=0))
    else: s.whole(m)
    k=len(m.p); tube(m,[(0,25.6,0),(-.1,27,0),(.2,28,0)],.42,.16,(.50,.06,.34),(.44,.20,.22),n=6); tube(m,[(0,.8,0),(.1,-.6,0),(-.3,-1.6,0)],.40,.08,(.48,.05,.32),(.40,.10,.24),n=6)
    if br: parts(m,k,1)
def spinach(m,br):
    R.seed(0x2f*37+10); q=K.spinach(2); m.p,m.n,m.c,m.a,m.f,m.k=[x-np.array([1.,0,2.2]) for x in q.p],q.n,q.c,q.a,q.f,q.k; K.GU[0]=0
    if br:       # seventeen stalks in four bunches, then leaf by leaf
        ks=np.cumsum([0]+[len(x) for x in m.p]); m.cut=[int(ks[i]) for i in (0,4,8,11)]+[int(x) for x in ks[17:-1]]
def pepper(m,br):
    def lobe(th): return abs(cos(th*2))
    def col(t,th): return mixc((.045,.25,.14),(.11,.47,.25),lobe(th)**.8)
    line=lambda t:(0,19.6*(1-t)-1.5*smooth(.10,0,t)+1.2*smooth(.90,1,t),0); s=Solid(line,lambda t:8.9*caps(t,.26,.34)*(1-.13*t),col,lambda t,th:-.20*(1-lobe(th)**.6)*(.75+.25*t),.92,36,65)
    def inside(r,t,h): q=mixc((.10,.34,.14),(.66,.82,.44),smooth(.74,.80,r)); sd=smooth(.34,.20,r)*(1-smooth(.50,.62,t)); q=mixc(q,(.94,.92,.72),sd*(.6+.4*sin(r*40)*sin(t*36))); return mixc(q,(.09,.40,.20),smooth(.94,1,r))
    if br: s.wedges(m,4,inside,pi/4); piece(m)
    else: s.whole(m)
    tube(m,[(0,17.4,0),(0,19.2,0),(.3,20.3,-.1),(1.0,21.0,-.2)],1.35,1.55,(.12,.44,.22),(.34,.68,.42),n=11)
VEG=[(0x22,'v_turnip',thing(turnip)),(0x23,'v_potato',thing(potato)),(0x24,'v_cucumber',thing(cucumber,0,True)),(0x25,'v_strawberry',thing(strawberry,0,True)),(0x26,'v_cabbage',thing(cabbage)),
 (0x27,'v_tomato',thing(tomato)),(0x28,'v_corn',thing(corn,-28,True)),(0x29,'v_onion',thing(onion)),(0x2a,'v_pumpkin',thing(pumpkin)),(0x2b,'v_pineapple',thing(pineapple,17,True)),
 (0x2c,'v_eggplant',thing(eggplant,22,True)),(0x2d,'v_carrot',thing(carrot,21,True)),(0x2e,'v_sweetpotato',thing(sweetpotato,40,True)),(0x2f,'v_spinach',thing(spinach,24,True)),(0x30,'v_pepper',thing(pepper,13,True))]
def light(X,N,F,held):      # how much of the sky a corner sees: free in the air, so softer from below
    o=K.light(X+np.array([0,6.,0]),np.stack([N[:,0],np.abs(N[:,1])+.05,N[:,2]],1),F); return np.clip(o*(1+.26*np.minimum(N[:,1],0)),.25,1)
