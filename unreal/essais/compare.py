# Meme suite d'operations que carte.py ? On rejoue Carte.pas en notant les appels.
import os,sys,re,subprocess; R=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path[:0]=[R,R+"/unreal"]
import carte,nuage,exporte,traduit
HORS={traduit.NOYAUX.index('MODELE'),*range(traduit.NOYAUX.index('MONTRE'),len(traduit.NOYAUX))}      # propres au jeu
for nom in ("bac",) if len(sys.argv)>1 else ("orage","cyclone","averse","cumulus","tornade","supercellule","altocumulus","cirrus","lenticulaire","bac"):
    vu={}
    class C(carte.Carte):
        def __init__(s,*a,**k): super().__init__(*a,**k); vu["g"]=s
        def va(s,n,b=None,forme=None,**v):
            s.val.update(v); s.val.update(rx=F[0],ry=F[1]);  x,y,z=forme or (s.n,s.n,s.nz); d={**s.val}
            s.log.append((n,(x+7)//8,(y+7)//8,1 if n in("PLUIE","ECHANGES","FREINE","RENOUVELLE","FOND","MODELE") else (z+3)//4,d,b))
        def regle(s,p,v): getattr(s,"val",{}).update(v) if hasattr(s,"val") else None
    carte.contexte=exporte.SansCarte; _,c,F=exporte.depart(nom,C)
    g=vu["g"]; g.log=[]; g.val={**g.niveaux[0]}; g.ctx=type('X',(),dict(memory_barrier=lambda s:None,copy_buffer=lambda s,*a:None))()
    mer=c["MER"] is not None; terre=nom=="bac"; g.zones=type("Z",(),dict(size=40,bind_to_storage_buffer=lambda s,i:None))() if terre else None; corio=2*7.292e-5*__import__("numpy").sin(__import__("numpy").radians(c["LATITUDE"]))*c["ECHELLE"] if mer else 0
    sortie=subprocess.run([os.environ["ESSAI"],nom,"45","5"],capture_output=True,text=True).stdout.split("IMAGE 4")[0]; L=[l for l in sortie.splitlines() if l.startswith("OP")]; L=[l for l,m in zip(L,L[1:]+[""]) if not (l.startswith("OP 0 ") and m.startswith(f"OP {traduit.NOYAUX.index('COUVRE')} "))]; ops=[l for l in L if l.startswith("OP") and not int(l.split()[1]) in HORS]
    par=len(ops)//5; deb=[0]+[i+1 for i,o in enumerate(ops[:-1]) if o.startswith("OP 9 ")]; dts=[float(re.search(r"dt (\S+)",ops[i])[1]) for i in deb]
    g.p={"x":None} ; role={}
    for dt in dts:
        g.pas(dt,terre=terre,frotte=bool(terre or mer or c["PERTURBATION"] or c["CISAILLEMENT"]),corio=corio,repere=F,bords=0 if mer or not(c["VENT"] or c["CISAILLEMENT"]) else 2 if c["CISAILLEMENT"] else 1); g.log.append(("CONDENSE",(g.n+7)//8,(g.n+7)//8,(g.nz+3)//4,{},None)); g.log.append(("VITESSE",(g.n+7)//8,(g.n+7)//8,(g.nz+3)//4,{},None))
    # carte.py ne pose les reglages que pour les noyaux qui les ont : on ne compare que ceux qui servent a chacun
    sert={"LISSE":"m mz o_ici o_prof o_sol h_max couleur h_","DESCEND":"m mz o_ici o_prof o_sol h_max M MZ o_bas","MONTE":"m mz o_ici o_prof o_sol h_max M MZ o_bas","ZERO":"m mz o_ici h_","CORRIGE":"m mz o_ici o_prof o_sol h_max","ETAPE":"a0 eponge dt","TOURNE":"couleur corio","ECHANGES":"dt","FREINE":"dt o_sol rx ry","RENOUVELLE":"quatre o_sol dt","DIVERGE":"o_sol","CONDENSE":"o_sol","PLUIE":"dt","ZONES":"dt o_sol","FOND":"m mz o_ici o_prof o_sol h_max couleur h_"}
    assert len(ops)==len(g.log),(len(ops),len(g.log)); faux=0
    for o,(n,x,y,z,v,b) in zip(ops,g.log):
        m=re.match(r"OP (\d+) (\d+) (\d+) (\d+) \| m (\d+) (\d+) ici (\d+) bas (\d+) prof (\d+) sol (\d+) gros (\d+) (\d+) coul (\d+) dt (\S+) a0 (\S+) ep (\S+) h (\S+) hm (\S+) corio (\S+) quatre (\d+) rep (\S+) (\S+)",o).groups()
        w=dict(zip("m mz o_ici o_bas o_prof o_sol M MZ couleur dt a0 eponge h_ h_max corio quatre rx ry".split(),map(float,m[4:])))
        v={**v,"rx":F[0],"ry":F[1]}
        if n in("FREINE","RENOUVELLE","DIVERGE","CONDENSE","ZONES"): v["o_sol"]=g.niveaux[0]["o_sol"]; v.setdefault("quatre",0)
        if n in("RENOUVELLE","ZONES"): v["dt"]=float(w["dt"])
        bon=traduit.NOYAUX[int(m[0])]==n and (x,y,z)==tuple(map(int,m[1:4])) and all(abs(w[k]-v[k])<=2e-5*max(1e-12,abs(v[k]))+1e-12 for k in sert.get(n,"").split() if not(terre and k=="h_max"))
        faux+=not bon
        if not bon and faux<4: print("DIFF",o,n,x,y,z,{k:v[k] for k in sert.get(n,"").split()})
        i=b and id(b)
        # memes roles de tampons : la correspondance entre les deux programmes doit rester constante
        if n in("CONDENSE","ETAPE","DIVERGE","CORRIGE","PLUIE","ECHANGES","FREINE","TOURNE","RENOUVELLE") and b is not None:
            s=re.search(r" s (\S+)",o)[1]; assert role.setdefault(i,s)==s,("tampon",o)
    assert not faux; print(nom,len(ops)//5,"operations par pas,",faux,"differences, dt",dts)
