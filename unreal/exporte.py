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
    """large, bas : largeur du domaine et altitude de son plancher ; une couche se repete jusqu'a passer sous l'horizon de la Terre ronde, a 3,6 km fois la racine de son altitude, et 90 km au moins."""
    v = {**COMMUN, **v}; (cx, cy, cz), (cap, site), (haut, azimut) = v["camera"], v["regard"], v["soleil"]
    tuiles = v["tuiles"] or 2 * int(np.ceil(max(90000, 3570 * bas**.5) / max(large, 1))) + 1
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


def forme(cle, g, c, F, fin, chaque=lambda dt: None, debut=0., suivi=None):
    """Mene une scene simulee jusqu'a l'instant fin (s) sur la carte graphique, comme nuage.py. Rend la vitesse du repere, qui suit l'orage."""
    v = SIMULEES[cle][4]; mer = c["MER"] is not None; bords = 0 if mer or not (c["VENT"] or c["CISAILLEMENT"]) else 2 if c["CISAILLEMENT"] else 1
    for b, dims in ((g.etat, (7, g.nz, g.n, g.n)), (g.surf, (7, g.n, g.n))) if debut == 0 else (): b.write(decale(np.frombuffer(b.read(), np.float32), dims, v).tobytes())
    X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; lieu, quand, F, t = np.zeros(2), debut, np.array(F), debut; s = v.get("suivi", COMMUN["suivi"]) if suivi is None else suivi; k = int(np.searchsorted(np.cumsum(g.epais) * g.dx, s))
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


def resserre(a, b, F, ou=(0., 0.)):
    """Copie dans la Carte b, aux mailles plus fines, l'etat releve sur une autre : a = (etat, profils, largeurs, epais, dx). F : vitesse du repere atteinte, comptee depuis celle de depart de b. ou : point de l'ancienne grille qui devient le centre (m)."""
    s, prof, l, e, dx = a; g = b; nz0 = len(e); g.decale(F); P = lambda x, nz, k: x.reshape(-1, nz + 2)[k, 1:-1][:, None, None]; neuf = np.empty((7, g.nz, g.n, g.n), np.float32)
    def poids(l, dx, large, face, tourne, pas=0.):                       # ou tombe chaque point de la grille fine : maille de gauche, et part de celle de droite
        x = np.cumsum(large[0]) * large[1] - large[0] * large[1] * (1. if face else .5) + pas; y = np.cumsum(l) * dx - l * dx * (1. if face else .5); D = (l * dx).sum()
        if tourne: y = np.concatenate([[y[-1] - D], y, [y[0] + D]])
        i = np.clip(np.searchsorted(y, x) - 1, 0, len(y) - 2); w = np.clip((x - y[i]) / (y[i + 1] - y[i]), 0, 1).astype(np.float32); return ((i - 1) % len(l), i % len(l), w) if tourne else (i, i + 1, w)
    for f in range(7):
        x = s[f] - P(prof, nz0, 9 if f == 3 else 10) if f in (3, 4) else s[f]
        for axe, (i, j, w) in enumerate((poids(e, dx, (g.epais, g.dx), f == 2, False), poids(l, dx, (g.largeurs, g.dx), f == 1, True, ou[1]), poids(l, dx, (g.largeurs, g.dx), f == 0, True, ou[0]))): w = w.reshape([-1 if m == axe else 1 for m in range(3)]); x = np.take(x, i, axe) * (1 - w) + np.take(x, j, axe) * w
        neuf[f] = x + P(np.frombuffer(g.profils.read(), np.float32), g.nz, 9 if f == 3 else 10) if f in (3, 4) else x
    g.etat.write(neuf)


def tourbillon(g, rayon):
    """Le plus fort tourbillon vers 150 m du sol, sous une ascendance et hors de la pluie, a moins de rayon du centre : rotation (1/s), ascendance a 400 m (m/s), lieu (m), et altitude du nuage le plus bas a 500 m autour."""
    X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; z = (np.cumsum(g.epais) - .5 * g.epais) * g.dx; bas, haut, t = *np.searchsorted(z, (150, 400)), g.n**2; moyenne = lambda a: sum(np.roll(a, (i, j), (0, 1)) for i in (-1, 0, 1) for j in (-1, 0, 1)) / 9
    a, b, _ = g.tranche(bas); w = moyenne(g.tranche(haut)[2]); pluie = sum(np.frombuffer(g.etat.read(4 * t, offset=4 * (f * g.N + bas * t)), np.float32) for f in (5, 6)).reshape(g.n, g.n); r = np.where((np.maximum(abs(X)[None], abs(X)[:, None]) > rayon) | (w < 3) | (moyenne(pluie) > 1.5e-3), 0, moyenne(np.gradient(b, X, axis=1) - np.gradient(a, X, axis=0))); y, x = np.unravel_index(r.argmax(), r.shape)
    nu = (np.frombuffer(g.eau.read(4 * haut * 3 * t), np.float32).reshape(-1, t)[:, (np.hypot(X[None] - X[x], X[:, None] - X[y]) < 500).ravel()] > 5e-5).any(1); return r[y, x], w[y, x], (X[x], X[y]), z[nu.argmax()] if nu.any() else z[-1]


def guette(cle, c0, fin):
    """Laisse vivre l'orage entier sur des mailles larges et releve l'air chaque fois qu'un tourbillon descend pres du sol : la ou une tornade peut naitre et se voir. Rend les cinq meilleures occasions, pour resserre()."""
    g, c, F0 = depart(cle, type("Vraie", (carte.Carte,), {}), **c0); t, garde = [0., 0.], []
    def releve(force, ou): garde.append((force, (np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n).copy(), np.frombuffer(g.profils.read(), np.float32).copy(), g.largeurs, g.epais, g.dx), np.array(g.repere) - np.array(F0), ou, t[0]))
    def chaque(dt):
        t[0] += dt
        if t[0] < 1500 or t[0] - t[1] < 30 or garde and t[0] - garde[-1][-1] < 180: return
        t[1] = t[0]; r, w, ou, _ = tourbillon(g, 8e3)
        if r > .055 and w > 5: releve(r * min(w, 10), ou)
    forme(cle, g, c, F0, fin, chaque, suivi=2500)
    if not garde: releve(0, (0., 0.))
    g.ctx.release(); return [o[1:] for o in sorted(garde, key=lambda o: -o[0])[:5]]


def chasse(cle, fin, modifs, suivi):
    """Comme un chasseur de tornades : resserre les mailles sur chaque occasion pendant trois minutes, garde la plus forte dont le nuage descend le plus bas, et s'arrete 40 s avant qu'elle culmine."""
    Vraie = type("Vraie", (carte.Carte,), {}); notes = []
    def reprend(a, dF, ou, tot, duree, voir): g, c, F = depart(cle, Vraie, **modifs); resserre(a, g, dF, ou); return g, c, forme(cle, g, c, np.array(F) + dF, tot + duree, voir(g, c), tot)
    occasions = guette(cle, {**SIMULEES[cle][4]["guette"], **{k: x for k, x in modifs.items() if k == "RESOLUTION"}}, fin)
    for o in occasions:
        vu = [0., 0., (-1., 45., 0., 0.)]
        def voir(g, c):
            def chaque(dt):
                vu[0] += dt
                if vu[0] < 40 or vu[0] - vu[1] < 10: return
                vu[1] = vu[0]; r, _, _, base = tourbillon(g, 2500); vu[2] = max(vu[2], (r / (1 + base / 200), vu[0], r, base))
            return chaque
        reprend(*o, 180, voir)[0].ctx.release(); notes.append(vu[2]); print(f"{cle} : tourbillon a {o[-1] / 60:.0f} min, rotation {vu[2][2]:.2f} /s, nuage a {vu[2][3]:.0f} m du sol au bout de {vu[2][1]:.0f} s", flush=True)
    k = max(range(len(notes)), key=notes.__getitem__); return reprend(*occasions[k], max(notes[k][1] - 40, 45), suivi)


def mene(cle, fin, suivi=lambda g, c: (lambda dt: None), **modifs):
    """La scene formee jusqu'a fin (s). Avec une ebauche, le nuage nait sur des mailles 1,5 fois plus larges, resserrees ensuite : bien plus rapide, et le tourbillon d'une tornade s'y noue mieux. suivi : ce qu'il faut faire a chaque pas de la grille fine."""
    global PRET; PRET = max(fin, 1.); v = {**COMMUN, **SIMULEES[cle][4]}; Vraie = type("Vraie", (carte.Carte,), {}); tot = min(60. * v["ebauche"], fin); n = depart(cle, **modifs)[0].n
    if v["guette"]: return chasse(cle, fin, modifs, suivi)
    if tot > 0:
        g, c, F0 = depart(cle, Vraie, **{**modifs, "RESOLUTION": 16 * round(n / 24)}); F = forme(cle, g, c, F0, tot); garde = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n).copy(), np.frombuffer(g.profils.read(), np.float32).copy(), g.largeurs, g.epais, g.dx; dF = F - np.array(F0); g.ctx.release()
    g, c, F = depart(cle, Vraie, **modifs)
    if tot > 0: resserre(garde, g, dF); F = np.array(F) + dF
    return g, c, forme(cle, g, c, F, fin, suivi(g, c), tot)


def lointain(cle, modele=carte.Carte, **modifs):
    """L'horizon lointain d'un orage : le meme air, sur 120 km et des mailles de 600 m, plus fines que celles des modeles de prevision. Le jeu le repete autour du domaine. Les memes bulles d'air chaud qu'au milieu y declenchent des orages, au hasard ; ce qu'elles deviennent, l'air en decide. Rend la Carte, les reglages, le vent du repere et la vue, ou rien si la scene n'est pas un orage."""
    v = {**COMMUN, **SIMULEES[cle][4]}; bulle = depart(cle)[1]["BULLE"]
    if not bulle or v["tuiles"] != 1 or v.get("terre"): return None
    g, c, F = depart(cle, modele, couches=8, **{**dict(RESOLUTION=192, LARGEUR=120000, HAUTEUR=5000 * np.ceil(depart(cle)[1]["HAUTEUR"] / 5000), ETIRE=0, ETIRE_Z=0, BULLE=0), **modifs}); H = np.random.default_rng(zlib.crc32(cle.encode())); X = (np.arange(g.n) + .5 - .5 * g.n) * g.dx; z = (np.arange(g.nz) + .5) * g.dx; D = g.n * g.dx; s = np.array(g.etat.a if hasattr(g.etat, "a") else np.frombuffer(g.etat.read(), np.float32)).reshape(7, g.nz, g.n, g.n)
    tour = lambda a: (a + .5 * D) % D - .5 * D; chaud = np.zeros_like(s[3]); tache = np.zeros((g.n, g.n))
    for ecart, petit, gros in ((60e3, 5000, 8000), (18e3, 1800, 4000)):      # quelques grosses, qui font les orages, et beaucoup de petites, qui font les nuages autour
        for x, y in H.uniform(-.5 * D, .5 * D, (round((D / ecart)**2), 2)): tache = np.maximum(tache, np.exp(-(tour(X - x)**2 + tour(X[:, None] - y)**2) / gros**2)); chaud = np.maximum(chaud, bulle * H.uniform(.5, 1.2) * np.cos(np.pi / 2 * np.minimum(np.sqrt((tour(X - x)**2 + tour(X[:, None] - y)**2) / H.uniform(petit, gros)**2 + ((z[:, None, None] - 1400) / 1400)**2), 1))**2)      # la bulle de nuage.py
    # Sous chaque bulle le sol chauffe plus, comme la tache de nuage.py au milieu : les orages se relaient au lieu de mourir ensemble
    s[3] += chaud; b = np.array(g.surf.a if hasattr(g.surf, "a") else np.frombuffer(g.surf.read(), np.float32)).reshape(7, g.n, g.n); b[:2] *= (.3 + .7 * tache) / (.3 + .7 * np.exp(-(X**2 + X[:, None]**2) / c["RAYON_CHAUD"]**2))
    for t, x in ((g.etat, s), (g.surf, b)):
        if hasattr(t, "a"): t.a = x.ravel().astype(np.float32)
        else: t.write(x.astype(np.float32).tobytes())
    return g, c, F, {**v, "tuiles": 3, "relief": 1., "vapeur": max(v["vapeur"], .15), "bourgeons": 1.4, "suivi": 0, "pose": 0, "decale": 0}


def poste(g):
    """D'ou regarder le tourbillon : a 2,2 km, du cote ou le moins de pluie le cache. Rend camera et regard, dans le repere d'Unreal ou y s'inverse."""
    _, _, (x, y), _ = tourbillon(g, 2500); X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; k = int(np.searchsorted(np.cumsum(g.epais) * g.dx, 150)); t = g.n**2; pluie = sum(np.frombuffer(g.etat.read(4 * t, offset=4 * (f * g.N + k * t)), np.float32) for f in (5, 6)).reshape(g.n, g.n)
    def cache(cap): c, s = np.cos(np.radians(cap)), np.sin(np.radians(cap)); d = np.linspace(200, 2200, 40); return pluie[np.abs(X[:, None] - (y + d * s)).argmin(0), np.abs(X[:, None] - (x - d * c)).argmin(0)].sum()
    cap = min(range(0, 360, 15), key=cache); c, s = np.cos(np.radians(cap)), np.sin(np.radians(cap)); return dict(camera=(x - 2200 * c, -y - 2200 * s, 30), regard=(cap, 11))


def exporte_simulee(cle):
    """Avec une vraie carte graphique, le nuage est forme d'avance : la scene s'ouvre toute prete. Sinon Unreal le forme au lancement."""
    v = SIMULEES[cle][4]; fin = lambda n: 16 * round(n / 16); ctx = carte.contexte(); vraie = ctx is not None and "llvmpipe" not in ctx.info["GL_RENDERER"]
    if ctx: ctx.release()
    if not vraie: g, c, F = depart(cle)
    else:
        g, c, F = mene(cle, 60 * v["formation"]); v = {**v, **poste(g)} if v.get("guette") else v; fige(g); v = {**v, "formation": 0, "decale": 0}
    pose(cle, cle, g, c, F, v)
    if l := lointain(cle, **({"modele": type("Vraie", (carte.Carte,), {})} if vraie else {})):
        g2, c2, F2, v2 = l
        if vraie: forme(cle, g2, c2, F2, 60 * v2["formation"], suivi=0); fige(g2); v2["formation"] = 0
        pose(cle + ".loin", cle, g2, c2, F2, v2, False)
    for part in (125, 150, 200):                                  # des mailles plus fines pour le meme nuage, que le jeu peut prendre en route : il en reprend l'etat, seuls les profils sont ecrits
        a, b, _ = depart(cle, couches=8, RESOLUTION=fin(g.n * part / 100), HAUTEUR=c["HAUTEUR"])      # le meme plafond, a une demi-tranche pres
        if a.n**2 * a.nz <= 8e6: a.etat.a = a.etat.a[:1]; pose(f"{cle}.{part}", cle, a, b, F, v)      # au-dela, une carte de 8 Go ne suit plus


def fige(g):
    """Ramene une Carte sur le processeur et libere la carte graphique."""
    lu = {k: np.frombuffer(getattr(g, k).read(), np.float32) for k in ("etat", "surf", "profils", "niv")}; taille = g.phi.size // 4; g.ctx.release()
    for k, a in lu.items(): setattr(g, k, Tampon(a))
    g.phi = Tampon(reserve=4 * taille)


def pose(nom, cle, g, c, F, v, fin=None):
    """Ecrit une Carte dans Nuages/Donnees. Un etat d'une seule valeur : rien que les mailles."""
    u, n, nz = g.u, g.n, g.nz; plein = g.etat.a.size > 1; mer = c["MER"] is not None; vent = np.abs(g.etat.a[:3 * g.N]).reshape(3 if plein else 1, -1)
    r = dict({k: u[k] for k in ("dx", "t00", "force", "seuil", "echelle", "Tmer")}, corio=2 * 7.292e-5 * np.sin(np.radians(c["LATITUDE"])) * c["ECHELLE"] if mer else 0., vmax=vent.sum(0).max(), Fx=F[0], Fy=F[1], base=plancher(c), rayon_haut=u["rayon"][0], rayon_bas=u["rayon"][1], rappel=u["rappel"], eclairs=0. if c["SONDAGE"] else 1., couvert=.25, etire=c["ETIRE"], etire_z=c["ETIRE_Z"], creux=c["CREUX"], frein=c["FREIN"], **vue(v, u["dx"], fine(c) if fin is None else fin, c["LARGEUR"], plancher(c)))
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
    # La supercellule a tornade : le vent mesure sous les vraies (Coffer et Parker 2017 : 159 et 224 m2/s2), et des mailles resserrees la ou l'on veut
    Z = np.arange(5, 16000, 10.); u, w, _ = nuage.vent_de_base(nuage.SimpleNamespace(**depart("supercellule-tornade")[1]), Z); tours = [-np.sum((u[:-1] * np.diff(w) - w[:-1] * np.diff(u))[Z[:-1] < h]) for h in (500, 1000)]; print("supercellule a tornade : enroulement du vent sur 500 m et 1 km :", *(f"{x:.0f}" for x in tours)); assert 130 < tours[0] < 190 and 180 < tours[1] < 250
    Vraie = type("Vraie", (carte.Carte,), {}); g, c, F = depart("supercellule", Vraie, RESOLUTION=64); X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; s = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n).copy(); s[3] += 5 * np.exp(-((X - 1800)**2 + (X[:, None] + 2500)**2) / 1e6); a = s, np.frombuffer(g.profils.read(), np.float32).copy(), g.largeurs, g.epais, g.dx; g.ctx.release()
    g, c, F = depart("supercellule-tornade", Vraie, RESOLUTION=64); resserre(a, g, 0 * np.array(F), (1800, -2500)); th = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n)[3, 2]; o = np.unravel_index(th.argmax(), th.shape); print("resserre : le point vise tombe a la maille", o, "sur 64"); assert abs(o[0] - 31.5) < 3 and abs(o[1] - 31.5) < 3; g.ctx.release()
    # La camera devant une tornade : un tourbillon pose dans l'air calme, de la pluie a l'est ; on le regarde de l'ouest, a 2,2 km
    g, c, F = depart("averse", type("Vraie", (carte.Carte,), {}), RESOLUTION=96); X = (np.cumsum(g.largeurs) - .5 * g.largeurs - .5 * g.largeurs.sum()) * g.dx; e = np.zeros((7, g.nz, g.n, g.n), np.float32); x0, y0 = X[52], X[44]; r = np.maximum(np.hypot(X[None] - x0, X[:, None] - y0), 1); tour = 20 / 300 * np.exp(.5 - .5 * (r / 300)**2); e[0], e[1], e[2], e[5] = -tour * (X[:, None] - y0), tour * (X[None] - x0), 8, 2e-3 * (X[None] > x0 + 400); g.etat.write(e); q = poste(g); (a, b, _), (cap, _) = q["camera"], q["regard"]; vise = (x0 - a) * np.cos(np.radians(cap)) + (-y0 - b) * np.sin(np.radians(cap)); print(f"camera a {np.hypot(a - x0, b + y0):.0f} m du tourbillon, visee juste a {np.degrees(np.arccos(vise / np.hypot(a - x0, b + y0))):.0f} degres"); assert vise > 1900 and a < x0; g.ctx.release()
    # L'horizon lointain part du meme air que l'orage, a l'epaisseur des couches pres ; une couche, qui se repete, n'en a pas besoin
    def air(g): P = np.asarray(g.profils.a, np.float32).reshape(-1, g.nz + 2)[:, 1:-1]; z = (np.cumsum(g.epais) - .5 * g.epais) * g.dx; return [np.interp((2000, 4000, 7000), z, P[k]) for k in (9, 10)]
    a, l = depart("orage")[0], lointain("orage"); e = [x - y for x, y in zip(air(a), air(l[0]))]; print("horizon lointain :", l[0].n, "mailles de", round(l[0].dx), "m, ecart de", *np.round(e[0], 1), "K et", *np.round(1e3 * e[1], 1), "g/kg avec l'air de l'orage"); assert l[0].n * l[0].dx > 1e5 and abs(e[0]).max() < 1 and abs(e[1]).max() < 1e-3 and lointain("cumulus") is None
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
