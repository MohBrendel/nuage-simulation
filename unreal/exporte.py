#!/usr/bin/env python3
"""Prepare l'etat de depart d'une scene pour le plugin Unreal : python3 unreal/exporte.py orage [resolution]  ->  Nuages/Donnees/orage.bin
Meme fonction de depart que nuage.py : on l'arrete juste avant le premier pas de temps."""
import os, sys
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))
import carte, nuage


class Pret(Exception): pass


class Tampon:
    def __init__(self, data=None, reserve=0): self.a = np.zeros(reserve // 4, np.float32) if data is None else np.array(data).ravel(); self.size = self.a.nbytes
    def bind_to_storage_buffer(self, i): pass


class SansCarte:                                                  # se fait passer pour la carte graphique, et retient ce qu'on lui envoie
    info = {"GL_RENDERER": "export"}; buffer = Tampon
    def compute_shader(self, code): return {}


def exporte(nom, n=128):
    c = {**nuage.REGLAGES, **({} if nom == "nuage" else getattr(nuage, nom.upper())), "RELIEF": 0, "RESOLUTION": n, "CARTE": 2}
    d = c["LARGEUR"] / n; c["HAUTEUR"] = 16 * d * max(1, round(c["HAUTEUR"] / d / 16))       # la multigrille va plus vite si la hauteur se divise bien par deux
    # shortcut: ni relief, ni vent venu d'ailleurs, ni cycle du jour ; a lever quand le monde procedural et la planete les fourniront
    if c["VENT"] or c["CISAILLEMENT"] or c["HEURE"] is not None: sys.exit(f"{nom} : pas encore dans Unreal (vent de fond ou cycle du jour).")
    vu = {}
    class Copie(carte.Carte):
        def __init__(self, *a, **k): super().__init__(*a, **k); vu["g"] = self; raise Pret
    garde = carte.Carte, carte.contexte; carte.Carte, carte.contexte = Copie, SansCarte
    try: nuage.simule(False, **c)
    except Pret: pass
    finally: carte.Carte, carte.contexte = garde
    from visite import bruit3d
    g, u = vu["g"], vu["g"].u; mer = c["MER"] is not None
    vent = np.abs(g.etat.a[:3 * g.N]).reshape(3, -1); corio = 2 * 7.292e-5 * np.sin(np.radians(c["LATITUDE"])) * c["ECHELLE"] if mer else 0.
    b = np.pad(bruit3d(), ((0, 1),) * 3 + ((0, 0),), mode="wrap").astype(np.float32) / 255
    os.makedirs(os.path.join(ICI, "Nuages/Donnees"), exist_ok=True); chemin = os.path.join(ICI, "Nuages/Donnees", nom + ".bin")
    with open(chemin, "wb") as f:
        np.array([0x4E554131, n, g.nz, mer, bool(mer or c["PERTURBATION"]), g.phi.a.size, len(g.niveaux)], np.int32).tofile(f)
        np.array([[a[k] for k in ("m", "mz", "o_ici", "o_prof", "o_sol")] for a in g.niveaux], np.int32).tofile(f); np.array([a["h_max"] for a in g.niveaux], np.float32).tofile(f)
        np.array([*(u[k] for k in ("dx", "t00", "force", "seuil", "echelle", "Tmer")), corio, vent.sum(0).max()], np.float32).tofile(f)
        for a in (g.etat.a, g.profils.a, g.niv.a, g.surf.a, b.ravel()): np.array([a.size], np.int32).tofile(f); a.astype(np.float32).tofile(f)
    print(f"{nom} : {n}x{n}x{g.nz} mailles de {u['dx']:.0f} m, {os.path.getsize(chemin) / 1e6:.0f} Mo"); return chemin


if __name__ == "__main__": exporte(sys.argv[1] if len(sys.argv) > 1 else "orage", int(sys.argv[2]) if len(sys.argv) > 2 else 128)
