#!/usr/bin/env python3
"""Affiche une scene du catalogue sans Unreal, avec exactement les shaders du plugin : simulation, images 3D et rendu. Pour regler l'aspect sur image.

  python3 unreal/apercu.py orage [minutes] [mailles]   calcule, garde l'etat dans apercu/orage.npz, ecrit apercu/orage.png
  python3 unreal/apercu.py orage --rendu               refait seulement l'image ; mesure aussi le grain
  python3 unreal/apercu.py --test                      verifie la peau fine du nuage
Besoin de glslang-tools, spirv-cross et moderngl."""
import os, re, subprocess, sys, tempfile, time
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [ICI, os.path.dirname(ICI)]
import carte, exporte, traduit
from catalogue import SIMULEES
relais = lambda g, dt: max(240. if g.u["Tmer"] else 8. if g.etire_z else 25., 8. * dt)      # s, comme dans Simu.h
DOSSIER = os.path.join(ICI, "apercu")


def vers_soleil(haut, azimut): h, a = np.radians([haut, azimut]); return np.array([np.cos(h) * np.cos(a), np.cos(h) * np.sin(a), np.sin(h)])      # repere d'Unreal : y vers la droite


def glsl(source, entree):
    d = tempfile.mkdtemp(); a, b = d + "/a.comp", d + "/a.spv"; open(a, "w").write(source)
    r = subprocess.run(["glslangValidator", "-D", "-V", "-S", "comp", "-e", entree, "--auto-map-bindings", "--auto-map-locations", "-o", b, a], capture_output=True, text=True); assert not r.returncode, r.stdout
    return subprocess.run(["spirv-cross", b, "--version", "430", "--no-es", "--glsl-emit-ubo-as-plain-uniforms"], capture_output=True, text=True, check=True).stdout


class Images:
    """Les noyaux propres a Unreal, accroches a une Carte de carte.py."""
    def __init__(self, g):
        self.g, self.c = g, g.ctx; s = traduit.traduit().replace('#include "/Engine/Public/Platform.ush"', "").replace('#include "/Plugin/Nuages/Montre.ush"', open(ICI + "/Nuages/Shaders/Montre.ush", encoding="utf-8").read())
        for i, n in enumerate(traduit.TAMPONS): s = s.replace(f"> b_{n};", f"> b_{n} : register(u{i});")
        s = s.replace("RWTexture3D<float4> image;", "RWTexture3D<float4> image : register(u14);")
        self.p = {n: self.c.compute_shader(re.sub(r"layout\(binding = 14, rgba32f\)", "layout(binding = 0, rgba16f)", glsl(f"#define NOYAU {n}\n#define MER 0\n" + s, "Calcule"))) for n in ("COUVRE", "MONTRE", "SUIT", "DEPLACE", "FIN", "RECOLLE", "PEAU", "SONDE", "RAFFINE")}
        self.chemin, self.autre = (self.c.buffer(np.zeros(6 * g.N // 8, np.float32)) for _ in range(2)); self.t = self.tour = self.part = 0.; self.fin = self.c.buffer(reserve=108 * g.N), self.c.buffer(reserve=108 * g.N); self.neuve = 1; self.vue = None      # vue : seuil et opacite, si la scene a une peau fine

    def va(self, nom, forme, image=None, **v):
        p = self.p[nom]; v = dict(n=self.g.n, nz=self.g.nz, dx=self.g.dx, t00=self.g.u["t00"], o_sol=self.g.u["o_sol"], frein=self.g.u["frein"], Tmer=self.g.u["Tmer"], repere=self.g.repere, etire=self.g.etire, etire_z=self.g.etire_z, **v); noms = {k.split(".")[-1]: k for k in p}
        for k, x in v.items():
            if "p_" + k in noms: p[noms["p_" + k]] = x
        if image: image.bind_to_image(0, read=False, write=True)
        p.run(*((a + 3) // 4 for a in forme)); self.c.memory_barrier()

    def suit(self, dt):
        g = self.g; self.t += dt; self.part = dt / relais(g, dt); self.tour = (self.tour + self.part) % 1
        g.etat.bind_to_storage_buffer(0); self.chemin.bind_to_storage_buffer(1); self.autre.bind_to_storage_buffer(2); self.va("SUIT", (g.n // 2, g.n // 2, g.nz // 2), dt=dt, a0=self.tour, h_=self.part); self.chemin, self.autre = self.autre, self.chemin
        if self.vue: self.peau(dt)

    def peau(self, dt):
        """La peau du nuage, apres chaque pas : meme ordre que dans Simu.h."""
        g, (a, b), forme = self.g, self.fin, (self.g.n, self.g.n, self.g.nz); g.condense(); self.va("COUVRE", forme, vue=self.vue); a.bind_to_storage_buffer(1); b.bind_to_storage_buffer(2); self.va("FIN", forme, dt=dt, couleur=self.neuve); self.neuve = 0
        b.bind_to_storage_buffer(0); g.etat.bind_to_storage_buffer(1); self.va("RECOLLE", forme, vue=self.vue, creux=g.creux()); self.fin = b, a

    def reprend(self, v):
        """L'air d'une autre Carte v passe sur les mailles de celle-ci, comme Herite() dans Simu.h."""
        g = self.g; tout = ((3, g.eau), (4, g.profils), (5, g.phi), (6, g.rhs), (7, g.niv), (8, g.surf), (9, g.compte), (10, g.vmax))
        for quoi, neuf, vieux in ((2, g.profils, v.profils), (1, g.surf, v.surf), (0, g.etat, v.etat)):
            neuf.bind_to_storage_buffer(0); vieux.bind_to_storage_buffer(1); g.profils.bind_to_storage_buffer(4); v.profils.bind_to_storage_buffer(5)
            self.va("RAFFINE", (2 * g.n, 2 * g.n, g.nz), couleur=quoi, m=v.n, mz=v.nz, a0=v.dx, saute=(0., 1.))
        g.pression = 0.; [b.bind_to_storage_buffer(i) for i, b in tout]

    def montre(self, r):
        g = self.g; im, gl = (self.c.texture3d(f, 4, dtype="f2") for f in ((g.n, g.n, g.nz), (g.n // 2, g.n // 2, g.nz // 2 * 3))); s = tuple(map(float, vers_soleil(r["haut"], r["azimut"]) * [1, -1, 1])); w = dict(vue=exporte.VOILES(r, g.dx))
        g.etat.bind_to_storage_buffer(0); self.va("COUVRE", im.size, **w); self.va("MONTRE", im.size, im, soleil=s, **w); self.chemin.bind_to_storage_buffer(0); g.etat.bind_to_storage_buffer(1); self.va("DEPLACE", gl.size, gl, a0=self.tour, h_=self.part)
        borde = lambda a: np.pad(a, ((0, 0), (0, 1), (0, 1), (0, 0)), mode="wrap"); return borde(np.frombuffer(im.read(), np.float16).reshape(g.nz, g.n, g.n, 4)), borde(np.frombuffer(gl.read(), np.float16).reshape(gl.size[2], g.n // 2, g.n // 2, 4)), borde(self.image_peau())

    def image_peau(self):
        g = self.g
        if not self.vue: return np.zeros((1, 1, 1, 4), np.float16)
        fi = self.c.texture3d((2 * g.n, 2 * g.n, 2 * g.nz), 4, dtype="f2"); self.fin[0].bind_to_storage_buffer(0); self.va("COUVRE", (0, 0, 0), vue=self.vue); self.va("PEAU", fi.size, fi); return np.frombuffer(fi.read(), np.float16).reshape(2 * g.nz, 2 * g.n, 2 * g.n, 4)


def calcule(cle, minutes=None, n=None):
    """Mene une scene jusqu'a l'instant voulu et garde ses images 3D."""
    os.makedirs(DOSSIER, exist_ok=True); v = SIMULEES[cle][4]; fin, t0, vu = 60 * (minutes or v["formation"] + 8), time.time(), {}
    def suivi(g, c):
        images = Images(g); r = dict(base=exporte.plancher(c), etire=c["ETIRE"], etire_z=c["ETIRE_Z"], **exporte.vue(v, g.dx, exporte.fine(c), c["LARGEUR"], exporte.plancher(c))); images.vue = exporte.VOILES(r, g.dx) if r["fin"] else None; vu.update(images=images, r=r); return images.suit
    g, c, F = exporte.mene(cle, fin, suivi, **({"RESOLUTION": n} if n else {})); images, r = vu["images"], vu["r"]
    print(f"{cle} : {fin / 60:.0f} min calculees en {time.time() - t0:.0f} s", flush=True)
    im, gl, fi = images.montre(r); np.savez(f"{DOSSIER}/{cle}.npz", im=im, gl=gl, fi=fi[..., :1], t=images.t, dx=g.dx, **{"r_" + k: x for k, x in r.items() if k != "dx"})


HOTE = """#define Texture3DSampleLevel(T, S, u, l) T.SampleLevel(S, u, l)
%s
Texture3D Im : register(t0); SamplerState ImS : register(s0); Texture3D Gl : register(t1); SamplerState GlS : register(s1); Texture3D Br : register(t2); SamplerState BrS : register(s2); Texture3D Fi : register(t3); SamplerState FiS : register(s3); RWTexture2D<float4> sortie : register(u0);
float3 Taille, Mailles, Derive; float Base, Tuiles, Epaisseur, Relief, Opacite, Flou, Vapeur, Voile, Etire, EtireZ; float3 Soleil, CoulSoleil, CoulHaut, CoulCiel, EclairLieu, EclairBout, EclairCouleur, oeil, avant, droite, haut; float Bourgeons, Temps, Fin, Rond, Trou, Debut, foc; int2 ecran;
[numthreads(8, 8, 1)] void m(uint3 id : SV_DispatchThreadID) {
  if (any(int2(id.xy) >= ecran)) return; FNuageVue v; v.Taille = Taille; v.Mailles = Mailles; v.Derive = Derive; v.Base = Base; v.Tuiles = Tuiles; v.Epaisseur = Epaisseur; v.Relief = Relief; v.Opacite = Opacite; v.Flou = Flou; v.Vapeur = Vapeur; v.Voile = Voile; v.Etire = Etire; v.EtireZ = EtireZ; v.Soleil = Soleil; v.CoulSoleil = CoulSoleil; v.CoulHaut = CoulHaut; v.CoulCiel = CoulCiel; v.EclairLieu = EclairLieu; v.EclairBout = EclairBout; v.EclairCouleur = EclairCouleur; v.Bourgeons = Bourgeons; v.Temps = Temps; v.Fin = Fin; v.Rond = Rond; v.Trou = Trou; v.Debut = Debut;
  float2 q = (float2(id.xy) + .5 - .5*float2(ecran))/float(ecran.x)*2.; float3 d = normalize(avant*foc + droite*q.x - haut*q.y); float loin; float4 r = NuageRend(Im, ImS, Gl, GlS, Br, BrS, Fi, FiS, v, oeil, d, d.z < 0. ? -oeil.z/d.z : 1e6, loin); sortie[id.xy] = r;
}"""


class Rendu:
    def __init__(self, cle, vue):
        bruit3d, domes = exporte.bruit3d, exporte.domes
        self.c = c = carte.contexte(); e = np.load(f"{DOSSIER}/{cle}.npz"); q = self.q = {k[2:]: float(e[k]) for k in e.files if k.startswith("r_")}; q.update({k: x for k, x in vue.items() if k not in ("tuiles", "epaisseur", "bourgeons", "fin")}); self.t, dx = float(e["t"]), float(e["dx"]); im, gl, fi = e["im"], e["gl"], e["fi"]; fine = fi.shape[0] > 1; b = bruit3d().astype(np.float32) / 255; b[..., 3] = domes(); b = np.pad(b, ((0, 1),) * 3 + ((0, 0),), mode="wrap").astype(np.float16)
        g = glsl(HOTE % re.sub("#pragma once", "", open(ICI + "/Nuages/Shaders/Rendu.ush", encoding="utf-8").read()), "m")
        for i, k in enumerate(re.findall(r"uniform sampler3D (\w+);", g)): g = g.replace(f"uniform sampler3D {k};", f"layout(binding = {'IGBF'.index(k.split('Combined')[1][0])}) uniform sampler3D {k};")
        self.p = c.compute_shader(g); self.noms = {k.split(".")[-1]: k for k in self.p}; self.tex = [c.texture3d(a.shape[2::-1], a.shape[3], a.tobytes(), dtype="f2") for a in (im, gl, b, fi)]
        for t in self.tex: t.repeat_x = t.repeat_y = t.repeat_z = False
        n = im.shape[1] - 1; self.v = dict(Taille=(carte.largeurs(n, q["etire"]).sum() * dx,) * 2 + (carte.couches(im.shape[0], q["etire_z"]).sum() * dx,), Mailles=(n, n, im.shape[0]), Derive=(0, 0, 0), Soleil=tuple(vers_soleil(q["haut"], q["azimut"])), Base=q["base"], Tuiles=q["tuiles"], Epaisseur=q["epaisseur"], Fin=float(fine), Relief=q["relief"], Opacite=q["opacite"], Flou=q["flou"], Vapeur=q["vapeur"], Voile=q.get("voile", 0.), Etire=q["etire"], EtireZ=q["etire_z"], CoulSoleil=(9., 8.4, 7.2), CoulHaut=(9.6, 9.4, 9.2), CoulCiel=(.23, .28, .37), EclairLieu=(0, 0, 0), EclairBout=(1, 0, 0), EclairCouleur=(0, 0, 0), Bourgeons=q["bourgeons"], Temps=10., Rond=7.848e-8, Trou=0., Debut=0.)

    def image(self, oeil, cap, site, champ=60, L=640, H=400, brut=False, **k):
        c, s = np.cos(np.radians([cap, site])), np.sin(np.radians([cap, site])); a = np.array([c[0] * c[1], s[0] * c[1], s[1]]); d = np.array([-s[0], c[0], 0])
        v = {**self.v, "oeil": oeil, "avant": tuple(a), "droite": tuple(d), "haut": tuple(np.cross(a, d)), "foc": 1 / np.tan(np.radians(champ / 2)), "ecran": (L, H), **k}
        for n, x in v.items():
            if n in self.noms: self.p[self.noms[n]] = x
        o = self.c.texture((L, H), 4, dtype="f4"); o.bind_to_image(0, read=False, write=True); [t.use(i) for i, t in enumerate(self.tex)]; self.p.run((L + 7) // 8, (H + 7) // 8); self.c.finish(); q = np.frombuffer(o.read(), np.float32).reshape(H, L, 4)
        if brut: return q
        y = np.linspace(1, -1, H)[:, None] * H / L * np.tan(np.radians(champ / 2)); z = np.sin(np.arctan(y) + np.radians(site)); f = np.where(z > 0, 1 - np.clip(z, 0, 1), 0)[..., None]**3
        fond = np.where(z[..., None] > 0, np.array([.05, .13, .42]) + f * np.array([.30, .34, .25]), np.array([.05, .07, .035])) * np.ones((H, L, 1)); x = q[..., :3] + fond * (1 - q[..., 3:]); l = np.sort((x @ [.21, .72, .07]).ravel()); x *= min(.18 * 2**1.6 / np.exp(np.log(l[int(.6 * l.size):int(.97 * l.size)]).mean()), 1.32 / (.25 * np.dot(v["CoulHaut"], [.21, .72, .07]) + .13))      # l'exposition de scene.py : reglee sur les hautes lumieres
        x = x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14); return (np.clip(x, 0, 1)**(1 / 2.2) * 255).astype(np.uint8)


def rend(cle):
    from PIL import Image
    v = SIMULEES[cle][-1]
    r = Rendu(cle, exporte.vue(v, 1.)); q = r.q; oeil, cap, site = (q["cx"], q["cy"], q["cz"]), q["cap"], q["site"]; Image.fromarray(r.image(oeil, cap, site, 70, 960, 540)).save(f"{DOSSIER}/{cle}.png")
    # Grain : la camera bouge d'un cheveu, l'image doit bouger d'un cheveu
    a, b = (r.image((oeil[0] + e, *oeil[1:]), cap, site, 70, brut=True) for e in (0, 2)); m = (a[..., 3] > .95) & (b[..., 3] > .95); e = abs(a - b)[..., 1][m] / max(a[..., 1][m].mean(), 1e-9) if m.any() else np.zeros(1); print(f"{cle} : grain {100 * e.mean():.1f} %", flush=True); return e.mean()


def verifie():
    """La peau contient-elle la meme eau que la grille, et montre-t-elle les petits nuages que la grille calcule ?"""
    v = SIMULEES["cumulus"][4]; g, c, F = exporte.depart("cumulus", type("Vraie", (carte.Carte,), {}), RESOLUTION=48); im = Images(g); r = dict(**exporte.vue(v, g.dx, True)); im.vue = exporte.VOILES(r, g.dx); exporte.forme("cumulus", g, c, F, 1500, im.suit)
    a, _, fi = im.montre(r); f = np.frombuffer(im.fin[0].read(), np.float32); n, nz, N = g.n, g.nz, g.N; zone = f[26 * N:].reshape(nz, n, n) == 2; q0 = np.frombuffer(g.profils.read(), np.float32).reshape(-1, nz + 2)[10, 1:-1]
    q = f[8 * N:16 * N].reshape(nz, 2, n, 2, n, 2).mean((1, 3, 5)) + q0[:, None, None]; e = np.frombuffer(g.etat.read(), np.float32).reshape(7, nz, n, n)[4]; perte = abs(q[zone].sum() / e[zone].sum() - 1); vus = (a[:, :-1, :-1, 3] > .5).sum(), (fi[:, :-1, :-1, 0] > .5).sum() / 8
    print(f"peau : {100 * zone.mean():.0f} % des mailles, eau a {perte:.0e} pres ; mailles de nuage montrees : {vus[1]:.0f}, au lieu de {vus[0]} sans elle"); assert zone.any() and perte < 2e-3 and vus[1] > vus[0]
    # Le vent pour le son : une seule maille a 60 m/s, entendue sur place, puis deux fois moins fort a 1500 m
    e = np.zeros((7, nz, n, n), np.float32); e[0, 9, 20, 20:22] = 60; g.etat.write(e); g.etat.bind_to_storage_buffer(0); d = round(1500 / g.dx); entend = []
    for i in (20, 20 + d): b = g.ctx.buffer(np.zeros(25, np.float32)); b.bind_to_storage_buffer(10); im.va("SONDE", (n, n, nz), sonde=(i, 20, 9)); x = np.frombuffer(b.read(), np.float32); entend.append([x[1], x[8:16].max()])
    print("vent ici et entendu (m/s) :", *np.round(entend, 1)); assert np.allclose(entend, [[60, 60], [0, 60 / (1 + d * g.dx / 1500)]], atol=.1)
    assert x[8:16].argmax() == 4 and x[12] > 0 and x[8] == 0, "le vent est vers -x, donc dans le secteur 4"
    e[:] = 0; e[2, 9:11, 20, 20] = 3, 5; g.etat.write(e); b = g.ctx.buffer(np.zeros(25, np.float32)); b.bind_to_storage_buffer(10); im.va("SONDE", (n, n, nz), sonde=(20, 20, 9)); x = np.frombuffer(b.read(), np.float32); assert abs(x[24] - 1004) < .01, "vent vertical a la camera"
    # Ce qui tombe a la camera : un peu de glace dans l'air froid est de la neige, beaucoup de la grele, et la pluie reste de la pluie
    P = np.frombuffer(g.profils.read(), np.float32).reshape(-1, nz + 2); tombe = []; k = 9
    for glace, pluie in ((2e-4, 0), (6e-3, 0), (0, 1e-3)): e[:] = 0; e[3, k, 20, 20] = 262 / P[3, k + 1] - g.u["t00"]; e[6, k, 20, 20] = glace / P[0, k + 1]; e[5, k, 20, 20] = pluie / P[0, k + 1]; g.etat.write(e); b = g.ctx.buffer(np.zeros(25, np.float32)); b.bind_to_storage_buffer(10); im.va("SONDE", (n, n, nz), sonde=(20, 20, k)); tombe.append(np.frombuffer(b.read(), np.float32)[20:23])
    print("pluie, grele, neige a la camera (mm/h) :", *(np.round(x, 1) for x in tombe)); assert [int(x.argmax()) for x in tombe] == [2, 1, 0] and all(x.max() > .99 * x.sum() for x in tombe) and tombe[0][2] / (3600 * 2e-4) < 1.5
    # Le meme nuage sur des mailles plus fines : ni l'eau ni le nuage ne changent, et le calcul continue. Puis un coup de froid : l'humidite relative reste, le nuage aussi
    def bilan(g): g.condense(); P = np.frombuffer(g.profils.read(), np.float32).reshape(-1, g.nz + 2)[0, 1:-1]; w = (np.outer(g.largeurs, g.largeurs) * (P * g.epais)[:, None, None]) * g.dx**3; e = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n); return np.array([(e[4:].sum(0) * w).sum(), (np.frombuffer(g.eau.read(4 * g.N), np.float32).reshape(g.nz, g.n, g.n) * w).sum(), np.abs(e[2]).max()])
    g, c, F = exporte.depart("averse", type("Vraie", (carte.Carte,), {}), RESOLUTION=64); F = exporte.forme("averse", g, c, F, 720); v, garde = g, {k: np.frombuffer(getattr(g, k).read(), np.float32).copy() for k in ("etat", "profils", "surf")}; a = bilan(v)
    g, c, _ = exporte.depart("averse", type("Vraie", (carte.Carte,), {}), RESOLUTION=80, couches=8, HAUTEUR=c["HAUTEUR"]); Images(g).reprend(type("Vieille", (), dict(n=v.n, nz=v.nz, dx=v.dx, **{k: g.ctx.buffer(x) for k, x in garde.items()}))); b = bilan(g); exporte.forme("averse", g, c, F, 780, debut=720); d = bilan(g)
    print(f"mailles {v.n} vers {g.n} : eau {b[0] / a[0] - 1:+.1e}, nuage {b[1] / a[1] - 1:+.0%}, ascendance {a[2]:.1f}, {b[2]:.1f} puis {d[2]:.1f} m/s"); assert abs(b[0] / a[0] - 1) < .01 and abs(b[1] / a[1] - 1) < .25 and .5 < d[2] / a[2] < 2
    for _ in range(25): g.saison(-.2)
    e = bilan(g); print(f"5 degres de moins : eau x {e[0] / d[0]:.3f}, nuage x {e[1] / d[1]:.3f}"); assert abs(e[0] / d[0] / np.exp(-.325) - 1) < .02 and abs(e[1] / d[1] - 1) < .25
    # Chaque noyau d'image ne lit que les tampons que Dessine() lui donne : Unreal s'arrete net s'il en manque un
    corps = open(ICI + "/Nuages/Source/Nuages/Simu.h", encoding="utf-8").read().split("FRDGTextureRef Dessine(")[1].split("return T;")[0]; s = traduit.traduit().replace('#include "/Engine/Public/Platform.ush"', "").replace('#include "/Plugin/Nuages/Montre.ush"', open(ICI + "/Nuages/Shaders/Montre.ush", encoding="utf-8").read())
    for k in ("COUVRE", "MONTRE", "DEPLACE", "BRUIT"): manque = set(re.findall(r"\bb_[a-z]+\b", glsl(f"#define NOYAU {k}\n#define MER 0\n" + s, "Calcule"))) - set(re.findall(r"P->(b_\w+) =", corps)); assert not manque, (k, manque)
    # La texture suit l'air : dans une onde stable, des stries et pas de bourgeons ; dans une tour, l'inverse
    def humeur(cle, minutes, n):
        g, c, F = exporte.depart(cle, type("Vraie", (carte.Carte,), {}), RESOLUTION=n); im = Images(g); r = dict(base=exporte.plancher(c), etire=c["ETIRE"], etire_z=c["ETIRE_Z"], **exporte.vue(SIMULEES[cle][4], g.dx, True)); exporte.forme(cle, g, c, F, 60 * minutes, im.suit); a, gl, _ = im.montre(r); m = g.n // 2
        dans = a[:g.nz // 2 * 2:2, :-1:2, :-1:2, 3] > .5; return [float(np.median(gl[g.nz // 2 * 2:, :m, :m, k][dans])) for k in (0, 1)]
    onde, tour = humeur("lenticulaire", 25, 96), humeur("averse", 13, 96); print(f"bourgeons et stries : lenticulaire {onde[0]:.0f} m et {onde[1]:.2f}, congestus {tour[0]:.0f} m et {tour[1]:.2f}"); assert onde[0] < 100 and tour[0] > 200 and tour[0] > 5 * onde[0] and onde[1] > .5 > tour[1]
    # Les vues dessinees par le plugin se compilent
    for f, passes in (("Vue", 4), ("Science", 3), ("Pluie", 2)):
        lit = lambda f: open(f"{ICI}/Nuages/Shaders/{f}", encoding="utf-8").read(); s = re.sub(r'#include "/(\w+)/.*?(\w+\.ush)"', lambda m: "" if m[1] == "Engine" else lit(m[2]).replace("#pragma once", ""), lit(f + ".usf")); [glsl(f"#define PASSE {k}\n" + s, "Dessine") for k in range(passes)]
    # La mer : ses pentes ont la variance de Cox et Munk, et l'ecume couvre la part mesuree par Monahan
    s = "#define Texture3DSampleLevel(T, S, u, l) T.SampleLevel(S, u, l)\nTexture3D Br : register(t2); SamplerState BrS : register(s2); RWTexture2D<float4> Sortie : register(u0); float V;\n" + lit("Sol.ush").replace("#pragma once", "") + "[numthreads(8, 8, 1)] void Dessine(uint3 id : SV_DispatchThreadID) { float2 p = float2(id.xy)*float2(7.31, 5.17); Sortie[id.xy] = float4(SolVagues(Br, BrS, p, .001, 9., V).xyz, SolCouleur(Br, BrS, p, .001, 1., 9., 0., V).r); }"
    p = g.ctx.compute_shader(re.sub(r"(layout\([^)]*\) )?uniform sampler3D", "layout(binding = 2) uniform sampler3D", glsl(s, "Dessine"))); t = g.ctx.texture3d((97,) * 3, 4, np.fromfile(exporte.DONNEES + "/bruit.raw", np.float32).astype(np.float16).tobytes(), dtype="f2"); t.use(2); o = g.ctx.texture((512, 512), 4, dtype="f4")
    for V in (3., 10., 26.):
        p[next(k for k in p if k.split(".")[-1] == "V")] = V; o.bind_to_image(0, read=False, write=True); p.run(64, 64); q = np.frombuffer(o.read(), np.float32).reshape(-1, 4); mer, blanc = (q[:, :2] ** 2).sum(1).mean() + q[0, 2], (q[:, 3] > .28).mean()
        print(f"mer, vent {V:.0f} m/s : variance des pentes {mer:.4f} au lieu de {.003 + .00512 * V:.4f}, ecume {100 * blanc:.1f} % au lieu de {100 * min(3.84e-6 * V ** 3.41, 1):.1f}"); assert .75 < mer / (.003 + .00512 * V) < 1.3 and abs(blanc - 3.84e-6 * V ** 3.41) < .08
    print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(verifie())
    n = [int(a) for a in sys.argv[1:] if a.isdigit()]; cles = [a for a in sys.argv[1:] if a in SIMULEES] or ["orage"]
    for cle in cles:
        if "--rendu" not in sys.argv: calcule(cle, *n)
        rend(cle)
