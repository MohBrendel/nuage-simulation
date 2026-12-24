#!/usr/bin/env python3
"""Affiche une scene du catalogue sans Unreal, avec exactement les shaders du plugin : simulation, images 3D et rendu. Pour regler l'aspect sur image.

  python3 unreal/apercu.py orage [minutes] [mailles]   calcule, garde l'etat dans apercu/orage.npz, ecrit apercu/orage.png
  python3 unreal/apercu.py orage --rendu               refait seulement l'image ; mesure aussi le grain
  python3 unreal/apercu.py cirrus altostratus          les scenes dessinees n'attendent pas
Besoin de glslang-tools, spirv-cross et moderngl."""
import os, re, subprocess, sys, tempfile, time
from types import SimpleNamespace
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [ICI, os.path.dirname(ICI)]
import carte, exporte, traduit
from catalogue import DESSINEES, SIMULEES
RELAIS = 120.                                                     # s, comme dans Nuages.cpp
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
        self.p = {n: self.c.compute_shader(re.sub(r"layout\(binding = 14, rgba32f\)", "layout(binding = 0, rgba16f)", glsl(f"#define NOYAU {n}\n#define MER 0\n" + s, "Calcule"))) for n in ("COUVRE", "MONTRE", "SUIT", "DEPLACE")}
        self.chemin, self.autre = (self.c.buffer(np.zeros(6 * g.N // 8, np.float32)) for _ in range(2)); self.t = 0.

    def va(self, nom, forme, image=None, **v):
        p = self.p[nom]; v = dict(n=self.g.n, nz=self.g.nz, dx=self.g.dx, t00=self.g.u["t00"], o_sol=self.g.u["o_sol"], **v); noms = {k.split(".")[-1]: k for k in p}
        for k, x in v.items():
            if "p_" + k in noms: p[noms["p_" + k]] = x
        if image: image.bind_to_image(0, read=False, write=True)
        p.run(*((a + 3) // 4 for a in forme)); self.c.memory_barrier()

    def suit(self, dt):
        g, t = self.g, self.t; self.t += dt; zero = sum((int((t + d) / RELAIS) != int((self.t + d) / RELAIS)) << i for i, d in enumerate((0, RELAIS / 2)))
        g.etat.bind_to_storage_buffer(0); self.chemin.bind_to_storage_buffer(1); self.autre.bind_to_storage_buffer(2); self.va("SUIT", (g.n // 2, g.n // 2, g.nz // 2), dt=dt, couleur=zero); self.chemin, self.autre = self.autre, self.chemin

    def montre(self, r):
        g = self.g; im, gl = (self.c.texture3d(f, 4, dtype="f2") for f in ((g.n, g.n, g.nz), (g.n // 2, g.n // 2, g.nz // 2 * 2))); s = tuple(map(float, vers_soleil(r["haut"], r["azimut"]) * [1, -1, 1])); w = dict(vue=(r["seuil_vue"], r["opacite"] / .15))
        g.etat.bind_to_storage_buffer(0); self.va("COUVRE", im.size, **w); self.va("MONTRE", im.size, im, soleil=s, **w); self.chemin.bind_to_storage_buffer(0); g.etat.bind_to_storage_buffer(1); self.va("DEPLACE", gl.size, gl)
        borde = lambda a: np.pad(a, ((0, 0), (0, 1), (0, 1), (0, 0)), mode="wrap"); return borde(np.frombuffer(im.read(), np.float16).reshape(g.nz, g.n, g.n, 4)), borde(np.frombuffer(gl.read(), np.float16).reshape(gl.size[2], g.n // 2, g.n // 2, 4))


def calcule(cle, minutes=None, n=None):
    """Mene une scene jusqu'a l'instant voulu et garde ses images 3D."""
    os.makedirs(DOSSIER, exist_ok=True); t = 0.; trombe = None
    if cle in DESSINEES:
        c = carte.contexte(); im, rho, T, r = exporte.dessine(cle, 1); nz, m = im.shape[2:4]; N = nz * m * m; e = np.zeros((7, nz, m, m), np.float32); e[3] = (T - r["t00"])[:, None, None]; e[5], e[6] = im[0, 1], im[0, 2]; prof = np.zeros((15, nz + 2), np.float32); prof[0], prof[3] = np.pad(rho, 1, mode="edge"), 1
        g = SimpleNamespace(ctx=c, n=m, nz=nz, N=N, dx=r["dx"], u=dict(t00=r["t00"], o_sol=0), etat=c.buffer(e)); garde = [c.buffer(a) for a in (np.concatenate([im[0, 0].ravel(), np.zeros(N, np.float32)]), prof, np.zeros(N, np.float32), np.zeros(m * m, np.float32))]
        for i, b in zip((3, 4, 6, 7), garde): b.bind_to_storage_buffer(i)
        images = Images(g)
    else:
        v = SIMULEES[cle][4]; g, c, F = exporte.depart(cle, type("Vraie", (carte.Carte,), {}), **({"RESOLUTION": n} if n else {})); images = Images(g); r = dict(base=0., seuil_vue=.02, **exporte.vue(v, g.dx)); fin = 60 * (minutes or v["formation"] + 8); t0 = time.time(); mer = c["MER"] is not None
        for b, forme in ((g.etat, (7, g.nz, g.n, g.n)), (g.surf, (7, g.n, g.n))): b.write(exporte.decale(np.frombuffer(b.read(), np.float32), forme, v).tobytes())
        X = (np.arange(g.n) + .5 - g.n / 2) * g.dx; lieu, quand, F = np.zeros(2), 0., np.array(F); bords = 0 if mer or not (c["VENT"] or c["CISAILLEMENT"]) else 2 if c["CISAILLEMENT"] else 1
        while t < fin:
            if bords and t - quand >= 40:                          # le domaine suit l'orage, comme dans nuage.py
                a, b, e = g.tranche(int(4000 / g.dx)); w = (np.maximum(e, 0) * np.maximum(np.gradient(b, axis=1) - np.gradient(a, axis=0), 0))**2 * np.exp(-((X - lieu[0])**2 + (X[:, None] - lieu[1])**2) / 5e7); d = t - quand
                ici = np.array([(w * X).sum(), (w * X[:, None]).sum()]) / w.sum() if t > 600 and w.sum() > 0 else np.zeros(2); dF = np.clip(d * (ici / 160000 + 2 * np.clip((ici - lieu) / d, -15, 15) / 400), -.03 * d, .03 * d); lieu, quand = ici, t; F += dF; g.decale(dF)
            dt = min(.8 * g.dx / max(g.vitesse(), 1e-6), 20., fin - t); g.pas(dt, frotte=bool(mer or c["PERTURBATION"] or c["CISAILLEMENT"]), corio=2 * 7.292e-5 * np.sin(np.radians(c["LATITUDE"])) * c["ECHELLE"] if mer else 0., repere=F, bords=bords); images.suit(dt); t += dt
        if cle in exporte.TOURNENT:
            from nuage import axe_tourbillon, H; e = np.frombuffer(g.etat.read(), np.float32).reshape(7, g.nz, g.n, g.n); a = axe_tourbillon(*(np.pad(x, H, mode="wrap") for x in e[:2]), g.dx, [75., 1500.], (np.arange(g.nz) + .5) * g.dx); x = (a[:, 0] / g.n - .5) * g.n * g.dx; y = (.5 - a[:, 1] / g.n) * g.n * g.dx
            trombe = (x[0], y[0], x[1], y[1], a[0, 2], exporte.plafond(e, g.u)); print("tourbillon :", *(f"{b:.0f}" for b in trombe))
        g.condense(); print(f"{cle} : {t / 60:.0f} min calculees en {time.time() - t0:.0f} s", flush=True)
    im, gl = images.montre(r); np.savez(f"{DOSSIER}/{cle}.npz", im=im, gl=gl, t=images.t, dx=g.dx, trombe=trombe or (0,) * 6, **{"r_" + k: x for k, x in r.items() if k != "dx"})


HOTE = """#define Texture3DSampleLevel(T, S, u, l) T.SampleLevel(S, u, l)
%s
Texture3D Im : register(t0); SamplerState ImS : register(s0); Texture3D Gl : register(t1); SamplerState GlS : register(s1); Texture3D Br : register(t2); SamplerState BrS : register(s2); RWTexture2D<float4> sortie : register(u0);
float3 Taille, Mailles, Derive; float Base, Tuiles, Epaisseur, Relief, Opacite, Flou, Vapeur; float4 Trombe; float2 Tourbillon; float3 Soleil, CoulSoleil, CoulCiel, EclairLieu, EclairCouleur, oeil, avant, droite, haut; float Relais, Bourgeons, Temps, foc; int2 ecran;
[numthreads(8, 8, 1)] void m(uint3 id : SV_DispatchThreadID) {
  if (any(int2(id.xy) >= ecran)) return; FNuageVue v; v.Taille = Taille; v.Mailles = Mailles; v.Derive = Derive; v.Base = Base; v.Tuiles = Tuiles; v.Epaisseur = Epaisseur; v.Relief = Relief; v.Opacite = Opacite; v.Flou = Flou; v.Vapeur = Vapeur; v.Trombe = Trombe; v.Tourbillon = Tourbillon; v.Soleil = Soleil; v.CoulSoleil = CoulSoleil; v.CoulCiel = CoulCiel; v.EclairLieu = EclairLieu; v.EclairCouleur = EclairCouleur; v.Relais = Relais; v.Bourgeons = Bourgeons; v.Temps = Temps;
  float2 q = (float2(id.xy) + .5 - .5*float2(ecran))/float(ecran.x)*2.; float3 d = normalize(avant*foc + droite*q.x - haut*q.y); sortie[id.xy] = NuageRend(Im, ImS, Gl, GlS, Br, BrS, v, oeil, d, d.z < 0. ? -oeil.z/d.z : 1e6);
}"""


class Rendu:
    def __init__(self, cle, vue):
        from visite import bruit3d; domes = exporte.domes
        self.c = c = carte.contexte(); e = np.load(f"{DOSSIER}/{cle}.npz"); q = self.q = {k[2:]: float(e[k]) for k in e.files if k.startswith("r_")}; q.update({k: x for k, x in vue.items() if k not in ("tuiles", "epaisseur", "bourgeons")}); self.t, dx = float(e["t"]), float(e["dx"]); im, gl = e["im"], e["gl"]; b = bruit3d().astype(np.float32) / 255; b[..., 3] = domes(); b = np.pad(b, ((0, 1),) * 3 + ((0, 0),), mode="wrap").astype(np.float16)
        g = glsl(HOTE % re.sub("#pragma once", "", open(ICI + "/Nuages/Shaders/Rendu.ush", encoding="utf-8").read()), "m")
        for i, k in enumerate(re.findall(r"uniform sampler3D (\w+);", g)): g = g.replace(f"uniform sampler3D {k};", f"layout(binding = {'IGB'.index(k.split('Combined')[1][0])}) uniform sampler3D {k};")
        self.p = c.compute_shader(g); self.noms = {k.split(".")[-1]: k for k in self.p}; self.tex = [c.texture3d(a.shape[2::-1], 4, a.tobytes(), dtype="f2") for a in (im, gl, b)]
        for t in self.tex: t.repeat_x = t.repeat_y = t.repeat_z = False
        n = im.shape[1] - 1; self.v = dict(Taille=(n * dx, n * dx, im.shape[0] * dx), Mailles=(n, n, im.shape[0]), Derive=(0, 0, 0), Trombe=tuple(map(float, e["trombe"][:4])), Tourbillon=tuple(map(float, e["trombe"][4:])), Soleil=tuple(vers_soleil(q["haut"], q["azimut"])), Base=q["base"], Tuiles=q["tuiles"], Epaisseur=q["epaisseur"], Relief=q["relief"], Opacite=q["opacite"], Flou=q["flou"], Vapeur=q["vapeur"], CoulSoleil=(13., 12.2, 11.), CoulCiel=(.20, .27, .40), EclairLieu=(0, 0, 0), EclairCouleur=(0, 0, 0), Bourgeons=q["bourgeons"], Temps=10.)

    def image(self, oeil, cap, site, champ=60, L=640, H=400, brut=False, **k):
        c, s = np.cos(np.radians([cap, site])), np.sin(np.radians([cap, site])); a = np.array([c[0] * c[1], s[0] * c[1], s[1]]); d = np.array([-s[0], c[0], 0]); w = 1 - abs(2 * (self.t / RELAIS % 1) - 1)
        v = {**self.v, "oeil": oeil, "avant": tuple(a), "droite": tuple(d), "haut": tuple(np.cross(a, d)), "Relais": 1 - w, "foc": 1 / np.tan(np.radians(champ / 2)), "ecran": (L, H), **k}
        for n, x in v.items():
            if n in self.noms: self.p[self.noms[n]] = x
        o = self.c.texture((L, H), 4, dtype="f4"); o.bind_to_image(0, read=False, write=True); [t.use(i) for i, t in enumerate(self.tex)]; self.p.run((L + 7) // 8, (H + 7) // 8); self.c.finish(); q = np.frombuffer(o.read(), np.float32).reshape(H, L, 4)
        if brut: return q
        y = np.linspace(1, -1, H)[:, None] * H / L * np.tan(np.radians(champ / 2)); z = np.sin(np.arctan(y) + np.radians(site)); f = np.where(z > 0, 1 - np.clip(z, 0, 1), 0)[..., None]**3
        fond = np.where(z[..., None] > 0, np.array([.05, .13, .42]) + f * np.array([.30, .34, .25]), np.array([.05, .07, .035])) * np.ones((H, L, 1)); x = (q[..., :3] + fond * (1 - q[..., 3:])) * .95
        x = x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14); return (np.clip(x, 0, 1)**(1 / 2.2) * 255).astype(np.uint8)


def rend(cle):
    from PIL import Image
    v = (SIMULEES.get(cle) or DESSINEES[cle])[-1]
    r = Rendu(cle, exporte.vue(v, 1.)); q = r.q; oeil, cap, site = (q["cx"], q["cy"], q["cz"]), q["cap"], q["site"]; Image.fromarray(r.image(oeil, cap, site, 70, 960, 540)).save(f"{DOSSIER}/{cle}.png")
    # Grain : la camera bouge d'un cheveu, l'image doit bouger d'un cheveu
    a, b = (r.image((oeil[0] + e, *oeil[1:]), cap, site, 70, brut=True) for e in (0, 2)); m = (a[..., 3] > .95) & (b[..., 3] > .95); e = abs(a - b)[..., 1][m] / max(a[..., 1][m].mean(), 1e-9) if m.any() else np.zeros(1); print(f"{cle} : grain {100 * e.mean():.1f} %", flush=True); return e.mean()


if __name__ == "__main__":
    n = [int(a) for a in sys.argv[1:] if a.isdigit()]; cles = [a for a in sys.argv[1:] if a in SIMULEES or a in DESSINEES] or ["orage"]
    for cle in cles:
        if "--rendu" not in sys.argv: calcule(cle, *n)
        rend(cle)
