"""The wild flowers and mushrooms that one can pick up, as 3D things -> assets/pick_ups.hmc (the format of crops.py, stage 1)

The flowers are those of the field when they are ripe (the game uses the same picture for both); the mushrooms are made here, each in
the shape, the size and the colours of its small picture: a brown one, a red one with yellow warts, a dark truffle on its crooked foot.
usage: wild.py [check.png [folder with the game's pictures]]
"""
import sys,os,math,struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from math import sin,cos,pi
import crops as K
from crops import Mesh,lathe,P,mixc,unit,UP,BACK,LEAF,SKIN,STALK,R,rgb
def wob(seed,n=5):        # soft noise round an axis: f(t,th)
    r=np.random.RandomState(seed); q=[(r.randint(1,7),r.uniform(1,9),r.uniform(0,6.3),r.uniform(0,6.3),1/(1+.35*i)) for i in range(n)]; s=sum(x[4] for x in q)
    return lambda t,th:sum(a*sin(k*th+p)*cos(f*t+g) for k,f,p,g,a in q)/s
def grain(seed,a,b):      # finer, sharper: cells
    r=np.random.RandomState(seed); g=r.rand(b+1,a); g[:,:]=g
    def f(t,th):
        x=(th/(2*pi)%1)*a; y=min(max(t,0),.9999)*b; i,j=int(x)%a,int(y); u,v=x-int(x),y-j; u,v=u*u*(3-2*u),v*v*(3-2*v); k=(i+1)%a
        return (g[j,i]*(1-u)+g[j,k]*u)*(1-v)+(g[j+1,i]*(1-u)+g[j+1,k]*u)*v
    return f
def smooth(a,b,x): x=min(max((x-a)/(b-a),0),1); return x*x*(3-2*x)
def spline(p,k):
    p=np.asarray(p,float); d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]; t=np.linspace(0,d[-1],k); q=np.stack([np.interp(t,d,p[:,i]) for i in range(2)],1)
    for _ in range(max(2,k//8)): q[1:-1]=(q[:-2]+2*q[1:-1]+q[2:])/4
    return [tuple(x) for x in q]
FRONT=-pi/2
def cap(m,col,bump,wide=11.0,low=11.4,top=24.6,seed=1,shine=.35,nt=88,k=58):
    """a hat: from the tip over its shoulder to the rim and a little way in below, then the gills"""
    h=top-low; pr=spline([(0,.02),(-.10,wide*.20),(-.075*h-.4,wide*.42),(-.20*h,wide*.63),(-.38*h,wide*.83),(-.58*h,wide*.955),(-.76*h,wide),(-.90*h,wide*.965),(-h,wide*.86),(-h*.985,wide*.74)],k)
    lathe(m,(0,top,0),(0,1,0),pr,col,bump,nt=nt,shine=shine,bend=0,what=SKIN)
    gill=lambda t,th:mixc((.30,.21,.13),(.62,.50,.34),(.5+.5*sin(th*44))*(1-.4*t)); lathe(m,(0,low+.2,0),(0,1,0),[(0,wide*.80),(.9,wide*.55),(1.2,wide*.30)],gill,nt=nt,shine=.02,bend=0,what=STALK)
def foot(m,c0,c1,low=11.4,r0=3.1,r1=5.9,seed=3):
    w=wob(seed); g=grain(seed,40,5)
    def col(t,th): v=.86+.24*g(t,th*1.0)-.10*max(0,sin(th*17+w(t,th)*3)); q=mixc(c0,c1,smooth(.0,.45,t)); return np.asarray(mixc(q,(.36,.27,.20),.42*smooth(.70,1.0,t)+.30*smooth(.08,.0,t)))*v
    lathe(m,(0,0,0),(0,1,0),spline([(0,.3),(.1,r0*.75),(1.0,r0*1.05),(3.4,r0*1.38),(6.4,r1*.98),(low+.9,r1*.90)],22),col,lambda t,th:.05*w(t,th)+.02*sin(th*17),nt=52,shine=.10,bend=0,what=STALK)
def mushroom():
    m=Mesh(); w=wob(11,7); g=grain(12,64,14); g2=grain(13,120,44); c=rgb('6d4a1e','a97a38','c99a50','4a3315')
    def col(t,th):        # paler on the crown, dark at the rim, fine fibres that run down, little scales
        q=mixc(c[2],c[1],smooth(.05,.42,t+.05*w(t,th))); q=mixc(q,c[0],smooth(.50,.86,t+.05*w(t,th*1.0))); q=mixc(q,c[3],.75*smooth(.84,1.0,t))
        fib=.5+.5*sin(th*58+3*w(t*2,th)); return np.asarray(q)*(.90+.16*g(t,th)+.07*fib*smooth(.1,.4,t))*(1-.22*smooth(.62,.82,g2(t,th))*smooth(.08,.3,t)*(1-smooth(.7,.95,t)))
    cap(m,col,lambda t,th:.030*w(t,th)*smooth(.05,.4,t)+.010*(g(t,th)-.5),shine=.30); foot(m,rgb('cfae72')[0],rgb('f6e3b0')[0]); return m
def poison():
    m=Mesh(); w=wob(21,7); g=grain(22,70,16); c=rgb('8a1604','d02c08','ee4a14','6a1002'); wide,low,top=11.0,11.4,24.6; r=np.random.RandomState(5)
    # the warts where the picture has its yellow spots: x, rows from its top; their size
    S=[(-2.0,5.4,1.35,2.1),(2.6,4.9,1.0,1.3),(-6.5,8.2,1.5,1.9),(7.2,6.1,1.3,1.5),(1.3,9.4,1.9,1.9),(-3.2,12.7,2.3,1.3),(6.6,11.6,1.5,1.7),(-5.6,2.9,.9,1.0),(-10.4,8.8,.7,1.3)]
    back=[(a,q) for a in np.arange(.35,pi-.3,.62) for q in (.34,.62)]
    h=top-low; prof=spline([(0,.02),(-.10,wide*.20),(-.075*h-.4,wide*.42),(-.20*h,wide*.63),(-.38*h,wide*.83),(-.58*h,wide*.955),(-.76*h,wide),(-.90*h,wide*.965),(-h,wide*.86),(-h*.985,wide*.74)],58)
    ax=unit((0,1,0)); a_=unit(np.cross(ax,(.2,.1,1.))); b_=np.cross(ax,a_)
    def wart(t,th):
        i=min(int(round(t*57)),57); hh,rr=prof[i]; p=np.array([0,top,0])+ax*hh+rr*(a_*cos(th)+b_*sin(th)); x,u=p[0],p[1]*UP+p[2]*BACK; e=1+.20*w(t*3,th*2); s=0
        if p[2]*BACK-0<4.6*(1-t)+1.5:
            for X,Y,A,B in S: s=max(s,1-math.hypot((x-X)/A,(u-(21.6-Y))/B)/e/1.12)
        if p[2]>3:
            for A,q in back: s=max(s,1-math.hypot((math.atan2(p[2],p[0])-A)/.17,(t-q)/.075)/e)
        return s
    memo={}
    def W(t,th):
        k=(round(t,4),round(th,4)); 
        if k not in memo: memo[k]=wart(t,th)
        return memo[k]
    def col(t,th):
        q=mixc(c[2],c[1],smooth(.10,.46,t+.05*w(t,th))); q=mixc(q,c[0],smooth(.52,.90,t+.05*w(t,th))); q=mixc(q,c[3],.7*smooth(.86,1,t)); q=np.asarray(q)*(.92+.14*g(t,th)); s=W(t,th)
        q=mixc(q,np.asarray(c[3])*1.1,.55*smooth(-.22,-.02,s)*(1-smooth(-.02,.10,s))); return mixc(q,np.asarray(mixc((.80,.58,.12),(.97,.83,.36),smooth(.05,.6,s)))*(.86+.24*g(t*3,th*3)),smooth(-.02,.10,s))
    cap(m,col,lambda t,th:.022*w(t,th)*smooth(.05,.4,t)+.075*smooth(-.02,.30,W(t,th))*(1-.5*smooth(.8,1,t)),wide,low,top,shine=.75,nt=132,k=58); foot(m,rgb('d2b67c')[0],rgb('f8e8b8')[0],seed=8); return m
def truffle():
    m=Mesh(); w=wob(31,7); w2=wob(35,6); g=grain(32,30,11); g2=grain(33,64,26); c=rgb('2e1a10','5e3f28','85643f','3c2416')
    # the crooked foot: rings along a bent way
    way=[(0,0),(.3,3.5),(-.6,8),(-1.6,12),(-2.4,17.6)]; ys=np.linspace(0,17.6,38); xs=np.interp(ys,[q[1] for q in way],[q[0] for q in way])
    for _ in range(12): xs[1:-1]=(xs[:-2]+2*xs[1:-1]+xs[2:])/4
    q=Mesh(); rad=np.interp(ys,[0,.4,2,4,8,12,17.6],[.4,2.0,2.9,3.4,3.5,3.9,4.0]); f=grain(36,26,14); f2=grain(37,60,40)
    def fc(t,th):
        z=mixc(rgb('4a3222')[0],rgb('8d6e50')[0],smooth(.20,.62,t+.10*w2(t,th))); z=mixc(z,rgb('c9b79c')[0],.85*smooth(.52,.86,t+.08*w2(t,th))); z=mixc(z,rgb('4b3a30')[0],.75*smooth(.90,1,t)); return np.asarray(z)*(.74+.34*f(t,th)+.16*f2(t,th)-.10*smooth(.6,.8,f(t*1.0,th+1)))
    knob=lambda t,th:.17*(f(t,th)-.5)+.09*w2(t,th)+.05*(f2(t,th)-.5)+.60*math.exp(-((t-.21)/.085)**2-((math.remainder(th-KN,2*pi))/.55)**2)
    ax=unit((0,1,0)); a_=unit(np.cross(ax,(.2,.1,1.))); b_=np.cross(ax,a_); KN=min(np.linspace(-pi,pi,200),key=lambda t:-np.dot(a_*cos(t)+b_*sin(t),unit((1,0,-.55))))
    lathe(q,(0,0,0),(0,1,0),list(zip(ys,rad)),fc,knob,nt=54,shine=.08,bend=0,what=STALK)
    PP,N,C,A,F=q.done(); PP[:,0]+=np.interp(PP[:,1],ys,xs); m.add(PP,N,C,A,F)
    def col(t,th):        # dark, rough, with paler tops of its warts
        s=g2(t,th); z=mixc(c[1],c[0],smooth(.42,.95,t+.06*w(t,th))); z=mixc(z,c[2],.75*smooth(.50,.90,.6*s+.5*g(t,th))*(1-smooth(.35,.85,t))); return np.asarray(z)*(.72+.45*s)
    lathe(m,(-2.4,23.0,0),(0,1,0),[(6.6*cos(pi*a)*(1.0 if a<.5 else .86),8.1*sin(pi*a)**.86) for a in np.linspace(0,1,46)],col,lambda t,th:.045*w(t,th)+.085*(g(t,th)-.5)+.055*(g2(t,th)-.5),nt=84,shine=.16,bend=0,what=SKIN); return m
# ---- the other things that lie or grow there. m.cut: where a new piece begins (for falling apart)
def piece(m): m.cut=getattr(m,'cut',[])+[m.k]
def settle(m,up=0.):    # down to the ground along the line of sight: it is seen at the same place; up: so far over it, out of the lawn
    y=min(x[:,1].min() for x in m.p); d=(.05+up-y)/(BACK/UP)
    for x in m.p: x[:,1]+=d*BACK/UP; x[:,2]-=d
    return m
def bamboo():
    """a young shoot, cut off: brown sheaths that lie over one another, lime tips, the pale cut end towards us"""
    m=Mesh(); r=np.random.RandomState(4); o,t=P(3.4,7.6,8),P(-4.7,27.6,-8); ax=unit(t-o); H=np.linalg.norm(t-o); a=unit(np.cross(ax,(0,BACK,-UP))); b=np.cross(ax,a); b*=np.sign(b@np.array([0,BACK,-UP]))
    rad=lambda q:np.interp(q,[0,.05,.14,.28,.45,.62,.78,.90,.97,1.],[7.0,7.9,8.3,8.0,6.7,5.0,3.3,1.8,.8,.1]); g=grain(41,70,5); w=wob(43,6)
    brown,dark,olive,lime,pale=rgb('6e4526','3a200e','8f8a1e','b9e01f','cfb084')
    def seg(q0,q1,k):             # the inside, closed at both ends
        piece(m); qs=np.linspace(q0,q1,k); pr=[(H*q0,.05)]+[(H*q,rad(q)*.88) for q in qs]+[(H*q1,.05)]; flesh=rgb('f4ead0','cfc08a')
        lathe(m,o,ax,pr,lambda tt,th:mixc(flesh[0],flesh[1],.4+.4*sin(th*3)) if tt<1.5/len(pr) or tt>1-1.5/len(pr) else mixc(olive,lime,.35+.5*g(tt,th)),nt=40,shine=.2,bend=0,what=STALK)
    for q0,q1 in ((.03,.36),(.36,.66),(.66,.985)): seg(q0,q1,9)
    # the cut end: rings, a paler heart, the little dark buds of its roots round the edge
    def cut(tt,th):
        c=mixc(rgb('f8efd8')[0],rgb('d9c49a')[0],.5+.5*sin(tt*26)); c=mixc(c,rgb('b59a72')[0],.8*smooth(.0,.25,.25-tt)); k=max(0,cos(th*13))**3*math.exp(-((tt-.26)/.07)**2)+max(0,cos(th*13+pi))**3*math.exp(-((tt-.44)/.06)**2); return mixc(c,(.40,.22,.24),min(1,k*.95))
    m.cut=m.cut; n0=m.k; lathe(m,o,ax,[(1.0,7.1),(-.1,7.0),(-.55,6.3),(-.75,5.2),(-.8,4.0),(-.8,2.6),(-.8,1.3),(-.8,.05)],cut,nt=78,shine=.15,bend=0,what=STALK); m.end=(n0,m.k)
    def sheath(q0,q1,az,span,out,lime_,fl):
        piece(m); nu,nv=22,19; Q=np.zeros((nu,nv,3)); C=np.zeros((nu,nv,3)); no=r.rand(); tt=np.linspace(0,1,nu); x=np.linspace(-1,1,nv); k=r.uniform(0,6)
        for i,u in enumerate(tt):
            q=q0+(q1-q0)*u; hw=span*(1-u**2.1)**.80*(1-.10*smooth(.2,0,u)); lift=out+fl*smooth(.62,1,u)**2+.25*u
            for j,X in enumerate(x):
                th=az+hw*X; rr=rad(min(q,1))*(1+.022*w(u,th))+lift*(1-.35*abs(X)**3)+.10*sin(X*24+k)*(1-u)
                Q[i,j]=o+ax*(H*q)+rr*(a*cos(th)+b*sin(th)); f=g(.2+u*.2,th+no*6)
                c=mixc(brown,dark,np.clip(.55*f+.30*(.5+.5*sin(X*46+k))+.35*smooth(.25,0,u)-.12,0,1)); c=mixc(c,pale,.55*smooth(.80,1,abs(X))*(1-u)); e=smooth(1-lime_,1.0,u+.10*(f-.5)); c=mixc(mixc(c,olive,smooth(0,.45,e)),lime,smooth(.40,.95,e)); C[i,j]=np.asarray(c)*(.90+.22*r.rand()*.4+.10*f)
        Q=Q.reshape(-1,3); N=K.normals(Q,nu,nv,False); mid=o+np.outer((Q-o)@ax,ax); N*=np.sign((N*(Q-mid)).sum(1))[:,None]+1e-9; A=np.zeros((nu*nv,6)); A[:,1]=STALK; A[:,2]=np.repeat(tt,nv); A[:,3]=np.tile(x*.5+.5,nu); A[:,4]=no; A[:,5]=.28; m.add(Q,N,C.reshape(-1,3),A,K.grid(nu,nv))
    h=pi/2         # az: h is towards us, 0 and pi the sides
    for q in ((.56,1.05,h+.5,1.5,.10,.85,.5),(.50,1.00,h-1.2,1.5,.20,.62,1.0),(.38,.93,h+2.0,1.6,.30,.40,1.2),(.32,.80,h-.75,1.5,.42,.58,1.1),(.20,.72,h+.95,1.55,.55,.56,.9),(.14,.66,h+3.0,1.7,.55,.3,.8),(.06,.52,h-1.35,1.45,.70,.26,1.0),(.02,.46,h+.45,1.25,.80,.56,.8),(-.01,.36,h+1.95,1.4,.85,.15,.9)): sheath(*q)
    return settle(m,1.6)
def grape():
    """wild grapes: a bunch of round pink-red berries under a leaf"""
    m=Mesh(); r=np.random.RandomState(9); lean=lambda u:-.62*(u-10); G0=rgb('4a0a20','a01540','ea3672','ff9ab8')
    front=[(-7.4,12.9),(-2.6,13.2),(1.3,10.2),(5.3,13.4),(8.4,14.2),(-5.3,7.4),(.1,4.6),(7.2,9.4),(-1.9,8.0),(3.9,6.2),(-8.6,9.6),(-2.6,2.6),(9.6,11.4),(-4.6,10.6)]
    back=[(-6.0,14.6,-5),(0,15.2,-5),(5.4,15.6,-5),(8.0,12.0,-5),(-7.4,10.6,-5),(4.6,8.6,-5),(-3.8,5.2,-4.6),(2.2,3.8,-4.2),(0,10,-6)]
    B=[(x*.84-.2,u,lean(u)+2.6-.045*(x*x*.6+(u-9)**2*.35)+r.uniform(-.4,.4),2.75+r.uniform(-.22,.18)) for x,u in front]+[(x*.80-.2,u,lean(u)+f*.62,2.75) for x,u,f in back]
    for i,(x,u,f,rr) in enumerate(B):
        if i<18 or i%2==0: piece(m)
        c=P(x,u,f); tone=r.uniform(-.10,.12); d=unit((r.uniform(-.5,.5),-.75,r.uniform(-.9,-.1))); k=r.uniform(0,6)
        def col(t,th,tone=tone,k=k):
            q=mixc(G0[1],G0[2],np.clip(.48+tone+.22*sin(t*5+k)+.10*sin(th*2+k),0,1)); q=mixc(q,G0[0],.75*smooth(.30,0,t)); q=mixc(q,G0[3],.16*(.5+.5*sin(th*3+t*7+k))); return mixc(q,(.16,.05,.08),.9*smooth(.955,.985,t))
        lathe(m,c,d,K.ball(rr,rr*2.06,15),col,nt=24,shine=.95,bend=0,what=SKIN)
    piece(m); st=rgb('4c6a2a','6d8a3c'); K.T(m,((-.5,13.5,lean(13.5)),(.6,17.0,lean(17)),(3.6,19.6,lean(19)),(5.4,21.6,lean(20)+1)),.55,.42,*st,k=12,bend=0); K.T(m,((1.2,17.4,lean(17)),(6.6,18.8,lean(18)+1),(8.0,20.2,lean(19)+1.6),(7.2,21.0,lean(19)+1.2)),.28,.18,*st,k=14,bend=0,n=6)
    lf=rgb('35602a','5c9a3c'); g=dict(shape='heart',teeth=.30,nteeth=9,lobes=.30,nlobes=2.4,fold=.22,wave=.10,flex=0,nu=23,nv=11,dup=False)
    piece(m); L_=K.L; L_(m,(.8,17.2,lean(17)+2.2),(-8.2,17.0,lean(16)+3.2),4.0,lf,arch=1.0,belly=1.6,**g); piece(m); L_(m,(1.0,17.4,lean(17)+3.0),(2.2,12.6,lean(13)+5.2),2.5,[mixc(x,(.55,.78,.30),.25) for x in lf],arch=0,belly=1.4,**g); L_(m,(1.2,17.4,lean(17)),(8.4,17.4,lean(17)+1),2.0,lf,arch=.6,**g)
    for x in m.a: x[:,0]=0
    return settle(m,2.6)
def fruit(broken=False):
    """the orange fruit that he picks from the orange flowers' plants on the field: whole, or in five slices with the juicy inside"""
    m=Mesh(); g=grain(51,96,40); g2=grain(52,30,12); w=wob(53,5); R0=6.5; H=12.0; o=np.array([0,H/2+.05,0]); a_,b_=np.array([1.,0,0]),np.array([0,0,1.]); c0,c1,c2,rind=rgb('b85a04','f28a08','ffae2c','8c7340')
    prof=lambda t:(o[1]-H/2*cos(pi*t)-.55*math.exp(-(t-1)**2/.004)+.25*math.exp(-t*t/.004),R0*(sin(pi*t)**.94)*(1-.10*smooth(.45,1,t)))
    def skin(t,th,rr=1.): y,r=prof(t); r*=rr*(1+.012*w(t,th)-.010*g(t,th)); return np.array([r*cos(th),y,r*sin(th)])
    def tint(t,th): q=mixc(c1,c2,.55*smooth(.35,.85,t+.06*w(t,th))); q=mixc(q,c0,.55*smooth(.42,.02,t)); q=mixc(q,rind,.85*smooth(.955,.995,t)*(.6+.4*sin(th*5))); return np.asarray(q)*(.94+.10*g2(t,th))*(1-.13*smooth(.60,.90,g(t,th)))
    def patch(t0,t1,nth,sg=1):
        nt=33; T_=np.linspace(0,1,nt); H_=np.linspace(t0,t1,nth); Q=np.array([[skin(t,th) for th in H_] for t in T_]).reshape(-1,3); C=[tint(t,th) for t in T_ for th in H_]; N=K.normals(Q,nt,nth,False); N*=np.sign((N*(Q-o)).sum(1))[:,None]+1e-9; N[:nth]=(0,-1,0); N[-nth:]=(0,1,0)
        A=np.zeros((len(Q),6)); A[:,1]=SKIN; A[:,2]=np.repeat(T_,nth); A[:,3]=np.tile(np.linspace(0,1,nth),nt); A[:,4]=.5; A[:,5]=.55; m.add(Q,N,C,A,K.grid(nt,nth))
    if not broken:
        patch(0,2*pi,61); top=np.array([0,prof(1)[0],0]); st=rgb('6f7a34','a08a4c')
        lathe(m,top,(0,1,0),[(-.1,.9),(.35,.75),(.8,.55),(.95,.05)],lambda t,th:mixc(st[0],st[1],t),nt=12,shine=.1,bend=0,what=STALK)
        for i in range(5): K.leaf(m,top+np.array([0,.25,0]),i*72+10,2.5,.75,12,-28,'lance',*st,nu=7,nv=5,flex=0,what=STALK)
        m.fall=lambda:fruit(True); return m
    pulp,vein,lime=rgb('ffa21a','ffe9a8','c4e35a')
    for k in range(5):
        piece(m); t0,t1=k*2*pi/5+.2,(k+1)*2*pi/5+.2; patch(t0,t1,14)
        for th,sg in ((t0,-1),(t1,1)):
            nt,nr=33,13; Q=[];C=[]
            for t in np.linspace(0,1,nt):
                e=skin(t,th); ax=np.array([0,min(max(e[1],prof(0)[0]),prof(1)[0]),0])
                for r in np.linspace(0,1,nr):
                    Q.append(ax+(e-ax)*r); f=g2((t*3)%1,r*5+k); q=mixc(np.asarray(pulp)*(.90+.16*f),vein,.45*smooth(.70,.95,f)); q=mixc(q,vein,.7*smooth(.16,.04,r)); q=mixc(q,lime,.85*smooth(.78,.88,r)*(1-smooth(.90,.97,r))); q=mixc(q,c1,smooth(.93,1,r)); C.append(q)
            n=np.array([-sin(th),0,cos(th)])*sg; A=np.zeros((len(Q),6)); A[:,1]=STALK; A[:,3]=.5; A[:,4]=.5; A[:,5]=.6; m.add(np.array(Q),np.tile(n,(len(Q),1)),np.array(C),A,K.grid(nt,nr))
    return m
def grass(lo,mid,hi):
    """a sprig of coloured grass: two stalks from one foot, a leaf bunch on each"""
    m=Mesh(); K.GU[0]=0; c=[mixc(lo,mid,.55),hi]; d=[np.asarray(lo),mixc(mid,hi,.3)]; o=dict(shape='grassy',nu=19,nv=9,fold=.24,wave=.08,df=2.6,flex=1.0)
    stem=dict(k=16,n=8,shine=.25)
    piece(m); K.T(m,((1.2,.2),(-1.2,1.4),(-3.4,4.0),(-4.2,8.4)),.95,.62,mixc(lo,mid,.35),mid,**stem)
    piece(m); K.T(m,((1.0,.2),(3.4,.9),(6.6,3.4),(8.6,8.2),(9.0,15.6)),1.0,.62,mixc(lo,mid,.35),mixc(mid,hi,.4),**stem)
    for a,b,W,cc,e in (((9.0,14.6,-.5),(6.3,24.3,-1.5),2.75,c,dict(arch=0,roll=-10)),((-4.0,7.4,-.5),(-5.2,16.4,-1.5),3.1,c,dict(arch=0,roll=10)),((9.0,13.6,1),(-.6,14.6,2.4),3.1,d,dict(arch=-.9)),((9.0,12.6,1),(15.4,17.0,.5),2.8,[mixc(x,lo,.18) for x in c],dict(arch=-1.0)),((-4.1,4.0,1),(3.7,9.9,2),2.6,d,dict(arch=.4)),((-3.8,4.6,1),(-12.8,5.0,2.6),2.7,c,dict(arch=.7))): piece(m); q=dict(o); q.update(e); K.L(m,a,b,W,cc,**q)
    return settle(m,3.2)
K.SHAPE['grassy']=lambda t:np.sin(pi*np.clip(t,0,1)**.86)**.78*(1-.18*np.clip((t-.55)/.45,0,1))
def fallen_pieces(m,X,N,C,A,F):
    cut=m.cut; num=np.searchsorted(cut,np.arange(len(X)),side='right')-1
    if hasattr(m,'end'): num[m.end[0]:m.end[1]]=0
    num=np.clip(num,0,23); q=Mesh(); fk=num[F[:,0]]
    for i in range(num.max()+1): take(q,X,N,C,A,F,fk==i,i)
    return q
def grown(f,*a): return lambda:f(*a)
# ---- the same thing in pieces: stage 2. Every corner's number (A[:,4]) is that of its piece
def parts_of(A,F): u,k=np.unique(np.round(A[:,4],9),return_inverse=True); return k.ravel()
def take(out,X,N,C,A,F,sel,i):      # some of the triangles as one piece
    f=F[sel]; u,k=np.unique(f,return_inverse=True); a=A[u].copy(); a[:,4]=i/255.; a[:,0]=0; out.add(X[u],N[u],C[u],a,k.reshape(-1,3))
def fallen_flower(c,X,N,C,A,F):
    k=parts_of(A,F); n=k.max()+1; what=np.array([A[k==i,1][0] for i in range(n)]); mid=np.array([X[k==i].mean(0) for i in range(n)]); size=np.array([np.ptp(X[k==i],0).max() for i in range(n)]); num=-np.ones(n,int); g=0
    pet=np.where(what==K.PETAL)[0]
    if c in (0x52,0x55):       # whole blossoms
        m=2 if c==0x52 else 4; cen=[mid[pet[0]]]
        while len(cen)<m: d=np.min([np.linalg.norm(mid[pet]-q,axis=1) for q in cen],0); cen.append(mid[pet[d.argmax()]])
        cen=np.array(cen)
        for _ in range(8): b=np.argmin([np.linalg.norm(mid[pet]-q,axis=1) for q in cen],0); cen=np.array([mid[pet[b==j]].mean(0) for j in range(m)])
        num[pet]=b; g=m
    else:                      # petal by petal; what is small in the middle stays in one piece
        small=[i for i in pet if size[i]<4.2]; big=[i for i in pet if size[i]>=4.2]
        for i in big: num[i]=g; g+=1
        if small: num[small]=g; g+=1
    last=None
    for i in sorted(np.where(num<0)[0],key=lambda i:np.where(k==i)[0][0]):
        if what[i]==LEAF and last is not None and np.linalg.norm(mid[i]-mid[last])<5.5: num[i]=num[last]
        elif g<24: num[i]=g; g+=1
        else: num[i]=23
        last=i if what[i]==LEAF else last
    m=Mesh(); fk=num[k[F[:,0]]]
    for i in range(g):
        if (fk==i).any(): take(m,X,N,C,A,F,fk==i,i)
    return m
def fallen_mushroom(c,X,N,C,A,F,axis=0.):
    """the hat in three wedges, closed with two faces of flesh each; the foot in two"""
    k=parts_of(A,F); order=sorted(range(k.max()+1),key=lambda i:-X[k==i][:,1].max()); m=Mesh(); fk=k[F[:,0]]; flesh=np.array((.95,.88,.68) if c!=0x5c else (.80,.70,.55)); rim=np.array((.62,.45,.25) if c!=0x5c else (.30,.19,.12))
    foot_=[i for i in range(k.max()+1) if X[k==i][:,1].min()<1][0]; col=np.round(A[:,3],6); g=0; hat=[i for i in order if i!=foot_]; cuts=(.10,.42,.71)
    for w in range(3):
        a,b=cuts[w],cuts[(w+1)%3]
        for h in hat:
            me=k==h; cs=np.unique(col[me]); lo,hi=(cs[np.abs(cs-x).argmin()] for x in (a,b)); fc=col[F]; lo_f=fc.min(1); hi_f=fc.max(1)
            sel=(fk==h)&(((lo_f>=lo-1e-6)&(hi_f<=hi+1e-6)) if a<b else ((lo_f>=lo-1e-6)|(hi_f<=hi+1e-6))); take(m,X,N,C,A,F,sel,w)
            if h!=hat[0]: continue
            for edge,sg in ((lo,1),(hi,-1)):
                q=np.where(me&(col==edge))[0]; e=X[q]; r0=np.hypot(e[:,0]-axis,e[:,2]); u=unit((e[r0.argmax()]-(axis,0,0))*(1,0,1)); nn=np.array([-u[2],0,u[0]])*sg; ts=np.linspace(0,1,7); y0,y1=e[0,1],e[-1,1]; PQ=[];CQ=[]
                for x in e:
                    for t in ts: PQ.append((axis+(x[0]-axis)*t,x[1] if t>0 else min(max(x[1],min(y0,y1)),max(y0,y1)),x[2]*t)); CQ.append(mixc(flesh,rim,smooth(.86,1,t))*(.94+.06*sin(x[1]*3+t*9)))
                PQ=np.array(PQ,float); AA=np.zeros((len(PQ),6)); AA[:,1]=STALK; AA[:,3]=.5; AA[:,4]=w/255.; AA[:,5]=.02; m.add(PQ,np.tile(nn,(len(PQ),1)),np.array(CQ),AA,K.grid(len(e),7))
    me=k==foot_; row=np.round(A[:,2],6); rs=np.unique(row[me]); cut=rs[np.abs(rs-.46).argmin()]; fr=row[F]
    for w,sel in ((3,(fk==foot_)&(fr.max(1)<=cut+1e-6)),(4,(fk==foot_)&(fr.min(1)>=cut-1e-6))):
        take(m,X,N,C,A,F,sel,w)
        for at,sg in ((cut,1 if w==3 else -1),) + (((rs[-1],1),) if w==4 else ()):
            e=X[me&(row==at)]; o=e.mean(0); PQ=np.concatenate([[o],e]); CQ=np.array([flesh]+[mixc(flesh,rim,.35)]*len(e)); AA=np.zeros((len(PQ),6)); AA[:,1]=STALK; AA[:,3]=.5; AA[:,4]=w/255.; AA[:,5]=.02
            m.add(PQ,np.tile((0,sg,0),(len(PQ),1)),CQ,AA,[(0,i+1,(i+1)%len(e)+1) for i in range(len(e))])
    return m
KINDS=[(0x51,grown(K.moondrop,3)),(0x52,grown(K.pinkcat,3)),(0x53,grown(K.magic,4)),(0x54,grown(K.magic,4,True)),(0x55,grown(K.toy,4)),(0x5a,mushroom),(0x5b,poison),(0x5c,truffle),
 (0x56,fruit),(0x58,bamboo),(0x59,grape),(0x5d,grown(grass,*rgb('1f4450','2f7590','3f9fcb'))),(0x5e,grown(grass,*rgb('4a1828','8a2a43','b83c5e'))),(0x5f,grown(grass,*rgb('344d1a','548a28','7fbe3a')))]
SEEDS={0x156:0x35*37+20,0x51:0x31*37+15,0x52:0x32*37+15,0x53:0x178*37+20,0x54:0x179*37+20,0x55:0x34*37+20,0x5d:0x5d,0x5e:0x5d,0x5f:0x5d}      # the very same plants as on the field
def pack():
    head=[];V=[];I=[];nv=ni=0;M=[];MESH={}
    def put(c,stage,X,N,C,A,F,o):
        nonlocal nv,ni; n=len(X)
        b=np.zeros(n,dtype=[('p','<i2',3),('b','<u2'),('n','i1',3),('k','u1'),('c','u1',4),('a','u1',4)])
        b['p']=np.round(X*200); b['b']=np.clip(A[:,0]/1.5*65535,0,65535); b['n']=np.round(N*127); b['k']=A[:,1]; b['c'][:,:3]=np.clip(C*255,0,255); b['c'][:,3]=o*255; b['a']=np.clip(A[:,[2,3,4,5]]*255,0,255)
        head.append(struct.pack('<HBBIII',c,stage,0,ni,F.size,0)); V.append(b.tobytes()); I.append((F+nv).astype('<u4').tobytes()); nv+=n; ni+=F.size
    for c,f in KINDS:
        R.seed(SEEDS.get(c,c)); K.GU[0]=0; mesh=f(); X,N,C,A,F=mesh.done(); o=K.light(X,N,F) if 0x50<=c<0x60 or c==0x156 else veg_light(X,N,F,1); n=len(X); MESH[c]=mesh
        put(c,1,X,N,C,A,F,o); M.append((c,1,0,X,N,C,A,F,o))
    for c,_,_,X,N,C,A,F,o in list(M):
        if hasattr(MESH[c],'fall'): MESH[c]=MESH[c].fall(); X,N,C,A,F=MESH[c].done()
        X,N,C,A,F=(fallen_pieces(MESH[c],X,N,C,A,F) if hasattr(MESH[c],'cut') else fallen_flower(c,X,N,C,A,F) if c<0x5a or c==0x156 else fallen_mushroom(c,X,N,C,A,F,-2.4 if c==0x5c else 0.)).done(); n=len(X); o=np.full(n,.72); put(c,2,X,N,C,A,F,o); M.append((c,2,0,X,N,C,A,F,o))
    d=b'HMC1'+struct.pack('<I',len(head))+b''.join(head)+struct.pack('<II',nv,ni)+b''.join(V)+b''.join(I); open('assets/'+os.environ.get('WILDFILE','pick_ups.hmc'),'wb').write(d)
    print(len(head),'things,',nv,'corners,',ni//3,'triangles, %.2f MB'%(len(d)/1e6)); return M
from veg import VEG,light as veg_light
KINDS+=[(c,f) for c,_,f in VEG]+[(0x156,grown(K.orange,4))]        # the last: what the game shows of the orange one when it comes from a box, a flower on its stalk
NAME={0x51:'moondrop',0x52:'pinkcat',0x53:'bluemagic',0x54:'redmagic',0x55:'toy',0x5a:'mushroom',0x5b:'poison',0x5c:'truffle',0x56:'orange',0x58:'bamboo',0x59:'grape',0x5d:'bluegrass',0x5e:'redgrass',0x5f:'greengrass'}
NAME.update({c:n for c,n,_ in VEG}); NAME[0x156]='orangeflower'
from ore import ORES
KINDS+=[(c,f) for c,_,f in ORES]; NAME.update({c:n for c,n,_ in ORES})        # what he finds in the mines
if __name__=='__main__':
    M=pack()
    if len(sys.argv)>1:
        from PIL import Image,ImageDraw
        S=8; W=44; H=40; L=[x for x in M if x[1]==1 and (len(sys.argv)<4 or '%x'%x[0] in sys.argv[3].split(','))]; pics=K.picture(L,S,W,H); T=Image.new('RGB',(4*W*S,(len(L)+3)//4*2*H*S),(40,40,40)); fo=sys.argv[2] if len(sys.argv)>2 else 'build'
        for i,((c,_,_),im) in enumerate(pics):
            I=Image.open(f'{fo}/wildpic_{NAME[c]}.png'); old=np.array(I)[:,:,3]>0; bg=np.abs(im.astype(int)-np.array([140,112,61])).max(2)>3; new=bg.reshape(H,S,W,S).mean((1,3))>.5
            best=max(((np.logical_and(new[y:y+old.shape[0],x:x+old.shape[1]],old).sum()*2/(new.sum()+old.sum()),x,y) for y in range(H-old.shape[0]+1) for x in range(W-old.shape[1]+1)))
            g,x,y=best; print(hex(c),NAME[c],'covers %.2f'%g,'foot',(W/2-x,H-11-y),'size new',np.ptp(np.argwhere(new),0)+1,'old',np.ptp(np.argwhere(old),0)+1)
            X,Y=i%4*W*S,i//4*2*H*S; T.paste((140,112,61),(X,Y,X+W*S,Y+H*S)); z=I.resize((I.width*S,I.height*S),0); T.paste(z,(X+x*S,Y+y*S),z); T.paste(Image.fromarray(im),(X,Y+H*S))
        T.save(sys.argv[1])
