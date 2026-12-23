#!/usr/bin/env python3
"""Dessine n'importe quel nuage de l'atlas de l'OMM a partir de son nom, pour visite.py. Rien n'est simule ici : la forme suit le nom.

  python3 atlas.py Altocumulus stratiformis translucidus undulatus
  python3 atlas.py Cumulonimbus capillatus incus mamma
  python3 atlas.py Stratocumulus cumulogenitus       un cumulus qui s'etale, au fil du temps
  python3 atlas.py mammatus                          les noms courants marchent aussi
  python3 atlas.py --liste                           tous les mots possibles
Puis : python3 visite.py
"""
import json, os, sys, unicodedata
from types import SimpleNamespace
import numpy as np
from nuage import ICI, REGLAGES, montagnes, options

# base (m), epaisseur (m), couverture, bosses, taille (m), eau (g/m3), pluie ; puis maille (m) et cotes de la grille
GENRES = {
    "cirrus":        (9000,   700, .30, .10,  2000, .03, 0, 75, 192, 152), "cirrocumulus": (8000, 200, .55, .6,   170, .05, 0, 30, 128, 304),
    "cirrostratus":  (8000,   800, 1.0, .00, 20000, .007, 0, 80, 128, 120), "altocumulus":  (4000, 400, .60, .6,   500, .15, 0, 40, 160, 152),
    "altostratus":   (3500,  1500, 1.0, .10, 20000, .03, .1, 80, 128, 80), "nimbostratus": (1000, 4000, 1., .1, 20000, .40, .8, 80, 128, 88),
    "stratocumulus": (1000,   500, .80, .5,  1500,  .35, 0, 50, 160, 64),  "stratus":      (200,  400, 1.0, .05, 10000, .25, 0, 40, 128, 32),
    "cumulus":       (1200,  1200, .30, .8,   900,  .50, 0, 45, 160, 80),  "cumulonimbus": (1300, 10500, .4, 1., 5200, 1.5, 1, 100, 192, 136),
}
CODES = dict(zip(("ci", "cc", "cs", "ac", "as", "ns", "sc", "st", "cu", "cb"), GENRES))
_ = lambda s: {CODES[x] for x in s.lower().split()}
ESPECES = {
    "fibratus": _("Ci Cs"), "uncinus": _("Ci"), "spissatus": _("Ci"), "castellanus": _("Ci Cc Ac Sc"), "floccus": _("Ci Cc Ac Sc"),
    "stratiformis": _("Cc Ac Sc"), "nebulosus": _("Cs St"), "lenticularis": _("Cc Ac Sc"), "volutus": _("Ac Sc"), "fractus": _("St Cu"),
    "humilis": _("Cu"), "mediocris": _("Cu"), "congestus": _("Cu"), "calvus": _("Cb"), "capillatus": _("Cb"),
}
VARIETES = {
    "intortus": _("Ci"), "vertebratus": _("Ci"), "undulatus": _("Cc Cs Ac As Sc St"), "radiatus": _("Ci Ac As Sc Cu"), "lacunosus": _("Cc Ac Sc"),
    "duplicatus": _("Ci Cs Ac As Sc"), "translucidus": _("Ac As Sc St"), "perlucidus": _("Ac Sc"), "opacus": _("Ac As Sc St"),
}
PARTICULARITES = {
    "incus": _("Cb"), "mamma": _("Ci Cc Ac As Sc Cb"), "virga": _("Cc Ac As Ns Sc Cu Cb"), "praecipitatio": _("As Ns Sc St Cu Cb"), "arcus": _("Cu Cb"),
    "tuba": _("Cu Cb"), "murus": _("Cb"), "cauda": _("Cb"), "fluctus": _("Ci Ac Sc St Cu"), "asperitas": _("Ac Sc"), "cavum": _("Cc Ac Sc"),
}
ANNEXES = {"pileus": _("Cu Cb"), "velum": _("Cu Cb"), "pannus": _("As Ns Cu Cb"), "flumen": _("Cb")}
SPECIAUX = {
    "flammagenitus": _("Cu Cb"), "homogenitus": _("Ci St Cu Cb"), "homomutatus": _("Ci Cc Cs"), "cataractagenitus": _("St Cu"), "silvagenitus": _("St"),
}
MERES = {   # nuage obtenu : (nuages-meres par extension, par transformation)
    "cirrus": ("Cc Ac Cb", "Cs"), "cirrocumulus": ("", "Ci Cs Ac"), "cirrostratus": ("Cc Cb", "Ci Cc As"), "altocumulus": ("Cu Cb", "Cc As Ns Sc"),
    "altostratus": ("Ac Cb", "Cs Ns"), "nimbostratus": ("Cu Cb", "Ac As Sc"), "stratocumulus": ("As Ns Cu Cb", "Ac Ns St"), "stratus": ("Ns Cu Cb", "Sc"),
    "cumulus": ("Ac Sc", "Sc St"), "cumulonimbus": ("Ac As Ns Sc Cu", "Cu"),
}
HAUTS = ("nacre", "nitrique", "surfondu", "noctulescent voiles", "noctulescent bandes", "noctulescent ondulations", "noctulescent tourbillons")
RELIEFS = ("chapeau", "banniere")                      # lies a une montagne, sans nom officiel
COURANTS = {
    "ciel moutonne": "altocumulus stratiformis perlucidus", "ciel pommele": "cirrocumulus floccus", "nuage soucoupe": "altocumulus lenticularis",
    "mammatus": "cumulonimbus capillatus incus mamma", "nuage en etagere": "cumulonimbus capillatus arcus", "nuage en rouleau": "stratocumulus volutus",
    "scud": "nimbostratus pannus", "diablotins": "nimbostratus pannus", "pyrocumulus": "cumulus congestus flammagenitus", "pyrocumulonimbus": "cumulonimbus calvus flammagenitus",
    "trainee de condensation": "cirrus homogenitus", "mer de nuages": "stratocumulus stratiformis opacus", "queue de castor": "cumulonimbus capillatus flumen",
    "chapeau de sommet": "chapeau", "nuage en banniere": "banniere", "noctulescent": "noctulescent ondulations", "morning glory": "stratocumulus volutus",
}
USUELLES = {"cirrus": "fibratus", "cirrocumulus": "stratiformis", "cirrostratus": "nebulosus", "altocumulus": "stratiformis", "stratocumulus": "stratiformis",
            "stratus": "nebulosus", "cumulus": "mediocris", "cumulonimbus": "capillatus"}


def analyse(nom):
    """Nom ou codes de l'OMM -> description. ValueError, en clair, si l'association n'existe pas."""
    nom = " ".join("".join(c for c in unicodedata.normalize("NFD", nom.lower()) if not unicodedata.combining(c)).replace("-", " ").split())
    nom = COURANTS.get(nom, nom)
    n = SimpleNamespace(nom=nom, genre=None, espece=None, mots=set(), mere=None, mutation=False)
    if nom in HAUTS or nom in RELIEFS: n.genre = nom.split()[0]; n.mots = set(nom.split()[1:]); return n
    if not nom: raise ValueError("donne un nom de nuage")
    premier, *reste = nom.split(); n.genre = CODES.get(premier, premier)
    if n.genre not in GENRES: raise ValueError(f"genre inconnu : {premier}")
    for m in reste:
        for table in (ESPECES, VARIETES, PARTICULARITES, ANNEXES, SPECIAUX):
            m = next((k for k in table if len(m) == 3 and k[:3] == m or len(m) == 2 and table is VARIETES and k[:2] == m), m)
            if m in table:
                if n.genre not in table[m]: raise ValueError(f"{m} n'existe pas pour {n.genre}")
                if table is ESPECES:
                    if n.espece: raise ValueError("une seule espèce par nuage")
                    n.espece = m
                else: n.mots.add(m)
                break
        else:
            suffixe = next((s for s in ("genitus", "mutatus") if m.endswith(s)), None)
            mere = next((g for g in GENRES if suffixe and m[:-7] in (g[:-2] + "o", g[:-2])), None)
            if not mere: raise ValueError(f"mot inconnu : {m}")
            if mere not in _(MERES[n.genre][suffixe == "mutatus"]): raise ValueError(f"{n.genre} ne vient pas ainsi de {mere}")
            n.mere, n.mutation = mere, suffixe == "mutatus"
    n.espece = n.espece or USUELLES.get(n.genre)
    if n.genre == "cumulus" and "flammagenitus" in n.mots and "congestus" not in reste: n.espece = "congestus"
    return n


def liste():
    s = [f"{g} {e}".capitalize() for g in GENRES for e in ESPECES if g in ESPECES[e]]
    print(f"{len(s)} noms genre et espèce, plus Altostratus et Nimbostratus :\n  " + "\n  ".join(s))
    for titre, t in (("Variétés", VARIETES), ("Particularités", PARTICULARITES), ("Nuages annexes", ANNEXES), ("Nuages spéciaux", SPECIAUX)):
        print(titre + " :"); [print(f"  {k:17s} {', '.join(sorted(v))}") for k, v in t.items()]
    print("Nuages-mères :"); [print(f"  {g.capitalize()} : " + ", ".join(m[:-2] + "o" + x for i, x in enumerate(("genitus", "mutatus")) for m in GENRES if m in _(MERES[g][i]))) for g in GENRES]
    print("Haute atmosphère :", ", ".join(HAUTS)); print("Liés au relief :", ", ".join(RELIEFS)); print("Noms courants :", ", ".join(COURANTS))


S = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


class Grille:
    """Le volume ou l'on dessine. Horizontalement, il se repete : tout y est periodique."""
    def __init__(self, n, nz, dx, graine):
        self.n, self.nz, self.dx, self.L, self.graine, self.t, self.memoire = n, nz, dx, n * dx, graine, 0., {}
        x = (np.arange(n) + .5) * dx - self.L / 2; self.x = x; self.X, self.Y = np.meshgrid(x, x); self.z = (np.arange(nz) + .5) * dx; self.Z = self.z[:, None, None]
        self.ql, self.qr, self.qg = (np.zeros((nz, n, n), np.float32) for _ in range(3))

    def efface(self):
        for a in (self.ql, self.qr, self.qg): a[:] = 0

    def alea(self, cle): return np.random.default_rng([self.graine, *map(ord, cle)])

    def bruit(self, cle, long, etire=(1, 1, 1), vie=25., plat=True):
        """Bruit entre 0 et 1, de longueur d'onde long (m), etire selon x, y (et z). Il se transforme en vie minutes environ."""
        from scipy.fft import irfftn, rfftn
        from scipy.special import ndtr
        if cle not in self.memoire:
            forme = (self.n, self.n) if plat else (self.nz, self.n, self.n); a = self.alea(cle)
            k = [np.fft.fftfreq(m, self.dx) for m in forme[:-1]] + [np.fft.rfftfreq(forme[-1], self.dx)]
            k2 = sum((q.reshape([-1 if i == j else 1 for j in range(len(k))]) * e)**2 for i, (q, e) in enumerate(zip(k, (etire[1], etire[0]) if plat else (etire[2], etire[1], etire[0]))))
            u = k2 * long**2; f = np.minimum(u, 1)**.75 * np.maximum(u, 1)**-(1.45 if plat else 1.75)         # pic a long, puis cascade vers le fin
            paire = []
            for _i in range(2):
                b = irfftn(rfftn(a.standard_normal(forme, np.float32), workers=-1) * f.astype(np.float32), forme, workers=-1); paire.append((b / b.std()).astype(np.float32))
            self.memoire[cle] = paire
        a, b = self.memoire[cle]; o = 2 * np.pi * self.t / (4 * vie); return ndtr(a * np.cos(o) + b * np.sin(o)).astype(np.float32)

    def cellules(self, cle, taille, etire=1., desordre=.55, tordu=.25):
        """Pavage : distance au centre de l'element le plus proche (0 au centre, 1 vers le bord) et hasard propre a l'element."""
        from scipy.spatial import cKDTree
        a = self.alea(cle); mx, my = (max(2, round(self.L / taille / e)) for e in (etire, 1))
        i, j = np.meshgrid(np.arange(mx), np.arange(my)); o = 2 * np.pi * self.t / 90; d = a.random((4, my, mx)) - .5
        px = (i + .5 * (j % 2) + desordre * (d[0] * np.cos(o) + d[1] * np.sin(o))) / mx; py = (j + desordre * (d[2] * np.cos(o) + d[3] * np.sin(o))) / my
        w = [(self.bruit(cle + c, taille * 1.5) - .5) * tordu * 2 / m for c, m in (("u", mx), ("v", my))]
        X, Y = ((c / self.L + .5 + q) % 1 for c, q in ((self.X, w[0]), (self.Y, w[1])))
        arbre = cKDTree(np.stack([px.ravel() % 1 * mx, py.ravel() % 1 * my], 1) % [mx, my], boxsize=[mx, my])
        d, q = arbre.query(np.stack([X.ravel() * mx % mx, Y.ravel() * my % my], 1), k=2, workers=-1)
        return (d[:, 0] / np.maximum(.5 * (d[:, 0] + d[:, 1]), 1e-6)).reshape(self.X.shape).astype(np.float32), a.random(mx * my)[q[:, 0]].reshape(self.X.shape).astype(np.float32)

    def couche(self, bas, haut, eau, flou=1.3, quoi="ql"):
        """Remplit entre deux surfaces bas(x, y) et haut(x, y)."""
        f = flou * self.dx; a = getattr(self, quoi); np.maximum(a, eau * np.clip((self.Z - bas) / f + .5, 0, 1) * np.clip((haut - self.Z) / f + .5, 0, 1), out=a)

    def fenetre(self, x, y, z, r, rz=None):
        """Indices et ecarts des cellules a moins de r d'un point ; x et y font le tour du domaine."""
        m = int(np.ceil(r / self.dx)) + 1; i, j = (int(np.floor((c + self.L / 2) / self.dx)) + np.arange(-m, m + 1) for c in (x, y)); m = int(np.ceil((rz or r) / self.dx)) + 1
        k = int(z / self.dx) + np.arange(-m, m + 1); k = k[(k >= 0) & (k < self.nz)]; c = lambda q: (q + .5) * self.dx - self.L / 2
        if len(i) > self.n: i = i[:self.n]; j = j[:self.n]
        return np.ix_(k, j % self.n, i % self.n), ((k + .5) * self.dx - z)[:, None, None], (c(j) - y)[:, None], c(i) - x

    def boules(self, liste, base, eau, haut, plat=True):
        """Union de boules, coupee net a la base : un cumulus."""
        s = np.full(self.ql.shape, 9e9, np.float32)
        for x, y, z, r in liste:
            ou, dz, dy, dx = self.fenetre(x, y, z, r + 2 * self.dx); s[ou] = np.minimum(s[ou], np.sqrt(dx * dx + dy * dy + dz * dz) - r)
        d = np.clip(.5 - s / (1.6 * self.dx), 0, 1) * (np.clip((self.Z - base) / self.dx + .5, 0, 1) if plat else 1)
        np.maximum(self.ql, d * eau * (.4 + .6 * np.clip((self.Z - base) / max(haut, 1), 0, 1)), out=self.ql)

    def tube(self, pts, rayons, eau, quoi="ql", aplati=1.):
        a = getattr(self, quoi)
        for (x, y, z), r, e in zip(pts, np.broadcast_to(rayons, len(pts)), np.broadcast_to(eau, len(pts))):
            r = max(r, .8 * self.dx); ou, dz, dy, dx = self.fenetre(x, y, z, 2 * r, 2 * r * aplati); a[ou] = np.maximum(a[ou], e * np.exp(-(dx * dx + dy * dy + (dz / aplati)**2) / (r * r) * 1.4))

    def lentille(self, x, y, z, rx, ry, h, eau):
        ex, ey = ((c - o + self.L / 2) % self.L - self.L / 2 for c, o in ((self.X, x), (self.Y, y))); r2 = (ex / rx)**2 + (ey / ry)**2
        dome = np.sqrt(np.clip(1 - r2, 0, 1)); m = r2 < 1; self.couche(np.where(m, z - .22 * h * dome + .25 * h * (1 - r2), 1e6), np.where(m, z + h * dome, -1e6), eau, 1.6)


def tour(g, cle, x, y, base, haut, large, penche=0.):
    """Bulles empilees, chacune couverte de bulles plus petites : le chou-fleur."""
    a = g.alea(cle); s = []; r0 = min(large / 2, haut * .62); m = max(1, round(haut / (r0 * .75))); etale = max(large / 2 - r0, 0)
    for i in range(m):
        f = i / max(m - 1, 1); r = r0 * (1 - .3 * f) * a.uniform(.85, 1.08); z = base + (haut - r) * (f if m > 1 else .5) + (.15 * r if not i else 0)
        for _i in range(1 + int(2.5 * etale / r0) if not i else 1):
            o = a.normal(0, .16 * r0, 2) + (a.uniform(-1, 1, 2) * [etale, etale * .7] if _i else 0); s.append((x + o[0] + penche * (z - base), y + o[1], z if not _i else base + r * .3, r * (1 if not _i else a.uniform(.55, .85))))
    for taille, nb in ((.46, 11), (.42, 7)):
        for X, Y, Z, R in s[-900:] if taille == .46 else [q for q in s if q[3] > 5 * g.dx]:
            if R * taille < .9 * g.dx: continue
            for _i in range(nb):
                d = a.normal(size=3); d[2] = abs(d[2]) * .9 - .25; d /= np.linalg.norm(d); s.append((*(np.array([X, Y, Z]) + d * R * .82), R * taille * a.uniform(.75, 1.15)))
    return [q for q in s if q[2] + q[3] > base]


def onde(g, longueur, angle, cle, tordu=.3):
    """Vagues paralleles, entre 0 et 1, un nombre entier par domaine."""
    kx, ky = (round(g.L / longueur * f) for f in (np.cos(np.radians(angle)), np.sin(np.radians(angle))))
    return .5 + .5 * np.sin(2 * np.pi * ((kx or (ky == 0)) * g.X + ky * g.Y) / g.L + 6.28 * tordu * (g.bruit(cle, longueur * 4) - .5) * 2 + g.t * .08)


def nappe(g, n, base, ep, couv, bosses, taille, eau, cle=""):
    """Tous les nuages en couche : un relief au-dessus, un autre au-dessous, des trous selon la couverture."""
    if n.espece == "castellanus" and not cle: return creneaux(g, base, ep, taille, eau)
    M = n.mots; d, hasard = g.cellules("c" + cle, taille * (1.5 if "lacunosus" in M else 1), tordu=.1 if "lacunosus" in M else .25) if bosses > .3 else (None, 0)
    large = g.bruit("large" + cle, max(taille * 5, 3500)); fin = g.bruit("fin" + cle, max(taille * .6, 6 * g.dx))
    if d is None: c = .6 * large + .4 * fin; relief = .25 * (fin - .5) + .2 * (large - .5)
    else:
        dome = np.sqrt(np.clip(1 - d * d, 0, 1)) if "lacunosus" not in M else np.sqrt(np.clip(d * 1.05 - .15, 0, 1))
        relief = bosses * (dome - .6) + .2 * (fin - .5); c = .62 * dome + .2 * large + .1 * hasard + .12 * fin
    if "undulatus" in M: o = onde(g, max(1.5 * taille if taille < 5000 else 900, 7 * g.dx), 65, "o" + cle, .12); c = .3 * c + .7 * o; relief = .35 * relief + .75 * (o - .5); couv = min(couv, .72 if d is not None else 1)
    if "radiatus" in M: o = onde(g, g.L / max(3, round(g.L / max(3 * taille if taille < 5000 else 1800, 8 * g.dx))), 0, "r" + cle, .06); c = .3 * c + .7 * o; relief = .5 * relief + .4 * (o - .5); couv = min(couv, .55)
    if "lacunosus" in M: couv, ep = .42, ep * .45; c = .85 * dome + .15 * fin
    if "perlucidus" in M: couv = .68
    if "virga" in M: couv = min(couv, .34)
    if "mamma" in M or "asperitas" in M: couv, relief = 1, relief * .2
    if "opacus" in M: couv, ep, eau = 1, ep * 1.5, eau * 1.6
    if "translucidus" in M: eau, ep = eau * (.22 if eau > .1 else .5), ep * .7
    if n.espece == "floccus" and not cle: couv = .38
    q = np.quantile(c, 1 - couv) if couv < 1 else -1; plein = S(q, q + .22 * (c.max() - q), c) if couv < 1 else np.ones_like(c)
    bas = base - ep * .16 * relief; haut = base + ep * (.30 + .70 * plein) * (1 + .8 * relief)
    if n.espece == "floccus": bas = base + ep * .25 * (1 - plein)
    if "asperitas" in M:                                                        # vagues chaotiques vues d'en dessous
        u, v, w = onde(g, 1900, 62, "a1", 1.1), onde(g, 1250, 118, "a2", .9), onde(g, 800, 80, "a3", .8); bas = base - 120 + 430 * u * (.4 + .6 * v) - 210 * v**2 - 70 * w; haut = np.maximum(haut, base + 700)
    if "mamma" in M: bas = bas - mamelons(g, max(900 if taille > 5000 else taille * 1.3, 9 * g.dx), max(.9 * ep if ep < 700 else 520, 6 * g.dx)) * (.45 + .55 * S(.2, .5, g.bruit("mam", 6000)))
    if "cavum" in M:
        e = np.sqrt((g.X / .30)**2 + (g.Y / .19)**2) / g.L + .10 * (g.bruit("cav", 900) - .5); trou = S(.8, 1, e); plein = plein * trou
        coeur = np.clip(1 - e * 2.2, 0, 1) * g.bruit("cv", 400, (3, 1, 1)); haut = np.where(trou > .02, base + (haut - base) * trou, -1e6)
        g.qg += .22 * coeur * np.clip((g.Z - base + 2.5 * ep) / (2 * ep), 0, 1) * (g.Z < base + ep * .5)
    masque = plein > .02; g.couche(np.where(masque, bas, 1e6), np.where(masque, haut, -1e6), eau * (.35 + .65 * plein))
    if "fluctus" in M: vagues_kh(g, float(np.quantile(haut[masque], .5)) if masque.any() else base + ep, max(1.6 * ep, 14 * g.dx), eau)
    if n.espece == "floccus" or "virga" in M: rideau(g, base, base - max(3.2 * ep, 900) * (1 if "virga" in M else .5), S(q, q + .4 * (c.max() - q), c) * S(.35, .7, g.bruit("vg", taille * 3)), (.6 if base > 2500 else .4), base > 2500)


def mamelons(g, taille, amp):
    d, h = g.cellules("mamelons", taille, desordre=.4, tordu=.12); return amp * (.55 + .45 * h) * np.sqrt(np.clip(1 - (d * 1.02)**2, 0, 1))


def rideau(g, base, bas, ou, eau, glace=False, penche=.35):
    """Precipitation sous le nuage, du haut (base) jusqu'a bas : au sol, ou evaporee avant."""
    a = g.qg if glace else g.qr
    for k in range(g.nz):
        if g.z[k] < base + 2 * g.dx and g.z[k] > bas:
            o = np.roll(ou, -int((base - g.z[k]) * penche / g.dx), 1); a[k] = np.maximum(a[k], eau * o * (S(bas, bas + .7 * (base - bas), g.z[k]) if bas > 0 else 1))


def creneaux(g, base, ep, taille, eau):
    """Rangees de tourelles sur une base commune."""
    a = g.alea("cren"); b = []; m = max(2, round(g.L / (5 * taille)))
    for r in range(m):
        y = (r + a.uniform(.3, .7)) / m * g.L - g.L / 2; v = np.clip(1.6 - abs((g.Y - y + g.L / 2) % g.L - g.L / 2) / (.55 * taille), 0, 1) * (g.bruit("cr", 1.5 * taille) > .22); g.couche(np.where(v > .1, base, 1e6), base + ep * .45 * v, eau)
        for i in range(max(3, round(g.L / (1.5 * taille)))):
            if a.random() < .75: b += tour(g, f"c{r},{i}", i * 1.5 * taille - g.L / 2 + a.normal(0, .2 * taille), y + a.normal(0, .3 * taille), base + .2 * ep, ep * a.uniform(1.1, 2.7) * (.8 + .2 * np.sin(g.t * .4 + i)), max(taille * .75, 5 * g.dx))
    g.boules(b, base, eau, 2 * ep)


def vagues_kh(g, z0, longueur, eau):
    """Kelvin-Helmholtz : des tourbillons enroulent la surface du nuage."""
    m = max(2, round(g.L / longueur)); l = g.L / m; xc = np.round((g.x / l)) * l; dx = g.x - xc; dz = g.z[:, None] - z0
    r2 = (dx / (.42 * l))**2 + (dz / (.30 * l))**2; o = 4.6 * np.exp(-1.6 * r2) * (.75 + .25 * np.sin(g.t * .2)); h = -np.sin(o) * dx + np.cos(o) * dz
    d = np.clip(.5 - h / (1.5 * g.dx), 0, 1) * (dz > -.35 * l) * (dz < .45 * l)
    np.maximum(g.ql, eau * d[:, None, :], out=g.ql)


def filaments(g, n, base, ep, eau):
    """Cirrus : des cristaux qui tombent d'une tete et que le vent etire."""
    M, a = n.mots, g.alea("ci"); L = g.L; haut = base + ep
    def chute(x, y, long, r, e, crochet=True, tourne=0.):
        s = np.linspace(0, 1, 46); vx = -long * s**(1.9 if crochet else 1); ang = tourne * s * 3; pts = np.stack([x + vx * np.cos(ang), y + vx * np.sin(ang) + long * .03 * np.sin(9 * s + x), haut - ep * .9 * s**(.8 if crochet else 1.) * (1 if crochet else .25)], 1)
        g.tube(pts, r * (.55 + 1.1 * s), e * (1 - .8 * s))
    if "homogenitus" in M:                                                        # trainees d'avion : nettes devant, elargies derriere
        for i, (y, ang) in enumerate(((-.12, .10), (.22, -.32), (.05, .75))):
            s = np.linspace(-.5, .5, 260); f = s + .5; av = .35 * (1 if i else (.4 + .6 * g.t / 20)); p = np.stack([s * L, y * L + np.tan(ang) * s * L * .8 + 60 * np.sin(20 * s), np.full(260, haut - 60. * i)], 1)
            v = f < min(.55 + av, 1); g.tube(p[v], (45 + 110 * np.clip(f.max() * .95 - f, 0, 1) * (1 + i))[v], eau * 1.1 / (1 + .5 * i))
        return
    if n.espece == "uncinus":
        for i in range(34): chute(*a.uniform(-L / 2, L / 2, 2), a.uniform(1500, 3800), a.uniform(90, 170), eau * a.uniform(.5, 1.1))
        return
    if "vertebratus" in M:
        for k in range(3):
            y0, r = (k - 1) * L * .3, a.uniform(.8, 1.1); s = np.linspace(-.42, .42, 120); g.tube(np.stack([s * L, y0 + 0 * s + 200 * np.sin(5 * s), 0 * s + base + .5 * ep], 1), 160, eau * .9)
            for q in np.linspace(-.4, .4, 26):
                for c in (-1, 1):
                    u = np.linspace(0, 1, 22); g.tube(np.stack([q * L - 700 * r * u**1.3, y0 + c * 1500 * r * u * (1 - (q / .55)**2), base + .5 * ep - 100 * u], 1), 95, eau * .8 * (1 - .8 * u))
        return
    if "intortus" in M:
        for i in range(46):
            p = np.array([*a.uniform(-L / 2, L / 2, 2), base + ep * a.uniform(.2, .9)]); c, w, pts = a.uniform(0, 6.3), a.normal(0, .02), []
            for _i in range(90): w = .93 * w + a.normal(0, .035); c += w; p = p + [55 * np.cos(c), 55 * np.sin(c), a.normal(0, 8)]; pts.append(p)
            g.tube(np.array(pts), 85, eau * a.uniform(.5, 1.1) * np.sin(np.linspace(.1, 3.04, 90)))
        return
    if n.espece in ("castellanus", "floccus"):
        tours = []
        for i in range(26):
            x, y = a.uniform(-L / 2, L / 2, 2); r = a.uniform(280, 520); b = tour(g, f"f{i}", x, y, base + .35 * ep, r * (2.4 if n.espece == "castellanus" else 1.2), 2 * r); tours += b
            if n.espece == "floccus": chute(x, y, 1800, r * .5, eau * 1.3)
        g.boules(tours, base, eau * 1.6, ep, n.espece == "castellanus")
        if n.espece == "castellanus": g.couche(np.where(g.bruit("cb", 2200, (3, 1, 1)) > .68, base + .2 * ep, 1e6), base + .45 * ep, eau * .7)
        return
    dense = n.espece == "spissatus"; s = g.bruit("fil", 1000 if dense else 520, (4, 1, 1) if dense else (14, 1, 1), 40); t = g.bruit("fil2", 210, (24, 1, 1), 40); m = g.bruit("plaque", 4500 if dense else 6500, (1.8, 1, 1) if dense else (3.2, 1, 1), 60)
    if "radiatus" in M: s, t = (np.clip(q, 0, 1).T for q in (s, t)); m = onde(g, L / 4, 0, "rc", .05)
    c = (S(.35, .75, m) if dense else S(.25, .8, m)) * (.35 + .65 * S(.2, .8, s) if dense else S(.35, 1., .5 * s + .5 * t)**1.5); e = eau * (4 if dense else .9)
    if "homomutatus" in M: c = np.maximum(.5 * c, S(.35, .9, onde(g, L / 3, 78, "hm", .05)) * (.5 + .5 * t))
    g.couche(np.where(c > .02, haut - ep * (.25 + .75 * c), 1e6), haut, e * c, 2.5)
    if "mamma" in M: g.couche(np.where(c > .1, haut - ep - mamelons(g, 900, 500) * S(.1, .4, c), 1e6), haut - .5 * ep, e * np.minimum(c * 2, 1))
    if "fluctus" in M: vagues_kh(g, haut, 1700, e)


def voile(g, n, base, ep, eau, fibres=0.):
    c = .75 + .25 * g.bruit("v1", 7000); t = g.bruit("v2", 500, (12, 1, 1)); g.couche(base + .25 * ep * g.bruit("v3", 3000), base + ep, eau * c * (1 - fibres + fibres * 1.8 * S(.2, .9, t)), 3)


def cumulus(g, n, base, ep, couv, taille, eau):
    """Un ou plusieurs cumulus a base commune. Renvoie le sommet du plus gros."""
    M, a = n.mots, g.alea("cu"); vie = np.clip(.45 + .55 * g.t / 14, 0, 1)
    if n.espece == "fractus":
        dechire = g.bruit("cf", 260, (1.5, 1, 1), 6, False)
        for i in range(16):
            x, y = a.uniform(-g.L / 2, g.L / 2, 2); r = a.uniform(180, 420); ou, dz, dy, dx = g.fenetre(x, y, base + 120, r * 1.2, r * .6); m = np.clip(1.15 - np.sqrt(dx * dx + (dy * 1.6)**2 + (dz * 2.2)**2) / r, 0, 1)
            g.ql[ou] = np.maximum(g.ql[ou], eau * .55 * S(.55, .85, m * (.45 + .85 * dechire[ou])))
        return base + 300
    if n.espece == "congestus": s = [(0, 0, 1.), (-.62 * taille, .3 * taille, .62), (.7 * taille, -.2 * taille, .5), (.2 * taille, .75 * taille, .42), (-1.25 * taille, -.1 * taille, .25)]
    elif M - {"radiatus"}: s = [(0, 0, 1.), (.7 * taille, .2 * taille, .5)]
    elif "radiatus" in M: s = [(x, y * g.L, a.uniform(.6, 1)) for x in np.linspace(-.375, .375, 4) * g.L for y in np.arange(-.45, .5, 1.25 * taille / g.L)]
    else: s = [(*(np.array([i % 4 + (i // 4 % 2) * .5, i // 4]) / 4 * g.L - g.L * .44 + a.normal(0, .06 * g.L, 2)), a.uniform(.45, 1.)) for i in range(16) if a.random() < .75]
    b = []
    for i, (x, y, f) in enumerate(s):
        v = np.clip(vie + (a.random() - .5) * .3 * (n.espece != "congestus"), .3, 1); b += tour(g, f"t{i}", x, y, base, ep * f * v, taille * (.55 + .45 * f) * (.7 + .3 * v), .06 if "flammagenitus" not in M else .22)
    g.boules(b, base, eau, ep); return base + ep * vie


def orage(g, n, base, ep, taille, eau):
    """Cumulonimbus : tours, puis sommet lisse (calvus) ou fibreux et etale (capillatus, incus)."""
    M = n.mots; haut = base + ep; vie = np.clip(.7 + .3 * g.t / 12, 0, 1); x0 = -.12 * g.L; b = []
    for i, (x, y, f, l) in enumerate(((0, 0, .93, 1.), (-.5, .25, .72, .7), (.5, -.15, .8, .75), (.1, .55, .6, .6), (-.95, 0, .38, .5), (-1.12, .2, .2, .3))): b += tour(g, f"cb{i}", x0 + x * taille, y * taille, base, ep * f * (vie if i else 1), taille * l, .05)
    g.boules(b, base, eau, ep)
    r = np.sqrt((g.X - x0)**2 + g.Y**2); f = g.bruit("enc", 900, (7, 1, 1), 40); large = g.bruit("encl", 5000)
    if n.espece == "calvus": g.boules([(x0 + x * taille, y * taille, haut - (r + h) * taille, r * taille) for x, y, r, h in ((.02, 0, .33, 0), (-.27, .1, .24, .12), (.3, -.05, .23, .16), (.05, .3, .22, .14), (.08, -.28, .22, .1))], base, .7, ep)
    else:
        etale = (1.9 if "incus" in M else 1.15) * taille * (.55 + .45 * vie); ex = np.where(g.X > x0, 1.75, .95) if "incus" in M else 1.15
        e = np.sqrt(((g.X - x0) / ex)**2 + g.Y**2) / etale + .22 * (f - .5) + .16 * (large - .5); m = e < 1; q = np.clip(1 - e, 0, 1)
        bas = haut - ep * (.035 + .05 * S(0, .5, q) + .16 * S(.45, .9, q)); dessus = haut - .035 * ep * (1 - q) + .02 * ep * np.exp(-(r / (.35 * taille))**2)
        if "mamma" in M: bas = bas - mamelons(g, 1150, 800) * S(.02, .15, q) * S(.55, .95, r / (.5 * taille))
        g.couche(np.where(m, bas, 1e6), np.where(m, dessus, -1e6), .45 * S(0, .3, q) * (.55 + .6 * f), 2.)
    return haut


def bas_du_nuage(g, n, base, taille, sommet, x0, eau=.5):
    """Tout ce qui s'accroche a un cumulus ou a un orage."""
    M, a = n.mots, g.alea("bas"); gros = n.genre == "cumulonimbus"; R = taille * (.5 if gros else .45); r = np.sqrt((g.X - x0)**2 + g.Y**2)
    if "praecipitatio" in M or "virga" in M or gros and not M & {"tuba", "murus", "cauda"}:
        fond = base * .45 if "virga" in M and "praecipitatio" not in M else -1; rideau(g, base, fond, S(1.05, .3, r / R) * (.4 + .6 * g.bruit("pl", 1500)), 2.2 if gros else .8, penche=.12)
    if M & {"murus", "cauda", "tuba"} and gros: rideau(g, base, -1, S(.55 * R, .3 * R, np.hypot(g.X - x0 + .75 * R, g.Y - .5 * R)), 1.8, penche=.05)
    mx, my = x0 + .35 * R, -.45 * R
    if "arcus" in M:                                                            # rouleau en croissant devant la pluie
        o = np.linspace(-1.15, 1.15, 150); rr = 1.5 * R
        for k in range(3): p = np.stack([x0 + rr * np.sin(o) * (1 - .04 * k), -rr * np.cos(o) * (.85 - .05 * k) + .3 * R, np.full(150, base * (.42 + .22 * k))], 1); g.tube(p, base * .22 * np.cos(o * .9), eau, aplati=.65)
        s = S(1.12 * rr, .5 * rr, np.hypot(g.X - x0, (g.Y - .3 * R) / .85)) * (g.Y < .3 * R); g.couche(np.where(s > .02, base * (1.05 - .35 * (1 - s)), 1e6), base * 1.25, eau)
    if M & {"murus", "cauda"}: g.couche(np.where(np.hypot(g.X - mx, g.Y - my) < 1300 * (.85 + .3 * g.bruit("mu", 700)), base * .66 + 200 * (g.bruit("mu2", 600) - .5), 1e6), base * 1.15, eau)
    if "cauda" in M: s = np.linspace(0, 1, 90); g.tube(np.stack([mx - 900 - 3600 * s, my + 500 * s, base * (.66 - .12 * s) + 60 * np.sin(12 * s)], 1), 330 * (1 - .75 * s), eau, aplati=.6)
    if "tuba" in M:
        z1 = base * (.74 if "murus" in M else 1); s = np.linspace(0, 1, 120); f = min(1, .35 + .65 * g.t / 8); l = 1. if gros else .55
        z = z1 * (1 - s * f * l); g.tube(np.stack([mx + 220 * np.sin(2.4 * s) + 60 * np.sin(7 * s), my + 0 * s, z], 1), (480 if gros else 190) * (1 - s)**1.6 + (120 if gros else 45), eau)
    if "flumen" in M: s = np.linspace(0, 1, 160); g.tube(np.stack([x0 + .3 * R + (.44 * g.L) * s, -.75 * R - 900 * s**2, base * (1. - .12 * s) + 70 * np.sin(16 * s)], 1), 620 * (1 - .7 * s), eau, aplati=.42)
    if "pileus" in M: q = r / (.30 * taille); h = sommet + 2.4 * g.dx - 3.6 * g.dx * q * q; g.couche(np.where(q < 1, h, 1e6), h + 2.2 * g.dx * (1 - .6 * q * q), .3)      # bonnet pose sur la tete
    if "velum" in M: q = r / (1.25 * taille) + .3 * (g.bruit("ve", 2500) - .5); h = base + .48 * (sommet - base); g.couche(np.where(q < 1, h, 1e6), h + 2.4 * g.dx, .3 * S(1, .7, q))
    if "pannus" in M: lambeaux(g, base * .5, base * .92, r < 1.4 * R)
    if "homogenitus" in M: s = np.linspace(0, 1, 70); g.tube(np.stack([x0 - 250 * (1 - s), 0 * s, 60 + (base - 60) * s], 1), 90 + 260 * s, .35)   # panache de centrale
    if "flammagenitus" in M: s = np.linspace(0, 1, 90); g.tube(np.stack([x0 - .22 * base * (1 - s) * 1.6 + 90 * np.sin(9 * s), 60 * np.cos(7 * s), base * s], 1), 170 + 520 * s, .45)
    if "cataractagenitus" in M: s = np.linspace(0, 1, 50); g.tube(np.stack([x0 + 0 * s, 0 * s, base * s], 1), 120 + 200 * s, .12)


def lambeaux(g, bas, haut, ou=True, force=.62, eau=.28):
    m = np.clip((g.Z - bas) / (haut - bas), 0, 1); g.ql = np.maximum(g.ql, eau * S(force, force + .2, g.bruit("la", 420, (1.6, 1, .8), 7, False)) * np.sin(np.pi * m)**.5 * ou)


def haute_atmosphere(g, n, base):
    """Nuages stratospheriques polaires et noctulescents."""
    if n.genre == "nacre":
        for i, (x, y, r) in enumerate(((-.1, .1, .3), (.2, -.12, .22), (.02, .33, .24), (-.3, -.2, .16), (.32, .25, .15))): g.lentille(x * g.L, y * g.L, base + 250 * i, r * g.L, r * g.L * .42, 700, .022)
        g.ql *= .5 + .5 * onde(g, 2600, 75, "nac", .25); return
    if n.genre in ("nitrique", "surfondu"): g.couche(base, base + 900 + 500 * g.bruit("p1", 9000), .005 * (.5 + .5 * g.bruit("p2", 7000, (3, 1, 1))) , 3); return
    q = S(.25, .8, g.bruit("n1", 42000, (2, 1, 1))); f = n.mots.pop() if len(n.mots) == 1 else "ondulations"; n.mots.add(f)
    if f == "bandes": c = q * S(.5, .95, onde(g, g.L / 5, 25, "n2", .1)) + .1 * q
    elif f == "ondulations": c = q * (.25 + .75 * S(.3, .9, onde(g, 6500, 80, "n3", .18)))
    elif f == "tourbillons": o = 5 * np.exp(-((g.X / 15000)**2 + (g.Y / 15000)**2)); u = np.cos(o) * g.X - np.sin(o) * g.Y; c = (.4 + .6 * q) * S(.35, .9, .5 + .5 * np.sin(2 * np.pi * u / 9000))
    else: c = .55 * q + .25 * g.bruit("n4", 9000)
    g.couche(base, base + 2 * g.dx, .0045 * c, 1.)


def peint(g, n, h=None):
    """Dessine le nuage n sur la grille g, a l'instant g.t."""
    M = n.mots; g.efface()
    if n.genre in ("nacre", "nitrique", "surfondu", "noctulescent"): return haute_atmosphere(g, n, 82000 if n.genre == "noctulescent" else 21500)
    if n.genre in RELIEFS:
        y, x = np.unravel_index(h.argmax(), h.shape); X, Y, z = g.x[x], g.x[y], h.max()
        if n.genre == "chapeau": g.lentille(X, Y, z - 80, 1900, 1700, 520, .3); g.lentille(X, Y, z + 620, 1300, 1150, 240, .25)
        else: s = np.linspace(0, 1, 120); g.tube(np.stack([X + 120 + 3300 * s, Y + 160 * np.sin(5 * s + g.t), z - 60 + 180 * s + 60 * np.sin(11 * s - g.t)], 1), 170 + 420 * s, .3 * (1 - .75 * s)); g.ql *= S(.2, .6, g.bruit("ba", 380, (2, 1, 1), 5, False))
        return
    base, ep, couv, bosses, taille, eau, pluie, *_r = GENRES[n.genre]
    if n.genre == "cirrus": filaments(g, n, base, ep, eau)
    elif n.genre == "cirrostratus" or n.genre == "cirrocumulus" and "homomutatus" in M: voile(g, n, base, ep, eau, .8 if n.espece == "fibratus" or "homomutatus" in M else 0.)
    elif n.genre == "cumulus":
        ep, taille = {"fractus": (300, 400), "humilis": (430, 1350), "mediocris": (1300, 1150), "congestus": (5000, 2300)}[n.espece]
        sommet = cumulus(g, n, base, ep, couv, taille, eau * (1.6 if ep > 3000 else 1)); bas_du_nuage(g, n, base, taille * (1.7 if ep > 3000 else 1), sommet, 0)
        if "fluctus" in M: g.couche(np.where(g.bruit("cfl", 3000) > .35, base + ep * .5, 1e6), base + ep * .5 + 200, .2); vagues_kh(g, base + ep * .5 + 200, 1100, .3)
    elif n.genre == "cumulonimbus": sommet = orage(g, n, base, ep, taille, eau); bas_du_nuage(g, n, base, taille * 1.5, sommet, -.12 * g.L)
    elif n.espece == "lenticularis":
        l = {"cirrocumulus": .6, "altocumulus": 1., "stratocumulus": 1.25}[n.genre]; p = 1 + .05 * np.sin(g.t * .3)
        for i, (x, y, r) in enumerate(((0, 0, 1.), (-.34, .3, .5), (.3, .36, .42))):
            for k in range(3 if not i else 1): g.lentille(x * g.L + 60 * k * l, y * g.L, base + k * 430 * l, 1500 * l * r * p * (1 - .16 * k), 1050 * l * r * p * (1 - .16 * k), 330 * l * r, eau * 1.3)
    elif n.espece == "volutus":
        r = min(.42 * ep + 120, 340); s = np.linspace(-.5, .5, 320, False); g.tube(np.stack([s * g.L, 120 * np.sin(2 * np.pi * s) + 0 * s, np.full(320, base + r)], 1), r * (1 + .07 * np.sin(2 * np.pi * 9 * s + g.t)), eau * 1.5)
    elif n.espece == "fractus": lambeaux(g, base * .7, base + 1.1 * ep, force=.80)
    elif M & {"silvagenitus", "cataractagenitus"}:                                    # brume accrochee au sol
        q = g.bruit("si", 900) if "silvagenitus" in M else np.exp(-(g.X**2 + g.Y**2) / 700**2) * (.6 + .6 * g.bruit("si", 500)); q = S(.60, .9, q); sol = np.maximum(h, 0) if h is not None else 0
        g.couche(np.where(q > .02, sol + 30, 1e6), sol + 60 + 230 * q, .10 * q); g.ql *= S(.35, .8, g.bruit("si3", 330, (1.4, 1, .5), 6, False))
    else:
        nappe(g, n, base, ep, couv, bosses, taille, eau)
        if "praecipitatio" in M or pluie > .5: rideau(g, base, -1, .45 + .55 * g.bruit("np", 2600), .55 if n.genre == "nimbostratus" else .22)
        if "pannus" in M: lambeaux(g, base * .35, base * .85)
        if "homogenitus" in M: s = np.linspace(0, 1, 60); g.tube(np.stack([-400 * (1 - s), 0 * s, 20 + base * s], 1), 60 + 160 * s, .3)
    if "duplicatus" in M:
        a, r, q = g.ql.copy(), g.qr.copy(), g.qg.copy(); ep2 = max(2.2 * ep, 7 * g.dx); m = SimpleNamespace(**{**vars(n), "mots": M - {"duplicatus"}}); vieux = g.graine; g.memoire, mem = {}, g.memoire; g.graine += 50
        d = int(ep2 / g.dx); peint(g, m); g.ql[d:] = .8 * g.ql[:-d].copy(); g.ql[:d] = 0; np.maximum(g.ql, a, out=g.ql); g.qr[:], g.qg[:] = r, q; g.graine, g.memoire = vieux, mem


def scene(n):
    """Grille, relief, camera et lumiere qui conviennent au nuage."""
    M = n.mots; isole = n.genre in ("cumulonimbus", *RELIEFS) or n.espece in ("lenticularis", "volutus") or n.genre == "cumulus" and n.espece == "congestus" or M & {"cataractagenitus", "silvagenitus"} or n.genre == "cumulus" and M - {"radiatus"} or "fluctus" in M
    s = dict(tuiles=1 if isole else 9, teinte=[1, 1, 1], irise=0, soleil=[28, 120], camera=[0, .03, 24], relief=0, eclairs=0., intervalle=60, vent=0)
    if n.genre == "nacre": g = (128, 64, 380); s.update(teinte=[1, .96, 1.02], irise=1, soleil=[-4, 165], camera=[0, .03, 27])
    elif n.genre in ("nitrique", "surfondu"): g = (128, 64, 380); s.update(teinte=[1, .95, .38] if n.genre == "nitrique" else [1, .97, .62], soleil=[-3, 165], camera=[0, .03, 20])
    elif n.genre == "noctulescent": g = (160, 128, 660); s.update(teinte=[.55, .85, 1.25], soleil=[-9, 172], camera=[0, .03, 20])
    elif n.genre in RELIEFS: g = (128, 64, 65); s.update(relief=2400, soleil=[25, 60], camera=[.85, .9, None])
    else:
        *_r, dx, m, nz = GENRES[n.genre]; g = (m, nz, dx)
        if n.genre == "cumulus": g = (128, 72, 92) if n.espece == "congestus" else (160, 72, 45); s.update(soleil=[32, 65], camera=[1.15, .5, None] if isole else [.2, .12, 9])
        if n.genre == "cumulonimbus": s.update(soleil=[24, 70], camera=[1.4, .7, None], eclairs=8.)
        if n.genre in ("cirrus", "cirrocumulus", "cirrostratus"): s.update(soleil=[35, 150], camera=[0, .03, 33], vent=12)
        if n.genre in ("altocumulus", "altostratus"): s.update(soleil=[22, 150], camera=[0, .03, 25], vent=8)
        if n.genre in ("stratocumulus", "stratus", "nimbostratus"): s.update(soleil=[30, 140], camera=[0, .03, 14], vent=6)
        if n.espece == "lenticularis": g = (160, 152 if n.genre == "altocumulus" else 48 if n.genre == "stratocumulus" else 304, 40 if n.genre == "altocumulus" else 60 if n.genre == "stratocumulus" else 30); s.update(relief={"altocumulus": 1800, "stratocumulus": 700}.get(n.genre, 0), soleil=[12, 110], camera=[.75, .3, None] if n.genre != "cirrocumulus" else [.8, 5., None], vent=0)
        if n.espece == "castellanus": s.update(camera=[0, GENRES[n.genre][0] * .86e-3, 6], soleil=[24, 60])
        if n.genre == "cirrostratus": s.update(halo=.12)
        if n.espece == "volutus": s.update(soleil=[14, 60], camera=[.44, .1, 13] if n.genre == "stratocumulus" else [.42, .03, 50], vent=0)
        if M & {"murus", "cauda", "tuba", "arcus", "flumen"}: s.update(camera=[.36, .12, 6] if M & {"murus", "cauda", "tuba"} else [.62, .15, 9])
        if "fluctus" in M: s.update(camera=[.80, (GENRES[n.genre][0] + (1.1 if n.genre != "cumulus" else .7) * GENRES[n.genre][1]) / 1000, 0], soleil=[24, 60])
        if "lacunosus" in M: s["camera"][2] = 52
        if "mamma" in M and "fluctus" not in M and s["tuiles"] > 1: s.update(camera=[0, .03, 40], soleil=[26, 60])
        if "asperitas" in M: s.update(camera=[0, .03, 24], soleil=[30, 60])
        if "virga" in M and s["tuiles"] > 1: s.update(camera=[0, .03, 22], soleil=[26, 75])
        if "mamma" in M and n.genre == "cumulonimbus": s.update(camera=[.62, .1, 38], soleil=[7, 35])
        if "flammagenitus" in M: s.update(teinte=[.80, .66, .52], eclairs=6.)
        if M & {"cataractagenitus", "silvagenitus"} and n.genre == "stratus": g = (160, 32, 32); s.update(relief=700 if "cataractagenitus" in M else 350, soleil=[20, 60], camera=[.75, .75, None])
        if n.nom == COURANTS["mer de nuages"]: s.update(camera=[.3, 2.6, -8], soleil=[9, 150], vent=0)
    if n.genre == "cumulus" and s["tuiles"] == 1 and s["camera"][0] == .2: s["camera"] = [.55, .12, None]
    if s["tuiles"] > 1: s["tuiles"] = 2 * int(np.ceil(min(11 * max(82000 if n.genre == "noctulescent" else GENRES.get(n.genre, (21500,))[0], 3500), 420e3) / (g[0] * g[2]))) + 1      # jusqu'a l'horizon
    s["detail"] = .2 if n.espece in ("lenticularis", "nebulosus") or "asperitas" in M or n.genre in ("altostratus", "cirrostratus", "nacre", "chapeau", "nitrique", "surfondu", "noctulescent") else .5 if n.genre == "cirrus" or n.espece == "volutus" else 1
    return g, s


def calcule(nom, graine=1, duree=None):
    n = analyse(nom); (m, nz, dx), s = scene(n)
    mere = analyse(n.mere) if n.mere else None
    if mere:                                                    # une grille assez haute et assez fine pour les deux
        (m2, nz2, dx2), s2 = scene(mere); dx, m = max(dx, dx2) if "cumulonimbus" in (n.genre, n.mere) else min(max(dx, 45), max(dx2, 45)), max(m, m2); nz = int(np.ceil(max(nz * scene(n)[0][2], nz2 * dx2) / dx / 8)) * 8
        if s2["tuiles"] == 1: s = s2
        s["intervalle"] = 120
    g = Grille(m, nz, dx, graine); nb = int(np.clip(9e7 / (nz * m * m), 8, 24)); c = SimpleNamespace(**{**REGLAGES, "RELIEF": s["relief"], "LARGEUR": g.L, "CHAINE": 0, "GRAINE": graine})
    relief = montagnes(c); i = (384 + (np.arange(m) + .5) * 256 / m).astype(int); h = relief[np.ix_(i, i)]
    T = np.where(g.z < 11000, 288.15 - .0065 * g.z, 216.65); T = np.where(g.z > 60000, 145., np.where(g.z > 15000, 190., T)); rho = np.maximum(1.225 * np.exp(-g.z / 8500), .05)
    champs = [[], [], []]
    for k in range(nb):
        g.t = k * s["intervalle"] / 60 if s["intervalle"] < 120 else k; peint(g, n, h); f = [g.ql, g.qr, g.qg]
        if mere:
            w = k / (nb - 1); a = [x.copy() for x in f]; peint(g, mere, h); p = S(0, 1, w); f = [np.maximum(b * (1 - p if n.mutation else 1 - .35 * p), x * p) for x, b in zip(a, (g.ql, g.qr, g.qg))]
        for l, x, q in zip(champs, f, (1, 2, 2)):
            x = x / rho[:, None, None]; x = x if q == 1 else x.reshape(nz // 2, 2, m // 2, 2, m // 2, 2).mean((1, 3, 5)); l.append(np.minimum(x, 6e4).astype(np.float16))
    ql, qr, qg = map(np.stack, champs); vent = np.zeros((nb, 3, nz // 4, m // 4, m // 4), np.float16); vent[:, 0] = s["vent"]          # le deplacement lui-meme est fait par visite.py
    if ql.max() <= .01: sys.exit("Nuage vide : c'est un bogue, signale ce nom.")
    ext = float(np.percentile((ql * rho[None, :, None, None])[ql > .01], 80)); s["finesse"] = float(np.clip(ext / .35, .004, 1)); s["nom"] = n.nom.capitalize()
    np.savez(os.path.join(ICI, "nuage_provisoire.npz"), eau_liquide_g_kg=ql, minutes=np.arange(nb) * s["intervalle"] / 60, taille_cellule_m=float(dx), densite_air=rho, pluie_g_kg=qr, glace_g_kg=qg,
             vent_m_s=vent, eclairs_par_min=np.full(nb, s["eclairs"]), temperature_K=T, relief_m=relief, humidite=np.full((nb, nz // 4, m // 4, m // 4), .6, np.float16), chaine=0,
             resume=np.stack([ql.sum((1, 2, 3), dtype=np.float64), ql.max((1, 2, 3)).astype(float)], 1), heure=-1., latitude=45., jour=172, scene=json.dumps(s))
    os.replace(os.path.join(ICI, "nuage_provisoire.npz"), os.path.join(ICI, "nuage.npz")); print(f"{s['nom']} : {nb} images, mailles de {dx} m. Pour le voir : python3 visite.py"); return s


def tests():
    noms = [f"{g} {e}" for e in ESPECES for g in ESPECES[e]]; assert len(noms) == 29, len(noms)
    assert sum(map(len, VARIETES.values())) == 31 and (len(VARIETES), len(PARTICULARITES), len(ANNEXES), len(SPECIAUX)) == (9, 11, 4, 5)
    assert analyse("Ac str tr un").mots == {"translucidus", "undulatus"} and analyse("Stratus stratocumulomutatus").mutation and analyse("Mammatus").genre == "cumulonimbus"
    for faux in ("cirrus incus", "stratus lenticularis", "nimbus", "cumulus humilis congestus", "cirrus stratogenitus", ""):
        try: analyse(faux)
        except ValueError as e: print(f"{faux or '(vide)'} : refusé, {e}")
        else: raise AssertionError(faux)
    print("Tout est bon.")


if __name__ == "__main__":
    mots = [m for i, m in enumerate(sys.argv[1:], 1) if not m.startswith("--") and sys.argv[i - 1] != "--reglages"]
    if "--test" in sys.argv: tests()
    elif "--liste" in sys.argv or not mots: liste()
    else:
        try: calcule(" ".join(mots), int(options().get("GRAINE", 1)))
        except ValueError as e: sys.exit(f"{e}. Tous les mots : python3 atlas.py --liste")
