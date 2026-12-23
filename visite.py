#!/usr/bin/env python3
"""Se promener dans le nuage calcule par nuage.py, ou en tirer des images et des videos.

  python3 visite.py            visite en temps reel
  python3 visite.py --image    rendu/image.png
  python3 visite.py --video    rendu/video.mp4 (demande ffmpeg)

Touches (disposition AZERTY) : Z Q S D avancer, souris regarder, Espace monter, Ctrl gauche descendre,
  Maj aller vite, fleches deplacer le soleil, P lecture/pause, +/- nuage plus ou moins opaque,
  E declencher un eclair, F photo, Echap quitter.
Besoin de : pip install moderngl glfw numpy scipy pillow
"""
import ctypes, os, subprocess, sys, threading, time
import numpy as np
from nuage import ICI, charge_c, ptr, recentre

# ============================ REGLAGES ============================
SOLEIL_HAUTEUR = 16      # degres. -8 = nuit, 0 = crepuscule, 16 = lumiere doree, 60 = plein jour
SOLEIL_COTE    = 65      # degres. 0 = dans le dos de la camera, 90 = de cote, 170 = contre-jour
GOUTTES        = 150     # par cm3. Air marin pur 50, campagne 150, air pollue 600 : plus = nuage plus blanc et opaque
DETAIL         = 1.      # bruit fin des bords, esthetique (la grille s'arrete a ~70 m). 0 = aucun
DISTANCE       = 1.25    # camera de depart, image et video. 1 = une largeur de domaine
ALTITUDE       = .6      # km
ECLAIRS        = 1.      # frequence. 1 = celle de la simulation, 0 = aucun, 5 = tres frequents
FOUDRE_SOL     = .4      # part des eclairs qui frappent le sol, les autres restent dans le nuage
EXPOSITION     = 1.      # luminosite generale
ANIME          = True    # video : le nuage se forme (sinon il reste fige a son maximum)
TOUR           = 50      # degres parcourus autour du nuage pendant la video
SECONDES       = 15      # duree de la video
TAILLE_IMAGE   = (1920, 1080)
PASSES         = 8       # lissage des images et videos. 4 = brouillon, 16 = final
# ==================================================================

G_GOUTTES = .85          # les gouttes devient peu la lumiere : asymetrie de Mie dans le visible


def extinction(ql_g_kg, rho, T):
    """Opacite reelle (1/m) : la meme eau en gouttes plus nombreuses et plus petites arrete plus de lumiere.
    En altitude, le nuage est fait de cristaux plus gros (35 microns) : l'enclume est plus translucide."""
    liquide = np.clip((T - 238.15) / 30, 0, 1)[:, None, None]                    # meme partage que dans nuage.c
    total = ql_g_kg * 1e-3 * rho[:, None, None]; eau = total * liquide           # kg d'eau par m3 d'air
    rayon = 1.1 * np.cbrt(3 * eau / (4 * np.pi * 1000 * GOUTTES * 1e6))         # rayon efficace, m
    return np.where(ql_g_kg > .01, 1.5 * eau / (1000 * np.maximum(rayon, 2e-6)) + 1.5 * (total - eau) / (917 * 35e-6), 0).astype(np.float32)


def atmosphere(h):
    """Couleur du soleil et du ciel pour un soleil a h degres : diffusion de Rayleigh, brume et ozone."""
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
    haut_ciel = transmis(trajet(np.array([0, 0, R + 9000.]), s, 64)[1].sum(-2))  # rebonds multiples, approches :
    vue = transmis(np.cumsum(c, -2) - c / 2)                                    # l'air recoit aussi la lumiere du reste du ciel
    ciel += E * .035 * haut_ciel * (vue * (c[..., :1] * bR + c[..., 1:2] * bM)).sum(-2)
    soleil = E * transmis(trajet(np.array([0, 0, R + 1500.]), s, 64)[1].sum(-2))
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


class Eclair:
    """Un eclair : un canal qui progresse par bonds au hasard et se ramifie, dans le nuage ou jusqu'au sol."""
    PUISSANCE = 1.2e8        # comparee au soleil, qui vaut 20 : a 1 km, un eclair eclaire a peu pres comme le plein jour

    def __init__(self, r, alea):
        self.a, self.r, self.seg = alea, r, []
        # Depart la ou les charges se separent : gresil et cristaux melanges, entre -5 et -25 degres
        poids = np.where((r.T[:, None, None] < 268) & (r.T[:, None, None] > 248), r.b * (r.G2 + 1e-9), 0)
        if not poids.any(): poids = r.b.copy()
        if not poids.any(): return
        c = np.searchsorted(np.cumsum(poids, dtype=np.float64), alea.random() * poids.sum(dtype=np.float64))
        k, j, i = np.unravel_index(min(int(c), poids.size - 1), poids.shape)
        depart = (np.array([i, j, k]) + .5) * r.dx - [r.boite[0] / 2, r.boite[1] / 2, 0]
        self.sol = alea.random() < FOUDRE_SOL
        if self.sol:
            vise = np.array([*(depart[:2] + alea.normal(0, .25 * depart[2], 2)), 0.])
            self.branche(depart, vise, 1., 0)
        for _ in range(2 if self.sol else 5):
            d = alea.normal(size=3) * [1, 1, .45]; d /= np.linalg.norm(d)
            self.branche(depart, depart + d * alea.uniform(1000, 3500), .5 if self.sol else .8, 1, True)
        s = np.array(self.seg, np.float32); self.segments = s
        # Energie : dans le nuage elle va aux cellules, a l'air libre elle devient quelques points lumineux
        long_ = np.linalg.norm(s[:, 3:6] - s[:, :3], axis=1) * s[:, 6]; e = self.PUISSANCE * long_ / long_.sum()
        m = (s[:, :3] + s[:, 3:6]) / 2; q = (m + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx
        x, y, z = (np.clip(q[:, a].astype(int), 0, l - 1) for a, l in enumerate((r.n, r.n, r.nz)))
        dedans = r.b[z, y, x] * r.dx > .1
        source = np.zeros_like(r.b); np.add.at(source, (z[dedans], y[dedans], x[dedans]), e[dedans])
        self.points = np.zeros((8, 4), np.float32); libre = np.flatnonzero(~dedans)
        for a, g in enumerate(np.array_split(libre[np.argsort(m[libre, 2])], 8)):
            if len(g): self.points[a] = *np.average(m[g], axis=0, weights=e[g]), e[g].sum()
        pts = self.points.copy(); pts[:, :3] = (pts[:, :3] + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx - .5
        self.phi, rien = np.zeros_like(r.b), np.zeros_like(r.b)
        self.ecart = r.diffuse(self.phi, rien, None, source, pts)
        # Un eclair clignote : plusieurs decharges empruntent le meme canal
        self.coups = np.cumsum([0, *alea.uniform(.05, .13, alea.integers(1, 5))]); self.forces = alea.uniform(.45, 1, len(self.coups))

    def branche(self, p, vise, force, niveau, dedans=False):
        a, r, long_ = self.a, self.r, np.linalg.norm(vise - p); pas = max(35., long_ / 90)
        for _ in range(int(3 * long_ / pas)):
            reste = vise - p; l = np.linalg.norm(reste)
            if l < pas or p[2] <= 0: break
            d = reste / l + a.normal(size=3) * .55; q = p + pas * d / np.linalg.norm(d); q[2] = max(q[2], 0)
            if dedans:                                      # un eclair interne s'arrete au bord du nuage
                i, j, k = ((q + [r.boite[0] / 2, r.boite[1] / 2, 0]) / r.dx).astype(int)
                if not (0 <= i < r.n and 0 <= j < r.n and k < r.nz and r.b[k, j, i] > 0): break
            self.seg.append([*p, *q, force]); p = q
            if niveau < 3 and a.random() < (.05 if niveau else .075):
                d = d / np.linalg.norm(d) + a.normal(size=3) * .6
                self.branche(p, p + d / np.linalg.norm(d) * l * a.uniform(.12, .4), force * .4, niveau + 1, dedans)

    def eclat(self, t):
        d = t - self.coups
        return float((self.forces * np.where(d >= 0, np.exp(-np.maximum(d, 0) / .045), 0)).sum()) if self.seg else 0.

    def fini(self, t): return not self.seg or t > self.coups[-1] + .3


class Rendu:
    def __init__(self, ctx):
        import moderngl
        self.ctx, self.gl = ctx, moderngl
        d = np.load(os.path.join(ICI, "nuage.npz"))
        if "glace_g_kg" not in d: sys.exit("nuage.npz vient d'une ancienne version : relance nuage.py.")
        self.ql, self.rho, self.dx = d["eau_liquide_g_kg"], d["densite_air"], float(d["taille_cellule_m"])
        self.qr, self.qg, self.taux, self.T = d["pluie_g_kg"], d["glace_g_kg"], d["eclairs_par_min"], d["temperature_K"]
        if not self.ql.max(): sys.exit("Aucun nuage dans nuage.npz : augmente l'humidite ou la chaleur du sol.")
        self.meilleur, self.cadre = recentre(self.ql)
        self.debut = int(np.argmax([q.max() > .05 for q in self.ql]))
        self.nz, self.n = self.ql.shape[1:3]
        self.lib = charge_c("lumiere")
        quad = "#version 330\nvoid main(){gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}"
        self.prog = ctx.program(vertex_shader=quad, fragment_shader=open(os.path.join(ICI, "visite.glsl")).read())
        self.montre = ctx.program(vertex_shader=quad, fragment_shader="""#version 330
            uniform sampler2D image; uniform vec2 ecran; uniform float expo; out vec4 s;
            void main() {                                       // courbe filmique (ACES ajuste)
              vec4 a = texture(image, gl_FragCoord.xy/ecran); vec3 c = a.rgb/a.a*expo;
              c = mat3(.59719,.07600,.02840,.35458,.90834,.13383,.04823,.01566,.83777)*c;
              c = (c*(c+.0245786)-.000090537)/(c*(.983729*c+.4329510)+.238081);
              c = mat3(1.60475,-.10208,-.00327,-.53108,1.10813,-.07276,-.07367,-.00605,1.07602)*c;
              s = vec4(pow(clamp(c,0.,1.), vec3(1./2.2)), 1.); }""")
        self.v1, self.v2 = ctx.vertex_array(self.prog, []), ctx.vertex_array(self.montre, [])
        taille = (self.n, self.n, self.nz)
        self.champ, self.dist = ctx.texture3d(taille, 4, dtype="f2"), ctx.texture3d(taille, 1, dtype="f2")
        self.pluie, self.lueur = ctx.texture3d(tuple(x // 2 for x in taille), 1, dtype="f2"), ctx.texture3d(taille, 1, dtype="f2")
        self.trait = ctx.program(vertex_shader=TRAIT_V, fragment_shader=TRAIT_F)
        self.trait["champ"] = 0
        self.vbo = ctx.buffer(reserve=28 * 6000); self.v3 = ctx.vertex_array(self.trait, [(self.vbo, "3f 3f 1f/i", "a", "b", "force")])
        self.eclair, self.t_eclair = None, 0.
        for t in (self.champ, self.dist, self.pluie, self.lueur): t.repeat_x = t.repeat_y = t.repeat_z = False
        b = bruit3d(); self.bruit = ctx.texture3d((96,) * 3, 4, b.tobytes())
        self.lut = ctx.texture((48, 64), 3, dtype="f4"); self.lut.repeat_x = self.lut.repeat_y = False
        for i, (nom, t) in enumerate((("champ", self.champ), ("distance_", self.dist), ("bruit", self.bruit), ("ciel_lut", self.lut), ("pluie", self.pluie), ("lueur", self.lueur))):
            t.filter = (moderngl.LINEAR, moderngl.LINEAR); t.use(i); self.prog[nom] = i
        self.trait["pluie"] = 4
        self.montre["image"] = 7
        self.boite = np.array([self.n, self.n, self.nz]) * self.dx
        self.prog["boite"], self.prog["cellule"] = tuple(self.boite), self.dx
        self.trait["boite"] = tuple(self.boite)
        self.prog["g"], self.prog["detail"] = G_GOUTTES, DETAIL
        self.phi, self.part = (np.zeros((self.nz, self.n, self.n), np.float32) for _ in range(2))
        self.fbo = None; self.epaissir = 1.; self.passes = 0
        self.image(self.meilleur, lumiere=False)
        z = (self.b.sum((1, 2)) * np.arange(self.nz)).sum() / self.b.sum()
        self.cible = np.array([0, 0, (z + .5) * self.dx])
        self.haut, self.cote = SOLEIL_HAUTEUR, SOLEIL_COTE
        self.soleil()

    def image(self, i, lumiere=True):
        """Charge l'instant i de la simulation."""
        from scipy.ndimage import distance_transform_edt
        self.i = i
        self.b = np.ascontiguousarray(extinction(self.cadre(self.ql[i]), self.rho, self.T))
        # Pluie : peu de grosses gouttes (1 mm), donc bien moins opaque que le nuage a masse d'eau egale
        # La neige et le gresil, plus legers a taille egale, sont environ deux a trois fois plus opaques
        rho = self.rho.reshape(-1, 2).mean(1)[:, None, None] * 1e-3
        qr, qg = self.cadre(self.qr[i]) * rho, self.cadre(self.qg[i]) * rho
        self.R = np.where(qr + qg > 2e-5, 1.5 * qr / (1000 * 7e-4) + 1.5 * qg / (400 * 7e-4), 0).astype(np.float32)
        self.G2 = qg.repeat(2, 0).repeat(2, 1).repeat(2, 2); self.pluie.write(self.R.astype("f2").tobytes())
        self.R2 = self.R.repeat(2, 0).repeat(2, 1).repeat(2, 2)
        nuages = plein = (self.b > 0) | (self.R2 > 0)
        self.k = np.flatnonzero(nuages.any((1, 2)))[[0, -1]] if nuages.any() else np.array([0, 0])
        ecart = distance_transform_edt(~plein) if plein.any() else np.full(plein.shape, 9.)
        self.dist.write((np.maximum(ecart - 2.8, 0) * self.dx).astype("f2").tobytes())
        if lumiere: self.lumiere()

    def diffuse(self, phi, part, tau, eclair=None, pts=None):
        """Diffusion de la lumiere du soleil et du ciel, ou de celle d'un eclair. Renvoie l'ecart du bilan."""
        ci, cf, nul = ctypes.c_int, ctypes.c_float, ctypes.POINTER(ctypes.c_float)()
        b = self.b * self.epaissir + self.R2
        return 1e-6 * self.lib.diffusion(ci(self.n), ci(self.nz), cf(self.dx), cf(G_GOUTTES), *ptr(b), *(ptr(tau) if tau is not None else [nul]),
                                         *(ptr(eclair, pts) if eclair is not None else [nul, nul]), ci(8 if eclair is not None else 0),
                                         ci(160 if eclair is None else 250), *ptr(phi, part))

    def foudroie(self, e):
        """Met un eclair en scene."""
        self.eclair, self.t_eclair = (e if e.seg else None), 0.
        if e.seg:
            s = e.segments[:6000]; self.vbo.write(s.tobytes()); self.nb = len(s)
            self.lueur.write(np.minimum(e.phi, 6e4).astype("f2").tobytes()); self.prog["points"].write(e.points.tobytes())

    def soleil(self):
        a, e = np.radians(-90 - self.cote), np.radians(self.haut)
        self.s = np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)], np.float32)
        ciel, sol, moyen = atmosphere(self.haut)
        sol = sol * np.clip((self.haut + 2) / 4, 0, 1)**2                            # le soleil passe derriere l'horizon
        nuit = np.array([.010, .014, .026]); ciel = ciel + nuit.astype("f4"); moyen = moyen + nuit        # lune et etoiles
        self.lut.write(ciel.tobytes())
        terre = np.array([.07, .075, .035]) * (sol * self.s[2] / np.pi + moyen)
        for nom, v in (("soleil", self.s), ("c_soleil", sol), ("c_ciel", moyen), ("c_sol", terre)):
            self.prog[nom] = tuple(float(x) for x in v)
        # Un nuage blanc en plein soleil doit etre clair sans etre brule, quelle que soit l'heure
        self.expo = 7.5 * EXPOSITION / max(sol @ [.21, .72, .07] + 3 * moyen @ [.21, .72, .07], 2.2)   # la nuit reste sombre
        self.lumiere()

    def lumiere(self):
        ci, cf = ctypes.c_int, ctypes.c_float
        b = self.b * self.epaissir + self.R2; tau = np.empty_like(b)
        self.lib.ombre(ci(self.n), ci(self.nz), cf(self.dx), *ptr(b, self.s), ci(int(self.k[0])), ci(int(self.k[1])), *ptr(tau))
        self.ecart = self.diffuse(self.phi, self.part, tau)
        self.champ.write(np.stack([self.b, tau / self.epaissir, self.phi, self.part], -1).astype("f2").tobytes())
        self.prog["epaissir"] = self.epaissir; self.passes = 0

    def camera(self, oeil, lacet, tangage):
        cl, sl, ct, st = np.cos(lacet), np.sin(lacet), np.cos(tangage), np.sin(tangage)
        self.avant, self.droite = np.array([cl * ct, sl * ct, st]), np.array([sl, -cl, 0])
        m = np.stack([self.droite, np.cross(self.droite, self.avant), self.avant])
        for p in (self.prog, self.trait): p["oeil"], p["vue"] = tuple(map(float, oeil)), tuple(map(float, m.ravel()))

    def vise(self, tour):
        a = np.radians(-90 + tour)
        oeil = np.array([np.cos(a) * DISTANCE, np.sin(a) * DISTANCE, ALTITUDE * 1000 / self.boite[0]]) * self.boite[0]; d = self.cible - oeil
        return oeil, np.arctan2(d[1], d[0]), np.arctan2(d[2], np.hypot(d[0], d[1]))

    def passe(self, taille):
        """Ajoute une image legerement decalee : elles se moyennent tant que rien ne bouge."""
        if self.fbo is None or self.fbo.size != taille:
            if self.fbo: self.tex.release(); self.fbo.release()
            self.tex = self.ctx.texture(taille, 4, dtype="f4"); self.tex.filter = (self.gl.LINEAR,) * 2
            self.fbo = self.ctx.framebuffer([self.tex]); self.passes = 0
        self.fbo.use()
        if not self.passes: self.fbo.clear()
        k = self.passes + 1
        self.prog["decal"] = ((k * .7549) % 1 - .5, (k * .5698) % 1 - .5) if self.passes else (0., 0.)
        self.prog["graine"], self.prog["ecran"], self.prog["focale"] = float(k % 1024), taille, 1.15
        self.ctx.enable(self.gl.BLEND); self.ctx.blend_func = self.gl.ONE, self.gl.ONE
        eclat = self.eclair.eclat(self.t_eclair) if self.eclair else 0.
        self.prog["c_eclair"] = (.78 * eclat, .86 * eclat, 1.08 * eclat)
        self.v1.render(self.gl.TRIANGLES, vertices=3)
        if eclat > .01:
            self.trait["ecran"], self.trait["focale"], self.trait["decal"] = taille, 1.15, self.prog["decal"].value
            self.trait["eclat"], self.trait["epaissir"] = eclat, self.epaissir
            self.v3.render(self.gl.TRIANGLES, vertices=12, instances=self.nb)
        self.ctx.disable(self.gl.BLEND)
        self.passes += 1

    def affiche(self, fbo, taille):
        fbo.use(); self.ctx.viewport = (0, 0, *taille)
        self.tex.use(7); self.montre["ecran"], self.montre["expo"] = taille, float(self.expo)
        self.v2.render(self.gl.TRIANGLES, vertices=3)

    def pixels(self, taille, passes=PASSES):
        self.passes = 0
        for _ in range(passes): self.passe(taille); self.ctx.finish()
        f = self.ctx.simple_framebuffer(taille, 3); self.affiche(f, taille)
        brut = np.frombuffer(f.read(components=3, alignment=1), "u1").reshape(taille[1], taille[0], 3)[::-1]
        f.release(); return brut


# Canal de l'eclair : chaque segment devient un trait lumineux et son halo, attenues par le nuage qui les cache
TRAIT_V = """#version 330
in vec3 a, b; in float force; out vec3 bord; out float lum;
uniform sampler3D champ, pluie; uniform vec3 oeil, boite; uniform mat3 vue; uniform vec2 ecran, decal; uniform float focale, eclat, epaissir;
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
  for (int i = 0; i < 96; i++) { vec3 u = mix(oeil, m, (float(i)+.5)/96.)/boite + vec3(.5,.5,0);
    if (all(greaterThan(u, vec3(0))) && all(lessThan(u, vec3(1)))) t += (texture(champ,u).r*epaissir + texture(pluie,u).r)*l; }
  lum = eclat*force*exp(-t)*(halo ? .22 : 40.); bord = vec3(c.y, halo ? 1. : 0., 0);
}"""
TRAIT_F = """#version 330
in vec3 bord; in float lum; out vec4 s;
void main() { float x = bord.x*bord.x; s = vec4(vec3(.72,.82,1.)*lum*(bord.y > .5 ? exp(-x*5.)*(1.-x) : exp(-x*4.)), 0.); }"""


class Orage:
    """Declenche les eclairs au hasard, au rythme donne par la simulation. Le suivant est calcule d'avance."""
    def __init__(self, r, direct=False):
        self.r, self.a, self.direct, self.pret, self.fil = r, np.random.default_rng(7), direct, None, None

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
        if force or self.a.random() < r.taux[r.i] * ECLAIRS / 60 * dt:
            if not self.direct: r.foudroie(Eclair(r, self.a))
            elif self.pret: r.foudroie(self.pret); self.prepare()
            elif not (self.fil and self.fil.is_alive()): self.prepare()
            return r.eclair is not None
        return False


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


def video(r):
    l, h = TAILLE_IMAGE; total = SECONDES * 24; f = os.path.join(ICI, "rendu", "video.mp4"); t0 = time.time()
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{l}x{h}", "-r", "24",
                           "-i", "-", "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", f], stdin=subprocess.PIPE)
    orage = Orage(r)
    for m in range(total):
        x = m / max(total - 1, 1)
        i = round(r.debut + x * (len(r.ql) - 1 - r.debut)) if ANIME else r.meilleur
        if i != r.i or not m: r.image(i)
        orage.avance(1 / 24); r.camera(*r.vise((x - .5) * TOUR)); ff.stdin.write(r.pixels((l, h)).tobytes())
        if m % 24 == 23: print(f"{m+1}/{total} images, reste {(time.time()-t0)/(m+1)*(total-m-1)/60:.1f} min", flush=True)
    ff.stdin.close()
    if ff.wait(): sys.exit("ffmpeg a echoue.")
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
    r = Rendu(moderngl.create_context()); oeil, lacet, tangage = r.vise(0)
    orage, veut_eclair = Orage(r, direct=True), False; orage.prepare()
    joue, veut_photo, echelle, souris, t0, titre = False, False, .6, glfw.get_cursor_pos(w), time.time(), 0

    def touche(_, k, *reste):
        nonlocal joue, veut_photo, veut_eclair
        if reste[1] != glfw.PRESS: return
        if k == glfw.KEY_ESCAPE: glfw.set_window_should_close(w, True)
        if k == glfw.KEY_P: joue = not joue
        if k == glfw.KEY_F: veut_photo = True
        if k == glfw.KEY_E: veut_eclair = True
    glfw.set_key_callback(w, touche)
    bas = lambda k: glfw.get_key(w, k) == glfw.PRESS
    while not glfw.window_should_close(w):
        glfw.poll_events(); t = time.time(); dt, t0 = min(t - t0, .2), t
        x, y = glfw.get_cursor_pos(w); dx, dy = x - souris[0], y - souris[1]; souris = x, y
        lacet -= dx * .002; tangage = float(np.clip(tangage - dy * .002, -1.5, 1.5))
        # glfw nomme les touches selon leur place sur un clavier QWERTY : W = Z, A = Q en AZERTY
        va = np.array([bas(glfw.KEY_W) - bas(glfw.KEY_S), bas(glfw.KEY_D) - bas(glfw.KEY_A), bas(glfw.KEY_SPACE) - bas(glfw.KEY_LEFT_CONTROL)])
        r.camera(oeil, lacet, tangage)
        if va.any():
            oeil = oeil + (r.avant * va[0] + r.droite * va[1] + np.array([0, 0, 1]) * va[2]) * dt * (1500 if bas(glfw.KEY_LEFT_SHIFT) else 300)
            oeil[2] = max(oeil[2], 5); r.camera(oeil, lacet, tangage)
        bouge = bool(va.any() or dx or dy)
        s = np.array([bas(glfw.KEY_RIGHT) - bas(glfw.KEY_LEFT), bas(glfw.KEY_UP) - bas(glfw.KEY_DOWN)])
        if s.any(): r.cote += s[0] * dt * 40; r.haut = float(np.clip(r.haut + s[1] * dt * 15, -12, 89)); r.soleil()
        op = (bas(glfw.KEY_EQUAL) or bas(glfw.KEY_KP_ADD)) - (bas(glfw.KEY_6) or bas(glfw.KEY_MINUS) or bas(glfw.KEY_KP_SUBTRACT))
        if op: r.epaissir = float(np.clip(r.epaissir * 3.**(op * dt), .01, 4)); r.lumiere()
        if joue: r.image(r.i + 1 if r.i + 1 < len(r.ql) else r.debut)
        foudre = orage.avance(dt, veut_eclair); veut_eclair = veut_eclair and not foudre
        ecran = glfw.get_framebuffer_size(w)
        if not all(ecran): continue
        if bouge or foudre: r.passes = 0
        actif = bouge or joue or s.any() or op or foudre
        ech = echelle if actif else 1.                      # moins de pixels en mouvement, image pleine a l'arret
        taille = tuple(max(16, int(c * ech)) for c in ecran)
        if veut_photo: photo(r, TAILLE_IMAGE, time.strftime("photo_%Hh%Mm%S.png")); veut_photo = False
        if r.passes < 64:
            d = time.time(); r.passe(taille); r.ctx.finish(); d = time.time() - d
            if actif: echelle = float(np.clip(echelle * np.clip((.022 / max(d, 1e-4))**.25, .9, 1.05), .2, 1))
        r.affiche(r.ctx.screen, ecran); glfw.swap_buffers(w)
        if t - titre > .5:
            titre = t
            glfw.set_window_title(w, f"Nuage | {1/max(dt,1e-3):.0f} images/s | soleil {r.haut:.0f} deg | opacite x{r.epaissir:.2f}")
    glfw.terminate()


def tests():
    """Couche de nuage uniforme, soleil au zenith : compare la part renvoyee vers le haut a la theorie a deux flux."""
    lib, n, nz, dx = charge_c("lumiere"), 96, 20, 50.
    ci, cf, s = ctypes.c_int, ctypes.c_float, np.array([0, 0, 1], np.float32)
    for epais in (5, 20, 80):
        b = np.zeros((nz, n, n), np.float32); b[8:12] = epais / (4 * dx)
        tau, phi, part = np.zeros_like(b), np.zeros_like(b), np.zeros_like(b)
        lib.ombre(ci(n), ci(nz), cf(dx), *ptr(b, s), ci(8), ci(11), *ptr(tau))
        nul = ctypes.POINTER(cf)()
        ecart = lib.diffusion(ci(n), ci(nz), cf(dx), cf(G_GOUTTES), *ptr(b, tau), nul, nul, ci(0), ci(160), *ptr(phi, part)) * 1e-6
        haut, reste = phi[11, 48, 48] / 2, phi[8, 48, 48] / 2 + np.exp(-epais * (1 - G_GOUTTES))
        x = (1 - G_GOUTTES) * epais; theorie = 1 - 1 / (1 + .75 * x)
        print(f"Epaisseur optique {epais}: renvoye {haut:.2f}, transmis {reste:.2f} | theorie {theorie:.2f} | bilan {ecart:.0e}")
        assert abs(haut + reste - 1) < .02 and ecart < 1e-3
        assert abs(haut - theorie) < .15
    print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(tests())
    if "--image" in sys.argv:
        r = hors_ecran(); r.camera(*r.vise(0)); photo(r, TAILLE_IMAGE)
    elif "--video" in sys.argv: video(hors_ecran())
    else: visite()
