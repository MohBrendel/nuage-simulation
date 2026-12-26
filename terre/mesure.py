"""La même règle pour toutes les planètes : python3 mesure.py terre|planete|terre_bin -> dimension des côtes, îles, hypsométrie, rugosité, chaînes.
Entrée de mesure(z) : altitudes en grille latitude-longitude, nord en haut ; z > 0 = terre (glace comprise)."""
import numpy as np,cv2
R=6371.
def cadre(h):la=np.radians(90-(np.arange(h)+.5)/h*180);lo=np.radians((np.arange(2*h)+.5)/h*180-180);return la,lo
def vec(la,lo):return np.stack([np.cos(la)*np.cos(lo),np.cos(la)*np.sin(lo),np.sin(la)],-1)
def cote(t):
    """Points du trait de côte : cases de terre qui touchent la mer (la carte se referme en longitude)."""
    m=~t;v=np.roll(m,1,1)|np.roll(m,-1,1);v[1:]|=m[:-1];v[:-1]|=m[1:];return t&v
def dimension(t,l0=20.,l1=320.):
    """Comptage de boîtes sur la sphère : N(l) ~ l^-D. Boîtes cubiques, donc sans déformation vers les pôles. Moyenne sur 6 décalages."""
    la,lo=cadre(len(t));j,i=np.nonzero(cote(t));p=vec(la[j],lo[i])*R;L=np.geomspace(l0,l1,9);g=np.random.default_rng(1);n=[]
    for l in L:n.append(np.mean([len(np.unique(((p+R*2+d)//l).astype('i8')@np.array([1,4096,4096**2]))) for d in g.random((6,3))*l]))
    return -np.polyfit(np.log(L),np.log(n),1)[0],L,np.array(n)
def iles(t,amin=2000.):
    """Loi nombre-surface des îles : N(>A) ~ A^-B, îles de amin à 1 million de km2 (maximum de vraisemblance, borné)."""
    h=len(t);la,_=cadre(h);w=np.repeat(np.cos(la)[:,None]*(np.pi/h*R)**2,2*h,1);n,l=cv2.connectedComponents(t.astype('u1'),connectivity=4);l=l.astype('i8')
    p=np.arange(n)
    def r(a):
        while p[a]!=a:a=p[a]
        return a
    for a,b in set(zip(l[:,0].tolist(),l[:,-1].tolist())):
        if a and b:p[r(a)]=r(b)
    A=np.bincount(np.array([r(a) for a in range(n)])[l].ravel(),w.ravel(),n)[1:];A=A[A>0];s=np.sort(A[(A>=amin)&(A<1e6)]);b=np.linspace(.1,2,400);u=np.log(s/amin).sum()
    ll=len(s)*np.log(b/(1-(1e6/amin)**-b))-b*u;return b[ll.argmax()],len(s),np.sort(A)[::-1]
def rugosite(z,t,l0=20.,l1=600.,n=400000):
    """Fonction de structure d'ordre 1 : <|dz|>(l) ~ l^H entre deux points de terre distants de l."""
    h=len(z);g=np.random.default_rng(2);L=np.geomspace(l0,l1,10);S=[]
    a=np.arcsin(g.uniform(-.87,.94,n));o=g.uniform(-np.pi,np.pi,n);az=g.uniform(0,2*np.pi,n);ix=lambda a,o:(np.clip(((.5-a/np.pi)*h).astype(int),0,h-1),((o/np.pi+1)*h).astype(int)%(2*h))
    for l in L:
        d=l/R;b=np.arcsin(np.sin(a)*np.cos(d)+np.cos(a)*np.sin(d)*np.cos(az));q=o+np.arctan2(np.sin(az)*np.sin(d)*np.cos(a),np.cos(d)-np.sin(a)*np.sin(b));A=ix(a,o);B=ix(b,(q+np.pi)%(2*np.pi)-np.pi);k=t[A]&t[B];S.append(np.abs(z[A]-z[B])[k].mean())
    return np.polyfit(np.log(L),np.log(S),1)[0],L,np.array(S)
def chaines(z,t):
    """Alignement du relief (0 : bosses sans direction, 1 : crêtes parallèles), moyenne sur 150 km, là où l'altitude passe 1000 m, entre 60S et 60N."""
    h=len(z);la,_=cadre(h);c=np.maximum(np.cos(la),.05)[:,None];km=np.pi*R/h;z=np.where(t,z,0).astype('f4');gx=(np.roll(z,-1,1)-np.roll(z,1,1))/(2*km*c);gy=np.gradient(z,km,axis=0);f=lambda a:cv2.GaussianBlur(a.astype('f4'),(0,0),75/km)
    a,b,d=f(gx*gx),f(gy*gy),f(gx*gy);k=(cv2.GaussianBlur(z,(0,0),50/km)>1000)&(np.abs(la)<np.pi/3)[:,None];w=(np.broadcast_to(c,z.shape)*np.sqrt(a+b))[k];return float((np.sqrt((a-b)**2+4*d*d)/(a+b+1e-9))[k]@w/w.sum())
def mesure(z,nom,t=None):
    t=z>0 if t is None else t;la,_=cadre(len(z));w=np.cos(la)[:,None]*np.ones(z.shape[1]);W=w[t].sum();f=lambda a,b=1e9:100*w[t&(z>a)&(z<=b)].sum()/W
    D,_,n=dimension(t);B,ni,A=iles(t);H,L,S=rugosite(z,t);r=dict(terres=100*W/w.sum(),altitude_moyenne=(z*w)[t].sum()/W,sous_200=f(-1e9,200),sous_500=f(-1e9,500),sous_1000=f(-1e9,1000),plus_2000=f(2000),plus_4000=f(4000),D_cote=D,B_iles=B,nb_iles=ni,H_relief=H,ecart_100km=float(np.interp(100,L,S)),alignement=chaines(z,t))
    print(nom,{k:round(float(v),3 if abs(v)<10 else 1) for k,v in r.items()});return r
def terre_reelle(h=2160):
    """Altitudes : pvlib (5 minutes d'arc) ; terre et mer : global-land-mask (1 minute)."""
    import pvlib,h5py,os,global_land_mask as g
    with h5py.File(os.path.join(os.path.dirname(pvlib.__file__),'data','Altitude.h5')) as f:k=list(f)[0];d=f[k][:]
    z=d.astype('f4')*28-450;m=np.load(os.path.join(os.path.dirname(g.__file__),'globe_combined_mask_compressed.npz'))['mask'];s=len(m)//h
    if z.shape[0]>z.shape[1]:z=z.T
    t=cv2.resize((~m).astype('f4'),(2*h,h),interpolation=cv2.INTER_AREA)>.5;return cv2.resize(z,(2*h,h),interpolation=cv2.INTER_AREA),t
def planete(f='out/planete.bin',h=2160):z=np.fromfile(f,'f4').reshape(720,1440,12)[...,0];return cv2.resize(z,(2*h,h),interpolation=cv2.INTER_LINEAR)
if __name__=='__main__':
    import sys
    for q in sys.argv[1:] or ['planete']:
        if q=='terre':z,t=terre_reelle();mesure(z,'Terre réelle',t)
        elif q=='planete':mesure(planete(),'planète 45 km')
        else:z=np.fromfile(q,'f4');h=int(round((len(z)/2)**.5));mesure(z.reshape(h,2*h),q)
