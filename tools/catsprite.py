"""Draws the cat of the farm the way the game's dog is drawn: a small picture, one dot of it a dot
of the console's picture, four slanting directions, six pictures a walk, few colours.
A round toy cat is built from balls and rods, looked at from the game's camera and brought down to dots.
python tools/catsprite.py [look]   -> src/port/cat_sprite.h, build/cat_sheet.png"""
import numpy as np, sys
from concurrent.futures import ProcessPoolExecutor
from PIL import Image
N,SS,FX,FY=32,5,16,27          # a picture, finer dots a dot, where it stands in it
CAM=np.array([[.7083,0,.7083],[.3174,.8984,-.3174],[-.6340,.4482,.6340]]); CAM/=np.linalg.norm(CAM,axis=1)[:,None]
COAT,WHITE,EAR,PINK=0,1,2,3
FRAMES=28                       # 0-5 walk, 6 stands, 7 looks aside, 8 to the other side, 9 10 eats, 11 12 is stroked, 13 sits, 14 is carried,
                                # 15 16 crouches and sneaks, 17 leaps up, 18 comes down, 19 has it under its paws, 20 21 strikes at something above, 22 23 washes, 24 stretches, 25 sits and strikes, 26 27 sleeps, rolled up
BLISS=(11,12,23,24,26,27)                 # its eyes are shut
def pieces(f):
    """a, b, ra, rb, what, part (0 body 1 head 2 legs 3 tail), then the same place on the cat at rest"""
    walk=f<6; ph=f/6; L=[]
    bob=(.35*np.cos(4*np.pi*ph) if walk else 0); yaw={7:.62,8:-.62}.get(f,0); sway=(.9*np.sin(2*np.pi*ph) if walk else {7:.8,8:-.8}.get(f,0))
    eat=f in(9,10); joy=f in BLISS; sit=f in(13,22,23,25); low=f in(15,16); air=f in(17,18); caught=f==19; rear=f in(20,21); wash=f in(22,23); long_=f==24; held=f==14; pitch={9:-.72,10:-.60,11:.16,12:.10,13:.06,15:-.10,16:-.10,17:-.12,18:-.05,19:-.25,20:-.35,21:-.45,22:-.02,23:-.20,24:.10,25:.10}.get(f,0); push=np.array({9:(1.9,-3.4,0),10:(1.8,-2.7,0),11:(0,.7,.5),12:(0,.4,-.7),13:(-2.6,1.5,0),15:(1.2,-3.6,0),16:(1.2,-3.6,0),17:(.4,.3,0),18:(.6,-.2,0),19:(2.0,-3.4,0),20:(-.6,.4,0),21:(-.6,.2,0),22:(-2.6,1.3,0),23:(-2.4,.9,0),24:(1.6,-4.2,0),25:(-2.6,1.6,0)}.get(f,(0,0,0)),float)
    cy,sy,cp,sp=np.cos(yaw),np.sin(yaw),np.cos(pitch),np.sin(pitch); T_=np.array([[cy,0,-sy],[0,1,0],[sy,0,cy]])@np.array([[cp,-sp,0],[sp,cp,0],[0,0,1]])
    if f in (26,27): return asleep(f)
    N_=T_; W={17:.50,18:-.32,20:.80,21:.88}.get(f,0); cw,sw=np.cos(W),np.sin(W); W_=np.array([[cw,-sw,0],[sw,cw,0],[0,0,1]]); T_=W_@T_; pivot=np.array([-4.2,3.4,0]) if rear else np.array([-.5,6.4,0])
    whole=lambda p:pivot+W_@(p-pivot)               # leaping and rearing: all of it turns
    def add(a,b,ra,rb,what,part,move=lambda p:p,raw=0): a,b=np.array(a,float),np.array(b,float); g=(lambda p:p) if raw or not W else whole; L.append((g(move(a)),g(move(b)),ra,rb,what,part,a,b))
    up=lambda p:p+np.array([0,bob,0])
    def head(p):
        return head_(p)
    def head_(p):
        return np.array([4.6,9.5+bob*.6+(.25*np.sin(4*np.pi*ph) if walk else 0),0])+push+N_@(p-np.array([4.6,9.5,0]))
    if sit: up=lambda p:np.array([-3.2+.62*(p[0]+4)*.80,p[1]-1.9+.62*(p[0]+4)*.78,p[2]])
    if low: up=lambda p:p+np.array([0,-2.7-.10*(p[0]+4),.35 if f==15 else -.35])
    if caught or long_: up=lambda p:p+np.array([0,.5-.52*max(0,p[0]+5),0])
    if eat: up=lambda p:p+np.array([0,-.16*max(0,p[0]+3),0])
    if joy: up=lambda p:p+np.array([0,.09*max(0,-p[0]+1),0])
    add((-4.0,6.5,0),(-2.0,6.6,0),4.55,4.4,COAT,0,up); add((-1,6.6,0),(2.0,6.8,0),4.3,4.15,COAT,0,up); add((3.7,5.9,0),(4.2,7.2,0),2.9,2.7,WHITE,0,up)
    add((5.4,11.3,0),(6.0,11.2,0),5.2,5.1,COAT,1,head)
    for s in (-1,1):
        add((6.6,9.9,2.2*s),(7.4,9.7,2.0*s),2.9,2.6,COAT,1,head); add((9.9,9.3,1.0*s),(10.2,9.2,1.0*s),1.65,1.5,WHITE,1,head)
        add((5.3,14.4,3.1*s),(4.9,18.1,4.1*s),2.1,.45,EAR,1,head)
    add((9.6,8.5,0),(9.8,8.5,0),1.5,1.4,WHITE,1,head)
    for i,(x0,z,off) in enumerate(((-4.6,2.5,0),(2.6,2.4,.25),(-4.6,-2.5,.5),(2.6,-2.4,.75))):
        dx=lift=0
        if walk:
            t=(ph-off+(0.5 if i%2 else 0))%1
            if t<.6: dx=2.3-4.6*t/.6
            else: u=(t-.6)/.4; dx=-2.3+4.6*u; lift=1.7*np.sin(np.pi*u)
        side=z*1.0; H=(-4.6,-2.5)[0]
        if low:
            dx=(1.3 if (i in(0,3))==(f==15) else -1.3); add((x0,3.6,z*1.15),(x0+.2+dx*.4,2.2,z*1.2),2.1,1.6,COAT,2); add((x0+.3+dx,1.4,z*1.2),(x0+1.1+dx,1.35,z*1.2),1.6,1.5,WHITE,2); continue
        if air:
            up_=f==17
            if i%2: add((3.0,5.0,z),(6.2 if up_ else 5.4,5.2 if up_ else 2.8,z),1.9,1.5,COAT,2); add((7.2 if up_ else 6.2,5.4 if up_ else 1.7,z),(8.0 if up_ else 6.8,5.5 if up_ else 1.2,z),1.6,1.5,WHITE,2)
            else: add((-4.6,5.0,z),(-7.0,3.0,z) if up_ else (-6.4,3.8,z),2.2,1.6,COAT,2); add((-7.9,2.2,z) if up_ else (-7.4,3.0,z),(-8.5,1.8,z) if up_ else (-8.0,2.7,z),1.55,1.45,WHITE,2)
            continue
        if (caught or long_) and i%2:
            e=8.6 if long_ else 6.6; add((2.4,3.0,z),(e-1.6,1.7,z*.75),1.9,1.6,COAT,2); add((e-.5,1.5,z*.72),(e+.6,1.4,z*.7),1.65,1.55,WHITE,2); continue
        if rear:
            if i%2==0: add((-4.0,4.6,z),(-3.4,2.4,z*1.1),2.4,1.8,COAT,2,raw=1); add((-3.2,1.5,z*1.1),(-2.0,1.45,z*1.1),1.7,1.6,WHITE,2,raw=1)
            else:
                high=(i==1)==(f==20); a=np.array([1.2,9.6,z]); b=a+(np.array([4.6,3.4,0]) if high else np.array([4.2,-1.4,0])); add(a,b,1.8,1.5,COAT,2,raw=1); add(b,b+np.array([.9,.7 if high else -.5,0]),1.6,1.55,WHITE,2,raw=1)
            continue
        if (wash or f==25) and i==3:       # the paw that we see from the front
            b=np.array([8.6,7.6 if f==22 else 9.4,-2.2]) if wash else np.array([7.4,9.4,-3.0]); a=np.array([1.4,5.2,-2.4]); add(a,b,1.8,1.5,COAT,2); add(b,b+np.array([.7,.8,0]),1.6,1.55,WHITE,2); continue
        if sit:
            if i%2==0: add((-3.6,3.0,z*1.25),(-1.4,2.4,z*1.35),2.5,2.0,COAT,2); add((-.6,1.4,z*1.35),(.4,1.4,z*1.35),1.5,1.5,WHITE,2); continue
            x0=1.2
        if held: dx=-1.2 if i%2==0 else .9; lift=.9
        m=lambda p,dx=dx,lift=lift: p+np.array([dx,lift,0])*(1 if p[1]<3.4 else .25)+np.array([0,bob if p[1]>3.4 else 0,0])
        add((x0,4.6,z),(x0+.2,2.6,z),2.0,1.6,COAT,2,m); add((x0+.3,1.5,z),(x0+.9,1.45,z),1.65,1.6,WHITE,2,m)
    T=[np.array(q,float) for q in ((-7.6,8.2,0),(-10.2,10.4,0),(-11.4,13.4,0),(-11.0,16.2,0))]
    if joy: T=[np.array(q,float) for q in ((-7.3,8.8,0),(-8.7,11.6,0),(-9.2,14.8,.4),(-8.9,17.6,.9 if f==11 else -.5))]
    if sit: T=[np.array(q,float) for q in ((-6.6,2.0,-1.6),(-5.4,1.4,-5.2),(-1.8,1.4,-6.3),(1.2,1.4,-5.8))]
    if low: T=[np.array(q,float) for q in ((-7.4,5.0,0),(-10.2,4.0,0),(-12.6,3.8,.6 if f==15 else -.6),(-14.2,5.2,1.5 if f==15 else -1.5))]
    if air: T=[np.array(q,float) for q in ((-7.4,7.6,0),(-10.2,8.6,0),(-12.8,9.4,0),(-14.6,11.0,0))]
    if rear: T=[np.array(q,float) for q in ((-5.8,3.4,0),(-8.0,2.4,0),(-10.2,2.6,.5),(-11.4,4.4,1.0 if f==20 else -1.0))]
    if held: T=[np.array(q,float) for q in ((-7.4,6.4,0),(-9.0,4.2,0),(-9.4,1.4,0),(-8.8,-1.2,0))]
    w=lambda p: p+np.array([0,bob,sway*max(0,(-p[0]-7.6)/3.8)])
    for a,b,k in ((T[0],T[1],COAT),(T[1],T[2],COAT),(T[2],T[3],COAT),(T[3],T[3]+np.array([.4,1.0,0]),WHITE)): add(a,b,1.45,1.4,k,3,w,raw=rear)
    return L,T_,W_,bob,(lambda p:whole(head(p)) if W else head(p))
def asleep(f):
    """rolled up: the back is a ring, the head lies on the hind legs, the tail comes round to the nose"""
    yaw=-2.30; pitch=-.16; cy,sy,cp,sp=np.cos(yaw),np.sin(yaw),np.cos(pitch),np.sin(pitch); T_=np.array([[cy,0,-sy],[0,1,0],[sy,0,cy]])@np.array([[cp,-sp,0],[sp,cp,0],[0,0,1]]); I_=np.eye(3); L=[]; b=.35 if f==27 else 0
    def head(p): return np.array([3.6,3.7+b*.5,-2.6])+T_@(np.array(p,float)-np.array([4.6,9.5,0]))
    def lie(a,b_,ra,rb,what,part,a0,b0): L.append((np.array(a,float),np.array(b_,float),ra,rb,what,part,np.array(a0,float),np.array(b0,float)))
    def on(a,b_,ra,rb,what): L.append((head(a),head(b_),ra,rb,what,1,np.array(a,float),np.array(b_,float)))
    lie((-4.6,3.9,-.6),(-3.0,4.3+b,2.4),4.2,4.6+b,COAT,0,(-4.6,6.4,0),(-2.6,6.6,0)); lie((-3.0,4.3+b,2.4),(1.0,4.4+b,3.6),4.6+b,4.5+b,COAT,0,(-2.4,6.6,0),(.6,6.7,0)); lie((1.0,4.4+b,3.6),(4.4,3.9,1.2),4.5+b,3.9,COAT,0,(.8,6.7,0),(2.0,6.8,0))
    lie((-2.8,2.2,-3.0),(-.6,1.9,-3.6),2.6,1.9,COAT,2,(-4.6,4.6,2.5),(-4.4,2.6,2.5))
    on((5.4,11.3,0),(6.0,11.2,0),5.0,4.9,COAT)
    for s in (-1,1): on((6.6,9.9,2.2*s),(7.4,9.7,2.0*s),2.8,2.5,COAT); on((9.9,9.3,1.0*s),(10.2,9.2,1.0*s),1.65,1.5,WHITE); on((5.3,14.4,3.1*s),(4.9,17.8,4.3*s),2.1,.45,EAR)
    on((9.6,8.5,0),(9.8,8.5,0),1.5,1.4,WHITE)
    T=[np.array(q,float) for q in ((-7.6,2.6,-2.6),(-7.4,1.9,-5.6),(-4.6,1.7,-7.8),(-1.2,1.7,-8.4))]; R=[np.array(q,float) for q in ((-7.6,8.2,0),(-10.2,10.4,0),(-11.4,13.4,0),(-11.0,16.2,0))]
    for i in range(3): lie(T[i],T[i+1],1.6,1.5,COAT,3,R[i],R[i+1])
    lie(T[3],T[3]+np.array([1.2,0,0]),1.5,1.4,WHITE,3,R[3],R[3]+np.array([.4,1.0,0]))
    return L,T_,I_,0,head
def dist(P,L):
    D=np.empty((len(L),len(P)))
    for i,(a,b,ra,rb,*_) in enumerate(L):
        d=b-a; l=max(d@d,1e-6); q=P-a; t=np.clip(q@d/l,0,1); D[i]=np.sqrt(((q-t[:,None]*d)**2).sum(1))-(ra+(rb-ra)*t)
    m=D.min(0); return m-.45*np.log(np.exp(-(D-m)/.45).sum(0)),D
def shot(job):
    f,face=job; L,T_,W_,bob,head=pieces(f); c,s=np.cos(face),np.sin(face)
    toworld=np.array([[c,0,-s],[0,-1,0],[s,0,c]])        # ahead, up, aside -> the game's x, y (down), z
    M=CAM@toworld; n=N*SS; g=(np.arange(n)+.5)/SS; X,Y=np.meshgrid(g-FX,g-FY); O=np.stack([X.ravel(),Y.ravel(),np.full(n*n,-40.)],1)@M; R=M[2]
    t=np.zeros(n*n); live=np.ones(n*n,bool); hit=np.zeros(n*n,bool)
    for _ in range(70):
        k=np.nonzero(live)[0]
        if not len(k): break
        d,_d=dist(O[k]+t[k,None]*R,L); t[k]+=d; hit[k[d<.02]]=True; live[k[(d<.02)|(t[k]>85)]]=False
    out=np.zeros((n*n,4),np.float32); part=np.zeros((n*n,4),np.float32); k=np.nonzero(hit)[0]; P=O[k]+t[k,None]*R
    d,D=dist(P,L); nn=np.stack([dist(P+e,L)[0]-dist(P-e,L)[0] for e in np.eye(3)*.05],1); nn/=np.linalg.norm(nn,axis=1)[:,None]+1e-9
    w=np.exp(-(D-D.min(0))/.45); w/=w.sum(0); best=D.argmin(0); what=np.array([q[4] for q in L])[best]; where=np.array([q[5] for q in L])[best]
    rest=np.zeros_like(P)
    for i,(a,b,ra,rb,_w,_p,a0,b0) in enumerate(L):
        q=P-(a+b)/2
        q=q@(T_ if _p==1 else W_)
        rest+=w[i][:,None]*(q+(a0+b0)/2)
    nw=nn@toworld.T; sun=np.array([-.45,-.80,-.40]); sun/=np.linalg.norm(sun)       # like the dog: light from above, a little from the front left
    shade=np.clip(.70+.40*(nw@sun)+.08*(-nn@R),.42,1.10)
    # the face turned to where the head looks
    return f,face,k,rest,what,where,shade,nn,T_
def paint(r,coat):
    f,face,k,p,what,where,shade,nn,T_=r; x,y,z=p.T; n=N*SS
    ramp={0:((246,160,66),(176,80,22)),1:((62,58,62),(40,37,42)),2:((158,156,152),(84,82,84)),3:((240,236,226),(236,150,62))}[coat]
    base,dark=[np.array(q,float) for q in ramp]; col=np.tile(base,(len(k),1)); st=np.zeros(len(k),bool)
    body=(where==0); st|=body&(y>5.2)&(np.abs(((x+6.6)/2.9)%1-.5)>.29)&(x<2.2); st|=(where==3)&(((y+(-x)*.5)/3.0)%1<.42); st|=(where==1)&(y>12.9)&(np.abs(z)<3.1)&(np.abs((np.abs(z)+.75)%2.3-.75)<.62)&(x>2.2); st|=(where==1)&(x<5.4)&(np.abs(z)>3.4)&(np.abs((y-8.6)%2.8-.7)<.62)&(y<13)
    if coat==3:
        st[:]=False; a=(where==0)&(x<-2.4)&(z*1.0+y*.5>2.2); b=((where==0)&(x>-1.6)&(x<2.2)&(y>5.4)); hd=(where==1)&(z>-.3)&(y>9.6); hb=(where==1)&(z<=-.3)&(y>10.4)
        col[b|hb]=(232,144,58); col[a|hd]=(60,54,58); col[(where==3)]=(232,144,58); col[(where==3)&(y>12.4)]=(60,54,58); col[(where==2)&(x>0)&(z>0)]=(60,54,58)
    else: col[st]=dark
    white=what==WHITE; col[white]=(250,244,226)
    if coat!=3: col[(where==0)&(y<3.6)]=(250,244,226)
    ear=what==EAR; front=nn@T_[:,0]>.35; col[ear&front&(y>14.6)]=(238,164,150) if coat!=1 else (150,104,104)
    pale=col.min(1)>140; shade=np.where(pale,.42+.58*shade,shade); c=col*shade[:,None]; c[pale]*=(1-(1-np.clip(shade[pale],0,1))[:,None]*np.array([0,.15,.75]))
    I=np.zeros((n*n,4)); I[k,:3]=c; I[k,3]=1; I=I.reshape(N,SS,N,SS,4).sum((1,3)); al=I[...,3]/SS/SS
    rgb=I[...,:3]/np.maximum(I[...,3:],1e-6); return rgb,al>.5
FACES=[0,np.pi/2,np.pi,-np.pi/2]          # +x (right, to us), +z (right, away), -x (left, away), -z (left, to us)
EYE={0:((112,164,52),(26,20,18)),1:((206,196,70),(12,10,12)),2:((150,176,62),(22,20,20)),3:((112,164,52),(26,20,18))}
def features(rgb,al,f,face,coat):
    """eyes, nose: a few single dots, set where they come to lie, as somebody drawing by hand would"""
    L,T_,W_,bob,head=pieces(f); c,s=np.cos(face),np.sin(face); M=CAM@np.array([[c,0,-s],[0,-1,0],[s,0,c]]); H=head(np.array([5.7,11.2,0]))
    def at(p): q=M@head(np.array(p,float)); return int(np.floor(q[0]+FX)),int(np.floor(q[1]+FY)),(M@(head(np.array(p,float))-H))[2]
    for sd in (-1,1):
        X,Y,dz=at((10.0,11.7,2.45*sd))
        if dz>-.6: continue
        for dy,cc in ((0,EYE[coat][1]),(1,EYE[coat][1])):
            if 0<=X<N and al[Y+dy-1,X]: rgb[Y+dy-1,X]=cc
        side=1 if at((10,11.7,2.45*sd+sd*1.0))[0]>=X else -1
        if f in BLISS:       # shut: a dark line, the upper dot is fur again
            rgb[Y-1,X]=rgb[Y-2,X] if al[Y-2,X] else rgb[Y-1,X+side]; 
            if al[Y,X+side]: rgb[Y,X+side]=EYE[coat][1]
            continue
        if al[Y,X+side] and dz<-1.2: rgb[Y,X+side]=EYE[coat][0]; rgb[Y-1,X+side]=EYE[coat][0]
    X,Y,dz=at((11.6,10.0,0))
    if dz<-1.5 and 0<=Y<N and al[Y,X]: rgb[Y,X]=(214,116,108); 
    return rgb
def palette(cells,keep):
    """fifteen colours for a whole cat, as the console has them"""
    P=np.concatenate([r[a] for r,a in cells]); keep=np.array(keep,float); rng=np.random.default_rng(1); C=P[rng.choice(len(P),15-len(keep),False)]
    for _ in range(40):
        i=((P[:,None]-C[None])**2).sum(2).argmin(1); C=np.array([P[i==j].mean(0) if (i==j).any() else P[rng.integers(len(P))] for j in range(len(C))])
    return np.round(np.concatenate([keep,C])/8.0).clip(0,31)*8
def main():
    jobs=[(f,a) for a in FACES for f in range(FRAMES)]
    with ProcessPoolExecutor(8) as e: S=list(e.map(shot,jobs))
    sheet=Image.new('RGBA',(FRAMES*N,4*4*N)); data=[]; pals=[]
    for coat in range(4):
        cells=[paint(r,coat) for r in S]; keep=[EYE[coat][0],EYE[coat][1],(214,116,108)]; pal=palette([c for c,(f,a) in zip(cells,jobs) if f<26],keep); pals.append(pal)
        for j,((f,a),(rgb,al)) in enumerate(zip(jobs,cells)):
            rgb=features(rgb.copy(),al,f,a,coat); own=(rgb[:,:,None]==np.array(keep,float)).all(3); i=((rgb[:,:,None]-pal[None,None,3:])**2).sum(3).argmin(2)+4; i=np.where(own.any(2),own.argmax(2)+1,i); i[~al]=0; data.append(i.astype(np.uint8))
            im=np.zeros((N,N,4),np.uint8); im[al,:3]=pal[i[al]-1]; im[al,3]=255; sheet.paste(Image.fromarray(im),(f*N,(coat*4+j//FRAMES)*N))
    sheet.save('build/cat_sheet.png'); D=np.concatenate([d.ravel() for d in data]); D=D[0::2]|D[1::2]<<4
    with open('src/port/cat_sprite.h','w',newline='\n') as o:
        o.write('/* made by tools/catsprite.py: the cat as small pictures of %d x %d dots, 4 bits each: 4 coats, 4 directions, %d pictures */\n#define CAT_DOTS %d\n#define CAT_PICS %d\n#define CAT_FOOT_X %d\n#define CAT_FOOT_Y %d\n'%(N,N,FRAMES,N,FRAMES,FX,FY))
        o.write('static const u32 cat_colours[4][16] = {\n'+',\n'.join('    { 0, '+', '.join('0x%02X%02X%02X'%tuple(int(v) for v in q) for q in p)+' }' for p in pals)+' };\n')
        o.write('static const char cat_dots[] =\n'+'\n'.join('"'+''.join(chr(97+(b&15))+chr(97+(b>>4)) for b in D[i:i+64])+'"' for i in range(0,len(D),64))+';\n')
if __name__=='__main__': main()
