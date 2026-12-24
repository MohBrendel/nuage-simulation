"""Les phenomenes electriques, un par fonction. Chacun remplit un Eclair (visite.py) : trace, couleur, rythme, lueurs diffuses.
Tailles et altitudes en haute atmosphere : Farges et Blanc 2016, Soula 2010, Lin 2026, van der Velde 2010. Boule : temoignages (Abrahamson 2000)."""
import numpy as np

NOMS = {   # cle : (nom affiche, camera : 0 ordinaire, 1 tres loin, 2 au ras du sol)
    "naturel": ("Mélange naturel", 0), "intranuage": ("Dans le nuage", 0), "internuage": ("De nuage à nuage", 0), "air": ("Du nuage vers l'air", 0),
    "sol": ("Vers le sol, négatif", 0), "positif": ("Vers le sol, positif", 0), "ascendant": ("Du sommet vers le nuage", 0), "araignee": ("Araignée, sous l'enclume", 0),
    "ciel_bleu": ("Coup de foudre par ciel bleu", 0), "chapelet": ("Foudre en chapelet", 0), "nappe": ("Éclair en nappe", 0), "chaleur": ("Éclair de chaleur, lointain", 1),
    "volcanique": ("Éclairs de panache", 0), "boule": ("Foudre en boule", 2), "saint_elme": ("Feu de Saint-Elme", 2),
    "farfadet": ("Farfadets", 1), "halo": ("Halo", 1), "elfe": ("Elfe", 1), "jet_bleu": ("Jet bleu", 1), "jet_geant": ("Jet géant", 1),
}
BLANC = (.72, .82, 1.)


def tire(a, sol):
    """Le melange d'un orage ordinaire. Un coup au sol sur dix est positif."""
    if a.random() < sol: return "positif" if a.random() < .1 else "sol"
    return str(a.choice(["intranuage", "nappe", "air", "araignee"], p=[.62, .2, .1, .08]))


def lueur(e, p, large, haut, couleur): e.lueurs.append([*p, large, *couleur, haut])


def sommet(e):
    """Point le plus haut du nuage le plus gros."""
    r = e.r; m = r.b.max(0); b = np.where(r.b > .15 * r.b.max(), r.b, 0); k = int(np.flatnonzero(b.any((1, 2)))[-1]); j, i = np.unravel_index(b[max(k - 2, 0):k + 1].sum(0).argmax(), m.shape)
    return np.array([(i + .5) * r.dx - r.boite[0] / 2, (j + .5) * r.dx - r.boite[1] / 2, (k + .5) * r.dx])


def base(e): return (int(np.flatnonzero((e.r.b > .05 * e.r.b.max()).any((1, 2)))[0]) + .5) * e.r.dx


def compose(e, genre, depart):
    a, r, L = e.a, e.r, e.r.boite[0]; rien = np.zeros(3); u = a.normal(size=3) * [1, 1, .3]; u /= np.linalg.norm(u)
    def au_sol(p, ecart, force=1., niveau=0): v = np.array([*(p[:2] + a.normal(0, ecart, 2)), 0.]); v[2] = r.altitude(v); e.branche(p, v, force, niveau); return v
    def dedans(nb, force, longueur=(1000, 3500)):
        for _ in range(nb): d = a.normal(size=3) * [1, 1, .45]; e.branche(depart, depart + d / np.linalg.norm(d) * a.uniform(*longueur), force, 1, True)
    if genre == "intranuage": dedans(5, .8)
    elif genre == "nappe": dedans(6, .8); e.cache = True                         # le canal reste cache : seul le nuage s'illumine
    elif genre == "chaleur": dedans(6, .9); e.cache = e.muet = True
    elif genre == "sol": au_sol(depart, .25 * depart[2]); dedans(2, .5)
    elif genre == "positif":                                                      # part de haut, peu ramifie, une seule decharge, plus forte et qui dure
        p = sommet(e) * [1, 1, .85] + [*(u[:2] * .18 * L), 0]; au_sol(p, .1 * p[2], 1.7, 3); dedans(3, .6); e.coups, e.forces, e.tenue = np.array([0.]), np.array([1.5]), .16
    elif genre == "ciel_bleu":                                                    # sort par le flanc, file loin a l'horizontale, puis tombe
        o = u[:2] / np.linalg.norm(u[:2]); p = np.array([*(depart[:2] + o * .42 * L), depart[2] * .8]); e.branche(depart, p, 1., 2); au_sol(np.array(e.seg[-1][3:6]) if e.seg else p, 500, 1., 1)
    elif genre == "air":
        o = u[:2] / np.linalg.norm(u[:2])
        for _ in range(3): e.branche(depart, np.array([*(depart[:2] + (o + a.normal(0, .35, 2)) * L * a.uniform(.25, .4)), depart[2] * a.uniform(.45, 1.)]), .8, 1)
    elif genre == "internuage":                                                   # rejoint une autre masse nuageuse, ou la plus eloignee
        k, j, i = np.nonzero(r.b > .2 * r.b.max()); p = (np.stack([i, j, k], 1) + .5) * r.dx - [L / 2, L / 2, 0]; d = np.hypot(*(p - depart)[:, :2].T); p = p[a.choice(np.flatnonzero(d >= .8 * d.max()))]; e.branche(depart, p, 1., 1); dedans(2, .5)
    elif genre == "ascendant":                                                    # part d'une cime et se ramifie vers le haut
        m = len(r.h); z = r.h[m * 3 // 8:m * 5 // 8, m * 3 // 8:m * 5 // 8]; j, i = np.unravel_index(z.argmax(), z.shape); q = np.array([(i + m * 3 // 8 + .5) / m * r.etendue - r.etendue / 2, (j + m * 3 // 8 + .5) / m * r.etendue - r.etendue / 2, z.max() + 5]); h = max(base(e), q[2] + 800)
        if z.max() < 50: q = np.array([*depart[:2], 30.])                         # plaine : une tour sous l'orage
        for _ in range(3): e.branche(q, np.array([*(q[:2] + a.normal(0, .35 * (h - q[2]), 2)), h + a.uniform(0, 600)]), 1., 1)
        e.montee = .12
    elif genre == "araignee":                                                     # rampe sous l'enclume, sur des kilometres
        s = sommet(e); z = .74 * s[2] if s[2] > 7000 else base(e) - 60; p = np.array([depart[0], depart[1], z]); t = a.uniform(0, 6.28)
        for k in range(7): o = t + k * .9 + a.normal(0, .2); q = p + [np.cos(o) * L * a.uniform(.25, .45), np.sin(o) * L * a.uniform(.25, .45), a.normal(0, 150)]; e.branche(p, q, .55, 0)
        e.montee, e.tenue = .45, .35; e.coups, e.forces = np.array([0., .25, .5]), np.array([.7, .6, .7])
    elif genre == "chapelet": au_sol(depart, .2 * depart[2], 1.2, 2); e.coups, e.forces, e.tenue, e.perle = np.array([0.]), np.array([1.3]), .45, .12
    elif genre == "volcanique":
        m = np.argwhere(r.b[:max(4, int(base(e) / r.dx) + 14)] > 0)
        for q in m[a.integers(len(m), size=7)]: p = (q[::-1] + .5) * r.dx - [L / 2, L / 2, 0]; d = a.normal(size=3); e.branche(p, p + d / np.linalg.norm(d) * a.uniform(300, 1100), .7, 1)
        e.couleur = (.85, .75, 1.)
    elif genre == "boule":                                                        # 30 cm, au ras du sol, a la vitesse d'un pas, une dizaine de secondes
        o = np.array([*r.avant[:2], 0]); o /= np.linalg.norm(o) + 1e-9; p = np.array(r.oeil) + o * 11; p[2] = max(r.altitude(p) + 1.2, p[2] - .6)
        lueur(e, p, .10, .10, (.42, .25, .10)); lueur(e, p, .4, .4, (.022, .010, .003)); e.vitesse = r.droite * .5; e.coups, e.forces, e.tenue, e.palier, e.muet = np.array([0.]), np.array([1.]), .5, 9., True
    elif genre == "saint_elme":                                                   # aigrettes violettes sur les pointes, tant que le champ est fort
        o = np.array(r.oeil); 
        for k in range(12):
            q = o + r.avant * [1, 1, 0] * a.uniform(10, 38) + r.droite * a.uniform(-14, 14); q[2] = r.altitude(q) + .8
            lueur(e, q + [0, 0, .5], .07, .40, (.05, .045, .16)); lueur(e, q, .4, .7, (.004, .0035, .014))
        e.coups, e.forces, e.tenue, e.palier, e.muet = np.array([0.]), np.array([1.]), .6, 7., True
    else: haute(e, genre, sommet(e))
    if not len(e.coups): e.coups = np.cumsum([0, *a.uniform(.05, .13, a.integers(1, 5))]); e.forces = a.uniform(.45, 1, len(e.coups))


def haute(e, genre, s):
    """Au-dessus de l'orage, jusqu'a 90 km. Durees reelles : 1 ms pour un elfe, 10 ms pour un farfadet. Ici elles sont etirees pour etre vues."""
    a = e.a; e.muet = e.lointain = True; e.gain = .035; e.coups, e.forces = np.array([0.]), np.array([1.]); fil = lambda pts, f: [e.seg.append([*p, *q, f]) for p, q in zip(pts[:-1], pts[1:])]
    if genre == "farfadet":
        e.couleur, e.couleur_bas, e.bornes, e.tenue = (1., .16, .12), (.35, .28, 1.), (46e3, 62e3), .14
        for _ in range(a.integers(4, 9)):
            x, y = s[:2] + a.normal(0, 13e3, 2); h = a.uniform(82e3, 90e3); lueur(e, (x, y, 77e3), 2600, 6500, (.030, .0045, .004))
            for i in range(7):                                                    # colonne, puis filaments vers le bas et panache vers le haut
                t = np.linspace(0, 1, 34)[:, None]; bas = a.uniform(42e3, 55e3); v = a.normal(0, 1, 2); fil(np.concatenate([np.array([x, y]) + v * 3300 * t**1.6 + a.normal(0, 130, (34, 2)), 73e3 + (bas - 73e3) * t], 1), 60 * a.uniform(.5, 1))
                t = np.linspace(0, 1, 20)[:, None]; fil(np.concatenate([np.array([x, y]) + v * 2600 * t + a.normal(0, 150, (20, 2)), 73e3 + (h - 73e3) * t], 1), 45 * a.uniform(.4, 1))
    elif genre == "halo": lueur(e, (*s[:2], 78e3), 34e3, 3200, (.030, .006, .007)); e.tenue = .16
    elif genre == "elfe": e.anneau = (*s[:2], 88e3, 130e3); e.tenue, e.vu = .22, .2
    else:
        geant = genre == "jet_geant"; fin = a.uniform(78e3, 90e3) if geant else a.uniform(38e3, 46e3); e.couleur, e.couleur_bas, e.bornes = ((1., .25, .4) if geant else (.25, .38, 1.)), (.25, .38, 1.), (50e3, 68e3); e.montee, e.tenue = .5, .45
        for i in range(22 if geant else 16):
            t = np.linspace(0, 1, 46)[:, None]; v = a.normal(0, 1, 2) * (.13 if not geant else .10) * (fin - s[2]); f = a.uniform(.72, 1); fil(np.concatenate([s[:2] + v * t**(1.7 if geant else 1.2) + np.cumsum(a.normal(0, 60, (46, 2)), 0), s[2] + (fin * f - s[2]) * t], 1), 38 * a.uniform(.4, 1))
        e.seg.sort(key=lambda q: q[2])
        for k in range(5): lueur(e, (*s[:2], s[2] + (fin - s[2]) * (k + .5) / 6), 900 + 900 * k, 3800, (.006, .011, .042))
