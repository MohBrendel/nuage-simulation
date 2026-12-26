"""Cartes de la planète : python3 carte.py -> fin/Terre relief.png, fin/Terre poles.png, fin/Terre plaques et massifs.png  (après ./planete N puis ./poles)"""
import numpy as np,cv2,csv,sys
H,W=720,1440;Z,age,pl,th,pli,oro,nl=np.fromfile('out/planete.bin','f4').reshape(H,W,12)[...,:7].transpose(2,0,1)
import carte_terre as CT
E=3;im=CT.c;z=CT.h;o=CT.o[...,None] # relief à 10 km (./terre)
def rampe(v,xs,cs):cs=np.array(cs,float);return np.stack([np.interp(v,xs,cs[:,k]) for k in range(3)],-1)
# --- pôles : calottes, barrières flottantes, banquise calculées par ./poles (10 km), peintes à 5 km
rg=np.random.default_rng(5);n_=1200;up=lambda a,k=cv2.INTER_CUBIC:cv2.resize(a,None,fx=2,fy=2,interpolation=k);fl=lambda a,s:cv2.GaussianBlur(a,(0,0),s)
def bruit(s):b_=fl(rg.normal(0,1,(2*n_,2*n_)).astype('f4'),s);return b_/b_.std()
def pole(nom,km=5,ox=0,oy=0): # km : taille d'un point de l'image ; ox oy : centre, en km depuis le pôle
    global n_;B,S,G,F,V,Q=np.fromfile(f'out/pole_{nom}.bin','f4').reshape(6,-1);n_=int(len(B)**.5);B,S,G,F,V,Q=[a.reshape(n_,n_) for a in(B,S,G,F,V,Q)];g=up((G>0).astype('f4'),cv2.INTER_LINEAR)>.5;f=up(F,cv2.INTER_LINEAR)>.5;Bu,Su,Vu=up(B),up(np.where(G>0,S,np.maximum(B,0))),np.maximum(up(fl(V,.7)),0);Qu=up(Q,cv2.INTER_LINEAR)
    yy,xx=np.mgrid[0:2*n_,0:2*n_].astype('f4');r=np.hypot((xx-n_)*km+ox,(yy-n_)*km+oy)/6371;la=90-np.degrees(r)
    eau=rampe(Bu,[-6500,-4500,-2500,-300,0],[(10,24,50),(16,40,76),(28,64,102),(56,112,142),(98,152,166)]);roc=rampe(Bu,[0,400,1200,2500,4500],[(150,142,120),(148,134,110),(128,112,94),(112,102,96),(150,146,142)])
    # filets d'écoulement : un bruit étiré le long de la pente de la glace
    sy,sx=np.gradient(fl(Su,2));q=np.hypot(sx,sy)+1e-6;ux,uy=(sx/q).astype('f4'),(sy/q).astype('f4');fi=bruit(1.0);acc=fi.copy();px,py=xx.copy(),yy.copy()
    for k in range(26):px+=cv2.remap(ux,px,py,cv2.INTER_LINEAR);py+=cv2.remap(uy,px,py,cv2.INTER_LINEAR);acc+=cv2.remap(fi,px,py,cv2.INTER_LINEAR)
    acc/=acc.std();vit=np.clip((np.log10(Vu+1)-1.7)/1.2,0,1);bas=np.clip(1-Su/900,0,1)*np.clip((82-la)/12,.15,1)
    gl=np.array([206,213,221.])*(1-(bas*.30)[...,None]*np.array([.75,.38,.10]));gl=gl*(1+(.13*vit*acc)[...,None]*np.array([1.2,1,.8]));gl=np.where(f[...,None],np.array([184,205,219.])*(1+.02*acc[...,None]),gl)
    # banquise : plaques séparées de chenaux, de plus en plus lâches vers le large
    m_=700;pts=rg.random((150000,2))*2*n_;from scipy.spatial import cKDTree as KD;d_,ix=KD(pts).query(np.stack([xx+1.5*bruit(5),yy+1.5*bruit(5)],-1).reshape(-1,2),k=2,workers=-1);jo=(d_[:,1]-d_[:,0]).reshape(xx.shape);to=rg.random(len(pts))[ix[:,0]].reshape(xx.shape);gr=bruit(28)
    che=np.clip(1-np.abs(bruit(16))/.10,0,1)*np.clip(bruit(60)+.3,0,1) # grands chenaux d'eau libre, là où la banquise se fend
    pl_=np.clip((jo-(.1+4*(1-Qu)**2))/1.2,.0+.75*Qu**2,1)*(to<Qu*1.9)*(Qu>.02)*(1-.8*che);bqc=np.array([176,189,201.])*(.93+.07*to+.04*gr)[...,None]
    # icebergs au large des fronts rapides
    fr=fl(((g)&(Vu>150)).astype('f4'),9)*(~g)*(Bu<0);ib=(rg.random(fr.shape)<fr*.05).astype('f4');ib=np.clip(fl(ib,.55)*3.2,0,1)*(~g)*(Bu<0)
    c=np.where((Bu>0)[...,None],roc,eau);c=c*(1-(pl_*(Bu<0))[...,None])+bqc*(pl_*(Bu<0))[...,None];c=c*(1-ib[...,None])+235*ib[...,None];nei=np.clip((Bu-np.interp(la,[40,60,72],[3000,1100,150]))/500,0,1)[...,None];c=np.where((Bu>0)[...,None],c*(1-nei*.85)+240*nei*.85,c);c=np.where(g[...,None],gl,c)
    # relief : la glace a sa propre surface, bombée ; petites ondulations là où elle file sur le socle
    hs=np.where(g,Su+(5+16*vit)*fl(acc,1),np.where(Bu>0,Bu+45*bruit(1.4),0));gy,gx=np.gradient(hs);k=np.where(g,95,240.)*(km/5)**.5;sh=np.clip(1+(-gx-gy)/k*.55,.35,1.22);gy,gx=np.gradient(fl(hs,9));sh*=np.clip(1+(-gx-gy)/70*.40,.62,1.13)
    om=np.clip(1-.55*fl((g&(Su>20)).astype('f4'),1.6)*(~g),.4,1) # ombre du front de glace sur la mer
    al=np.clip(g+pl_*(Bu<0)+ib+(1-om)*(Bu<0),0,1);return np.dstack([np.clip(c*(sh*om)[...,None],0,255),al*255]).astype('f4') # 4e couche : part de glace ; ailleurs, la carte à 10 km reste seule
PO=[pole('nord'),pole('sud')]
if len(sys.argv)>2:cv2.imwrite('/tmp/zone.png',pole('zone',1,*map(float,sys.argv[1:3]))[...,2::-1].astype('u1'));sys.exit()
def ciel(la,lo): # couleur de la planète en un point : carte, et pôles à partir de 45°
    c=cv2.remap(im.astype('f4'),((lo/(2*np.pi)+.5)*W*E-.5).astype('f4'),((.5-la/np.pi)*H*E-.5).astype('f4'),cv2.INTER_LINEAR,borderMode=cv2.BORDER_WRAP)
    for s,p in enumerate(PO):
        t=np.pi/2-(la if s==0 else -la);r=t*6371/5;w=np.clip((np.pi/4-t)/.10+.0,0,1)[...,None];q=cv2.remap(p,(n_+r*np.cos(lo)).astype('f4'),(n_+r*np.sin(lo)).astype('f4'),cv2.INTER_AREA if 0 else cv2.INTER_LINEAR);w=w*q[...,3:]/255;c=c*(1-w)+q[...,:3]*w
    return c
im=ciel(*np.meshgrid(np.pi/2-(np.arange(H*E)+.5)/(H*E)*np.pi,(np.arange(W*E)+.5)/(W*E)*2*np.pi-np.pi,indexing='ij'));cv2.imwrite('out/Terre relief.png',np.clip(im,0,255)[...,::-1].astype('u1'))
def globe(la0,lo0,N=1300): # vue de l'espace
    y,x=np.mgrid[0:N,0:N];x=(x-N/2)/(N*.47);y=(N/2-y)/(N*.47);r2=x*x+y*y;zz=np.sqrt(np.clip(1-r2,0,1));a_,o_=np.radians(la0),np.radians(lo0);la=np.arcsin(np.clip(y*np.cos(a_)+zz*np.sin(a_),-1,1));lo=o_+np.arctan2(x,zz*np.cos(a_)-y*np.sin(a_));lo=(lo+np.pi)%(2*np.pi)-np.pi
    c=ciel(la,lo);l=np.clip(.30+.85*(-.42*x+.50*y+.76*zz),0,1.0);at=(1-zz)**3;c=c*l[...,None]*(1-.55*at[...,None])+np.array([120,165,225])*(.55*at*np.clip(l+.1,0,1))[...,None];ex=np.clip((np.sqrt(r2)-1)/.045,0,1);return np.where((r2<1)[...,None],c,np.array([70,120,200])*((1-ex)**3*.55)[...,None]+np.array([6,8,12]))
v=np.hstack([globe(68,-150),globe(-68,40)]);cv2.imwrite('out/Terre poles.png',np.clip(v,0,255)[...,::-1].astype('u1'));v=np.hstack([globe(18,-85),globe(5,75)]);cv2.imwrite('out/Terre globe.png',np.clip(v,0,255)[...,::-1].astype('u1'))
# type de massif tiré du journal : les couches encore en place, l'épaisseur plissée et l'altitude
R=list(csv.DictReader(open('out/journal.csv')));T=np.zeros((H,W),int);noms=['Plaine et bassin','Calcaire plissé','Marnes et flysch','Socle, granite','Arc volcanique','Grès'];coul=[(190,184,160),(222,218,204),(126,140,120),(196,120,104),(120,60,52),(206,150,84)]
P=[];K=[]
for r in R:
    e={}
    for x in r['journal'].split('|'):k,_,q=x.split(':');e[k]=e.get(k,0)+float(q)
    g=lambda *k:sum(e.get(q,0) for q in k);a=float(r['alt'])
    if a<=0:continue
    v={1:g('Calcaire de plateforme'),2:g('Marne','Flysch','Molasse'),4:g('Andésite','Basalte'),5:g('Grès continental')};m=max(v,key=v.get)
    P.append((float(r['lat']),float(r['lon'])));K.append(0 if a<500 else 3 if v[m]<250 else m)
P=np.array(P);K=np.array(K);from scipy.spatial import cKDTree
u=lambda la,lo:np.stack([np.cos(la)*np.cos(lo),np.cos(la)*np.sin(lo),np.sin(la)],-1);LA=np.radians(90-(np.arange(H)+.5)/H*180);LO=np.radians((np.arange(W)+.5)/W*360-180);T=K[cKDTree(u(*np.radians(P).T)).query(u(*np.meshgrid(LA,LO,indexing='ij')))[1]];T=cv2.medianBlur(T.astype('u1'),7).astype(int)
c=np.array(coul)[T].astype(float);c=cv2.GaussianBlur(cv2.resize(c,None,fx=E,fy=E,interpolation=cv2.INTER_NEAREST),(0,0),2);c=np.where((z>0)[...,None],c,rampe(np.clip(np.where(CT.ag<0,120,CT.ag),0,180),[0,60,180],[(120,180,200),(60,110,146),(26,56,92)]));q=CT.pa.astype('u1');c*=o**.6
bd=(q!=np.roll(q,1,1))|(q!=np.roll(q,1,0));bd[0]=0;c[cv2.dilate(bd.astype('u1'),np.ones((3,3)))>0]=(230,60,40);c=np.clip(c,0,255).astype('u1')[...,::-1].copy();x=30
for k,l in enumerate(noms):cv2.rectangle(c,(x,H*E-52),(x+30,H*E-26),coul[k][::-1],-1);cv2.putText(c,l,(x+40,H*E-31),0,.8,(255,255,255),2,cv2.LINE_AA);x+=90+17*len(l)
cv2.line(c,(x,H*E-39),(x+34,H*E-39),(40,60,230),4);cv2.putText(c,'Limite de plaque',(x+44,H*E-31),0,.8,(255,255,255),2,cv2.LINE_AA)
cv2.imwrite('out/Terre plaques et massifs.png',c)
t=Z>0;w=np.cos(LA)[:,None]*np.ones((1,W));m=Z<-1500;print('océan profond, moyenne %.0f m'%((Z*w)[m].sum()/w[m].sum()));print('terres %.0f %%, sommet %.0f m, plaques %d'%((t*w).sum()/w.sum()*100,Z.max(),len(np.unique(pl))));[print(noms[k],round((w*(t&(T==k))).sum()/(w*t).sum()*100),'%') for k in range(6)]
