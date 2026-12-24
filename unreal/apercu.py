#!/usr/bin/env python3
"""Affiche un orage sans Unreal, avec exactement les shaders du plugin : simulation, images 3D et rendu. Pour regler l'aspect sur image.

  python3 unreal/apercu.py [minutes] [mailles]   calcule, garde l'etat dans apercu.npz, ecrit apercu.png
  python3 unreal/apercu.py --rendu               refait seulement l'image ; mesure aussi le grain (doit rester nul)
Besoin de glslang-tools, spirv-cross et moderngl."""
import os, re, subprocess, sys, tempfile, time
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [ICI, os.path.dirname(ICI)]
import carte, nuage, traduit
RELAIS = 120.                                                     # s, comme dans Nuages.cpp
SOLEIL = np.array([-.424, .734, .530])                            # vers le soleil, repere d'Unreal (y vers la droite) : celui de scene.py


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

    def montre(self):
        g = self.g; g.condense(); im, gl = (self.c.texture3d(f, 4, dtype="f2") for f in ((g.n, g.n, g.nz), (g.n // 2, g.n // 2, g.nz // 2 * 2))); s = tuple(map(float, SOLEIL * [1, -1, 1]))
        g.etat.bind_to_storage_buffer(0); self.va("COUVRE", im.size); self.va("MONTRE", im.size, im, soleil=s); self.chemin.bind_to_storage_buffer(0); g.etat.bind_to_storage_buffer(1); self.va("DEPLACE", gl.size, gl)
        return np.frombuffer(im.read(), np.float16).reshape(g.nz, g.n, g.n, 4), np.frombuffer(gl.read(), np.float16).reshape(gl.size[2], g.n // 2, g.n // 2, 4)


def calcule(minutes, n):
    import exporte; vu = {}; Base = carte.Carte
    class Suivie(Base):
        def __init__(self, *a, **k): super().__init__(*a, **k); vu["i"] = Images(self)
        def pas(self, dt, **k): super().pas(dt, **k); vu["i"].suit(dt)
    carte.Carte = Suivie
    try: nuage.simule(True, **{**nuage.ORAGE, **exporte.RETOUCHES["orage"], "RELIEF": 0, "RESOLUTION": n, "DUREE": minutes, "INTERVALLE": 60 * minutes, "CARTE": 2})
    finally: carte.Carte = Base
    i = vu["i"]; im, gl = i.montre(); np.savez(ICI + "/apercu.npz", im=im, gl=gl, t=i.t, dx=i.g.dx)


HOTE = """#define Texture3DSampleLevel(T, S, u, l) T.SampleLevel(S, u, l)
%s
Texture3D Im : register(t0); SamplerState ImS : register(s0); Texture3D Gl : register(t1); SamplerState GlS : register(s1); Texture3D Br : register(t2); SamplerState BrS : register(s2); RWTexture2D<float4> sortie : register(u0);
float3 Taille, Soleil, CoulSoleil, CoulCiel, EclairLieu, EclairCouleur, oeil, avant, droite, haut; float Relais, Bourgeons, Temps, foc; int2 ecran;
[numthreads(8, 8, 1)] void m(uint3 id : SV_DispatchThreadID) {
  if (any(int2(id.xy) >= ecran)) return; FNuageVue v; v.Taille = Taille; v.Soleil = Soleil; v.CoulSoleil = CoulSoleil; v.CoulCiel = CoulCiel; v.EclairLieu = EclairLieu; v.EclairCouleur = EclairCouleur; v.Relais = Relais; v.Bourgeons = Bourgeons; v.Temps = Temps;
  float2 q = (float2(id.xy) + .5 - .5*float2(ecran))/float(ecran.x)*2.; float3 d = normalize(avant*foc + droite*q.x - haut*q.y); sortie[id.xy] = NuageRend(Im, ImS, Gl, GlS, Br, BrS, v, oeil, d, d.z < 0. ? -oeil.z/d.z : 1e6);
}"""


class Rendu:
    def __init__(self, etat=ICI + "/apercu.npz"):
        from visite import bruit3d; from exporte import domes
        self.c = c = carte.contexte(); e = np.load(etat); self.t, dx = float(e["t"]), float(e["dx"]); im, gl = e["im"], e["gl"]; b = bruit3d().astype(np.float32) / 255; b[..., 3] = domes(); b = np.pad(b, ((0, 1),) * 3 + ((0, 0),), mode="wrap").astype(np.float16)
        g = glsl(HOTE % re.sub("#pragma once", "", open(ICI + "/Nuages/Shaders/Rendu.ush", encoding="utf-8").read()), "m")
        for i, k in enumerate(re.findall(r"uniform sampler3D (\w+);", g)): g = g.replace(f"uniform sampler3D {k};", f"layout(binding = {'IGB'.index(k.split('Combined')[1][0])}) uniform sampler3D {k};")
        self.p = c.compute_shader(g); self.noms = {k.split(".")[-1]: k for k in self.p}; self.tex = [c.texture3d(a.shape[2::-1], 4, a.tobytes(), dtype="f2") for a in (im, gl, b)]
        for t in self.tex: t.repeat_x = t.repeat_y = t.repeat_z = False
        n = im.shape[1]; self.v = dict(Taille=(n * dx, n * dx, im.shape[0] * dx), Soleil=tuple(SOLEIL), CoulSoleil=(13., 12.2, 11.), CoulCiel=(.20, .27, .40), EclairLieu=(0, 0, 0), EclairCouleur=(0, 0, 0), Bourgeons=1., Temps=10.)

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


def rend(sortie=ICI + "/apercu.png"):
    from PIL import Image
    r, t = Rendu(), time.time(); vues = [r.image((-14000, 14000, 2000), -45, 16, 48), r.image((-19000, -3000, 1800), 9, 15, 45), r.image((-7000, 5000, 5000), -38, 12, 60), r.image((-6000, -5000, 3000), 42, 22, 65)]
    Image.fromarray(np.vstack([np.hstack(vues[:2]), np.hstack(vues[2:])])).save(sortie); print(f"{sortie} en {time.time() - t:.0f} s")
    # Grain : la camera bouge d'un cheveu, l'image doit bouger d'un cheveu
    a, b = (r.image((-14000 + e, 14000, 2000), -45, 16, 48, brut=True) for e in (0, 2)); m = (a[..., 3] > .95) & (b[..., 3] > .95); e = abs(a - b)[..., 1][m] / a[..., 1][m].mean(); print(f"Grain : {100 * e.mean():.1f} % en moyenne, {100 * np.percentile(e, 99):.0f} % au pire"); return e.mean()


if __name__ == "__main__":
    n = [int(a) for a in sys.argv[1:] if a.isdigit()]
    if "--rendu" not in sys.argv: calcule(n[0] if n else 24, n[1] if len(n) > 1 else 160)
    rend()
