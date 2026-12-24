#!/usr/bin/env python3
"""Se promener dans le nuage calcule par nuage.py, ou en tirer des images et des videos.

  python3 visite.py            visite en temps reel
  python3 visite.py --image    rendu/image.png
  python3 visite.py --video    rendu/video.mp4 (demande ffmpeg)

Touches (disposition AZERTY) : Z Q S D avancer, souris regarder, Espace monter, Ctrl gauche descendre,
  Maj aller vite, fleches deplacer le soleil, +/- nuage plus ou moins opaque,
  E declencher un eclair, N changer de phenomene electrique, F photo, J revenir a l'heure de la simulation (journee), Echap quitter.
Temps : P lecture/pause, R marche arriere, Page haut/bas accelerer/ralentir, X et C image precedente/suivante, Debut/Fin,
  clic maintenu : glisser dans la barre du temps.
Besoin de : pip install moderngl glfw numpy scipy pillow
"""
import ctypes, json, os, shutil, subprocess, sys, tempfile, threading, time, wave
from types import SimpleNamespace
import numpy as np
import electrique, son
from nuage import ICI, charge_c, options, position_soleil, ptr, recentre

# ============================ REGLAGES ============================
SOLEIL_HAUTEUR = 16      # degres. -8 = nuit, 0 = crepuscule, 16 = lumiere doree, 60 = plein jour
SOLEIL_COTE    = 65      # degres. 0 = dans le dos de la camera, 90 = de cote, 170 = contre-jour
GOUTTES        = 150     # par cm3. Air marin pur 50, campagne 150, air pollue 600 : plus = nuage plus blanc et opaque
DETAIL         = 1.      # bruit fin des bords, esthetique (la grille s'arrete a ~70 m). 0 = aucun
DISTANCE       = 1.25    # camera de depart, image et video. 1 = une largeur de domaine
ALTITUDE       = .6      # km
ECLAIRS        = 1.      # frequence. 1 = celle de la simulation, 0 = aucun, 5 = tres frequents
PHENOMENE      = "naturel"   # ou : intranuage internuage air sol positif ascendant araignee ciel_bleu chapelet nappe chaleur volcanique boule
                         # saint_elme farfadet halo elfe jet_bleu jet_geant
VITESSE        = 1.      # du temps. 2 = deux fois plus vite, .25 = ralenti, -1 = a reculons
FOUDRE_SOL     = .4      # part des eclairs qui frappent le sol, les autres restent dans le nuage
EXPOSITION     = 1.      # luminosite generale
BRUME          = 2.      # poussieres dans l'air. 0 = air pur, 2 = ordinaire, 6 = voile epais, rayons de soleil tres marques
SON            = 1.      # volume du vent, de la pluie, de la grele et du tonnerre. 0 = muet
ANIME          = True    # video : le nuage se forme (sinon il reste fige a son maximum)
TOUR           = 50      # degres parcourus autour du nuage pendant la video
SECONDES       = 15      # duree de la video
TAILLE_IMAGE   = (1920, 1080)
PASSES         = 8       # lissage des images et videos. 4 = brouillon, 16 = final
# ==================================================================

globals().update({k: v for k, v in options().items() if k in globals()})
G_GOUTTES, G_GLACE = .85, .74   # les gouttes devient peu la lumiere (Mie) ; les vrais cristaux, rugueux, davantage (Jarvinen 2026 : 0,738)


def atmosphere(h, z0=1500.):
    """Couleur du soleil a l'altitude z0 et du ciel pour un soleil a h degres : diffusion de Rayleigh, brume et ozone."""
    R, haut = 6.36e6, 8e4
    bR, bM, bO = np.array([5.8, 13.5, 33.1]) * 1e-6, 5e-6, np.array([.65, 1.88, .085]) * 1e-6
    s = np.array([np.cos(np.radians(h)), 0, np.sin(np.radians(h))])

    def couches(z):
        return np.stack([np.exp(-z / 8000), np.exp(-z / 1200), np.maximum(0, 1 - abs(z - 25000) / 15000)], -1)

    def trajet(p, d, n):
        """Quantite d'air traversee depuis p jusqu'a l'espace."""
        b = (p * d).sum(-1); L = -b + np.sqrt(np.maximum(b * b - (p * p).sum(-1) + (R + haut)**2, 0))
        t = ((np.arange(n) + .5) / n)**2; dt = np.diff(np.linspace(0, 1, n + 1)**2)
        q = p[..., None, :] + d[..., None, :] * (L[..., None] * t)[..., None]
        return q, couches(np.maximum(np.linalg.norm(q, axis=-1) - R, 0)) * (L[..., None] * dt)[..., None]

    transmis = lambda c: np.exp(-(c[..., :1] * bR + c[..., 1:2] * bM * 1.1 + c[..., 2:] * bO))
    az, z = np.meshgrid(np.linspace(0, np.pi, 48), np.linspace(0, 1, 64)**2)
    d = np.stack([np.sqrt(1 - z * z) * np.cos(az), np.sqrt(1 - z * z) * np.sin(az), z], -1)
    q, c = trajet(np.broadcast_to([0, 0, R + 10.], d.shape), d, 32)
    vers = trajet(q, np.broadcast_to(s, q.shape), 12)[1].sum(-2)
    mu = (d @ s)[..., None]
    pR, pM = 3 / (16 * np.pi) * (1 + mu**2), (1 - .76**2) / (4 * np.pi * (1.5776 - 1.52 * mu)**1.5)
    T = transmis(np.cumsum(c, -2) - c / 2) * transmis(vers)
    E = 20.
    ciel = E * ((T * c[..., :1] * bR).sum(-2) * pR + (T * c[..., 1:2] * bM).sum(-2) * pM)
    haut_ciel = transmis(trajet(np.array([0, 0, R + 9000. + 5000 * max(0, 2 - h)]), s, 64)[1].sum(-2))  # rebonds multiples, approches (au crepuscule, d'air plus haut : l'ozone y rend le ciel bleu) :
    vue = transmis(np.cumsum(c, -2) - c / 2)                                    # l'air recoit aussi la lumiere du reste du ciel
    ciel += E * .035 * haut_ciel * (vue * (c[..., :1] * bR + c[..., 1:2] * bM)).sum(-2)
    soleil = E * transmis(trajet(np.array([0, 0, R + z0]), s, 64)[1].sum(-2))
    poids = np.gradient(np.linspace(0, 1, 64)**2)[:, None, None] * z[..., None]
    moyen = (ciel * poids).sum((0, 1)) / poids.sum()
    return ciel.astype("f4"), soleil, moyen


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


def mie(d):
    """Diffusion par des gouttes de d microns : un pic vers l'avant et un lobe large (Jendersie et d'Eon 2023, de 5 a 50 microns)."""
    d = float(np.clip(d, 5, 50)); e = np.exp
    return tuple(float(x) for x in (e(-.0990567 / (d - 1.67154)), e(-2.20679 / (d + 3.91029) - .428934), e(3.62489 - 8.29288 / (d + 5.52825)), e(-.599085 / (d - .641583) - .665888)))


def pluie_opaque(q): return 1.2e-4 * (3600 * 14.16 * np.maximum(q, 0)**1.1364)**.81      # q en kg/m3, resultat en 1/m


class Eclair:
    """Un eclair : un canal qui progresse par bonds au hasard et se ramifie, dans le nuage ou jusqu'au sol."""
    PUISSANCE = 1.2e8        # comparee au soleil, qui vaut 20 : a 1 km, un eclair eclaire a peu pres comme le plein jour

    def __init__(self, r, alea, genre=None):
        self.a, self.r, self.seg, self.lueurs, self.anneau = alea, r, [], [], (0, 0, 0, 0); self.coups = self.forces = np.zeros(0)
        self.couleur = self.couleur_bas = electrique.BLANC; self.bornes, self.tenue, self.palier, self.montee, self.perle = (0, 1), .045, 0., 0., 0.
        self.cache = self.muet = self.lointain = False; self.gain, self.vu = 1., .01; self.vitesse = np.zeros(3); self.segments = np.zeros((0, 7), np.float32)
        genre = genre or PHENOMENE; genre = electrique.tire(alea, FOUDRE_SOL) if genre == "naturel" else genre; self.genre = genre
        # Depart la ou les charges se separent : gresil et cristaux melanges, entre -5 et -25 degres
        poids = np.where((r.T[:, None, None] < 268) & (r.T[:, None, None] > 248), r.b * (r.G2 + 1e-9), 0)
        if not poids.any(): poids = r.b.copy()
        if not poids.any(): return
        c = np.searchsorted(np.cumsum(poids, dtype=np.float64), alea.random() * poids.sum(dtype=np.float64))
        k, j, i = np.unravel_index(min(int(c), poids.size - 1), poids.shape)
        depart = (np.array([i, j, k]) + .5) * r.dx - [r.boite[0] / 2, r.boite[1] / 2, 0]
        electrique.compose(self, genre, depart); self.points = np.zeros((8, 4), np.float32); self.phi = np.zeros_like(r.b)
        if not self.seg: return
        s = np.array(self.seg[:6000], np.float32); self.segments = s
        if self.lointain: return                            # trop haut pour eclairer le nuage
        # Energie : dans le nuage elle va aux cellules, a l'air libre elle devient quelques points lumineux
        long_ = np.linalg.norm(s[:, 3:6] - s[:, :3], axis=1) * s[:, 6]; e = self.PUISSANCE * long_ / long_.sum()
        m = (s[:, :3] + s[:, 3:6]) / 2; q = (m + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx
        x, y, z = (np.clip(q[:, a].astype(int), 0, l - 1) for a, l in enumerate((r.n, r.n, r.nz)))
        dedans = r.b[z, y, x] * r.dx > .1
        source = np.zeros_like(r.b); np.add.at(source, (z[dedans], y[dedans], x[dedans]), e[dedans])
        libre = np.flatnonzero(~dedans)
        for a, g in enumerate(np.array_split(libre[np.argsort(m[libre, 2])], 8)):
            if len(g): self.points[a] = *np.average(m[g], axis=0, weights=e[g]), e[g].sum()
        pts = self.points.copy(); pts[:, :3] = (pts[:, :3] + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx - .5
        self.phi, rien = np.zeros_like(r.b), np.zeros_like(r.b)
        self.ecart = r.diffuse(self.phi, rien, None, source, pts)

    def branche(self, p, vise, force, niveau, dedans=False):
        a, r, long_ = self.a, self.r, np.linalg.norm(vise - p); pas = max(35., long_ / 90)
        for _ in range(int(3 * long_ / pas)):
            reste = vise - p; l = np.linalg.norm(reste)
            if l < pas or p[2] <= r.altitude(p): break
            d = reste / l + a.normal(size=3) * .55; q = p + pas * d / np.linalg.norm(d); q[2] = max(q[2], r.altitude(q))
            if dedans:                                      # un eclair interne s'arrete au bord du nuage
                i, j, k = ((q + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx).astype(int)
                if not (0 <= i < r.n and 0 <= j < r.n and k < r.nz and r.b[k, j, i] > 0): break
            self.seg.append([*p, *q, force]); p = q
            if niveau < 3 and a.random() < (.05 if niveau else .075):
                d = d / np.linalg.norm(d) + a.normal(size=3) * .6
                self.branche(p, p + d / np.linalg.norm(d) * l * a.uniform(.12, .4), force * .4, niveau + 1, dedans)

    def tonnerre(self, oeil, droite, taux=22050):
        """Bruit entendu depuis oeil. Chaque morceau du canal claque ; le son arrive a 340 m/s, donc en desordre et etale :
        sec tout pres, roulement au loin, ou l'air a aussi mange les aigus. Rend (retard en s, signal stereo)."""
        s = self.segments; a = np.random.default_rng(len(s)); u = (np.arange(12) + a.random((len(s), 12))) / 12
        p = (s[:, None, :3] + (s[:, None, 3:6] - s[:, None, :3]) * u[..., None]).reshape(-1, 3); v = p - np.asarray(oeil); r = np.maximum(np.linalg.norm(v, axis=1), 30)
        axe = np.repeat(s[:, 3:6] - s[:, :3], 12, 0); l = np.linalg.norm(axe, axis=1); travers = 1 - .8 * abs((axe * v).sum(1) / (l * r))    # un canal claque surtout de cote
        force = np.repeat(s[:, 6], 12)**.7 * l / 12 * travers / r; retard = r.min() / 340; n = int(taux * min(np.ptp(r) / 340 + 4, 30)); m = np.fft.rfftfreq(2 * n, 1 / taux)
        cote = (v @ np.asarray(droite)) / r; sortie = []
        onde = np.fft.rfft(np.interp(np.arange(2 * n) / taux, [0, .001, .022, .024], [0, 1, -1, 0]))                      # onde de choc en N
        aigu = np.exp(-(m / (90 + 2.2e6 / r.min()**1.05))**.9) * (m > 12)
        salve = sum(f * np.exp(-2j * np.pi * m * t) for f, t in zip(self.forces, self.coups))
        echo = 1 + .35 * np.fft.rfft(np.concatenate([a.standard_normal(n) * np.exp(-np.arange(n) / taux / .9), np.zeros(n)]))  / np.sqrt(taux * .45)
        for o in (-1, 1):
            h = np.bincount(((r - r.min()) / 340 * taux).astype(int).clip(0, n - 1), force * (1 + .5 * o * cote) * a.choice([-1, 1], len(r)), n)
            sortie.append(np.fft.irfft(np.fft.rfft(h, 2 * n) * onde * aigu * salve * echo, 2 * n)[:n])
        x = np.stack(sortie, 1); x *= np.minimum(1, (n - np.arange(n)) / (.8 * taux))[:, None]
        return retard, np.tanh(x * SON * 60).astype(np.float32)

    def eclat(self, t):
        d = t - self.coups
        return float((self.forces * np.where(d >= 0, np.exp(-np.maximum(d - self.palier, 0) / self.tenue), 0)).sum()) * (.85 + .15 * np.sin(t * 47) * np.sin(t * 31) if self.palier else 1) if len(self.coups) else 0.

    def fini(self, t): return not len(self.coups) or t > self.coups[-1] + self.palier + 6.5 * self.tenue

    def visibles(self, t):
        """Segments a tracer a l'instant t : le canal progresse, ou se defait en perles."""
        s = self.segments[:0] if self.cache else self.segments
        if self.montee: s = s[:max(1, int(len(s) * min(1, t / self.montee)))]
        if self.perle and t > self.perle: s = s[np.arange(len(s)) % 6 < 2]
        return s


class Rendu:
    def __init__(self, ctx):
        import moderngl
        self.ctx, self.gl = ctx, moderngl
        d = np.load(os.path.join(ICI, "nuage.npz"))
        if "heure" not in d: sys.exit("nuage.npz vient d'une ancienne version : relance nuage.py.")
        self.ql, self.rho, self.dx = d["eau_liquide_g_kg"], d["densite_air"], float(d["taille_cellule_m"])
        self.scene = {"tuiles": 1, "teinte": [1, 1, 1], "irise": 0, "halo": 0, "finesse": 1, "camera": None, **(json.loads(str(d["scene"])) if "scene" in d else {})}; self.tuiles = self.scene["tuiles"]      # atlas.py
        self.qr, self.qg, self.vent, self.taux, self.T = d["pluie_g_kg"], d["glace_g_kg"], d["vent_m_s"], d["eclairs_par_min"], d["temperature_K"]; self.relief, self.humide = d["relief_m"], d["humidite"]; self.face = 40 if d["chaine"] else 0        # devant une chaine, on se place de biais
        masse, maxi = d["resume"].T
        if not maxi.max(): sys.exit("Aucun nuage dans nuage.npz : augmente l'humidite ou la chaleur du sol.")
        self.meilleur, self.cadre = recentre(self.ql, 1e-9 if self.tuiles > 1 else .08, bouge=not self.relief.any() and "scene" not in d and not ("suivi" in d and d["suivi"].size) and not ("vue" in d and "cible" in str(d["vue"])), masse=masse)        # sur un relief, le nuage garde sa place
        self.debut = int(np.argmax(maxi > .05))
        # Scene prete a observer (scenes.py) : ou se placer, quand, sous quel soleil. Les tempetes gardent la trace de leur tourbillon
        self.scene.update(json.loads(str(d["vue"])) if "vue" in d else {}); self.suivi = d["suivi"] if "suivi" in d and d["suivi"].size else None
        from scipy.ndimage import gaussian_filter1d; self.piste = None
        if self.suivi is not None:
            self.meilleur = int(self.suivi[:, 1].argmin()); self.piste = gaussian_filter1d(self.suivi[:, 3:5], 4, axis=0, mode="nearest")
        self.axes = d["axes"] if "axes" in d and len(d["axes"]) and self.dx <= 100 else None      # sur une grille trop large, la rotation au sol n'est pas un entonnoir
        if self.axes is not None:
            self.axes = np.concatenate([gaussian_filter1d(self.axes[..., :2], 1.5, axis=0), gaussian_filter1d(self.axes[..., 2:], 3, axis=0)], -1); self.bases = d["bases"]; self.piste = gaussian_filter1d(self.axes[:, 0, :2], 3, axis=0)
        if self.scene.get("cible") == "pluie":                  # au bord de l'averse, quand elle est la plus forte
            q = (self.qr[:, 0].astype(np.float32) + self.qg[:, 0])**2; m = q.shape[-1]; c = (np.arange(m) + .5) * 2 * self.dx - m * self.dx; p = q.sum((1, 2)); self.meilleur = int(p.argmax())
            t = np.stack([(q.sum(1) * c).sum(1), (q.sum(2) * c).sum(1)], 1) / np.maximum(p, 1e-12)[:, None]; bon = p > .05 * p.max(); k = np.arange(len(p)); self.piste = gaussian_filter1d(np.stack([np.interp(k, k[bon], t[bon, a]) for a in (0, 1)], 1), 8, axis=0, mode="nearest")
        if self.scene.get("cible") == "cyclone":                # le bon moment : l'oeil le plus degage, dans la seconde moitie du calcul
            n = self.ql.shape[-1]; Y, X = np.ogrid[:n, :n]; R = lambda k: np.hypot((X + .5 - n / 2) * self.dx - self.piste[k, 0], (Y + .5 - n / 2) * self.dx - self.piste[k, 1])
            def ferme(k): c = self.ql[k].sum(0, dtype=np.float32); r = R(k); return c[r < 1500].mean() / max(c[(r > 3000) & (r < 6000)].mean(), 1e-6)
            self.meilleur = min(range(len(self.ql) // 2, len(self.ql)), key=ferme)
        t = np.asarray(d["minutes"]) - d["minutes"][self.meilleur]
        if "avant" in self.scene: self.debut = max(self.debut, int(np.searchsorted(t, -self.scene["avant"])))
        self.fin = min(len(t) - 1, int(np.searchsorted(t, self.scene.get("apres", 1e9))))
        self.nz, self.n = self.ql.shape[1:3]
        self.lib = charge_c("lumiere")
        quad = "#version 330\nvoid main(){gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}"
        self.prog = ctx.program(vertex_shader=quad, fragment_shader=open(os.path.join(ICI, "visite.glsl")).read())
        self.montre = ctx.program(vertex_shader=quad, fragment_shader="""#version 330
            uniform sampler2D image; uniform vec2 ecran, barre; uniform float expo; out vec4 s;
            void main() {                                       // courbe filmique (ACES ajuste)
              vec4 a = texture(image, gl_FragCoord.xy/ecran); vec3 c = a.rgb/a.a*expo;
              c = mat3(.59719,.07600,.02840,.35458,.90834,.13383,.04823,.01566,.83777)*c;
              c = (c*(c+.0245786)-.000090537)/(c*(.983729*c+.4329510)+.238081);
              c = mat3(1.60475,-.10208,-.00327,-.53108,1.10813,-.07276,-.07367,-.00605,1.07602)*c;
              s = vec4(pow(clamp(c,0.,1.), vec3(1./2.2)), 1.);
              vec2 u = vec2((gl_FragCoord.x/ecran.x - .06)/.88, gl_FragCoord.y - 28.);      // barre du temps
              if (barre.y > 0. && u.x > 0. && u.x < 1. && abs(u.y) < 2.5) s.rgb = mix(s.rgb, u.x < barre.x ? vec3(1.) : vec3(.5), barre.y*(u.x < barre.x ? .9 : .45));
              if (barre.y > 0. && length(vec2((u.x - barre.x)*ecran.x*.88, u.y)) < 6.5) s.rgb = mix(s.rgb, vec3(1.), barre.y); }""")
        self.v1, self.v2 = ctx.vertex_array(self.prog, []), ctx.vertex_array(self.montre, [])
        taille = (self.n, self.n, self.nz)
        self.champ, self.dist = ctx.texture3d(taille, 4, dtype="f2"), ctx.texture3d(taille, 1, dtype="f2")
        self.pluie, self.lueur = ctx.texture3d(tuple(x // 2 for x in taille), 1, dtype="f2"), ctx.texture3d(taille, 1, dtype="f2")
        self.trait = ctx.program(vertex_shader=TRAIT_V, fragment_shader=TRAIT_F)
        self.trait["champ"] = 0
        self.vbo = ctx.buffer(reserve=28 * 6000); self.v3 = ctx.vertex_array(self.trait, [(self.vbo, "3f 3f 1f/i", "a", "b", "force")])
        self.eclair, self.t_eclair = None, 0.
        self.duree = float(d["minutes"][1] - d["minutes"][0]) * 60 if len(d["minutes"]) > 1 else 1e9        # s entre deux images
        self.vole, self.horloge = float(self.scene.get("vent", 0)), 0.; self.cadence = 4 if "scene" in d else 24     # images calculees par seconde, a vitesse 1
        self.verrou = threading.Lock(); self.air = {}; quart = tuple(x // 4 for x in taille)
        self.glisse = [ctx.texture3d(quart, 4, dtype="f2") for _ in range(2)]; self.moite = ctx.texture3d(quart, 1, dtype="f2"); self.prog["trouble"] = 9e-6 * BRUME
        self.terrain(); c = (np.arange(self.n // 2) + .5) * 2 * self.dx - self.n * self.dx / 2
        self.pied = np.array([[min(int(self.altitude((x, y)) / (2 * self.dx) + .5), self.nz // 2 - 1) for x in c] for y in c])          # premiere maille au-dessus du sol
        self.melange = ctx.program(vertex_shader=quad, fragment_shader=FUSION); self.v4 = ctx.vertex_array(self.melange, [])
        self.melange["image"], self.melange["profondeur"], self.melange["ancien"] = 7, 9, 10
        for t in (*self.glisse, self.moite, self.champ, self.dist, self.pluie, self.lueur): t.repeat_x = t.repeat_y = self.tuiles > 1; t.repeat_z = False
        for nom in ("tuiles", "irise", "finesse", "halo", "teinte"): v = self.scene[nom]; self.prog[nom] = tuple(v) if nom == "teinte" else v
        b = bruit3d(); self.bruit = ctx.texture3d((96,) * 3, 4, b.tobytes())
        self.lut = ctx.texture((48, 64), 3, dtype="f4"); self.lut.repeat_x = self.lut.repeat_y = False
        for i, (nom, t) in enumerate((("champ", self.champ), ("distance_", self.dist), ("bruit", self.bruit), ("ciel_lut", self.lut), ("pluie", self.pluie), ("lueur", self.lueur), (None, None), ("glisse_a", self.glisse[0]), ("glisse_b", self.glisse[1]))):
            if not nom: continue                             # l'unite 6 reste libre
            t.filter = (moderngl.LINEAR, moderngl.LINEAR); t.use(i); self.prog[nom] = i
        self.trait["pluie"] = 4
        self.montre["image"] = 7
        self.boite = np.array([self.n, self.n, self.nz]) * self.dx
        self.prog["boite"], self.prog["cellule"] = tuple(self.boite), self.dx
        self.trait["boite"] = tuple(self.boite)
        self.prog["g"], self.prog["detail"], self.prog["mie"] = G_GOUTTES, DETAIL * self.scene.get("detail", 1), mie(2e6 * np.cbrt(3 * .5e-3 / (4 * np.pi * 1000 * GOUTTES * 1e6)))
        # Part de lumiere vraiment deviee a chaque altitude, et niveaux entre lesquels les gouttes laissent place aux cristaux
        self.liquide = np.clip((self.T - 238.15) / 30, 0, 1).astype(np.float32)             # meme partage que dans nuage.c
        self.devie = (1 - G_GLACE + (G_GLACE - G_GOUTTES) * self.liquide)[:, None, None]
        z = (np.arange(self.nz) + .5) * self.dx; self.prog["cristaux"] = tuple(float(np.interp(-t, -self.T, z)) for t in (268.15, 238.15)); self.prog["g_glace"] = G_GLACE
        self.marge = self.n // 4 if self.tuiles > 1 else 0; m = self.n + 2 * self.marge                          # un ciel qui se repete : on calcule un peu au-dela des bords
        self.phi, self.part = (np.zeros((self.nz, m, m), np.float32) for _ in range(2))
        self.assombri = 1.; self.barre = (0., 0.); self.fbo = self.vieux = None; self.epaissir = 1.; self.passes = 0
        self.image(self.meilleur, lumiere=False)
        z = (self.b.sum((1, 2)) * np.arange(self.nz)).sum() / self.b.sum()
        self.cible = np.array([0, 0, (z + .5) * self.dx])
        if "PHENOMENE" not in options(): globals()["PHENOMENE"] = self.scene.get("phenomene", PHENOMENE)
        self.haut, self.cote = self.scene.get("soleil", (SOLEIL_HAUTEUR, SOLEIL_COTE))
        for nom, v in (("SOLEIL_HAUTEUR", "haut"), ("SOLEIL_COTE", "cote")): setattr(self, v, options().get(nom, getattr(self, v)))
        # Journee simulee : le soleil suit l'heure, sauf si on le deplace aux fleches
        self.depart, self.lieu, self.suit = float(d["heure"]), (float(d["latitude"]), int(d["jour"])), float(d["heure"]) >= 0
        if self.suit: self.haut, self.cote = self.soleil_a(self.i)
        self.soleil()

    def terrain(self):
        """Carte du relief pour la carte graphique : altitude, creux et bosses, et plus tard ombre portee."""
        from scipy.ndimage import gaussian_filter, maximum_filter, zoom
        self.etendue = 4 * self.n * self.dx; self.h = zoom(self.relief, 2, order=3, mode="grid-wrap", grid_mode=True).astype(np.float32); m = self.etendue / 2048
        self.creux = np.clip(.5 + sum((self.h - gaussian_filter(self.h, s, mode="wrap")) / (s * m * p) for s, p in ((3, .5), (14, .9))), 0, 1).astype(np.float32)
        voisin = maximum_filter(self.h[::4, ::4], 13, mode="wrap").repeat(4, 0).repeat(4, 1)      # point le plus haut a moins de 20 mailles
        self.sol = self.ctx.texture((2048, 2048), 4, np.stack([self.h, self.creux, voisin, voisin], -1).astype("f2").tobytes(), dtype="f2"); self.sol.use(11)
        self.soleil_sol = self.ctx.texture((1024, 1024), 1, dtype="f2"); self.soleil_sol.use(12); self.prog["relief_soleil"] = 12; self.moite.use(13); self.moite.filter = (self.gl.LINEAR,) * 2; self.prog["humidite"] = 13
        for t in (self.sol, self.soleil_sol): t.filter = (self.gl.LINEAR,) * 2
        for p in (self.prog, self.trait): p["relief"], p["etendue"] = 11, self.etendue
        self.prog["haut_relief"] = float(max(self.h.max(), 0)) + 1

    def altitude(self, p):
        i = np.floor((np.asarray(p[:2]) / self.etendue + .5) * 2048).astype(int) % 2048; return max(float(self.h[i[1], i[0]]), 0.)

    def ambiance(self):
        """Ce qu'on entend la ou se trouve la camera, pour son.py : vent, pluie et grele autour, grondement du tourbillon."""
        o = np.array(self.oeil); ici = lambda m: tuple((o[a] / self.boite[0] + .5) * m for a in (1, 0)); m = self.n // 4; j, i = (int(np.floor(c)) for c in ici(m)); k = min(max(int(o[2] / (4 * self.dx)), 0), self.nz // 4 - 1); libre = self.tuiles > 1
        dedans = libre or (0 <= i < m and 0 <= j < m); haut = max(o[2] - self.altitude(o), 0)
        a, b = self.cadre.decale; V = self.vent[int(self.i)][:, k, (j - a // 4) % m, (i - b // 4) % m].astype(float) if dedans and o[2] < self.boite[2] else np.zeros(3)
        if self.suivi is not None: V[:2] += self.suivi[int(self.i), 5:7]                    # le calcul se fait en suivant l'orage
        s = {"vent": float(np.hypot(np.hypot(*V[:2]), V[2])) + abs(self.vole)}
        m = self.n // 2; j, i = ici(m); y, x = np.ogrid[:m, :m]; dy, dx = y + .5 - j, x + .5 - i
        if libre: dy, dx = (q - m * np.round(q / m) for q in (dy, dx))
        poids = np.exp(-(dx**2 + dy**2) * (2 * self.dx / 250)**2 / 2); poids /= max(poids.sum(), (2 * np.pi * (250 / (2 * self.dx))**2)); s["pluie"], s["grele"] = (float((q * poids).sum()) / (1 + (haut / 250)**2) for q in self.averse)      # on entend la pluie du voisinage, depuis le sol
        if self.suivi is not None and self.scene.get("cible") == "tornade":
            v, _, w, *p = self.suivi[int(self.i)][:5]; s["tornade"] = float(v * np.clip((w - .08) / .1, 0, 1) / (1 + (np.linalg.norm(o - [*p, 0]) / 2500)**2))
        return s

    def glissement(self, i):
        """Chemin parcouru par l'air a l'instant i, pour que le bruit fin suive le nuage. Deux jeux decales : l'un
        s'efface quand il devient trop etire, pendant que l'autre prend le relais."""
        if self.vole:                                       # atlas : vent uniforme, chemin connu d'avance
            sortie = []; forme = (self.nz // 4, self.n // 4, self.n // 4)
            for a in (0, .5): D = np.zeros((*forme, 4), "f2"); D[..., 0] = self.vole * (((self.horloge / 240 + a) % 1) * 240 - 120); D[..., 3] = .8; sortie.append(D)
            return sortie, 1 - abs(2 * ((self.horloge / 240) % 1) - 1)
        reste, i = i - int(i), int(i); n, nz, pas = self.n // 4, self.nz // 4, max(2, round(240 / self.duree)); f = self.duree / (4 * self.dx); sortie = []
        for a in range(2):
            age = (i + a * (pas // 2)) % pas if self.duree < 120 else 0
            avant, D = self.air.get(a, (None, None))
            debut = i if avant == i - 1 and age else max(i - age + 1, 1)
            if avant != i - 1 or not age: D = np.zeros((3, nz, n, n), np.float32)
            for k in range(debut, i + 1) if age else ():
                S = np.empty_like(D); self.lib.derive(n, nz, *ptr(np.ascontiguousarray(self.cadre(self.vent[k], False)) * np.float32(f), D, S)); D = S
            self.air[a] = i, D; sortie.append(D * 4 * self.dx + (self.cadre(self.vent[i], False) * (reste * self.duree) if reste and self.duree < 120 else 0))
            if not a: poids = 1 - abs(2 * (age + reste) / pas - 1) if self.duree < 120 else 1.
        v = self.cadre(self.vent[i], False) / (4 * self.dx)
        trouble = np.sqrt(sum(g * g for a in v for g in np.gradient(a)))                    # dechirement de l'air, 1/s
        w = np.clip(.75 + 45 * trouble, .75, 1.5)
        return [np.stack([*D, w], -1).astype("f2") for D in sortie], poids

    def entre(self, champ, i):
        """Champ a l'instant i, meme entre deux images calculees ; le ciel de l'atlas file en plus avec le vent."""
        k = int(i); w = np.float32(i - k); a = champ[k] if not w else (champ[k] * (1 - w) + champ[min(k + 1, len(champ) - 1)] * w).astype(np.float16)
        return np.ascontiguousarray(np.roll(a, 2 * round(self.vole * self.horloge / (2 * self.dx)) // (self.n // a.shape[-1]), -1)) if self.vole else a

    def calcule(self, i, lumiere=True):
        """Prepare l'instant i sans toucher a la carte graphique : peut tourner en arriere-plan."""
        x = SimpleNamespace(i=i); ci, cf = ctypes.c_int, ctypes.c_float; f32 = lambda a: np.ascontiguousarray(a, np.float32)
        demi = lambda a: a.ctypes.data_as(ctypes.POINTER(ctypes.c_ushort)); x.b, x.R2, x.G2 = (np.empty(self.ql.shape[1:], np.float32) for _ in range(3))
        goutte = 1.5 / 1000 / (1.1 * np.cbrt(3 / (4 * np.pi * 1000 * GOUTTES * 1e6)))
        self.lib.opacite(ci(self.n), ci(self.nz), demi(self.entre(self.ql, i)), *map(ci, self.cadre.decale), *ptr(self.cadre.fondu, f32(self.rho), self.liquide), cf(goutte), cf(.01 * self.scene["finesse"]), *ptr(x.b))
        # Pluie : opacite mesuree, 0,12 R^0,81 par km (Montero-Martinez 2025), avec R en mm/h tire de la vitesse de chute de nuage.c :
        # plus il pleut, plus les gouttes sont grosses, donc moins opaques a masse egale. Le gresil, plus leger, l'est davantage.
        rho = self.rho.reshape(-1, 2).mean(1)[:, None, None] * 1e-3
        qr, qg = self.cadre(self.entre(self.qr, i)) * rho, self.cadre(self.entre(self.qg, i)) * rho
        m = np.arange(qr.shape[1]); colonne = m[:, None], m; sol = lambda q, v, e: 3600 * v * np.maximum(q[(self.pied, *colonne)], 0)**e       # ce qui touche le sol, mm/h
        x.averse = sol(qr, 14.16, 1.1364), sol(qg, 10, 1.125)
        x.R = np.where(qr + qg > 2e-5, pluie_opaque(qr) + 1.5 * qg / (400 * 7e-4), 0).astype(np.float32)
        for a, s in ((x.R, x.R2), (qg, x.G2)): self.lib.double_taille(ci(self.n), ci(self.nz), *ptr(f32(a), s))
        B, R = self.elargi(x.b), self.elargi(x.R2); D = np.empty(B.shape, np.uint16); self.lib.ecarts(ci(B.shape[1]), ci(self.nz), ci(24), *ptr(B, R), cf(2.8), cf(self.dx), demi(D)); x.dist = self.coeur(D)
        x.glisse, x.poids = self.glissement(i); x.moite = self.cadre(self.humide[int(i)], False).astype("f2")
        if lumiere and self.suit: x.ciel = self.prepare_ciel(*self.soleil_a(i))
        if lumiere: x.champ = self.eclaire(x.b, x.R2, x.ciel.s if self.suit else None)
        return x

    def pose(self, x):
        """Envoie un instant calcule a la carte graphique."""
        self.i, self.b, self.R, self.R2, self.G2, self.averse = x.i, x.b, x.R, x.R2, x.G2, x.averse
        self.pluie.write(x.R.astype("f2").tobytes()); self.dist.write(x.dist); self.prog["poids_a"] = x.poids
        if self.axes is not None: self.trompe(x.i)
        for t, D in zip(self.glisse, x.glisse): t.write(D.tobytes())
        self.moite.write(x.moite.tobytes())
        if hasattr(x, "ciel"): self.pose_ciel(x.ciel)
        if hasattr(x, "champ"): self.champ.write(x.champ)
        self.passes = 0

    def trompe(self, i):
        """L'entonnoir a l'instant i : axe et force du tourbillon, base des nuages, poussiere levee des 17 m/s de vent."""
        k = int(i); w = i - k; e = lambda a: a[k] * (1 - w) + a[min(k + 1, len(a) - 1)] * w; a = np.zeros((12, 4), "f4"); a[:, :3] = e(self.axes)
        self.prog["axe"].write(a.tobytes()); self.prog["pas_axe"], self.prog["plafond"], self.prog["tourne"] = 150., float(e(self.bases)), float(i % 1e5) * .045; self.prog["poudre"] = float(np.clip((e(self.suivi[:, 0]) - 17) / 15, 0, 1))

    def image(self, i, lumiere=True): self.pose(self.calcule(i, lumiere))

    def elargi(self, a): return np.ascontiguousarray(np.pad(a, ((0, 0),) + ((self.marge,) * 2,) * 2, mode="wrap")) if self.marge else a

    def coeur(self, a): m = self.marge; return np.ascontiguousarray(a[:, m:-m, m:-m]) if m else a

    def reduit(self, b, R2): return b * (self.devie * np.float32(self.epaissir)) + R2 * np.float32(1 - G_GOUTTES)

    def diffuse(self, phi, part, tau, eclair=None, pts=None, b=None):
        """Diffusion de la lumiere du soleil et du ciel, ou de celle d'un eclair. Renvoie l'ecart du bilan."""
        ci, cf, nul = ctypes.c_int, ctypes.c_float, ctypes.POINTER(ctypes.c_float)()
        b = self.reduit(self.b, self.R2) if b is None else b
        return 1e-6 * self.lib.diffusion(ci(b.shape[1]), ci(self.nz), cf(self.dx), *ptr(b), *(ptr(tau) if tau is not None else [nul]),
                                         *(ptr(eclair, pts) if eclair is not None else [nul, nul]), ci(8 if eclair is not None else 0),
                                         ci(160 if eclair is None else 250), *ptr(phi, part))

    def foudroie(self, e):
        """Met un eclair en scene."""
        self.eclair, self.t_eclair = (e if len(e.coups) else None), 0.
        if self.eclair:
            q = np.zeros((32, 8), "f4"); q[:len(e.lueurs)] = np.array(e.lueurs[:32], "f4").reshape(-1, 8); self.taches = q; self.prog["nb_lueurs"] = min(len(e.lueurs), 32); self.prog["anneau"] = tuple(map(float, e.anneau))
            self.prog["lueurs2"].write(q[:, 4:].tobytes()); self.trait["couleur"], self.trait["couleur_bas"], self.trait["bornes"] = e.couleur, e.couleur_bas, e.bornes
            self.lueur.write(np.minimum(e.phi, 6e4).astype("f2").tobytes()); self.prog["points"].write(e.points.tobytes())

    def heure(self, i): return self.depart + i * self.duree / 3600

    def soleil_a(self, i):
        haut, azimut, _ = position_soleil(self.heure(i), *self.lieu); return max(haut, -18.), azimut - 180

    def prepare_ciel(self, haut, cote):
        """Direction du soleil, couleurs du ciel et ombres des montagnes. Ne touche pas a la carte graphique."""
        c = SimpleNamespace(haut=haut, cote=cote); a, e = np.radians(-90 - cote), np.radians(haut)
        c.s = np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)], np.float32)
        ciel, sol, moyen = atmosphere(haut)
        sol = sol * np.clip((haut + 2) / 4, 0, 1)**2                            # le soleil passe derriere l'horizon
        nuit = np.array([.010, .014, .026]) + np.array([.003, .011, .034]) * np.exp(-((haut + 7) / 4.)**2);      # heure bleue
        ciel = ciel + nuit.astype("f4"); moyen = moyen + nuit        # lune et etoiles
        eclaire = np.empty((1024, 1024), np.float32); gros = np.ascontiguousarray(self.h[::2, ::2])
        self.lib.ombre_relief(ctypes.c_int(1024), ctypes.c_float(self.etendue / 1024), *ptr(gros, c.s, eclaire))
        terre = np.array([.07, .075, .035]) * (sol * max(c.s[2], 0) / np.pi + moyen)
        c.lut, c.ombres = ciel.tobytes(), eclaire.astype("f2").tobytes()
        c.couleurs = {nom: tuple(float(x) for x in v) for nom, v in (("soleil", c.s), ("c_soleil", sol), ("c_ciel", moyen), ("c_sol", terre))}
        z = float(self.cible[2]); c.couleurs["c_haut"] = c.couleurs["c_soleil"]                         # la-haut, le soleil brille encore quand il est couche pour nous
        if z > 15000: c.couleurs["c_haut"] = tuple(map(float, atmosphere(haut + .6 * np.degrees(np.sqrt(2 * z / 6.36e6)), z)[1] * .25))      # shortcut: Terre plate, les nuages vus vers le soleil l'ont plus haut que nous
        c.couleurs["nuit"] = float(np.clip((-haut - 3) / 9, 0, 1))
        # Un nuage blanc en plein soleil doit etre clair sans etre brule, quelle que soit l'heure
        c.expo = 7.5 * EXPOSITION / max(sol @ [.21, .72, .07] + 3 * moyen @ [.21, .72, .07], 2.2)   # la nuit reste sombre
        return c

    def pose_ciel(self, c):
        self.haut, self.cote, self.s, self.expo = c.haut, c.cote, c.s, c.expo; self.lut.write(c.lut); self.soleil_sol.write(c.ombres)
        for nom, v in c.couleurs.items(): self.prog[nom] = v

    def soleil(self):
        self.pose_ciel(self.prepare_ciel(self.haut, self.cote)); self.lumiere()

    def eclaire(self, b, R2, s=None):
        """Ombre et diffusion du soleil et du ciel, rangees en couleurs pour la carte graphique."""
        ci, total = ctypes.c_int, self.elargi(self.reduit(b, R2)); tau = np.empty_like(total); N = total.shape[1]; champ = np.empty((*b.shape, 4), np.uint16)
        self.lib.ombre(ci(N), ci(self.nz), ctypes.c_float(self.dx), *ptr(total, self.s if s is None else s, tau))
        tau_vrai = tau; tau = tau / np.float32(self.epaissir * (1 - G_GOUTTES))      # en gouttes equivalentes, pour le shader
        if self.marge:                                      # sous un ciel couvert, il fait sombre, mais l'oeil s'habitue
            t = tau_vrai[:max(1, int(self.cible[2] / self.dx / 2))].min(0) if hasattr(self, "cible") else tau_vrai[0]; self.assombri = float((1 / (1 + .75 * t)).mean())
        with self.verrou:                                   # phi et part servent de depart au calcul suivant
            self.ecart = self.diffuse(self.phi, self.part, tau_vrai, b=total)
            self.lib.couleurs(ctypes.c_long(b.size), *ptr(b, *map(self.coeur, (tau, self.phi, self.part))), champ.ctypes.data_as(ctypes.POINTER(ctypes.c_ushort)))
        return champ

    def lumiere(self):
        self.champ.write(self.eclaire(self.b, self.R2)); self.prog["epaissir"] = self.epaissir; self.passes = 0

    def camera(self, oeil, lacet, tangage):
        cl, sl, ct, st = np.cos(lacet), np.sin(lacet), np.cos(tangage), np.sin(tangage)
        self.avant, self.droite = np.array([cl * ct, sl * ct, st]), np.array([sl, -cl, 0])
        self.oeil = tuple(map(float, oeil))
        m = np.stack([self.droite, np.cross(self.droite, self.avant), self.avant])
        for p in (self.prog, self.trait): p["oeil"], p["vue"] = tuple(map(float, oeil)), tuple(map(float, m.ravel()))

    def vise(self, tour, loin=False):
        """Camera de depart : celle des reglages, de l'atlas, ou tres en retrait pour ce qui se passe au-dessus des orages."""
        cible = self.cible
        if self.piste is not None and self.scene.get("cible"):                              # face au tourbillon, ou qu'il aille
            k = int(self.i); w = self.i - k; cible = np.array([*(self.piste[k] * (1 - w) + self.piste[min(k + 1, len(self.piste) - 1)] * w), self.scene.get("vers", 700)])
        recul, haut, tangage = self.scene["camera"] or (DISTANCE, ALTITUDE, None); recul, haut = options().get("DISTANCE", recul), options().get("ALTITUDE", haut)
        if loin == 1: recul, haut, tangage = 150e3 / self.boite[0], .3, 17
        if loin == 2:                                       # a hauteur d'homme, pres du point le plus haut s'il y en a un
            m = len(self.h); z = self.h[m * 3 // 8:m * 5 // 8, m * 3 // 8:m * 5 // 8]; j, i = np.unravel_index(z.argmax(), z.shape); p = (np.array([i, j]) + m * 3 // 8 + .5) / m * self.etendue - self.etendue / 2 if z.max() > 50 else np.zeros(2)
            oeil = np.array([p[0], p[1] - 45, 0.]); oeil[2] = max(self.altitude(p), self.altitude(oeil)) + 2.5; return oeil, np.pi / 2, .06
        a = np.radians(-90 + self.face + tour + self.scene.get("cote", 0))
        oeil = np.array([np.cos(a) * recul, np.sin(a) * recul, 0]) * self.boite[0]
        if cible is not self.cible: oeil[:2] += cible[:2]
        oeil[2] = haut * 1000 + max(self.altitude(oeil), 0); d = cible - oeil
        if tangage is not None: return oeil, a + np.pi, np.radians(tangage)
        return oeil, np.arctan2(d[1], d[0]), np.arctan2(d[2], np.hypot(d[0], d[1]))

    def mouvement(self, taille, ecran):
        """En mouvement : une passe allegee, completee par les images precedentes remises a leur place."""
        self.suite = getattr(self, "suite", 0) + 1; self.passes = 0; self.passe(taille, self.suite); self.passes = 0
        if self.vieux is None or self.vieux[0].size != ecran:
            for f in self.vieux or (): f.color_attachments[0].release(); f.release()
            textures = [self.ctx.texture(ecran, 4, dtype="f2") for _ in range(2)]; self.vieux = [self.ctx.framebuffer([t]) for t in textures]
            for t in textures: t.filter = (self.gl.LINEAR,) * 2; t.repeat_x = t.repeat_y = False
            self.avant_cam = None
        ici = self.oeil, self.prog["vue"].value; avant = self.avant_cam or ici
        for nom, v in (("oeil", ici[0]), ("vue", ici[1]), ("oeil0", avant[0]), ("vue0", avant[1]), ("ecran", ecran), ("focale", 1.15),
                       ("decal", self.prog["decal"].value), ("part", 1. if self.avant_cam is None else .4 if self.eclair else .1)): self.melange[nom] = v
        self.tex.use(7); self.prof.use(9); self.vieux[0].color_attachments[0].use(10); self.vieux[1].use()
        self.v4.render(self.gl.TRIANGLES, vertices=3); self.vieux.reverse(); self.avant_cam = ici

    def passe(self, taille, k=None):
        """Ajoute une image legerement decalee : elles se moyennent tant que rien ne bouge."""
        if self.fbo is None or self.fbo.size != taille:
            if self.fbo: self.tex.release(); self.prof.release(); self.fbo.release()
            self.tex, self.prof = self.ctx.texture(taille, 4, dtype="f4"), self.ctx.texture(taille, 1, dtype="f4")
            self.tex.filter = (self.gl.LINEAR,) * 2; self.prof.filter = (self.gl.NEAREST,) * 2
            for t in (self.tex, self.prof): t.repeat_x = t.repeat_y = False
            self.fbo = self.ctx.framebuffer([self.tex, self.prof]); self.passes = 0
        self.fbo.use()
        if not self.passes: self.fbo.clear()
        k = k or self.passes + 1
        self.prog["decal"] = ((k * .7549) % 1 - .5, (k * .5698) % 1 - .5) if k > 1 else (0., 0.)
        self.prog["graine"], self.prog["ecran"], self.prog["focale"] = float(k % 1024), taille, 1.15
        self.ctx.enable(self.gl.BLEND); self.ctx.blend_func = self.gl.ONE, self.gl.ONE
        eclat = self.eclair.eclat(self.t_eclair) if self.eclair else 0.
        self.prog["assombri"] = self.assombri if self.oeil[2] < self.cible[2] else 1.
        self.prog["eclat"], self.prog["age"] = eclat, self.t_eclair
        if eclat and self.eclair.lueurs: q = self.taches[:, :4].copy(); q[:, :3] += self.eclair.vitesse * self.t_eclair; self.prog["lueurs"].write(q.tobytes())
        self.prog["c_eclair"] = (.78 * eclat, .86 * eclat, 1.08 * eclat)
        self.v1.render(self.gl.TRIANGLES, vertices=3)
        if eclat > .01 and len(s := self.eclair.visibles(self.t_eclair)):
            self.vbo.write(s.tobytes()); self.nb = len(s)
            self.trait["ecran"], self.trait["focale"], self.trait["decal"] = taille, 1.15, self.prog["decal"].value
            self.trait["eclat"], self.trait["epaissir"] = eclat * self.eclair.gain, self.epaissir
            self.v3.render(self.gl.TRIANGLES, vertices=12, instances=self.nb)
        self.ctx.disable(self.gl.BLEND)
        self.passes += 1

    def affiche(self, fbo, taille):
        fbo.use(); self.ctx.viewport = (0, 0, *taille)
        # A l'arret, on garde l'image du mouvement le temps que la nouvelle soit assez nette pour la remplacer
        (self.vieux[0].color_attachments[0] if self.vieux and self.passes < 6 and self.vieux[0].size == taille else self.tex).use(7)
        self.montre["ecran"], self.montre["expo"], self.montre["barre"] = taille, float(self.expo / (.12 + .88 * self.assombri)**.75 if self.oeil[2] < self.cible[2] else self.expo), self.barre
        self.v2.render(self.gl.TRIANGLES, vertices=3)

    def pixels(self, taille, passes=PASSES):
        self.passes = 0
        for _ in range(passes): self.passe(taille); self.ctx.finish()
        f = self.ctx.simple_framebuffer(taille, 3); self.affiche(f, taille)
        brut = np.frombuffer(f.read(components=3, alignment=1), "u1").reshape(taille[1], taille[0], 3)[::-1]
        f.release(); return brut


# Replace l'image precedente selon la profondeur du nuage, ecarte ce qui ne colle plus, et y mele la nouvelle passe
FUSION = """#version 330
uniform sampler2D image, profondeur, ancien; uniform vec3 oeil, oeil0; uniform mat3 vue, vue0;
uniform vec2 ecran, decal; uniform float focale, part; out vec4 s;
vec3 serre(vec3 c) { return c/(1.+max(c.r,max(c.g,c.b))); }
vec3 ouvre(vec3 c) { return c/max(1.-max(c.r,max(c.g,c.b)), 1e-3); }
vec3 net(vec2 u) {                                        // Catmull-Rom : ne se floute pas image apres image
  vec2 n = ecran, p = u*n, c = floor(p-.5)+.5, f = p-c, w0 = f*(-.5+f*(1.-.5*f)), w3 = f*f*(-.5+.5*f), w1 = 1.+f*f*(-2.5+1.5*f), w12 = 1.-w0-w3;
  vec2 a = (c-1.)/n, b = (c+(w12-w1)/w12)/n, d = (c+2.)/n;
  vec4 s = vec4(texture(ancien, b).rgb, 1.)*w12.x*w12.y + vec4(texture(ancien, vec2(a.x,b.y)).rgb, 1.)*w0.x*w12.y + vec4(texture(ancien, vec2(d.x,b.y)).rgb, 1.)*w3.x*w12.y
         + vec4(texture(ancien, vec2(b.x,a.y)).rgb, 1.)*w12.x*w0.y + vec4(texture(ancien, vec2(b.x,d.y)).rgb, 1.)*w12.x*w3.y;
  return max(s.rgb/s.a, 0.);
}
void main() {
  vec2 t = vec2(textureSize(image, 0)), u = gl_FragCoord.xy/ecran, v = u - decal/t;
  vec3 c = serre(texture(image, v).rgb), m = vec3(0), m2 = vec3(0);
  for (int i = 0; i < 9; i++) { vec3 x = serre(texture(image, v + vec2(i%3-1, i/3-1)/t).rgb); m += x/9.; m2 += x*x/9.; }
  vec3 e = 1.4*sqrt(max(m2 - m*m, 0.)) + .002;
  vec3 d = normalize(vue*vec3((u-.5)*ecran/ecran.y, focale)), p = oeil + d*texture(profondeur, v).r, q = transpose(vue0)*(p - oeil0);
  vec2 w = q.xy/q.z*focale*ecran.y/ecran + .5;
  bool hors = q.z <= 0. || any(lessThan(w, vec2(0))) || any(greaterThan(w, vec2(1)));
  s = vec4(ouvre(mix(clamp(serre(net(w)), m - e, m + e), c, hors ? 1. : part)), 1.);
}"""

# Canal de l'eclair : chaque segment devient un trait lumineux et son halo, attenues par le nuage qui les cache
TRAIT_V = """#version 330
in vec3 a, b; in float force; out vec3 bord, teint; out float lum; uniform vec3 couleur, couleur_bas; uniform vec2 bornes;
uniform sampler3D champ, pluie; uniform sampler2D relief; uniform float etendue; uniform vec3 oeil, boite; uniform mat3 vue; uniform vec2 ecran, decal; uniform float focale, eclat, epaissir;
void main() {
  vec3 A = transpose(vue)*(a-oeil), B = transpose(vue)*(b-oeil);
  if (A.z < 5. || B.z < 5.) { gl_Position = vec4(2,2,2,1); return; }
  vec2 p = A.xy/A.z*focale*ecran.y, q = B.xy/B.z*focale*ecran.y, d = q-p; d = length(d) > .01 ? normalize(d) : vec2(1,0);
  bool halo = gl_VertexID >= 6; int k = gl_VertexID % 6;
  float coeur = max(.75*ecran.y/1080., 1.6*force/A.z*focale*ecran.y), large = halo ? coeur*16. : coeur*2.;
  vec2 c = vec2(k == 1 || k == 2 || k == 4 ? 1. : 0., k == 2 || k == 4 || k == 5 ? 1. : -1.);
  vec2 s = mix(p - d*coeur, q + d*coeur, c.x) + vec2(-d.y, d.x)*c.y*large;
  gl_Position = vec4((s - decal)/ecran*2., 0, 1);
  float t = 0.; vec3 m = (a+b)*.5; float l = length(m-oeil)/96.;
  for (int i = 0; i < 96; i++) { vec3 x = mix(oeil, m, (float(i)+.5)/96.), u = x/boite + vec3(.5,.5,0);
    if (x.z < texture(relief, x.xy/etendue + .5).r - 5.) t += 99.;        // cache par une montagne
    if (all(greaterThan(u, vec3(0))) && all(lessThan(u, vec3(1)))) t += (texture(champ,u).r*epaissir + texture(pluie,u).r)*l; }
  teint = mix(couleur_bas, couleur, smoothstep(bornes.x, bornes.y, m.z)); lum = eclat*min(force, 1.7)*exp(-t)*(halo ? .22 : 40.); bord = vec3(c.y, halo ? 1. : 0., 0);
}"""
TRAIT_F = """#version 330
in vec3 bord, teint; in float lum; layout(location=0) out vec4 s; layout(location=1) out float rien;
void main() { float x = bord.x*bord.x; rien = 0.; s = vec4(teint*lum*(bord.y > .5 ? exp(-x*5.)*(1.-x) : exp(-x*4.)), 0.); }"""


class Orage:
    """Declenche les eclairs au hasard, au rythme donne par la simulation. Le suivant est calcule d'avance."""
    def __init__(self, r, direct=False):
        self.r, self.a, self.direct, self.pret, self.fil = r, np.random.default_rng(7), direct, None, None
        self.annonce = None                                 # appele a chaque nouvel eclair

    def prepare(self):
        self.pret = None
        if self.direct:                                     # en visite : sans bloquer l'image
            def calcule(): self.pret = Eclair(self.r, np.random.default_rng(self.a.integers(1 << 30)))
            self.fil = threading.Thread(target=calcule, daemon=True); self.fil.start()

    def avance(self, dt, force=False):
        """Renvoie True pendant un eclair."""
        r = self.r
        if r.eclair:
            r.t_eclair += dt
            if r.eclair.fini(r.t_eclair): r.eclair = None; r.passes = 0
            return True
        taux = r.taux[int(r.i)] if PHENOMENE == "naturel" else max(r.taux[int(r.i)], 12)       # un phenomene choisi expres se montre souvent
        if force or self.a.random() < taux * ECLAIRS / 60 * dt:
            if not self.direct: r.foudroie(Eclair(r, self.a))
            elif self.pret: r.foudroie(self.pret); self.prepare()
            elif not (self.fil and self.fil.is_alive()): self.prepare()
            if r.eclair and self.annonce: self.annonce(r.eclair)
            return r.eclair is not None
        return False


def ecrit_son(x, fichier, taux=22050):
    with wave.open(fichier, "wb") as f: f.setnchannels(2); f.setsampwidth(2); f.setframerate(taux); f.writeframes((np.clip(x, -1, 1) * 32000).astype("<i2").tobytes())


SONS = tempfile.TemporaryDirectory(prefix="tonnerre_")          # efface tout seul a la fermeture


def gronde(e, oeil, droite):
    """Joue le tonnerre avec le lecteur du systeme, au bon moment, sans bloquer l'image."""
    if e.muet or not e.seg: return
    lecteur = next((x for x in ("pw-play", "paplay", "aplay") if shutil.which(x)), None)
    if not SON or not lecteur: return
    def joue():
        t = time.time(); retard, x = e.tonnerre(oeil, droite); nom = os.path.join(SONS.name, f"{t}.wav"); ecrit_son(x, nom)
        time.sleep(max(0, retard - (time.time() - t))); subprocess.run([lecteur, nom], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); os.unlink(nom)
    threading.Thread(target=joue, daemon=True).start()


def hors_ecran():
    import moderngl
    try: ctx = moderngl.create_standalone_context(backend="egl")
    except Exception: ctx = moderngl.create_standalone_context()
    os.makedirs(os.path.join(ICI, "rendu"), exist_ok=True)
    print("Carte :", ctx.info["GL_RENDERER"]); return Rendu(ctx)


def photo(r, taille, nom="image.png", passes=PASSES):
    from PIL import Image
    os.makedirs(os.path.join(ICI, "rendu"), exist_ok=True)
    f = os.path.join(ICI, "rendu", nom); Image.fromarray(r.pixels(taille, passes)).save(f); print("Enregistre :", f)


def va_et_vient(t, fin):
    """Aller-retour sans fin entre 0 et fin."""
    t = t % (2 * fin) if fin else 0; return min(t, 2 * fin - t)


def video(r):
    l, h = TAILLE_IMAGE; total = SECONDES * 24; f = os.path.join(ICI, "rendu", "video.mp4"); muet = f[:-4] + "_muet.mp4"; t0 = time.time()
    piste = np.zeros((int(SECONDES * 22050), 2), np.float32)
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{l}x{h}", "-r", "24",
                           "-i", "-", "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", muet], stdin=subprocess.PIPE)
    def entend(e):
        if e.muet or not e.seg: return
        retard, x = e.tonnerre(r.oeil, r.droite); a = int((m / 24 + retard) * 22050); x = x[:max(0, len(piste) - a)]; piste[a:a + len(x)] += x
    orage = Orage(r); orage.annonce = entend; fond = son.Ambiance()
    haut = r.scene["camera"] and r.scene["camera"][2] is not None; loin = electrique.NOMS[PHENOMENE][1]; tour = TOUR * (.25 if haut or loin else 1)      # le nez en l'air, on tourne moins
    for m in range(total):
        x = m / max(total - 1, 1); fin = r.fin
        if r.cadence < 24: r.horloge = m / 24 * r.cadence * VITESSE * r.duree; i = va_et_vient(m / 24 * r.cadence * abs(VITESSE), fin)
        else: p = x * abs(VITESSE); p = p - int(p) if p > 1 else p; i = r.debut + (p if VITESSE > 0 else 1 - p) * (fin - r.debut); i = round(i) if abs(VITESSE) >= 1 else i
        if not ANIME: i = r.meilleur
        if i != r.i or not m: r.image(i)
        r.camera(*r.vise((x - .5) * tour, loin)); orage.avance(1 / 24); a, b = (int(q / 24 * 22050) for q in (m, m + 1)); b = min(b, len(piste)); piste[a:b] += fond.morceau(b - a, **r.ambiance()) * SON; ff.stdin.write(r.pixels((l, h)).tobytes())
        if m % 24 == 23: print(f"{m+1}/{total} images, reste {(time.time()-t0)/(m+1)*(total-m-1)/60:.1f} min", flush=True)
    ff.stdin.close()
    if ff.wait(): sys.exit("ffmpeg a echoue.")
    if SON and piste.any():
        ecrit_son(piste, muet + ".wav")
        if subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", muet, "-i", muet + ".wav", "-c:v", "copy", "-c:a", "aac", "-b:a", "160k", f]).returncode: sys.exit("ffmpeg a echoue.")
        os.unlink(muet); os.unlink(muet + ".wav")
    else: os.replace(muet, f)
    print("Enregistre :", f)


def visite():
    import glfw, moderngl
    if not glfw.init(): sys.exit("Impossible d'ouvrir une fenetre.")
    for a, b in ((glfw.CONTEXT_VERSION_MAJOR, 3), (glfw.CONTEXT_VERSION_MINOR, 3),
                 (glfw.OPENGL_PROFILE, glfw.OPENGL_CORE_PROFILE), (glfw.OPENGL_FORWARD_COMPAT, True)): glfw.window_hint(a, b)
    w = glfw.create_window(1280, 720, "Nuage", None, None)
    if not w: sys.exit("La carte graphique doit accepter OpenGL 3.3.")
    glfw.make_context_current(w); glfw.swap_interval(1)
    glfw.set_input_mode(w, glfw.CURSOR, glfw.CURSOR_DISABLED)
    r = Rendu(moderngl.create_context()); oeil, lacet, tangage = r.vise(0, electrique.NOMS[PHENOMENE][1])
    r.camera(oeil, lacet, tangage)
    orage, veut_eclair = Orage(r, direct=True), False; orage.prepare(); orage.annonce = lambda e: gronde(e, oeil, r.droite); son.diffuse(r.ambiance, SON, lambda: glfw.window_should_close(w))
    suivant, t_image = None, 0.
    fin, tete, vite, vue_barre, base = len(r.ql) - 1, float(r.i), float(VITESSE), 0., r.cadence
    joue, veut_photo, echelle, souris, t0, titre = False, False, .6, glfw.get_cursor_pos(w), time.time(), 0

    def touche(_, k, *reste):
        nonlocal joue, veut_photo, veut_eclair, tete, vite, vue_barre, oeil, lacet, tangage
        global PHENOMENE
        if reste[1] == glfw.RELEASE: return
        if k in (glfw.KEY_X, glfw.KEY_C): joue = False; tete = float(np.clip(round(tete) + (1 if k == glfw.KEY_C else -1), 0, fin))
        if reste[1] != glfw.PRESS: vue_barre = time.time() if k in (glfw.KEY_X, glfw.KEY_C) else vue_barre; return
        if k == glfw.KEY_R: vite, joue = -vite, True
        if k in (glfw.KEY_PAGE_UP, glfw.KEY_PAGE_DOWN): vite = float(np.sign(vite) * np.clip(abs(vite) * (2 if k == glfw.KEY_PAGE_UP else .5), 1 / 16, 16))
        if k == glfw.KEY_HOME: tete = float(r.debut)
        if k == glfw.KEY_END: tete = float(fin)
        if k in (glfw.KEY_P, glfw.KEY_R, glfw.KEY_PAGE_UP, glfw.KEY_PAGE_DOWN, glfw.KEY_HOME, glfw.KEY_END, glfw.KEY_X, glfw.KEY_C): vue_barre = time.time()
        if k == glfw.KEY_N:
            noms = list(electrique.NOMS); avant = electrique.NOMS[PHENOMENE][1]; PHENOMENE = noms[(noms.index(PHENOMENE) + 1) % len(noms)]; orage.pret = None; orage.prepare()
            if electrique.NOMS[PHENOMENE][1] != avant: oeil, lacet, tangage = r.vise(0, electrique.NOMS[PHENOMENE][1]); r.camera(oeil, lacet, tangage)
        if k == glfw.KEY_ESCAPE: glfw.set_window_should_close(w, True)
        if k == glfw.KEY_P: joue = not joue
        if k == glfw.KEY_F: veut_photo = True
        if k == glfw.KEY_E: veut_eclair = True
        if k == glfw.KEY_J and r.depart >= 0: r.suit = True; r.haut, r.cote = r.soleil_a(r.i); r.soleil()
    glfw.set_key_callback(w, touche)
    bas = lambda k: glfw.get_key(w, k) == glfw.PRESS
    while not glfw.window_should_close(w):
        glfw.poll_events(); t = time.time(); dt, t0 = min(t - t0, .2), t
        x, y = glfw.get_cursor_pos(w); dx, dy = x - souris[0], y - souris[1]; souris = x, y
        if glfw.get_mouse_button(w, glfw.MOUSE_BUTTON_LEFT) == glfw.PRESS:         # clic maintenu : on glisse dans le temps
            tete = float(np.clip(tete + dx * max(fin, 1) / 900, 0, fin)); joue, dx, dy, vue_barre = False, 0, 0, t
        lacet -= dx * .002; tangage = float(np.clip(tangage - dy * .002, -1.5, 1.5))
        # glfw nomme les touches selon leur place sur un clavier QWERTY : W = Z, A = Q en AZERTY
        va = np.array([bas(glfw.KEY_W) - bas(glfw.KEY_S), bas(glfw.KEY_D) - bas(glfw.KEY_A), bas(glfw.KEY_SPACE) - bas(glfw.KEY_LEFT_CONTROL)])
        r.camera(oeil, lacet, tangage)
        if va.any():
            oeil = oeil + (r.avant * va[0] + r.droite * va[1] + np.array([0, 0, 1]) * va[2]) * dt * (1500 if bas(glfw.KEY_LEFT_SHIFT) else 300)
            oeil[2] = max(oeil[2], r.altitude(oeil) + 5); r.camera(oeil, lacet, tangage)
        bouge = bool(va.any() or dx or dy)
        s = np.array([bas(glfw.KEY_RIGHT) - bas(glfw.KEY_LEFT), bas(glfw.KEY_UP) - bas(glfw.KEY_DOWN)])
        if s.any(): r.suit = False; r.cote += s[0] * dt * 40; r.haut = float(np.clip(r.haut + s[1] * dt * 15, -12, 89)); r.soleil()
        op = (bas(glfw.KEY_EQUAL) or bas(glfw.KEY_KP_ADD)) - (bas(glfw.KEY_6) or bas(glfw.KEY_MINUS) or bas(glfw.KEY_KP_SUBTRACT))
        if op: r.epaissir = float(np.clip(r.epaissir * 3.**(op * dt), .01, 4)); r.lumiere()
        # Le temps avance au rythme demande, meme si la machine ne suit pas : elle saute alors des instants, calcules en arriere-plan
        pose = bool(suivant and not suivant[0].is_alive())
        if pose and suivant[1]: r.pose(suivant[1][0])
        if pose: suivant = None
        if joue and fin:
            tete += dt * base * vite; r.horloge += dt * r.cadence * vite * r.duree
            if r.cadence < 24:                                                      # atlas : aller-retour, le ciel file toujours dans le meme sens
                if not 0 <= tete <= fin: base = -base; tete = float(np.clip(tete, 0, fin))
            elif tete > fin: tete = float(r.debut)
            elif tete < r.debut: tete = float(fin)
        i = round(tete) if r.cadence >= 24 and (abs(vite) >= 1 or not joue) else round(tete, 2)
        if not suivant and i != r.i and t - t_image > 1 / 24:
            boite, t_image = [], t
            suivant = threading.Thread(target=lambda i=i, b=boite: b.append(r.calcule(i)), daemon=True), boite; suivant[0].start()
        foudre = orage.avance(dt * min(abs(vite), 1), veut_eclair); veut_eclair = veut_eclair and not foudre
        ecran = glfw.get_framebuffer_size(w)
        if not all(ecran): continue
        if bouge or foudre: r.passes = 0
        actif = bouge or joue or pose or s.any() or op or foudre
        ech = echelle if actif else 1.                      # moins de pixels en mouvement, image pleine a l'arret
        taille = tuple(max(16, int(c * ech)) for c in ecran)
        if veut_photo: photo(r, TAILLE_IMAGE, time.strftime("photo_%Hh%Mm%S.png")); veut_photo = False
        if r.passes < 64:
            d = time.time(); r.mouvement(taille, ecran) if actif else r.passe(taille); r.ctx.finish(); d = time.time() - d
            if actif: echelle = float(np.clip(echelle * np.clip((.013 / max(d, 1e-4))**.25, .9, 1.05), .3, .8))
        r.barre = (tete / max(fin, 1), float(np.clip(3 - (t - vue_barre), 0, 1))); r.affiche(r.ctx.screen, ecran); glfw.swap_buffers(w)
        if t - titre > .5:
            titre = t
            glfw.set_window_title(w, f"{r.scene.get('nom', 'Nuage')} à {f'{int(r.heure(r.i)) % 24} h {int(r.heure(r.i) % 1 * 60):02d}' if r.depart >= 0 else f'{r.i * r.duree / 60:.0f} min'}, temps ×{vite * r.cadence * r.duree:.0f}{'' if joue else ' en pause'}, {electrique.NOMS[PHENOMENE][0].lower()}, soleil à {r.haut:.0f}°, opacité {100 * r.epaissir:.0f} %, {1 / max(dt, 1e-3):.0f} images/s")
    glfw.terminate()


def tests():
    """Couche de nuage uniforme, soleil au zenith : compare la part renvoyee vers le haut a la theorie a deux flux."""
    lib, n, nz, dx = charge_c("lumiere"), 96, 20, 50.
    ci, cf, s = ctypes.c_int, ctypes.c_float, np.array([0, 0, 1], np.float32)
    for epais in (5, 20, 80):
        b = np.zeros((nz, n, n), np.float32); b[8:12] = epais * (1 - G_GOUTTES) / (4 * dx)
        tau, phi, part = np.zeros_like(b), np.zeros_like(b), np.zeros_like(b)
        lib.ombre(ci(n), ci(nz), cf(dx), *ptr(b, s, tau))
        nul = ctypes.POINTER(cf)()
        ecart = lib.diffusion(ci(n), ci(nz), cf(dx), *ptr(b, tau), nul, nul, ci(0), ci(160), *ptr(phi, part)) * 1e-6
        haut, reste = phi[11, 48, 48] / 2, phi[8, 48, 48] / 2 + np.exp(-epais * (1 - G_GOUTTES))
        x = (1 - G_GOUTTES) * epais; theorie = 1 - 1 / (1 + .75 * x)
        print(f"Epaisseur optique {epais}: renvoye {haut:.2f}, transmis {reste:.2f} | theorie {theorie:.2f} | bilan {ecart:.0e}")
        assert abs(haut + reste - 1) < .02 and ecart < 1e-3
        assert abs(haut - theorie) < .15
    # Premier rebond : toute la lumiere est rendue, et deviee autant que dans un calcul de Mie complet (g = 0,868 a 20 microns)
    pic, large, alpha, w = mie(20); c = np.cos(np.linspace(0, np.pi, 200001)); hg = lambda g: (1 - g * g) / 2 / (1 + g * g - 2 * g * c)**1.5
    f = (1 - w) * hg(pic) + w * hg(large) * (1 + alpha * c * c) / (1 + alpha * (1 + 2 * large**2) / 3); somme, g = (-np.trapezoid(f * a, c) for a in (1, c))
    print(f"Premier rebond : energie {somme:.3f}, asymetrie {g:.3f}"); assert abs(somme - 1) < .01 and abs(g - .868) < .02
    # Pluie : 50 mm/h arretent environ 2,9 par km
    x = 1e3 * pluie_opaque((50 / 3600 / 14.16)**(1 / 1.1364)); print(f"Pluie de 50 mm/h : {x:.2f} par km"); assert abs(x - 2.85) < .05
    # Tonnerre d'un canal vertical de 3 km : retard exact, et plus grave au loin
    e = object.__new__(Eclair); z = np.linspace(0, 3000, 61); o = np.zeros(60); e.coups, e.forces = np.array([0.]), np.array([1.])
    e.segments = np.stack([o, o, z[:-1], o, o, z[1:], o + 1], 1).astype(np.float32); hauteur = []
    for D in (300, 6000):
        retard, x = e.tonnerre((D, 0, 5), (0, 1, 0)); F = abs(np.fft.rfft(x[:, 0])); hauteur.append((F * np.fft.rfftfreq(len(x), 1 / 22050)).sum() / F.sum())
        print(f"Tonnerre a {D} m : entendu apres {retard:.1f} s, frequence moyenne {hauteur[-1]:.0f} Hz"); assert abs(retard - D / 340) < .1
    assert hauteur[1] < hauteur[0]
    assert [va_et_vient(t, 4) for t in (0, 3, 4, 5, 8, 9.5)] == [0, 3, 4, 3, 0, 1.5]                  # lecture en aller-retour
    print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(tests())
    if PHENOMENE not in electrique.NOMS: sys.exit("Phenomene inconnu. Choix : " + ", ".join(electrique.NOMS))
    if "--image" in sys.argv:
        r = hors_ecran(); r.camera(*r.vise(0, electrique.NOMS[PHENOMENE][1]))
        if PHENOMENE != "naturel": r.foudroie(Eclair(r, np.random.default_rng(options().get("GRAINE", 3)))); r.t_eclair = max(r.eclair.montee, r.eclair.vu) if r.eclair else 0
        photo(r, TAILLE_IMAGE)
    elif "--video" in sys.argv: video(hors_ecran())
    else: visite()
