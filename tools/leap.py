"""The fish that leap out of the lake and the goddess' spring -> assets/leap.hml

The same carp and char that he catches (catch.py), only stretched out straight, the nose at +x, the back up, one unit long,
and with two sides: the side that is seen in the picture is mirrored. A corner is 20 bytes: x, y, z (short, 1/30000), 0;
normal (3 signed bytes), 0; colour (3 bytes), how light (1 byte); 255 a fin, 0 the rest; shine; 0, 0.
usage: leap.py [check.png]
"""
import sys,struct
import numpy as np
import catch as C
from crops import Mesh
from veg import light
FISH=[(0xED,C.carp,7.6),(0xEE,C.char,6.0),(0xF1,None,0),(0xA1,C.large,6.4),(0xA2,C.medium,5.4),(0xA3,C.small,4.4),(0xF2,C.bream,6.6)]            # how long the tail is, in the picture's dots

def straight(make,fork):
    fins={}; bodies=[]; tail=[]; fin0,add0=C.fin,C.Body.add
    def fin(m,*a,**k):
        if k.get('along',(0,0))[1]==1: tail.append((a[2:],k.get('rays',9))); return          # the picture shows it from an angle: made anew below
        z=k.get('z',(0,0)); fins[len(m.p)]=abs(sum(z))/2<.45; fin0(m,*a,**k)
    def add(s,m,*a,**k): bodies.append(s); add0(s,m,*a,**k)
    C.fin,C.Body.add=fin,add; m=Mesh()
    try: make(m,0)
    finally: C.fin,C.Body.add=fin0,add0
    b=bodies[0]; t=np.linspace(0,1,1500); mid=(b.up(t)+b.dn(t))/2; d=np.gradient(mid,axis=0); d/=np.linalg.norm(d,axis=1)[:,None]
    e=np.linspace(.02,16,600)[:,None]                                        # it goes on before the nose and behind the root of the tail
    line=np.r_[mid[0]-d[0]*e[::-1],mid,mid[-1]+d[-1]*e]; along=np.r_[0,np.cumsum(np.linalg.norm(np.diff(line,axis=0),axis=1))]; T=np.gradient(line,axis=0); T/=np.linalg.norm(T,axis=1)[:,None]
    U=np.c_[-T[:,1],T[:,0]]; U*=np.sign(((b.up(.4)-b.dn(.4))*U[len(e)+600]).sum())
    P=[];N=[];K=[];S=[];W=[];F=[];n=0; m2=Mesh(); end=-along[len(e)+1499]; h=np.linalg.norm(b.up(1.)-b.dn(1.))/2*.96; (c,rays),L=tail[0],fork
    fin0(m2,((end,h),(end,-h)),((end-L*.93,h+L*.60),(end-L,h+L*.42),(end-L*.64,0),(end-L,-h-L*.38),(end-L*.93,-h-L*.56)),*c,rays=rays,cut=.05,bulge=0,deep=1.0)
    for p,q,c,a,f in zip(m2.p,m2.n,m2.c,m2.a,m2.f): P.append(p*[1,1,.12]); N.append(q); K.append(c); S.append(a[:,5]); W.append(np.ones(len(p))); F.append(f+n); n+=len(p)
    for i,(p,q,c,a,f) in enumerate(zip(m.p,m.n,m.c,m.a,m.f)):
        f=f-f.min(); k=np.concatenate([((p[j:j+2000,None,:2]-line[None])**2).sum(2).argmin(1) for j in range(0,len(p),2000)]); r=p[:,:2]-line[k]
        x=np.c_[-(along[k]+(r*T[k]).sum(1)),(r*U[k]).sum(1),p[:,2]]; g=np.c_[-(q[:,:2]*T[k]).sum(1),(q[:,:2]*U[k]).sum(1),q[:,2]]; g/=np.linalg.norm(g,axis=1)[:,None]+1e-9
        one=fins.get(i)                                                      # True: a fin in the middle, there is only one
        if one: x[:,2]=(x[:,2]-x[:,2].mean())*.12; sides=(1,)
        else:
            if i not in fins: f=f[p[f][:,:,2].mean(1)<=1e-6]
            sides=(1,-1)
        for s in sides: P.append(x*[1,1,s]); N.append(g*[1,1,s]); K.append(c); S.append(a[:,5]); W.append(np.full(len(x),float(i in fins))); F.append((f if s>0 else f[:,::-1])+n); n+=len(x)
    P,N,K,S,W,F=[np.concatenate(v) for v in (P,N,K,S,W,F)]; used=np.unique(F); to=np.zeros(len(P),int); to[used]=np.arange(len(used)); P,N,K,S,W=[v[used] for v in (P,N,K,S,W)]; F=to[F]
    O=light(P,N,F,1); long=np.ptp(P[:,0]); P=P-[P[:,0].max(),0,0]; P/=long; P[:,0]+=.5; return P,N,K,S,W,O,F

def level():
    """the angler for the pond: its body is round already and lies level in the picture; the rod comes to the middle, eyes on both sides"""
    fins={}; lamp=[]; fin0,lathe0=C.fin,C.lathe
    def fin(m,*a,**k): z=k.get('z',(0,0)); fins[len(m.p)]=abs(sum(z))/2<.45; fin0(m,*a,**k)
    def lathe(m,*a,**k): lamp.append(len(m.p)); return lathe0(m,*a,**k)
    C.fin,C.lathe=fin,lathe; m=Mesh()
    try: C.angler(m,0)
    finally: C.fin,C.lathe=fin0,lathe0
    P=[];N=[];K=[];S=[];W=[];F=[];n=0; l=lamp[-1]
    for i,(p,q,c,a,f) in enumerate(zip(m.p,m.n,m.c,m.a,m.f)):
        f=f-f.min(); x=p*[-1,1,1]-[0,7.,0]; g=q*[-1,1,1]; two=i>l or fins.get(i) is False
        if fins.get(i): x[:,2]=(x[:,2]-x[:,2].mean())*.5
        if i in (l-1,l): x[:,2]+=1.2
        for s in ((1,-1) if two else (1,)): P.append(x*[1,1,s]); N.append(g*[1,1,s]); K.append(c); S.append(a[:,5]); W.append(np.full(len(x),float(i in fins))); F.append(f+n); n+=len(x)
        if i==l: ball=x.mean(0)
    P,N,K,S,W,F=[np.concatenate(v) for v in (P,N,K,S,W,F)]; O=light(P,N,F,1); long=np.ptp(P[:,0]); far=P[:,0].max(); P=(P-[far,0,0])/long+[.5,0,0]; print('the lamp is at',np.round((ball-[far,0,0])/long+[.5,0,0],4)); return P,N,K,S,W,O,F

def main():
    V=[];I=[];head=[];nv=ni=0;M=[]
    for code,make,fork in FISH:
        P,N,K,S,W,O,F=straight(make,fork) if make else level(); b=np.zeros(len(P),dtype=[('p','<i2',3),('_','<i2'),('n','i1',3),('x','u1'),('c','u1',3),('o','u1'),('w','u1'),('s','u1'),('y','<u2')])
        b['p']=np.round(P*30000); b['w']=W*255; b['n']=np.round(np.clip(N,-1,1)*127); b['s']=np.clip(S*255,0,255); b['c']=np.clip(K*255,0,255); b['o']=np.clip(O*255,0,255);
        head.append(struct.pack('<III',code,ni,F.size)); V.append(b.tobytes()); I.append((F+nv).astype('<u4').tobytes()); nv+=len(P); ni+=F.size; M.append((P,N,K,O,F)); print('%x'%code,len(P),'corners,',len(F),'triangles, high %.2f, thick %.2f'%(np.ptp(P[:,1]),np.ptp(P[:,2])))
    open('assets/leap.hml','wb').write(b'HML1'+struct.pack('<I',len(head))+b''.join(head)+struct.pack('<II',nv,ni)+b''.join(V)+b''.join(I))
    if len(sys.argv)>1:                                                      # from the side and from above
        from PIL import Image
        Z=900; out=[]
        for P,N,K,O,F in M:
            for ax,sg in ((1,1),(1,-1),(2,1)):
                H=430; im=np.full((H,Z,3),.55); z=np.full((H,Z),-9.); T=P[F]; w=np.random.RandomState(1).dirichlet((1,1,1),40)
                q=np.einsum('kb,tbc->tkc',w,T).reshape(-1,3); c=np.einsum('kb,tbc->tkc',w,K[F]).reshape(-1,3); n=np.einsum('kb,tbc->tkc',w,N[F]).reshape(-1,3); o=np.einsum('kb,tb->tk',w,O[F]).reshape(-1)
                dep=q[:,2]*sg if ax==1 else q[:,1]; X=((q[:,0]*(sg if ax==1 else 1)+.5)*(Z-20)+10).astype(int); Y=(H/2-(q[:,ax] if ax==1 else -q[:,ax])*(Z-20)).astype(int); ok=(Y>=0)&(Y<H); s=np.argsort(dep[ok]); lit=(.55+.45*np.clip(np.abs(n[:,2 if ax==1 else 1]),0,1))*(.6+.4*o)
                im[Y[ok][s],X[ok][s]]=(c*lit[:,None])[ok][s]; out.append((np.clip(im,0,1)*255).astype('u1'))
        a=np.concatenate([np.concatenate(out[i:i+3],0) for i in range(0,len(out),3)],1)[:,:]; Image.fromarray(a).save(sys.argv[1])
main()
