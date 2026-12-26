"""La planete : une sphere couverte de mailles sans pole ni couture, son relief, sa mer, et l'atmosphere de planete.c.
Le tour complet ramene exactement au point de depart. L'eau et l'air se conservent : voir bilan().

  python3 planete.py             fait vivre la planete et dessine rendu/planete.png
  python3 planete.py 5 terre.bin la meme chose, cinq jours, sur la planete du generateur de Terre, en taille reelle
  python3 planete.py --test      conservation, rotation, tour du monde
"""
import ctypes, os, sys, time, zlib
import numpy as np
from nuage import ICI, charge_c

# ============================ REGLAGES ============================
RAYON    = 637e3     # m. La Terre : 6371e3. Dix fois plus petite, on en fait le tour en 4000 km
ROTATION = 2.4       # heures par tour. Dix fois plus petite que la Terre, elle doit tourner dix fois plus vite pour garder les memes tempetes
JOUR     = 24.       # heures d'un midi a l'autre. Plus court, le sol n'a pas le temps de chauffer assez pour faire naitre des cumulus
SAISON   = None      # degres. Latitude ou le soleil passe au zenith, de -23 a 23, pour une date figee. None : les saisons tournent
DEPART   = 172       # jour de l'annee au premier instant. 172 = 21 juin, 355 = 21 decembre
INCLINE  = 23.44     # degres. Inclinaison de l'axe : 0, plus de saisons
COURANTS = True      # les vents poussent la mer, qui deplace sa chaleur
FACE     = 32        # mailles par cote. La planete en compte 6 x FACE x FACE
GRAINE   = 4         # change les continents
MERS     = .62       # part de la surface sous l'eau
MELANGE, FOND = 29.3, 150.      # m. Epaisseur de la couche de surface de la mer (1,2e8 J/m2/K dans planete.c) et de celle, plus froide, qui la nourrit par en dessous
# ==================================================================
SIGMA = np.array([1, .97, .92, .85, .76, .66, .56, .46, .36, .26, .17, .09, 0.])
K, G, RD, P0 = len(SIGMA) - 1, 9.81, 287., 1e5
unit = lambda a: a / np.linalg.norm(a, axis=-1, keepdims=True)


class Terrain:
    """Relief de la planete : une hauteur (m, negative en mer) pour toute direction depuis le centre. A remplacer par le monde du joueur :
    il suffit d'une fonction altitude(points unitaires) qui donne toujours la meme valeur au meme endroit."""
    def __init__(self, graine=GRAINE):
        a = np.random.default_rng(graine); self.ondes = []; f = 1.6
        for o in range(15): self.ondes.append((f, 1.9**-o if o else 1., unit(a.standard_normal((6, 3))), a.uniform(0, 6.283, 6))); f *= 1.9      # jusqu'a 60 m de long
        p = unit(a.standard_normal((20000, 3))); self.seuil = np.quantile(self.brut(p, 4), MERS)

    def brut(self, p, detail=15):
        h = 0.; q = p
        for f, g, d, ph in self.ondes[:detail]:
            q = q + .35 / f * np.sin(f * 1.3 * q[..., [1, 2, 0]] + ph[:3]); h = h + g * np.sin(f * (q @ d.T) + ph).sum(-1) / 2.4     # les ondes se tordent entre elles : cotes decoupees
        return h

    def altitude(self, p, detail=15):
        h = self.brut(p, detail) - self.seuil; return np.where(h > 0, 1500 * h * (.35 + .65 * np.clip(h, 0, 1.5)), 3000 * h)


class Releve:
    """La planete du generateur de Terre : out/terre.bin, 4320 x 2160 en latitude-longitude, 10 km. Le premier champ est l'altitude."""
    def __init__(self, fichier): self.h = np.fromfile(fichier, np.float32, 4320 * 2160).reshape(2160, 4320); self.nom = f"{os.path.abspath(fichier)} {zlib.crc32(self.h)}"

    def altitude(self, p, detail=15):
        y = np.clip((.5 - np.arcsin(np.clip(p[..., 2], -1, 1)) / np.pi) * 2160 - .5, 0, 2158.999); x = (np.arctan2(p[..., 1], p[..., 0]) / (2 * np.pi) + .5) * 4320 - .5; i, j = np.floor(x).astype(int), y.astype(int); x, y, d = x - i, y - j, (i + 1) % 4320; i = i % 4320
        return (self.h[j, i] * (1 - x) + self.h[j, d] * x) * (1 - y) + (self.h[j + 1, i] * (1 - x) + self.h[j + 1, d] * x) * y


class Grille(ctypes.Structure):
    _fields_ = [(k, ctypes.c_int) for k in "CEK"] + [(k, ctypes.c_void_p) for k in ("ab", "loin", "nl", "cote", "aire", "r", "phis", "sig")] + [("omega", ctypes.c_double)]


def sphere(n):
    """Cube gonfle en sphere. Rend centres, aires (part de la sphere), aretes (deux mailles, normale x longueur), les 4 aretes de chaque maille et les 2 coins de chaque arete (normale = du premier au second, tourne d'un quart de tour)."""
    t = np.tan(np.linspace(-np.pi / 4, np.pi / 4, n + 1)); y, x = np.meshgrid(t, t, indexing="ij"); u = np.ones_like(x)
    coins = unit(np.stack([np.stack(f, -1) for f in ((u, x, y), (-x, u, y), (-u, -x, y), (x, -u, y), (-y, x, u), (y, x, -u))]))
    A, B, D, E = coins[:, :-1, :-1], coins[:, :-1, 1:], coins[:, 1:, 1:], coins[:, 1:, :-1]
    tri = lambda a, b, c: 2 * np.arctan2(abs((a * np.cross(b, c)).sum(-1)), 1 + (a * b).sum(-1) + (b * c).sum(-1) + (a * c).sum(-1))
    aire = (tri(A, B, D) + tri(A, D, E)).ravel(); r = unit(A + B + D + E).reshape(-1, 3); C = len(r); vus, ab, nl, bouts, noms = {}, [], [], [], {}; cote = np.zeros((C, 4), np.int32)
    paires = [(q[0].reshape(-1, 3), q[1].reshape(-1, 3)) for q in ((A, E), (B, D), (A, B), (E, D))]         # gauche, droite, bas, haut : j et j^1 se font face
    for j, (p, q) in enumerate(paires):
        for c, cle in enumerate(map(tuple, np.round((p + q) * 1e6).astype(np.int64))):
            if cle in vus: e = vus[cle]; ab[e][1] = c
            else:
                e = vus[cle] = len(ab); ab.append([c, -1]); a = np.cross(q[c] - p[c], unit(p[c] + q[c])); sens = np.sign(a @ (p[c] + q[c] - 2 * r[c])); nl.append(a * sens); bouts.append([noms.setdefault(tuple(np.round(u * 1e6).astype(np.int64) + 0), len(noms)) for u in (p[c], q[c])][::int(sens)])
            cote[c, j] = e
    ab = np.array(ab, np.int32); assert len(ab) == 2 * C and ab.min() >= 0; loin = np.empty_like(ab)
    for k in (0, 1):
        c = ab[:, k]; j = (cote[c] == np.arange(len(ab))[:, None]).argmax(1); f = cote[c, j ^ 1]; loin[:, k] = np.where(ab[f, 0] == c, ab[f, 1], ab[f, 0])
    return r, aire, ab, loin, np.array(nl), cote, np.array(bouts)


class Mer:
    """La mer sous le vent, en deux couches (Codron 2012) : la surface, dont planete.c tient la temperature, et l'eau plus froide du dessous.
    Les grands tourbillons viennent du vent, de la rotation et des cotes (Stommel 1948), sur toute la profondeur. La derive de surface (Ekman) part de cote ;
    la ou elle s'ecarte, l'eau froide remonte. La chaleur ne fait que changer de place."""
    def __init__(self, p, bouts):
        from scipy.sparse import csr_matrix, diags
        from scipy.sparse.linalg import splu
        self.p = p; E, V = len(p.ab), bouts.max() + 1; e = np.arange(E); un = np.ones(E); a, b = p.ab.T; self.eau = p.terre <= .5; self.libre = self.eau[a] & self.eau[b]; f = 2 * p.omega * p.r[:, 2]; self.f, self.frein = f, .07 * 2 * p.omega
        self.d = (p.r[b] - p.r[a]) * p.rayon; self.long = np.linalg.norm(p.nl, axis=1); self.B = B = csr_matrix((np.r_[un, -un], (np.r_[e, e], np.r_[bouts[:, 1], bouts[:, 0]])), (E, V)); self.C = C = csr_matrix((np.r_[un, -un], (np.r_[e, e], np.r_[b, a])), (E, p.C))
        M = csr_matrix((np.full(8 * p.C, .125), (np.repeat(np.arange(p.C), 8), bouts[p.cote].ravel())), (p.C, V)); r = 2 * p.omega * p.pas_h * np.where(self.libre, 1, 1e6)      # le courant du bord ouest fait une maille ; les terres freinent tant que rien n'y passe : chaque continent trouve seul sa valeur, et un courant peut faire le tour du pole
        self.A = splu((B.T @ (diags(.5 * (f[a] + f[b])) @ C @ M + diags(r * np.linalg.norm(self.d, axis=1) / self.long) @ B))[1:, 1:].tocsc()); self.vent = np.zeros((3, p.C)); self.poids = self.duree = 0.; self.tourbillons = self.derive = np.zeros(E)

    def pousse(self, duree):
        """Retient la poussee du vent. Les courants suivent sa moyenne sur un mois."""
        V = self.p.Q[2:, 0]; x = 1 - np.exp(-duree / (30 * 86400)); self.vent += x * (1.2 * 1.3e-3 * np.sqrt((V**2).sum(0) + 9) * V * self.eau / 1025 - self.vent); self.poids += x * (1 - self.poids); self.duree += duree

    def coule(self):
        """Deplace la chaleur de la mer depuis le dernier appel."""
        p, (a, b) = self.p, self.p.ab.T; T = self.vent / self.poids; aux = lambda v: .5 * (v[:, a] + v[:, b]).T * self.libre[:, None]
        self.tourbillons = self.B @ np.r_[0, self.A.solve((self.B.T @ (aux(T) * self.d).sum(1))[1:])] * self.libre                       # m3/s a travers chaque arete
        self.derive = (aux((self.frein * T - self.f * np.cross(p.r, T.T).T) / (self.frein**2 + self.f**2)) * p.nl).sum(1); part = MELANGE / (MELANGE + FOND); haut, bas = part * self.tourbillons + self.derive, (1 - part) * self.tourbillons - self.derive
        monte = -(self.C.T @ haut); fois = int(np.ceil(self.duree / 86400 * max(1, 86400 * 2 * max((self.C.T.__abs__() @ abs(haut) / p.aire).max() / MELANGE, (self.C.T.__abs__() @ abs(bas) / p.aire).max() / FOND)))); dt = self.duree / fois; self.duree = 0.
        am, bm = p.loin.T; remous = 1000 * self.long / np.linalg.norm(self.d, axis=1) * self.libre                                        # m2/s : les petits tourbillons melangent
        def porte(F, x, h): x = np.maximum(x, 271.35); g = x[b] - x[a]; q = lambda u, v: np.where(u * v > 0, u * v / np.where(u + v == 0, 1, u + v), 0); return self.C.T @ (F * np.where(F > 0, x[a] + q(np.where(self.eau[am], x[a] - x[am], 0), g), x[b] - q(np.where(self.eau[bm], x[bm] - x[b], 0), g)) - remous * h * g)
        for _ in range(fois):
            t, u = p.Ts, p.fond; ech = np.where(monte > 0, monte * np.maximum(u, 271.35), monte * np.maximum(t, 271.35))
            dt_, du = (porte(haut, t, MELANGE) + ech) * dt / (p.aire * MELANGE), (porte(bas, u, FOND) - ech) * dt / (p.aire * FOND); t[self.eau] += dt_[self.eau]; u[self.eau] += du[self.eau]
            m = self.eau & (u > t); x = part * t[m] + (1 - part) * u[m]; t[m] = u[m] = x                                                  # une eau plus froide que celle du dessous y plonge

    def chaleur(self): p = self.p; return 4.1e6 * ((MELANGE * p.Ts + FOND * p.fond) * p.aire)[self.eau].sum()

class Planete:
    def __init__(self, face=FACE, rayon=RAYON, rotation=ROTATION, terrain=None):
        self.rayon, self.omega, self.t, self.terrain = rayon, 2 * np.pi / (rotation * 3600), 0., terrain or Terrain()
        self.r, aire, self.ab, self.loin, nl, self.cote, bouts = sphere(face); self.C = C = len(self.r); self.aire, self.nl = aire * rayon**2, nl * rayon; self.pas_h = np.sqrt(4 * np.pi / C)
        a = np.random.default_rng(1); e = unit(self.r[:, None] + a.normal(0, .3 * self.pas_h, (C, 24, 3))); h = self.terrain.altitude(e, 9)      # relief moyen de la maille
        self.terre = (h > 0).mean(1).round(); self.haut = np.maximum(h, 0).mean(1); self.phis = G * self.haut
        lat = np.arcsin(self.r[:, 2]); T0 = 301 - 38 * np.sin(lat)**2; self.Ts = T0 - .0065 * self.haut
        self.ps = P0 * np.exp(-self.haut * G / (RD * 280)); s = .5 * (SIGMA[1:] + SIGMA[:-1]); self.Q = np.zeros((5, K, C)); p = s[:, None] * self.ps
        T = np.maximum(T0 * (p / P0)**.19, 205.); self.Q[0] = T / (p / P0)**(RD / 1005); es = 610.94 * np.exp(17.625 * (T - 273.15) / (T - 30.11)); self.Q[1] = np.where(p > 2e4, .7 * .622 * es / p * s[:, None], 1e-6)
        self.Q[2:] += a.normal(0, .5, (3, K, C)); self.Q[2:] -= np.einsum("ikc,ci->kc", self.Q[2:], self.r) * self.r.T[:, None]
        self.sol, self.mer, self.couvert, self.pluie, self.evap = np.where(self.terre > .5, 75., 0), np.zeros(C), np.zeros(C), np.zeros(C), np.zeros(C)
        self.etages, self.eaux, self.espace = np.zeros((3, C)), np.zeros((3, C)), np.zeros((2, C))
        self.fond = self.Ts - 7 * np.cos(lat)**2; self.courants = Mer(self, bouts) if COURANTS else None
        self.lib = charge_c("planete"); self.sig = SIGMA.copy(); self.g = Grille(C, len(self.ab), K, *(x.ctypes.data for x in (self.ab, self.loin, self.nl, self.cote, self.aire, self.r, self.phis, self.sig)), self.omega)
        self.dt = .75 * .72 * self.pas_h * rayon / 340

    def soleil(self, t=None):
        """Direction du soleil, dans le repere qui tourne avec la planete."""
        t = self.t if t is None else t; a, d = -2 * np.pi / (JOUR * 3600) * t, np.arcsin(np.sin(np.radians(INCLINE)) * np.sin(2 * np.pi * (DEPART + t / 86400 - 80) / 365)) if SAISON is None else np.radians(SAISON); return np.array([np.cos(a) * np.cos(d), np.sin(a) * np.cos(d), np.sin(d)])

    def avance(self, duree):
        """Fait vivre la planete pendant duree secondes. La colonne d'air (soleil, pluie) est revue toutes les 5 minutes au plus."""
        ptr = lambda *t: [x.ctypes.data_as(ctypes.c_void_p) for x in t]; reste = duree
        while reste > 1e-6:
            bloc = min(reste, 300.); m = max(int(np.ceil(bloc / self.dt)), 1)
            self.lib.avance(ctypes.byref(self.g), ctypes.c_double(bloc / m), m, *ptr(self.ps, self.Q)); cosz = self.r @ self.soleil(self.t + bloc / 2)
            self.lib.colonnes(ctypes.byref(self.g), ctypes.c_double(bloc), *ptr(self.ps, self.Q, cosz, self.terre, self.Ts, self.sol, self.mer, self.couvert, self.pluie, self.evap, self.etages, self.eaux, self.espace)); self.t += bloc; reste -= bloc
            if self.courants:
                self.courants.pousse(bloc)
                if self.courants.duree >= 21600: self.courants.coule()

    def corrige(self, c, pluie, evap, LV):
        """Ajoute a la maille c de la pluie et de l'evaporation (kg/m2, ou en retire), prises et rendues dans la meme colonne : le total ne change pas."""
        m = -np.diff(SIGMA) * self.ps[c] / G; eau = self.Q[1, :, c] * m; pi = (.5 * (SIGMA[1:] + SIGMA[:-1]) * self.ps[c] / P0)**(RD / 1005); sol = self.sol if self.terre[c] > .5 else self.mer
        dispo = self.sol[c] if self.terre[c] > .5 else np.inf; pluie = np.clip(pluie, -.5 * dispo, .3 * eau.sum()); part = eau / eau.sum()
        self.Q[1, :, c] -= pluie * part / m; self.Q[0, :, c] += LV * pluie * part / (1005 * m * pi); sol[c] += pluie; self.pluie[c] += pluie                # la pluie en plus a chauffe l'air
        evap = np.clip(evap, -.3 * self.Q[1, 0, c] * m[0], .5 * dispo); self.Q[1, 0, c] += evap / m[0]; sol[c] -= evap; self.evap[c] += evap; self.Ts[c] -= LV * evap / (4e5 if self.terre[c] > .5 else 1.2e8)

    def bilan(self):
        """Kilos d'air et d'eau de toute la planete : en l'air, dans le sol, et gain de la mer."""
        m = self.ps * self.aire / G; return m.sum(), (self.Q[1] * -np.diff(SIGMA)[:, None] * m).sum() + ((self.sol + self.mer) * self.aire).sum()


    def garde(self, fichier): np.savez(fichier, t=self.t, **{k: getattr(self, k) for k in ("ps", "Q", "Ts", "sol", "mer", "couvert", "fond", "etages", "eaux")}, vent=self.courants.vent if self.courants else 0, poids=self.courants.poids if self.courants else 0, cle=self.cle())

    def cle(self): return repr((self.C, self.rayon, self.omega, JOUR, SAISON, DEPART, INCLINE, COURANTS, getattr(self.terrain, "nom", (GRAINE, MERS)), SIGMA.tolist()))

    def reprend(self, fichier):
        """Relit une planete deja vivante. Faux si elle a ete faite avec d'autres reglages."""
        if not os.path.exists(fichier): return False
        d = np.load(fichier)
        if str(d["cle"]) != self.cle(): return False
        self.t = float(d["t"])
        for k in ("ps", "Q", "Ts", "sol", "mer", "couvert", "fond", "etages", "eaux"): getattr(self, k)[...] = d[k]
        if self.courants: self.courants.vent[...] = d["vent"]; self.courants.poids = float(d["poids"])
        return True


def image(p, fichier=None, taille=360):
    """Carte plane de la planete : relief, nuages, pluie, vent."""
    from scipy.spatial import cKDTree
    from PIL import Image
    la, lo = np.meshgrid(np.linspace(np.pi / 2, -np.pi / 2, taille), np.linspace(-np.pi, np.pi, 2 * taille), indexing="ij"); d = np.stack([np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)], -1)
    w, i = cKDTree(p.r).query(d, k=4); w = 1 / (w + 1e-6)**2; w /= w.sum(-1, keepdims=True); f = lambda x: (x[i] * w).sum(-1)
    h = p.terrain.altitude(d, 9); vert = np.clip(f(p.sol) / 100, 0, 1)[..., None]; c = np.where((h > 0)[..., None], (1 - vert) * [.62, .54, .38] + vert * [.24, .40, .20] + np.clip(h / 6000, 0, .4)[..., None], np.array([.07, .20, .33]) + np.clip(h / 6000 + .12, 0, .12)[..., None])
    c = np.where((f(p.Ts) < 270)[..., None], [.9, .93, .96], c); n = np.clip(f(p.couvert), 0, 1)[..., None] * .92; c = c * (1 - n) + n; jour = np.clip((d @ p.soleil()) * 3 + .4, .16, 1)[..., None]; x = (np.clip(c * jour, 0, 1) * 255).astype(np.uint8)
    if fichier: Image.fromarray(x).save(fichier)
    return x


def tests():
    # Geometrie : les aires font une sphere entiere, et chaque maille est fermee
    r, aire, ab, loin, nl, cote, bouts = sphere(16); print(f"Aire : {aire.sum() / (4 * np.pi):.12f} sphere"); assert abs(aire.sum() / (4 * np.pi) - 1) < 1e-12
    # Une planete entierement en mer : rien ne se perd, ni aux aretes ni aux coins du cube
    p = Planete(16, terrain=type("Plat", (), {"altitude": lambda s, q, detail=0: np.full(q.shape[:-1], -100.)})()); a = p.bilan()
    p.avance(6 * 3600); b = p.bilan(); print(f"Six heures de planete : air {b[0] / a[0] - 1:+.0e}, eau {(b[1] - a[1]) / a[1]:+.0e}"); assert abs(b[0] / a[0] - 1) < 1e-12 and abs(b[1] - a[1]) < 1e-12 * a[1]
    assert p.Q[1].min() >= -1e-9 and np.isfinite(p.Q).all() and abs(np.einsum("ikc,ci->kc", p.Q[2:], p.r)).max() < 1e-9            # pas d'eau negative, vent tangent
    c = 7; a = p.bilan()[1]; p.corrige(c, 3., -1., 2.5e6); b = p.bilan()[1]; print(f"Pluie rendue par la loupe : eau {(b - a) / a:+.0e}"); assert abs(b - a) < 1e-12 * a
    # Courants : la chaleur se conserve, rien ne traverse les cotes, une mer partout a la meme temperature n'est pas changee
    p = Planete(16); m = p.courants; lat = np.arcsin(p.r[:, 2]); m.vent[:] = -1e-4 * np.cos(3 * lat) * np.cross([0, 0, 1.], p.r).T * m.eau; m.poids = 1.; a = m.chaleur(); t0 = p.Ts.copy(); m.duree = 30 * 86400.; m.coule(); b = m.chaleur(); q = np.zeros(p.C); np.add.at(q, p.ab[:, 1], m.tourbillons); np.add.at(q, p.ab[:, 0], -m.tourbillons)
    print(f"Courants : chaleur {b / a - 1:+.0e}, jusqu'a {abs(p.Ts - t0)[m.eau].max():.1f} degC en un mois"); assert abs(b / a - 1) < 1e-12 and (p.Ts == t0)[~m.eau].all() and abs(q[m.eau]).max() < 1e-4 * abs(m.tourbillons).max()
    p.Ts[:] = p.fond[:] = 290.; m.duree = 86400.; m.coule(); assert abs(p.Ts - 290)[m.eau].max() < 1e-3
    hiver = p.soleil(0)[2], p.soleil(182.5 * 86400)[2]; assert SAISON is not None or hiver[0] > .39 and hiver[1] < -.39
    t = Terrain(); q = unit(np.random.default_rng(0).standard_normal((50000, 3))); h = t.altitude(q); print(f"Mers {(h < 0).mean() * 100:.0f} %, sommet {h.max():.0f} m"); assert abs((h < 0).mean() - MERS) < .05
    print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(tests())
    reelle = next((a for a in sys.argv[1:] if a.endswith(".bin")), None); garde = os.path.join(ICI, "terre.npz" if reelle else "planete.npz"); p = Planete(rayon=6371e3, rotation=24., terrain=Releve(reelle)) if reelle else Planete(); p.reprend(garde) and print("On reprend la planete la ou elle en etait"); b = p.bilan(); depart = p.t; t = time.time(); jours = next((float(a) for a in sys.argv[1:] if not a.endswith(".bin")), 5)
    print(f"{p.C} mailles de {p.pas_h * p.rayon / 1e3:.0f} km, pas de {p.dt:.0f} s")
    while p.t < depart + jours * 86400:
        p.avance(43200); a = p.bilan(); v = np.sqrt((p.Q[2:]**2).sum(0)); lat = np.degrees(np.arcsin(p.r[:, 2])); z = [np.average(p.Ts[m], weights=p.aire[m]) - 273.15 for m in (abs(lat) < 20, (abs(lat) > 40) & (abs(lat) < 60), abs(lat) > 70)]
        print(f"jour {p.t / 86400:4.1f} | vent max {v.max():3.0f} m/s, au sol {v[0].mean():4.1f} | sol {z[0]:3.0f} / {z[1]:3.0f} / {z[2]:3.0f} degC | pluie {np.average(p.pluie, weights=p.aire) * 2:.1f} mm/j, evaporation {np.average(p.evap, weights=p.aire) * 2:.1f} | nuages {np.average(p.couvert, weights=p.aire) * 100:.0f} % | air {a[0] / b[0] - 1:+.0e}, eau {(a[1] - b[1]) / (a[1] - (p.mer * p.aire).sum()):+.0e} | {time.time() - t:.0f} s", flush=True); p.pluie[:] = p.evap[:] = 0
    p.garde(garde); os.makedirs(os.path.join(ICI, "rendu"), exist_ok=True); image(p, os.path.join(ICI, "rendu", "planete.png")); print("rendu/planete.png")
