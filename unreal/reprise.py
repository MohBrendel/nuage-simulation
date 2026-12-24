"""Le dessin partiel (Vue.usf : un pixel sur quatre par image) donne-t-il la meme image que le dessin complet, camera immobile, qui tourne, qui vole ?

  python3 unreal/apercu.py orage 30 96 stratocumulus ; python3 unreal/reprise.py      image comparee dans unreal/apercu/reprise.png"""
import os, re, sys, time
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/"; sys.path[:0] = [R + "unreal", R]
import numpy as np
import apercu, exporte
from catalogue import SIMULEES,DESSINEES
from PIL import Image
W,H=640,360
src=open(R+"unreal/Nuages/Shaders/Vue.usf").read().replace('#include "/Engine/Public/Platform.ush"',"").replace('#include "/Plugin/Nuages/Rendu.ush"',open(R+"unreal/Nuages/Shaders/Rendu.ush").read().replace("#pragma once",""))
def prog(c,k):
    s=f"#define PASSE {k}\n"+src; T=(["Im","Gl","Br"],["Neuf","NeufLoin","Vieux"])[k]
    for i,n in enumerate(T): s=re.sub(rf"(Texture[23]D(?:<float4>)? {n});",rf"\1 : register(t{i});",s)
    s=s.replace("SamplerState Lisse;","SamplerState Lisse : register(s5);").replace("RWTexture2D<float4> Sortie;","RWTexture2D<float4> Sortie : register(u0);").replace("RWTexture2D<float4> SortieLoin;","RWTexture2D<float4> SortieLoin : register(u1);")
    g=apercu.glsl(s,"Dessine"); 
    for u in re.findall(r"uniform sampler[23]D (\w+);",g):
        n=next((i for i,x in enumerate(T) if re.search(rf"_Combined{x}(Lisse|SPIR|$)",u) or u==x),None); assert n is not None,(u,T); g=re.sub(rf"(layout\([^)]*\) )?uniform sampler([23])D {u};",rf"layout(binding = {n}) uniform sampler\2D {u};",g)
    p=c.compute_shader(g); return p,{k_.split(".")[-1]:k_ for k_ in p}
def pose(P,**v):
    p,n=P
    for k,x in v.items():
        if k in n: p[n[k]]=x
class Reprise:
    def __init__(s,cle):
        s.r=apercu.Rendu(cle,exporte.vue((SIMULEES.get(cle) or DESSINEES[cle])[-1],1.)); c=s.c=s.r.c; s.A,s.B=prog(c,0),prog(c,1); s.f=0; s.v=None
        te=lambda w,h: c.texture((w,h),4,dtype="f2"); s.neuf,s.nl=te(W//2,H//2),te(W//2,H//2); s.col=[te(W,H),te(W,H)]; s.loin=te(W,H)
        for t in s.col: t.repeat_x=t.repeat_y=False
    def image(s,oeil,cap,site,champ=70,**k):
        q=s.r.v; a=np.radians([cap,site]); av=np.array([np.cos(a[0])*np.cos(a[1]),np.sin(a[0])*np.cos(a[1]),np.sin(a[1])]); dr=np.array([-np.sin(a[0]),np.cos(a[0]),0]); ha=np.cross(av,dr); tx=np.tan(np.radians(champ/2)); cam=dict(Oeil=tuple(oeil),Avant=tuple(av),Droite=tuple(dr),Haut=tuple(ha),Champ=(tx,tx*H/W)); de=((0,0),(1,1),(1,0),(0,1))[s.f%4]
        w=1-abs(2*(s.r.t/apercu.RELAIS%1)-1); v={**q,**k}; v=dict(v,Forme=(v["Base"],v["Tuiles"],v["Epaisseur"]),Aspect=(v["Relief"],v["Opacite"],v["Flou"]),TrombeBas=(*v["Trombe"][:2],v["Tourbillon"][0]),TrombeHaut=(*v["Trombe"][2:],v["Tourbillon"][1]),Relais=1-w,Ecran=(W,H),Decal=de,**cam)
        pose(s.A,**v); [t.use(i) for i,t in enumerate(s.r.tex)]; s.neuf.bind_to_image(0,read=False,write=True); s.nl.bind_to_image(1,read=False,write=True); s.A[0].run((W//2+7)//8,(H//2+7)//8); s.c.memory_barrier(); s.c.finish()
        pose(s.B,**v,Reprend=int(s.v is not None)); s.v and pose(s.B,**{("Vieil" if n!="Champ" else "Vieux")+n:x for n,x in s.v.items()}); s.neuf.use(0); s.nl.use(1); s.col[0].use(2); s.col[1].bind_to_image(0,read=False,write=True); s.loin.bind_to_image(1,read=False,write=True); s.B[0].run((W+7)//8,(H+7)//8); s.c.memory_barrier(); s.c.finish()
        s.col.reverse(); s.v=cam; s.f+=1; return np.frombuffer(s.col[0].read(),np.float16).reshape(H,W,4).astype(float)
def ton(x): x=np.clip(x[...,:3],0,None)+np.array([.15,.25,.5])*(1-np.clip(x[...,3:],0,1)); x=x*.95; x=x*(2.51*x+.03)/(x*(2.43*x+.59)+.14); return np.clip(x,0,1)**(1/2.2)
def bilan(nom,cle,cam,n=9,**k):
    s=Reprise(cle); ts=[]
    for i in range(n): t=time.time(); x=s.image(*cam(i),**(k if i==n-1 or not k.pop("fin",0) else {})); ts.append(time.time()-t)
    o,cap,site=cam(n-1); s.r.image(tuple(o),cap,site,70,W,H,brut=True,**k); t=time.time(); y=s.r.image(tuple(o),cap,site,70,W,H,brut=True,**k); ty=time.time()-t; e=np.abs(ton(x)-ton(y)); print(f"{nom:22} {np.median(ts):.2f} s au lieu de {ty:.2f} s | ecart moyen {100*e.mean():.2f} %, pire 1 % des pixels {100*np.percentile(e.max(-1),99):.1f} %",flush=True); assert e.mean() < .006, nom; return ton(x),ton(y)
if __name__=="__main__":
    out=[]
    out.append(bilan("orage immobile","orage",lambda i:((-3000.,-27000.,500.),86,12)))
    out.append(bilan("orage, on tourne","orage",lambda i:((-3000.,-27000.,500.),86+.6*i,12)))
    out.append(bilan("orage, vol a 700 m/s","orage",lambda i:((-3000.+8*i,-9000.+12.*i,3000.),86,12)))
    out.append(bilan("stratocumulus, vol","stratocumulus",lambda i:((12.*i,0.,250.),30+.3*i,13)))
    p=Image.new("RGB",(W*2,H*4)); [p.paste(Image.fromarray((a*255).astype(np.uint8)),(W*j,H*i)) for i,q in enumerate(out) for j,a in enumerate(q)]; p.save(R + "unreal/apercu/reprise.png"); print("Tout est bon.")
