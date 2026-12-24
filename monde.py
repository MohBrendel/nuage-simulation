"""Un monde vivant : la planete entiere en grandes mailles, et autour du joueur un domaine fin ou naissent les vrais nuages.

Le domaine fin est une loupe. L'air qui en sort d'un cote y rentre de l'autre, et sa moyenne, a chaque altitude, suit le vent,
la chaleur et l'humidite de la planete a l'endroit ou l'on se trouve. En retour il lui rend sa pluie et
son evaporation a la place de celles que la planete avait estimees a cet endroit. Seule la planete tient les comptes : l'eau et l'air se
conservent donc exactement, que le joueur marche, vole, ou fasse le tour du monde. C'est ce calcul que le plugin Unreal fera vivre.

  python3 monde.py              deux heures au-dessus d'une terre chaude et humide, a revoir avec visite.py
  python3 monde.py 12 45        au meme endroit de la planete : latitude, longitude
  python3 monde.py --test       tour complet de la planete
"""
import json, os, sys, time
import numpy as np
import carte, planete
from nuage import ICI, H, LV
from planete import G, K, P0, RD, SIGMA, unit

CP = 1005.


class Monde:
    def __init__(self, p, ici, n=128, d=100., haut=12800., ctx=None):
        """p : la planete. ici : direction du joueur depuis le centre. n mailles de d metres."""
        self.p, self.n, self.d, self.nz, self.R = p, n, d, 4 * round(haut / d / 4), p.rayon; self.z = (np.arange(self.nz) + .5) * d; self.t = p.t
        self.P = unit(np.asarray(ici, float)); a = np.cross([0, 0, 1.], self.P); self.ex = unit(a) if np.linalg.norm(a) > 1e-9 else np.array([1., 0, 0]); self.ey = np.cross(self.P, self.ex)
        self.x = (np.arange(n) + .5 - n / 2) * d; self.reste, self.chemin, self.pas = np.zeros(2), 0., 0
        from scipy.spatial import cKDTree
        self.arbre = cKDTree(p.r); self.t00 = 288.; self.terrain(np.ones((n, n), bool)); prof = self.air(); nz = self.nz
        etat = np.zeros((7, nz + 2 * H, n + 2 * H, n + 2 * H), np.float32); c = (slice(H, -H),) * 3
        for f, a in ((0, prof[7]), (1, prof[8]), (3, prof[9]), (4, prof[10])): etat[(f, *c)] = np.asarray(a)[:, None, None]
        etat[(3, *c)] += .3 * np.random.default_rng(1).uniform(-1, 1, (nz, n, n)) * (self.z < 1000)[:, None, None]
        self.g = carte.Carte(ctx or carte.contexte(), etat, prof, self.surface(), self.sol, nz, n, H, dx=d, t00=self.t00, force=1., seuil=1e-3, echelle=1., Tmer=0., diffus=0.); self.g.projette(self.g.etat); self.soleil()
        self.vu = np.zeros(4); self.planete_vu = self.releve()

    # --- Ou l'on est ---
    def points(self, X, Y): return unit(self.P + (np.asarray(X)[..., None] * self.ex + np.asarray(Y)[..., None] * self.ey) / self.R)

    def terrain(self, neuf):
        """Relief des mailles neuves ; les autres gardent le leur."""
        X, Y = np.meshgrid(self.x, self.x); q = self.points(X[neuf], Y[neuf]); h = self.p.terrain.altitude(q); lit = lambda nom, v: getattr(self, nom, np.zeros((self.n, self.n), np.float32)).copy()
        for nom, v in (("h", h), ("eau", h < 0), ("Ts", self.pres(q, self.p.Ts) - .0065 * (np.maximum(h, 0) - self.pres(q, self.p.haut))), ("humide", np.clip(self.pres(q, self.p.sol) / 75, .08, .6))): a = lit(nom, v); a[neuf] = v; setattr(self, nom, a)
        mer = self.eau > 0; self.Ts[mer & neuf] = self.pres(self.points(X[mer & neuf], Y[mer & neuf]), self.p.Ts, 0) if (mer & neuf).any() else 0
        h = np.maximum(self.h, 0); self.pente = np.gradient(h, self.d)[::-1]
        b = np.clip((np.minimum(np.arange(self.n), self.n - 1 - np.arange(self.n)) + .5) / (self.n / 8), 0, 1); b = b * b * (3 - 2 * b); b = np.minimum.outer(b, b); bord = np.concatenate([h[0], h[-1], h[:, 0], h[:, -1]]).mean()
        self.sol = np.clip(np.round((h * b + bord * (1 - b)) / self.d), 0, self.nz - 8).astype(np.int32)                 # pour l'air, les bords opposes se raccordent

    def voisines(self, q, terre=None):
        """Mailles de la planete autour des points q, et leurs poids. Ils varient sans saut quand on avance."""
        w, i = self.arbre.query(q, k=8); r = w[..., -1:]; w = (1 - w / np.maximum(r, 1e-12))**2; w = np.where(w.sum(-1, keepdims=True) > 0, w, 1)
        if terre is not None: m = w * (self.p.terre[i] == terre); w = np.where(m.sum(-1, keepdims=True) > 0, m, w)
        return i, w / w.sum(-1, keepdims=True)

    def pres(self, q, champ, terre=None): i, w = self.voisines(q, terre); return (champ[..., i] * w).sum(-1)

    def surface(self):
        mer = self.eau > 0; nul = np.zeros((self.n, self.n)); return nul, nul, np.where(mer, 1, self.humide), self.Ts, self.Ts, np.where(mer, 1e9, 1.3e5), nul

    # --- Ce que la planete donne ---
    def air(self):
        """Profils de l'air au-dessus du joueur, a chaque hauteur du domaine fin."""
        p = self.p; i, w = self.voisines(self.P); ps, haut = (p.ps[i] * w).sum(), (p.haut[i] * w).sum(); th, q, *V = (p.Q[..., i] * w).sum(-1); s = .5 * (SIGMA[1:] + SIGMA[:-1]); T = th * (s * ps / P0)**(RD / CP)
        z, h = np.zeros(K), haut
        for k in range(K): z[k] = h + RD * T[k] / G * np.log(SIGMA[k] / s[k]); h += RD * T[k] / G * np.log(SIGMA[k] / SIGMA[k + 1]) if k < K - 1 else 0
        V = np.array(V); f = lambda a: np.interp(self.z, z, a); th, q, u, v = f(th), np.maximum(f(q), 0), f(self.ex @ V), f(self.ey @ V)
        p0 = ps * np.exp(G * haut / (RD * T[0])); ex = (p0 / P0)**(RD / CP) - np.cumsum(G * self.d / (CP * th)) + .5 * G * self.d / (CP * th); pr = P0 * ex**(CP / RD); rho = pr / (RD * th * ex); rf = np.concatenate([rho[:1], .5 * (rho[1:] + rho[:-1]), rho[-1:]])
        zero = np.zeros(self.nz); froid = np.where(self.z < 11000, 1.7 / 86400, 0) / ex; eponge = np.clip((self.z / (self.nz * self.d) - .8) / .2, 0, 1) / 60
        return rho, rf, th * (1 + .61 * q), ex, pr, froid, eponge, u, v, th - self.t00, q, zero, zero, zero, zero + 1

    def suit(self, duree):
        """Rapproche la moyenne du domaine de l'air de la planete : vite en altitude, lentement pres du sol ou le domaine fin fait mieux, et a mesure qu'on avance."""
        a = list(self.air()); m = self.g.moyennes(); x = 1 - np.exp(-duree / np.interp(self.z, [1000, 3000], [7200, 1200]) - self.chemin / (self.n * self.d)); self.chemin = 0.
        a[11:] = x * (a[7] - m[0]), x * (a[8] - m[1]), x * (a[9] - m[2]), 1 + x * np.clip(a[10] / np.maximum(m[3], 1e-9) - 1, -.5, 1); self.g.decor(a, self.sol); self.g.va("AJOUTE", self.g.etat)

    def soleil(self):
        """Soleil recu par chaque pente. shortcut: les montagnes ne se font pas d'ombre, a reprendre d'Unreal qui la connait deja"""
        s = self.p.soleil(); x, y, z = s @ self.ex, s @ self.ey, s @ self.P; direct = np.zeros((self.n, self.n), np.float32); diffus = 0.
        if z > 0: direct[:] = 1361 * .7**((1 / (z + .02))**.678) * np.maximum(z - x * self.pente[0] - y * self.pente[1], 0); diffus = .12 * 1361 * z + 5
        self.g.surf.write(direct.tobytes(), 24 * self.n**2)
        for q in self.g.p.values(): self.g.regle(q, {"diffus": diffus})

    # --- Ce que la loupe rend ---
    def releve(self): c = self.ou(); return c, self.p.pluie[c], self.p.evap[c]

    def ou(self): return int(self.arbre.query(self.P)[1])

    def rend(self):
        """Remplace, dans la maille de la planete ou l'on se trouve, la pluie et l'evaporation estimees par celles du domaine fin."""
        p, (c, pluie, evap) = self.p, self.planete_vu; vu = self.g.comptes() / self.n**2; fin = vu - self.vu; self.vu = vu; a = min((self.n * self.d)**2 / p.aire[c], 1.)
        p.corrige(c, a * (fin[0] - (p.pluie[c] - pluie)), a * (fin[3] - (p.evap[c] - evap)), LV); self.planete_vu = self.releve()

    # --- Le temps et le mouvement ---
    def bouge(self, dx, dy):
        """Le joueur avance de dx, dy metres. Le domaine le suit par bonds de 4 mailles, et tourne avec la surface de la planete."""
        self.reste += dx, dy; pas = 4 * np.trunc(self.reste / (4 * self.d)).astype(int)
        while pas.any():
            un = np.clip(pas, -self.n, self.n); self.saute(un); pas -= un

    def saute(self, pas):
        m = pas * self.d; self.reste -= m; a = np.linalg.norm(m) / self.R; t = unit(m[0] * self.ex + m[1] * self.ey); n = np.cross(self.P, t); u, v = self.ex @ t, self.ex @ n
        self.P, t = unit(self.P * np.cos(a) + t * np.sin(a)), t * np.cos(a) - self.P * np.sin(a); self.ex = unit(u * t + v * n); self.ex = unit(self.ex - (self.ex @ self.P) * self.P); self.ey = np.cross(self.P, self.ex)
        self.Ts = np.frombuffer(self.g.surf.read(4 * self.n**2, 12 * self.n**2), np.float32).reshape(self.n, self.n).copy(); i = np.arange(self.n); neuf = np.ones((self.n, self.n), bool)
        x, y = ((i + s >= 0) & (i + s < self.n) for s in pas); neuf[np.ix_(y, x)] = False
        for nom in ("h", "eau", "Ts", "humide"): setattr(self, nom, np.roll(getattr(self, nom), (-pas[1], -pas[0]), (0, 1)))
        self.terrain(neuf); self.g.surf.write(np.stack([np.asarray(a, np.float32) for a in self.surface()])); self.g.decor(self.air(), self.sol); self.g.glisse(pas); self.soleil(); self.chemin += np.linalg.norm(m)

    def avance(self, duree, pas_max=1e9):
        """Fait vivre le monde. La planete et la loupe s'echangent leurs nouvelles toutes les deux minutes."""
        fin = self.t + duree
        while self.t < fin - 1e-6:
            bloc = min(120., fin - self.t); self.p.avance(bloc); self.suit(bloc); self.soleil(); but = self.t + bloc; f = 2 * self.p.omega * self.P[2]
            while self.t < but - 1e-6:
                vit = self.g.vitesse()
                if not np.isfinite(vit): raise FloatingPointError("Le domaine fin diverge")
                dt = min(self.d / max(vit, 1e-6), 10., but - self.t, pas_max); self.g.pas(dt, terre=True, frotte=True, corio=f); self.t += dt; self.pas += 1
            self.t = but; self.rend()

    def lit(self):
        """Champs du domaine fin : u v w th q qr qg, eau condensee."""
        self.g.condense(); f = (self.nz, self.n, self.n); return np.frombuffer(self.g.etat.read(), np.float32).reshape(7, *f), np.frombuffer(self.g.eau.read(4 * self.g.N), np.float32).reshape(f)


def coin_chaud(p):
    """Une terre basse, humide et peu couverte, en milieu de matinee : bon endroit pour voir naitre des cumulus."""
    s = p.soleil(); est = np.cross([0, 0, 1.], p.r); heure = np.degrees(np.arctan2(est @ s, p.r @ s)); lat = np.degrees(np.arcsin(p.r[:, 2])); ok = (p.terre > .5) & (abs(lat) < 35) & (heure > 5) & (heure < 45) & (p.haut < 900) & (p.couvert < .6)
    return p.r[np.where(ok, p.Q[1, 1], -1).argmax()] if ok.any() else p.r[np.where((p.terre > .5) & (abs(lat) < 35), p.Q[1, 1], -1).argmax()]


def filme(m, duree, intervalle=30., fichier=os.path.join(ICI, "nuage.npz")):
    """Fait vivre le monde et garde des images au format de visite.py."""
    n, nz = m.n, m.nz; bloc = lambda a, k: a.reshape(nz // k, k, n // k, k, n // k, k).mean((1, 3, 5)); im = {k: [] for k in "ql qr qg v h t".split()}; debut = time.time()
    for i in range(int(duree / intervalle) + 1):
        if i: m.avance(intervalle)
        s, ql = m.lit(); a = m.air(); T = (s[3] + m.t00 + np.frombuffer(m.g.eau.read(4 * m.g.N, 4 * m.g.N), np.float32).reshape(ql.shape)) * a[3][:, None, None]; e = 610.94 * np.exp(17.625 * (T - 273.15) / (T - 30.11)); rh = np.clip((s[4] - ql) / (.622 * e / a[4][:, None, None]), 0, 1)
        for k, v in (("ql", ql * 1e3), ("qr", bloc(s[5], 2) * 1e3), ("qg", bloc(s[6], 2) * 1e3), ("v", np.stack([bloc(x, 4) for x in s[:3]])), ("h", bloc(rh, 4))): im[k].append(v.astype(np.float16))
        im["t"].append(i * intervalle / 60)
        if i % 20 == 0: print(f"{i * intervalle / 60:4.0f} min | montee max {s[2].max():4.1f} m/s | nuage {ql.max() * 1e3:4.2f} g/kg, {(ql.max(0) > 1e-5).mean() * 100:3.0f} % du ciel | pluie {m.vu[0]:.2f} mm | {time.time() - debut:4.0f} s", flush=True)
    x = (np.arange(1024) + .5 - 512) * 4 * n * m.d / 1024; ql = np.array(im["ql"]); h = m.p.terrain.altitude(m.points(*np.meshgrid(x, x))); z = m.p.soleil() @ m.P
    np.savez_compressed(fichier, eau_liquide_g_kg=ql, minutes=np.array(im["t"]), taille_cellule_m=m.d, densite_air=a[0], pluie_g_kg=np.array(im["qr"]), glace_g_kg=np.array(im["qg"]), vent_m_s=np.array(im["v"]), humidite=np.array(im["h"]), eclairs_par_min=np.zeros(len(ql)),
                        temperature_K=(a[9] + m.t00) * a[3], cumul_mm=np.zeros((len(ql), 2)), relief_m=h.astype(np.float32), chaine=0, heure=-1, latitude=0, jour=172, resume=np.array([(q.sum(dtype=np.float64), q.max()) for q in ql.astype(np.float32)]), suivi=np.zeros((0, 7)), axes=[], bases=[],
                        vue=json.dumps(dict(nom="Monde", camera=[.8, .3, None], soleil=[max(float(np.degrees(np.arcsin(z))), 5.), 65])))


def tests():
    """Tour complet de la planete a 1 km/s, avec un domaine fin grossier : on revient au point de depart, et rien ne s'est perdu."""
    p = planete.Planete(16); m = Monde(p, unit([1., .2, .3]), n=16, d=400., haut=6400.); a, P, ex, h = p.bilan(), m.P.copy(), m.ex.copy(), m.h.copy(); tour = 2 * np.pi * p.rayon; bonds = round(tour / 1600); loin = 0.; t = time.time()
    for k in range(bonds):
        m.bouge(1600., 0.); loin = max(loin, np.degrees(np.arccos(np.clip(m.P @ P, -1, 1))))
        if k % 75 == 74: m.avance(120)
    b = p.bilan(); ecart = np.linalg.norm(m.P - P) * p.rayon; print(f"Tour de {tour / 1e3:.0f} km en {bonds} bonds, jusqu'a {loin:.0f} degres du depart : retour a {ecart:.0f} m, cap change de {np.degrees(np.arccos(min(m.ex @ ex, 1))):.2f} degre | {time.time() - t:.0f} s")
    print(f"Air {b[0] / a[0] - 1:+.0e}, eau {(b[1] - a[1]) / a[1]:+.0e} | relief du depart retrouve a {abs(m.h - h).mean():.0f} m pres pour des hauteurs de {np.ptp(h):.0f} m"); s, ql = m.lit()
    assert loin > 179 and ecart < 801 and abs(m.ex @ ex) > .9999 and abs(b[0] / a[0] - 1) < 1e-12 and abs(b[1] - a[1]) < 1e-11 * a[1] and np.isfinite(s).all()
    c = m.voisines(m.P)[1]; assert abs(c.sum() - 1) < 1e-12
    v = m.g.moyennes(); assert abs(v[0] - s[0].mean((1, 2))).max() < .5; print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(tests())
    ctx = carte.contexte() or sys.exit("Il faut une carte graphique avec OpenGL 4.3.")
    p = planete.Planete(); garde = os.path.join(ICI, "planete.npz")
    if not p.reprend(garde):
        print("Premiere fois : la planete vit cinq jours pour que son climat s'installe")
        for j in range(5): p.avance(86400); print(f"jour {j + 1}", flush=True)
        p.garde(garde)
    if len(sys.argv) > 2: la, lo = np.radians([float(a) for a in sys.argv[1:3]]); ici = [np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)]
    else: ici = coin_chaud(p)
    m = Monde(p, ici, ctx=ctx); print(f"Latitude {np.degrees(np.arcsin(m.P[2])):.1f}, longitude {np.degrees(np.arctan2(m.P[1], m.P[0])):.1f}, relief de {m.h.min():.0f} a {m.h.max():.0f} m, sol a {m.Ts.mean() - 273.15:.0f} degC"); filme(m, 7200.); p.garde(garde); print("Pret : python3 visite.py")
