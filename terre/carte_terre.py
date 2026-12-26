"""Couleurs de la planète à 10 km, sans les glaces des pôles (carte.py les ajoute) : python3 carte_terre.py [sortie] (après ./terre). Sans végétation : la couleur vient de la roche, du climat et de l'altitude."""
import numpy as np,cv2,sys
H,W=2160,4320;h,lac,q,pl,ro,tp,pa,ag,li=np.fromfile('out/terre.bin','f4').reshape(9,H,W)
def rampe(v,xs,cs):cs=np.array(cs,'f4');return np.stack([np.interp(v,xs,cs[:,k]) for k in range(3)],-1).astype('f4')
la=np.radians(90-(np.arange(H)+.5)/H*180)[:,None];t=h>0;eau=lac>-1e8
mer=rampe(h,[-9000,-6200,-5000,-3800,-2600,-1500,-300,-120,0],[(2,6,18),(8,22,52),(13,35,74),(28,64,108),(60,110,150),(70,122,158),(84,142,170),(100,160,180),(124,180,190)])
# terre : du clair des déserts au sombre des pays humides ; roches volcaniques et socles anciens plus foncés
sec=rampe(np.log10(np.maximum(pl,.01)),[-1.6,-1,-.5,0,.6],[(222,196,150),(208,176,128),(170,146,110),(124,114,92),(92,88,74)]);fr=np.clip((4-tp)/10,0,1)[...,None];sec=sec*(1-.55*fr)+np.array([134,130,122],"f4")*.55*fr
R=np.array([(1,.96,.93),(1.05,1.04,1.0),(.98,.98,.95),(1.04,.95,.84),(.92,.93,.92),(1,.98,.92),(1.1,1.09,1.05),(.88,.90,.90),(1,1,1),(.74,.72,.72),(.78,.75,.74),(.84,.88,.84)],'f4');sec*=cv2.GaussianBlur(R[np.clip(ro,0,11).astype(int)],(0,0),2.2)
sec=sec*(1-.30*np.clip((h-1500)/3500,0,1))[...,None]+np.array([120,114,110],'f4')*(.30*np.clip((h-1500)/3500,0,1))[...,None]
nei=np.clip((h-((tp+6)/.0062-200*np.minimum(pl,3)))/650+.2,0,1)[...,None];sec=sec*(1-nei)+np.array([238,242,247],'f4')*nei
k=np.maximum(np.cos(la),.12);gx=(np.roll(h,-1,1)-np.roll(h,1,1))/2/k;gy=np.gradient(h,axis=0);o=np.clip(1+(-gx-gy)/np.where(t,620,1500.),.42,1.55);o=np.where(t,o,.35+.65*o)
c=np.where(t[...,None],sec,mer)*o[...,None]
fl=np.clip((np.log10(np.maximum(q,1))-2.5)/1.5,0,1)*t*(tp-.0062*np.maximum(h,0)>-9);c=c*(1-.85*fl[...,None])+np.array([46,84,112],'f4')*(.85*fl[...,None])
c=np.where((eau&t&(tp>-12))[...,None],np.array([44,88,118],'f4'),c)
c=np.clip(c,0,255).astype('f4')
if __name__=='__main__':cv2.imwrite(sys.argv[1] if len(sys.argv)>1 else '/tmp/terre.png',c[...,::-1].astype('u1'))
