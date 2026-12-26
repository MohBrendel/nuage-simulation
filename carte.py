"""Fait tourner la simulation de nuage.py sur la carte graphique (nuage.comp). Le processeur ne sert plus qu'a enregistrer les images."""
import os
import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
NOYAUX = "CONDENSE ETAPE DIVERGE LISSE DESCEND MONTE CORRIGE ZERO PLUIE VITESSE ECHANGES FREINE TOURNE RENOUVELLE DECALE GLISSE MOYENNE AJOUTE ZONES BRASSE MODELE SAISON FOND".split()
f32 = lambda a: np.ascontiguousarray(a, np.float32)


def contexte():
    """La carte graphique, ou None si elle ne sait pas calculer (OpenGL 4.3 au moins)."""
    try: import moderngl
    except ImportError: return None
    for options in (dict(backend="egl"), {}):
        try: return moderngl.create_standalone_context(require=430, **options)
        except Exception: pass


def largeurs(n, etire):
    """Largeur de chaque maille, en mailles du centre. etire = 0 : toutes egales ; 4 : quatre fois plus larges au bord."""
    if not etire: return np.ones(n)
    return np.diff(np.sinh(etire * (np.arange(n + 1) / n - .5))) * n / etire


def couches(nz, etire):
    """Epaisseur de chaque couche, en couches du sol. etire = 0 : toutes egales ; 3 : dix fois plus epaisses au plafond."""
    return np.diff(np.sinh(etire * np.arange(nz + 1) / nz)) * nz / etire if etire else np.ones(nz)


class Carte:
    def __init__(self, ctx, etat, profils, surface, relief, nz, n, H, mer=False, etire=0., etire_z=0., pression=False, frein=.02, **constantes):
        """etat : 7 champs avec leurs bords. profils : r rf tv0 ex p froid eponge u0 v0 th0 q0. surface : chaleur vapeur mouille Ts profond capacite soleil."""
        self.ctx, self.n, self.nz, self.H, self.N, self.largeurs = ctx, n, nz, H, n * n * nz, largeurs(n, etire); self.etire, self.etire_z, self.vraie = etire, etire_z, pression; self.epais = couches(nz, etire_z); code = open(os.path.join(ICI, "nuage.comp"), encoding="utf-8").read()
        noms = "".join(f"#define {k} {i}\n" for i, k in enumerate(NOYAUX)) + ("#define MER\n" if mer else "")
        self.p = {k: ctx.compute_shader(f"#version 430\n{noms}#define NOYAU {k}\n{code}") for k in NOYAUX}
        place = self.multigrille(profils, relief)
        vide = lambda taille: ctx.buffer(np.zeros(taille, np.float32))
        self.etat = ctx.buffer(np.concatenate([self.coeur(a).ravel() for a in etat])); self.A, self.B = (ctx.buffer(reserve=self.etat.size) for _ in range(2))
        self.eau, self.phi, self.rhs, self.compte = vide(2 * self.N), vide(place), vide(place), ctx.buffer(np.concatenate([np.zeros(4 * n * n), np.full((n // 8)**2, 1e6)]).astype(np.float32)); self.profils = ctx.buffer(self.colonnes(profils))
        self.surf = ctx.buffer(np.stack([f32(a) for a in surface])); self.vmax = ctx.buffer(np.zeros(1, np.uint32))
        for i, b in ((3, self.eau), (4, self.profils), (5, self.phi), (6, self.rhs), (7, self.niv), (8, self.surf), (9, self.compte), (10, self.vmax)): b.bind_to_storage_buffer(i)
        self.regles, self.chrono = {}, None
        self.dx = constantes["dx"]; self.u = dict(n=n, nz=nz, **self.niveaux[0], frein=frein, **constantes); self.pression = 0.; self.restes = []; self.repere = 0., 0.; self.zones = None
        for p in self.p.values(): self.regle(p, self.u)

    def multigrille(self, profils, relief):
        """Niveaux de la multigrille : on divise par deux tant que c'est possible. Rend la taille totale."""
        self.niveaux, m, mz, place, h, niv, o = [], self.n, self.nz, 0, f32(relief), [], 0; l, e = self.largeurs, self.epais
        ef = np.concatenate([e[:1], .5 * (e[1:] + e[:-1]), e[-1:]]); r, rf = f32(profils[0][:mz] * e), f32(profils[1][:mz + 1] / ef)      # l'epaisseur des couches entre dans les coefficients : l'equation garde sa forme
        while True:
            self.niveaux.append(dict(m=m, mz=mz, o_ici=place, o_prof=o, o_sol=o + 2 * mz + 1, h_max=float(h.max()))); niv += [r[:mz], rf[:mz + 1], h.ravel(), f32(1 / l), f32(2 / (l + np.roll(l, 1)))]; o += 2 * mz + 1 + m * m + 2 * m; place += m * m * mz
            if m == self.n: niv += [f32(e), f32(ef)]; o += 2 * mz + 1
            if m % 2 or mz % 2 or min(m, mz) <= 4: break
            l = l.reshape(-1, 2).mean(1); m, mz, r, rf, h = m // 2, mz // 2, r[:mz].reshape(-1, 2).mean(1), rf[:mz + 1:2], h.reshape(m // 2, 2, m // 2, 2).mean((1, 3)) / 2
        niv = np.concatenate(niv)
        if hasattr(self, "niv"): self.niv.write(niv)
        else: self.niv = self.ctx.buffer(niv)
        return place

    colonnes = lambda self, profils: np.concatenate([np.pad(f32(a), (1, self.nz + 1 - len(a)), mode="edge") for a in profils])

    def decor(self, profils, relief):
        """Change l'air de reference et le relief sans toucher a l'etat."""
        self.profils.write(self.colonnes(profils)); self.multigrille(profils, relief)

    def pose(self, zones):
        """Bac a sable. zones : (sorte, x, y, demi-axe, demi-axe, orientation en degres, force, epaisseur) ; sorte 0 temperature (K), 1 humidite (%), 2 pression (hPa)."""
        self.zones = self.ctx.buffer(f32([[k, x, y, a, b, np.cos(np.radians(o)), np.sin(np.radians(o)), f, h, 0] for k, x, y, a, b, o, f, h in zones])) if zones else None

    def modele(self, h, eau, soleil, profonde):
        """Bac a sable : relief (m), eau libre (0 ou 1), soleil en plus ou en moins selon la pente (W/m2), temperature du sol en profondeur (K)."""
        sol = np.clip(np.round(h / self.dx), 0, self.nz - 8); prof = np.frombuffer(self.profils.read(), np.float32).reshape(-1, self.nz + 2); self.multigrille((prof[0, 1:-1], prof[1, 1:]), sol)
        b = self.ctx.buffer(np.stack([f32(eau), f32(soleil), f32(profonde)])); b.bind_to_storage_buffer(1); self.va("MODELE")

    def saison(self, degres):
        """Rechauffe ou refroidit tout l'air d'un coup, a humidite relative egale. Peu a la fois : 0,05 degre par pas."""
        self.condense(); self.va("SAISON", self.etat, saute=(degres, float(np.exp(.065 * degres))))

    def glisse(self, pas):
        self.A.bind_to_storage_buffer(2); self.va("GLISSE", self.etat, pas=tuple(map(int, pas))); self.etat, self.A = self.A, self.etat; self.pression = 0.; self.compte.write(np.full((self.n // 8)**2, 1e6, np.float32), 16 * self.n**2)      # la carte des pluies n'a pas glisse

    def moyennes(self):
        """u, v, th, q moyens a chaque hauteur, hors de la roche."""
        y, z = self.n, self.nz; p = self.p["MOYENNE"]; self.etat.bind_to_storage_buffer(0); p.run(1, (y + 7) // 8, (z + 3) // 4); self.ctx.memory_barrier()
        a = np.frombuffer(self.rhs.read(20 * y * z), np.float32).reshape(z, y, 5).sum(1, dtype=np.float64); return (a[:, :4] / np.maximum(a[:, 4:], 1)).T

    coeur = lambda self, a: f32(a[self.H:self.H + self.nz, self.H:-self.H, self.H:-self.H])

    def regle(self, p, valeurs):
        for k, v in valeurs.items():
            if k in p and self.regles.get((p.glo, k)) != v: p[k] = v; self.regles[p.glo, k] = v              # une constante inutile a ce noyau n'y existe pas

    def va(self, nom, s=None, forme=None, **valeurs):
        p = self.p[nom]; self.regle(p, valeurs); s and s.bind_to_storage_buffer(0); x, y, z = forme or (self.n, self.n, self.nz)
        groupes = (x + 7) // 8, (y + 7) // 8, 1 if nom in ("PLUIE", "ECHANGES", "FREINE", "RENOUVELLE", "MODELE") else (z + 3) // 4
        if self.chrono is None: p.run(*groupes)
        else:
            q = self.ctx.query(time=True)
            with q: p.run(*groupes)
            self.chrono.setdefault(nom, []).append(q)
        self.ctx.memory_barrier()

    def projette(self, s, duree=0., cycles=1):
        """Retire la partie du vent qui comprimerait l'air. duree : du sous-pas, pour repartir de la pression precedente : un seul cycle suffit alors."""
        self.va("DIVERGE", s); a = self.niveaux[0]; self.va("ZERO", h_=duree / self.pression if self.pression else 0., **a); cycles = cycles if self.pression else 2; self.pression = duree
        for _ in range(cycles): self.cycle(0)
        self.va("CORRIGE", s, **a)

    def lisse(self, a, fois, w=1.):
        for i in range(2 * fois): self.va("LISSE", forme=((a["m"] + 1) // 2, a["m"], a["mz"]), couleur=i % 2, h_=w, **a)

    def cycle(self, i):
        a = self.niveaux[i]
        if i == len(self.niveaux) - 1: return self.va("FOND", forme=(1, 1, 1), couleur=4 * max(a["m"], a["mz"]), h_=1.6, **a) if a["m"]**2 * a["mz"] <= 4096 else self.lisse(a, 2 * max(a["m"], a["mz"]), 1.6)
        b = self.niveaux[i + 1]; bas = dict(M=b["m"], MZ=b["mz"], o_bas=b["o_ici"])
        self.lisse(a, 2); self.va("DESCEND", forme=(b["m"], b["m"], b["mz"]), **a, **bas); self.cycle(i + 1)
        self.va("MONTE", forme=(a["m"], a["m"], a["mz"]), **a, **bas); self.lisse(a, 2)

    def vitesse(self):
        self.vmax.write(b"\0\0\0\0"); self.va("VITESSE", self.etat); return float(np.frombuffer(self.vmax.read(), np.float32)[0])

    def creux(self): return 1 / self.pression if self.vraie and self.pression else 0.
    def condense(self, s=None): self.va("CONDENSE", s or self.etat, creux=self.creux())

    def pas(self, dt, terre=False, frotte=False, corio=0., repere=(0, 0), bords=0):
        """Un pas de temps. terre : le sol a sa propre temperature ; bords : 1 l'air se renouvelle a gauche et a droite, 2 des quatre cotes."""
        self.repere = tuple(map(float, repere)); va, e = self.va, self.etat; pose = lambda **v: [self.regle(p, v) for p in self.p.values()]; pose(dt=dt)
        if terre or self.u["Tmer"]: self.condense(); va("ECHANGES", e, creux=self.creux(), repere=self.repere)
        if bords: va("RENOUVELLE", e, quatre=bords - 1)              # avant le pas : sa projection remet aussi les bords d'accord
        if frotte: va("FREINE", e, repere=tuple(map(float, repere)), creux=self.creux())
        if self.vraie and self.u["Tmer"]:
            for c, (de, vers) in enumerate(((e, self.A), (e, self.A), (self.A, e))): vers.bind_to_storage_buffer(2); va("BRASSE", de, couleur=c)
        if self.zones: self.zones.bind_to_storage_buffer(1); va("ZONES", e, combien=self.zones.size // 40)
        if corio: va("TOURNE", e, couleur=0, corio=corio * dt); va("TOURNE", e, couleur=1, corio=corio * dt)
        for depart, sortie, a0, part in ((e, self.A, 0., 1.), (self.A, self.B, .75, .25), (self.B, self.A, 1 / 3, 2 / 3)):
            self.condense(depart); e.bind_to_storage_buffer(1); sortie.bind_to_storage_buffer(2)
            va("ETAPE", depart, a0=a0, eponge=dt if a0 == 1 / 3 else 0.); self.projette(sortie, part * dt, 2 if corio and a0 == 1 / 3 else 1)
        self.etat, self.A = self.A, self.etat; self.condense(); va("PLUIE", self.etat)

    def decale(self, dF): self.va("DECALE", self.etat, saute=tuple(map(float, dF)))

    def tranche(self, k):
        """u, v, w a la hauteur k."""
        t = self.n * self.n; return [np.frombuffer(self.etat.read(4 * t, 4 * (f * self.N + k * t)), np.float32).reshape(self.n, self.n) for f in range(3)]

    def lit(self, etat, ql, dth):
        """Recopie l'etat vers les tableaux du processeur, bords compris. Rend la pression."""
        self.condense(); H, forme = self.H, (self.nz, self.n, self.n); x = np.frombuffer(self.etat.read(), np.float32).reshape(7, *forme); y = np.frombuffer(self.eau.read(), np.float32).reshape(2, *forme)
        for a, b in zip((*etat, ql, dth), (*x, *y)): a[H:-H] = np.pad(b, ((0, 0), (H, H), (H, H)), mode="wrap")
        return np.frombuffer(self.phi.read(4 * self.N), np.float32).reshape(forme)

    def comptes(self): return (np.frombuffer(self.compte.read(16 * self.n**2), np.float32).reshape(4, self.n, self.n) * np.outer(self.largeurs, self.largeurs)).sum((1, 2), dtype=np.float64)      # kg/m2 cumules, par colonne


def compare(noms=("tornade", "orage", "journee", "cyclone", "supercellule"), n=32):
    """Meme calcul sur le processeur et sur la carte : les vents doivent coincider."""
    import nuage
    for nom in noms:
        f = lambda c: nuage.simule(False, **{**getattr(nuage, nom.upper()), "RESOLUTION": n, "DUREE": 6, "INTERVALLE": 180, "RELIEF": 0, "CARTE": c}); a, b = f(0), f(2)
        x, y = (s.vent[-1].astype(float) for s in (a, b)); ecart = np.sqrt(((x - y)**2).mean() / (x**2).mean())
        print(f"{nom:13} ecart du vent {ecart:.0e}, eau perdue {b.erreur_eau:.0e}, air comprime {b.div:.0e}"); assert ecart < 1e-2 and b.erreur_eau < 1e-3 and b.div < 1e-2
    b = nuage.simule(False, **{**nuage.ORAGE, "RESOLUTION": n, "DUREE": 6, "INTERVALLE": 180, "CARTE": 2}); print(f"{'relief':13} vent a travers la roche {b.fuite:.0e} m/s"); assert b.fuite < 1e-6


def essai(ctx, tailles, limite):
    """Duree d'un pas, sans l'enregistrement des images, puis part de chaque noyau sur la carte."""
    import time, nuage
    for n in tailles:
        if 28 * n**3 > limite: print(f"{n} : trop grand pour un bloc de memoire de cette carte ({limite / 1e9:.1f} Go)"); continue
        vues = {}
        class Essai(Carte):
            def __init__(self, *a, **k): super().__init__(*a, **k); vues["g"] = self
        garde, globals()["Carte"] = Carte, Essai
        try: s = nuage.simule(False, **{**nuage.TORNADE, "RESOLUTION": n, "DUREE": .2, "INTERVALLE": 12, "CARTE": 2})
        finally: globals()["Carte"] = garde
        g = vues["g"]; pas = lambda: (g.vitesse(), g.pas(1., frotte=True)); [pas() for _ in range(3)]; ctx.finish(); t = time.time(); [pas() for _ in range(20)]; ctx.finish(); t = (time.time() - t) / 20 * 1000
        c = nuage.simule(False, **{**nuage.TORNADE, "RESOLUTION": n, "DUREE": 1.5, "INTERVALLE": 90, "CARTE": 0}); vide = nuage.simule(False, **{**nuage.TORNADE, "RESOLUTION": n, "DUREE": .01, "INTERVALLE": .6, "CARTE": 0}); cpu = (c.secondes - vide.secondes) / max(c.pas - vide.pas, 1) * 1000
        g.chrono = {}; [pas() for _ in range(5)]; ctx.finish(); d = {k: sum(q.elapsed for q in v) / 5e6 for k, v in g.chrono.items()}; g.chrono = None
        print(f"{n}^3, cellules de {9600 / n:.0f} m : processeur {cpu:.0f} ms par pas, carte {t:.0f} ms, soit {cpu / t:.1f} fois plus vite\n     " + ", ".join(f"{k.lower()} {v:.1f}" for k, v in sorted(d.items(), key=lambda x: -x[1])[:8]) + f" ms ; total {sum(d.values()):.0f} ms sur la carte")


if __name__ == "__main__":
    # python3 carte.py : la carte trouve-t-elle le meme resultat que le processeur, et combien de fois plus vite ?
    import sys, nuage
    ctx = contexte()
    if not ctx: sys.exit("Cette carte graphique ne sait pas calculer : OpenGL 4.3 est necessaire.")
    print("Carte :", ctx.info["GL_RENDERER"]); limite = ctx.info["GL_MAX_SHADER_STORAGE_BLOCK_SIZE"]; compare()
    if "--test" in sys.argv: sys.exit(print("Tout est bon."))
    import carte; carte.essai(ctx, [int(a) for a in sys.argv[1:]] or [128, 192, 256], limite)
