#!/usr/bin/env python3
"""Prepare les scenes du plugin Unreal, decrites dans catalogue.py, dans Nuages/Donnees : python3 unreal/exporte.py [scene ...]"""
import glob, hashlib, os, sys, zlib
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import carte, nuage
from catalogue import COMMUN, COUCHES, SIMULEES


class Pret(Exception): pass


class Tampon:
    def __init__(self, data=None, reserve=0): self.a = np.zeros(reserve // 4, np.float32) if data is None else np.array(data).ravel(); self.size = self.a.nbytes
    def bind_to_storage_buffer(self, i): pass


class SansCarte:                                                  # se fait passer pour la carte graphique, et retient ce qu'on lui envoie
    info = {"GL_RENDERER": "export"}; buffer = Tampon
    def compute_shader(self, code): return {}


def bruit3d(n=96):
    """Bruit qui se repete sans couture : rgb pour deplacer les bords, a pour les bourgeons."""
    alea = np.random.default_rng(3)
    k = np.fft.fftfreq(n) * n; kx = np.arange(n // 2 + 1)
    r = np.sqrt(k[:, None, None]**2 + k[None, :, None]**2 + kx**2)
    def champ(bas, haut, pente):
        f = np.where((r >= bas) & (r <= haut), np.maximum(r, 1)**-pente, 0)
        a = np.fft.irfftn(np.fft.rfftn(alea.standard_normal((n, n, n))) * f, (n, n, n), axes=(0, 1, 2)); return a / a.std()
    b = [np.clip(.5 + .16 * champ(3, 20, 3.1), 0, 1) for _ in range(3)]
    b.append(np.clip(abs(champ(3, 24, 2.5)) * .6, 0, 1))
    return (np.stack(b, -1) * 255).astype("u1")


def domes(n=96):
    """Bourgeons : six spheres serrees par cote (bruit de Worley), sommets ronds et sillons nets. Le rendu en empile cinq tailles. Se repete sans couture."""
    from scipy.spatial import cKDTree
    alea = np.random.default_rng(7); x = (np.arange(n) + .5) / n; p = np.stack(np.meshgrid(x, x, x, indexing="ij"), -1).reshape(-1, 3); w = 0
    for m, part in ((6, 1.),):
        c = (np.stack(np.meshgrid(*[np.arange(m)] * 3, indexing="ij"), -1).reshape(-1, 3) + alea.random((m**3, 3))) / m; w = w + part * np.clip(1 - (cKDTree(c, boxsize=1).query(p)[0] * m)**2 / .9, 0, 1)
    return w.reshape(n, n, n)


# Reglages d'une scene, dans l'ordre ou Simu.h les lit
FLOTTANTS = "dx t00 force seuil echelle Tmer corio vmax Fx Fy base tuiles epaisseur relief opacite flou seuil_vue bourgeons vent formation vitesse cx cy cz cap site haut azimut eclairs couvert vapeur etire etire_z creux frein suivi fin rayon_haut rayon_bas rappel voile heure pose".split()
DONNEES = os.path.join(ICI, "Nuages/Donnees")
AVANCE, PRET = lambda part: None, 1.      # atelier.py y suit la formation du nuage, de 0 a 1 ; PRET : sa duree, en s


def ecrit(nom, entiers, reglages, tableaux):
    """Comprime : un ciel est surtout vide."""
    brut = b"".join([np.array(entiers, np.int32).tobytes(), np.array([reglages[k] for k in FLOTTANTS], np.float32).tobytes(), *(x for a in tableaux for x in (np.array([np.size(a)], np.int32).tobytes(), np.asarray(a).astype(np.int32 if np.asarray(a).dtype.kind == "i" else np.float32).tobytes()))])
    c = zlib.compress(brut, 1); os.makedirs(DONNEES, exist_ok=True)
    with open(os.path.join(DONNEES, nom + ".bin"), "wb") as f: f.write(np.array([0x32415541, len(brut), len(c)], np.int32).tobytes()); f.write(c)
    print(f"{nom:14} {entiers[1]}x{entiers[1]}x{entiers[2]} mailles de {reglages['dx']:.0f} m, {len(c) / 1e6:.1f} Mo", flush=True)


VOILES = lambda r, dx: (r["seuil_vue"], r["opacite"] / .15, (r["voile"] - r.get("base", 0)) / dx if r["voile"] else 1e6)      # p_vue de Montre.ush, comme dans Simu.h


def vue(v, dx, fin=False, large=0., bas=0.):
    """large, bas : largeur du domaine et altitude de son plancher ; une couche se repete assez pour que son bord passe sous l'horizon."""
    v = {**COMMUN, **v}; (cx, cy, cz), (cap, site), (haut, azimut) = v["camera"], v["regard"], v["soleil"]
    tuiles = v["tuiles"] or 2 * int(np.ceil(max(30000, 13 * bas) / max(large, 1))) + 1
    return dict(tuiles=tuiles, seuil_vue=v["seuil"], fin=float(fin), epaisseur=(3.5 if fin else 6) * dx, relief=v["relief"], opacite=v["opacite"], flou=v["flou"], vapeur=v["vapeur"], bourgeons=v["bourgeons"] * (.6 if fin else 1) * (dx / 150 if tuiles > 1 and dx < 60 else 1), vent=v.get("vent", 0), formation=v["formation"], vitesse=v["vitesse"], suivi=v["suivi"], voile=v["voile"], heure=v["heure"], pose=v["pose"], cx=cx, cy=cy, cz=cz, cap=cap, site=site, haut=haut, azimut=azimut)


plancher = lambda c: float(c["SONDAGE"][0][0]) if c["SONDAGE"] else 0.      # altitude du bas du domaine
fine = lambda c: c["MER"] is None      # la peau du nuage, deux fois plus fine que la grille. Essayee sur le cyclone : ses couches hautes font un kilometre, la peau y dessine des terrasses


def depart(cle, modele=carte.Carte, couches=16, **modifs):
    """L'etat de depart d'une scene simulee : nuage.py est arrete juste avant le premier pas de temps. Rend la Carte, les reglages et le vent du repere."""
    _, _, base, reglages, v = SIMULEES[cle]; c = {**nuage.REGLAGES, **(getattr(nuage, base.upper()) if base else {}), "RELIEF": 0, **reglages, "CARTE": 2, **modifs}
    n = c["RESOLUTION"] = c["RESOLUTION"] if "RESOLUTION" in modifs else 16 * round(c["RESOLUTION"] * float(os.environ.get("FINESSE", 1)) / 16); d = c["LARGEUR"] / carte.largeurs(n, c["ETIRE"]).sum(); e = couches * d * carte.couches(16, c["ETIRE_Z"]).mean(); c["HAUTEUR"] = e * max(1, round(c["HAUTEUR"] / e))       # la multigrille va plus vite si la hauteur se divise bien par deux
    if c["HEURE"] is not None: sys.exit(f"{cle} : le cycle du jour n'est pas encore dans Unreal.")
    vu = {}; terre = SIMULEES[cle][4].get("terre")
    class Copie(modele):
        def __init__(self, *a, **k):
            if terre: t00 = k["t00"]; un = np.ones((n, n), np.float32); a = (*a[:3], (a[3][0] * 0, a[3][1] * 0, .3 * un, t00 * un, t00 * un, 1.3e5 * un, 0 * un), *a[4:])      # le sol a sa propre temperature
            super().__init__(*a, **k); vu.update(g=self, F=tuple(map(float, sys._getframe(1).f_locals["F"]))); raise Pret
    garde = carte.Carte, carte.contexte; carte.Carte = Copie
    if modele is garde[0]: carte.contexte = SansCarte
    try: nuage.simule(False, **c)
    except Pret: pass
    finally: carte.Carte, carte.contexte = garde
    return vu["g"], c, vu["F"]


def decale(a, forme, v): return np.roll(np.asarray(a).reshape(forme), int(round(v.get("decale", 0) * forme[-1])), -1).ravel()      # l'orage part d'un cote, pour que l'enclume ait la place de s'etaler


def forme(cle, g, c, F, fin, chaque=lambda dt: None, debut=0.):
    """Mene une scene simulee jusqu'a l'instant fin (s) sur la carte graphique, comme nuage.py. Rend la vitesse du repere, qui suit l'orage."""
    v = SIMULEES[cle][4]; mer = c["MER"] is not None; bords = 0 if mer or not (c["VENT"] or c["CISAILLEMENT"]) else 2 if c["CISAILLEMENT"] else 1
    for b, dims in ((g.etat, (7, g.nz, g.n, g.n)), (g.surf, (7, g.n, g.n))) if debut == 0 else (): b.write(decale(np.frombuffer(b.read(), np.float32), dims, v).tobytes())
    X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; lieu, quand, F, t = np.zeros(2), debut, np.array(F), debut; s = v.get("suivi", COMMUN["suivi"]); k = int(np.searchsorted(np.cumsum(g.epais) * g.dx, s))
    terre = bool(v.get("terre")); soleil = max(np.sin(np.radians(v["soleil"][0])), 0)
    if terre: [g.regle(p, dict(diffus=1000 * soleil**1.1)) for p in g.p.values()]      # comme Chauffe() dans Simu.h
    while t < fin:
        if mer and c["CREUX"] and t - quand >= 120:                           # le domaine suit l'oeil, la ou la pression est la plus basse : il derive, et les mailles fines sont au milieu
            o = int(np.frombuffer(g.phi.read(4 * g.n * g.n), np.float32).argmin()); d = t - quand; ici = lieu + .3 * (np.array([X[o % g.n], X[o // g.n]]) - lieu); dF = np.clip(d * (ici / 1200**2 + 2 * np.clip((ici - lieu) / d, -15, 15) / 1200), -.03 * d, .03 * d); lieu, quand = ici, t; F += dF; g.decale(dF)
        if bords and s > 0 and t - quand >= 40:                              # le domaine suit l'ascendance qui tourne le plus
            a, b, e = g.tranche(k); w = (np.maximum(e, 0) * np.maximum(np.gradient(b, axis=1) / g.largeurs - np.gradient(a, axis=0) / g.largeurs[:, None], 0))**2 * np.outer(g.largeurs, g.largeurs) * np.exp(-((X - lieu[0])**2 + (X[:, None] - lieu[1])**2) / (3.1 * s * s)); d = t - quand
            ici = np.array([(w * X).sum(), (w * X[:, None]).sum()]) / w.sum() if t > .15 * s and w.sum() > 0 else np.zeros(2); dF = np.clip(d * (ici / (40 * s) + 2 * np.clip((ici - lieu) / d, -15, 15) / 400), -.03 * d, .03 * d); lieu, quand = ici, t; F += dF; g.decale(dF)
        dt = min(1.2 * g.dx / max(g.vitesse(), 1e-6), 20., fin - t)      # le calcul diverge au-dela de 1,53 maille par pas
        if not dt > 0: sys.exit(f"{cle} : calcul instable.")
        g.pas(dt, terre=terre, frotte=bool(terre or mer or c["PERTURBATION"] or c["CISAILLEMENT"]), corio=2 * 7.292e-5 * np.sin(np.radians(c["LATITUDE"])) * c["ECHELLE"] if mer else 0., repere=F, bords=bords); chaque(dt); t += dt; AVANCE(t / PRET)
    g.condense(); return F


def resserre(a, b, F):
    """Copie dans la Carte b, aux mailles plus fines, l'etat releve sur une autre : a = (etat, profils, largeurs, epais, dx). F : vitesse du repere atteinte, comptee depuis celle de depart de b."""
    s, prof, l, e, dx = a; g = b; nz0 = len(e); g.decale(F); P = lambda x, nz, k: x.reshape(-1, nz + 2)[k, 1:-1][:, None, None]; neuf = np.empty((7, g.nz, g.n, g.n), np.float32)
    def poids(l, dx, large, face, tourne):                       # ou tombe chaque point de la grille fine : maille de gauche, et part de celle de droite
        x = np.cumsum(large[0]) * large[1] - large[0] * large[1] * (1. if face else .5); y = np.cumsum(l) * dx - l * dx * (1. if face else .5); D = (l * dx).sum()
        if tourne: y = np.concatenate([[y[-1] - D], y, [y[0] + D]])
        i = np.clip(np.searchsorted(y, x) - 1, 0, len(y) - 2); w = np.clip((x - y[i]) / (y[i + 1] - y[i]), 0, 1).astype(np.float32); return ((i - 1) % len(l), i % len(l), w) if tourne else (i, i + 1, w)
    for f in range(7):
        x = s[f] - P(prof, nz0, 9 if f == 3 else 10) if f in (3, 4) else s[f]
        for axe, (i, j, w) in enumerate((poids(e, dx, (g.epais, g.dx), f == 2, False), poids(l, dx, (g.largeurs, g.dx), f == 1, True), poids(l, dx, (g.largeurs, g.dx), f == 0, True))): w = w.reshape([-1 if m == axe else 1 for m in range(3)]); x = np.take(x, i, axe) * (1 - w) + np.take(x, j, axe) * w
        neuf[f] = x + P(np.frombuffer(g.profils.read(), np.float32), g.nz, 9 if f == 3 else 10) if f in (3, 4) else x
    g.etat.write(neuf)


def mene(cle, fin, suivi=lambda g, c: (lambda dt: None), **modifs):
    """La scene formee jusqu'a fin (s). Avec une ebauche, le nuage nait sur des mailles 1,5 fois plus larges, resserrees ensuite : bien plus rapide, et le tourbillon d'une tornade s'y noue mieux. suivi : ce qu'il faut faire a chaque pas de la grille fine."""
    global PRET; PRET = max(fin, 1.); v = {**COMMUN, **SIMULEES[cle][4]}; Vraie = type("Vraie", (carte.Carte,), {}); tot = min(60. * v["ebauche"], fin); n = depart(cle, **modifs)[0].n
    if tot > 0:
        g, c, F0 = depart(cle, Vraie, **{**modifs, "RESOLUTION": 16 * round(n / 24)}); F = forme(cle, g, c, F0, tot); garde = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n).copy(), np.frombuffer(g.profils.read(), np.float32).copy(), g.largeurs, g.epais, g.dx; dF = F - np.array(F0); g.ctx.release()
    g, c, F = depart(cle, Vraie, **modifs)
    if tot > 0: resserre(garde, g, dF); F = np.array(F) + dF
    return g, c, forme(cle, g, c, F, fin, suivi(g, c), tot)


def exporte_simulee(cle):
    """Avec une vraie carte graphique, le nuage est forme d'avance : la scene s'ouvre toute prete. Sinon Unreal le forme au lancement."""
    v = SIMULEES[cle][4]; fin = lambda n: 16 * round(n / 16); ctx = carte.contexte(); vraie = ctx is not None and "llvmpipe" not in ctx.info["GL_RENDERER"]
    if ctx: ctx.release()
    if not vraie: g, c, F = depart(cle)
    else:
        g, c, F = mene(cle, 60 * v["formation"]); lu = {k: np.frombuffer(getattr(g, k).read(), np.float32) for k in ("etat", "surf", "profils")}; niv0 = np.frombuffer(g.niv.read(), np.float32); taille = g.phi.size // 4; g.ctx.release()
        for k, a in lu.items(): setattr(g, k, Tampon(a))
        g.niv, g.phi, v = Tampon(niv0), Tampon(reserve=4 * taille), {**v, "formation": 0, "decale": 0}
    pose(cle, cle, g, c, F, v)
    for part in (125, 150, 200):                                  # des mailles plus fines pour le meme nuage, que le jeu peut prendre en route : il en reprend l'etat, seuls les profils sont ecrits
        a, b, _ = depart(cle, couches=8, RESOLUTION=fin(g.n * part / 100), HAUTEUR=c["HAUTEUR"])      # le meme plafond, a une demi-tranche pres
        if a.n**2 * a.nz <= 8e6: a.etat.a = a.etat.a[:1]; pose(f"{cle}.{part}", cle, a, b, F, v)      # au-dela, une carte de 8 Go ne suit plus


def pose(nom, cle, g, c, F, v):
    """Ecrit une Carte dans Nuages/Donnees. Un etat d'une seule valeur : rien que les mailles."""
    u, n, nz = g.u, g.n, g.nz; plein = g.etat.a.size > 1; mer = c["MER"] is not None; vent = np.abs(g.etat.a[:3 * g.N]).reshape(3 if plein else 1, -1)
    r = dict({k: u[k] for k in ("dx", "t00", "force", "seuil", "echelle", "Tmer")}, corio=2 * 7.292e-5 * np.sin(np.radians(c["LATITUDE"])) * c["ECHELLE"] if mer else 0., vmax=vent.sum(0).max(), Fx=F[0], Fy=F[1], base=plancher(c), rayon_haut=u["rayon"][0], rayon_bas=u["rayon"][1], rappel=u["rappel"], eclairs=0. if c["SONDAGE"] else 1., couvert=.25, etire=c["ETIRE"], etire_z=c["ETIRE_Z"], creux=c["CREUX"], frein=c["FREIN"], **vue(v, u["dx"], fine(c), c["LARGEUR"], plancher(c)))
    niv = np.array([[a[k] for k in ("m", "mz", "o_ici", "o_prof", "o_sol")] for a in g.niveaux], np.int32); bords = 0 if mer or not (c["VENT"] or c["CISAILLEMENT"]) else 2 if c["CISAILLEMENT"] else 1
    ecrit(nom, [0, n, nz, 2 if v.get("terre") else mer, bool(v.get("terre") or mer or c["PERTURBATION"] or c["CISAILLEMENT"]), bords, g.phi.a.size, len(niv)], r, [niv, np.array([a["h_max"] for a in g.niveaux]), decale(g.etat.a, (7, nz, n, n), v) if plein else g.etat.a, g.profils.a, g.niv.a, decale(g.surf.a, (7, n, n), v)])


def prudent(cle):
    """Une scene personnelle qui ne se calcule plus ne doit pas empecher l'installation."""
    try: exporte_simulee(cle)
    except (Exception, SystemExit) as e: print(f"Scene personnelle ignoree : {cle} ({e})")


def exporte_tout():
    """Toutes les scenes, le bruit et la liste du menu. Ne refait que ce qui a change."""
    sources = [os.path.join(d, f) for d in (ICI, os.path.dirname(ICI)) for f in ("exporte.py", "catalogue.py", "nuage.py", "nuage.c", "carte.py", "nuage.comp") if os.path.isfile(os.path.join(d, f))]; marque = os.path.join(DONNEES, "version.txt")
    version = hashlib.sha1(b"".join(open(f, "rb").read() for f in sources)).hexdigest(); import atelier; miennes = atelier.lit(); cles = [*SIMULEES]; version += os.environ.get("FINESSE", "")
    fini = lambda: (atelier.scenes(DONNEES, [k for k in miennes if os.path.isfile(os.path.join(DONNEES, k + ".bin"))]), atelier.decrit(DONNEES, [k for k in cles if os.path.isfile(os.path.join(DONNEES, k + ".bin"))]))
    if os.path.isfile(marque) and open(marque).read() == version and all(os.path.isfile(os.path.join(DONNEES, k + ".bin")) for k in cles if k not in miennes): [prudent(k) for k in miennes if not os.path.isfile(os.path.join(DONNEES, k + ".bin"))]; fini(); return print("Scenes deja pretes.")
    b = bruit3d().astype(np.float32) / 255; b[..., 3] = domes(); os.makedirs(DONNEES, exist_ok=True); [os.remove(f) for f in glob.glob(DONNEES + "/*.bin")]; np.pad(b, ((0, 1),) * 3 + ((0, 0),), mode="wrap").astype(np.float32).tofile(os.path.join(DONNEES, "bruit.raw"))
    [exporte_simulee(k) if k not in miennes else prudent(k) for k in cles]
    with open(os.path.join(DONNEES, "scenes.txt"), "w", encoding="utf-8-sig") as f: f.writelines(f"{k}|{g}|{SIMULEES[k][0]}|{SIMULEES[k][1]}\n" for g, d in (("Cumulus et orages", [k for k in SIMULEES if k not in COUCHES and k not in miennes]), ("Couches et voiles", COUCHES)) for k in d)
    fini(); open(marque, "w").write(version)


def verifie():
    """Tornade aux mailles inegales dans les trois directions : l'eau se conserve, et la baisse de pression fait bien descendre le nuage."""
    bas = []
    for creux in (0, 1):
        g, c, F = depart("tornade", type("Vraie", (carte.Carte,), {}), RESOLUTION=48, CREUX=creux, PERTURBATION=30, HUMIDITE_SOL=90); rho = np.frombuffer(g.profils.read(), np.float32).reshape(-1, g.nz + 2)[0, 1:-1]; aire = np.outer(g.largeurs, g.largeurs); z = (np.cumsum(g.epais) - .5 * g.epais) * g.dx
        eau = lambda: float((np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n)[4:].sum(0, dtype=np.float64) * (rho * g.epais)[:, None, None] * aire).sum() * g.dx)
        a = eau(); forme("tornade", g, c, F, 300); p = g.comptes(); perte = abs(eau() - a - p[2] - 300 * float((np.frombuffer(g.surf.read(), np.float32).reshape(7, g.n, g.n)[1] * aire).sum()) + p[0]) / a
        ql = np.frombuffer(g.eau.read(4 * g.N), np.float32).reshape(g.nz, g.n, g.n); bas.append(z[(ql > 2e-5).any((1, 2))].min()); print(f"creux {creux} : eau perdue {perte:.0e}, nuage le plus bas a {bas[-1]:.0f} m"); assert perte < 1e-4
    assert bas[1] < bas[0], "la baisse de pression devrait faire descendre le nuage"
    # Un stratocumulus sans chaleur du sol : l'eau se conserve malgre l'air qui se renouvelle, et le froid de son sommet le brasse
    brasse = []
    for rayon in ((0, 0), (60, 20)):
        g, c, F = depart("stratocumulus", type("Vraie", (carte.Carte,), {}), RESOLUTION=48, LARGEUR=2400, CHALEUR_SOL=0, EVAPORATION_SOL=0, RAYONNEMENT=rayon); rho = np.frombuffer(g.profils.read(), np.float32).reshape(-1, g.nz + 2)[0, 1:-1]
        etat = lambda: np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n); eau = lambda: float((etat()[4:].sum(0, dtype=np.float64) * rho[:, None, None]).sum() * g.dx)
        a = eau(); forme("stratocumulus", g, c, F, 1200); p = g.comptes(); perte = abs(eau() - a - p[2] + p[0]) / a; brasse.append(float(etat()[2].std())); print(f"stratocumulus, rayonnement {rayon} W/m2 : eau perdue {perte:.0e}, brassage {brasse[-1]:.2f} m/s"); assert perte < 1e-4
    assert brasse[1] > 1.4 * brasse[0], "le rayonnement devrait brasser la couche"
    # Un cyclone : la basse pression fait evaporer davantage la mer, et l'eau se conserve
    mer = []
    for creux in (0, 1):
        g, c, F = depart("cyclone", type("Vraie", (carte.Carte,), {}), RESOLUTION=48, CREUX=creux, ETIRE_Z=0); aire = np.outer(g.largeurs, g.largeurs); masse = (np.frombuffer(g.profils.read(), np.float32).reshape(-1, g.nz + 2)[0, 1:-1] * g.epais)[:, None, None] * aire * g.dx; eau = lambda: float((np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n)[4:].sum(0, dtype=np.float64) * masse).sum())
        a = eau(); forme("cyclone", g, c, F, 1800); p = g.comptes(); mer.append(p[3]); perte = abs(eau() - a - p[2] - p[3] + p[0]) / a; print(f"cyclone, creux {creux} : la mer donne {p[3] / aire.sum():.2f} kg/m2 en une demi-heure, eau perdue {perte:.0e}, vent max {np.abs(np.frombuffer(g.etat.read(), np.float32)[:2 * g.N]).max():.0f} m/s"); assert perte < 1e-4
    assert mer[1] > mer[0], "un cyclone creux devrait pomper davantage la mer"
    # Changer de finesse en plein cyclone : la premiere pression, enorme, ne doit pas faire diverger les echanges avec la mer
    garde = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n).copy(), np.frombuffer(g.profils.read(), np.float32).copy(), g.largeurs, g.epais, g.dx; b, c, F = depart("cyclone", type("Vraie", (carte.Carte,), {}), RESOLUTION=80, CREUX=1, ETIRE_Z=0); resserre(garde, b, np.zeros(2)); forme("cyclone", b, c, F, 120)
    # L'air de la supercellule est celui de Weisman et Klemp : humide a 2 km, sec en haut. Sinon la pluie laisse un air froid trop sec, et la base monte au lieu de s'abaisser en nuage-mur
    g, c, F = depart("supercellule", RESOLUTION=96); P = np.asarray(g.profils.a, np.float32).reshape(-1, g.nz + 2)[:, 1:-1]; z = (np.cumsum(g.epais) - .5 * g.epais) * g.dx; T = (P[9] + g.u["t00"]) * P[3]; hr = np.interp((2000, 5000, 11000), z, P[10] / nuage.qsat(T, 1e5 * P[3]**3.5)); print("supercellule : humidite a 2, 5 et 11 km :", *(f"{100 * x:.0f} %" for x in hr)); assert hr[0] > .85 and .65 < hr[1] < .85 and hr[2] < .4
    # Le pas de temps : trop long, la stratosphere d'une supercellule s'emballe en trois minutes, partout ou le vent est le plus fort. Simu.h prend le meme
    assert "FMath::Min(1.2f * Dx" in open(os.path.join(ICI, "Nuages/Source/Nuages/Simu.h"), encoding="utf-8").read(); g, c, F = depart("supercellule", type("Vraie", (carte.Carte,), {}), RESOLUTION=96); th = lambda: np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n)[3]; a = th().mean((1, 2)); forme("supercellule", g, c, F, 200); ecart = abs(th() - a[:, None, None])[-g.nz // 4:].max(); print(f"supercellule : l'air du haut a bouge de {ecart:.2f} K en 200 s"); assert ecart < 1
    # Bac a sable : un relief et un lac poses en plein vol, une depression a cote. Rien ne souffle dans la roche, la depression aspire l'air au sol et le fait monter, l'eau reste plus fraiche que la terre
    g, c, F = depart("bac", type("Vraie", (carte.Carte,), {}), RESOLUTION=64, VENT=3); n, x = g.n, (np.arange(g.n) + .5 - g.n / 2) * g.dx; X, Y = np.meshgrid(x, x); r = np.hypot(X + 5000, Y); lac = np.hypot(X - 5000, Y + 5000) < 2000; h = 2000 * np.exp(-((X - 5000)**2 + (Y - 4000)**2) / 2000**2)
    F = forme("bac", g, c, F, 300); g.pose([(2, -5000, 0, 3000, 3000, 0, -3, 1500)]); g.modele(h, lac, 0 * X, g.u["t00"] - .0065 * h - 3. * lac); forme("bac", g, c, F, 1500, debut=300)
    e = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, n, n); T = np.frombuffer(g.surf.read(), np.float32).reshape(7, n, n)[3]; roche = np.arange(g.nz)[:, None, None] < np.round(h / g.dx); dans, w = abs(e[:3, roche]).max(), e[2, int(1500 / g.dx)][r < 1500].mean(); aspire = -((e[0, 0] * (X + 5000) + e[1, 0] * Y) / r)[(r > 1500) & (r < 2500)].mean(); frais = T[~lac & (h < 100)].mean() - T[lac].mean()
    print(f"bac a sable : {dans:.0e} m/s dans la roche, la depression aspire a {aspire:.1f} m/s et souleve a {w:.1f} m/s, lac {frais:.1f} K plus frais"); assert roche.any() and dans < 1e-3 and aspire > .5 and w > .5 and frais > 2; print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: verifie()
    elif len(sys.argv) > 1: [exporte_simulee(k) for k in sys.argv[1:]]
    else: exporte_tout()
