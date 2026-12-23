#!/usr/bin/env python3
"""Convertit nuage.npz en fichiers VDB pour Unreal (ou Blender, Houdini).

  python3 vdb.py   ->  vdb/fige/nuage.vdb             le nuage a son maximum, pour la balade
                       vdb/anime/nuage_0000.vdb ...   toute l'evolution, pour les videos

Besoin de : sudo apt install python3-openvdb
"""
import os, shutil
import numpy as np
from nuage import recentre
try:
    import openvdb as vdb
except ImportError:
    import pyopenvdb as vdb   # ancien nom du module

ICI = os.path.dirname(os.path.abspath(__file__))
SEUIL = .01        # g/kg : en dessous, l'air est considere clair


def ecrit(champ, taille, fichier):
    g = vdb.FloatGrid(0.)
    g.copyFromArray(champ)
    g.name, g.gridClass, g.saveFloatAsHalf = "density", vdb.GridClass.FOG_VOLUME, True
    g.transform = vdb.createLinearTransform(voxelSize=taille)
    vdb.write(fichier, grids=[g])


def relit(fichier, forme):
    g = vdb.read(fichier, "density")
    a = np.zeros(forme, np.float32)
    g.copyToArray(a)
    return a, g.transform.voxelSize()[0]


def main():
    d = np.load(os.path.join(ICI, "nuage.npz"))
    ql, taille = d["eau_liquide_g_kg"], float(d["taille_cellule_m"])
    if not ql.max(): raise SystemExit("Aucun nuage dans nuage.npz.")
    m, cadre = recentre(ql, bouge=not ("relief_m" in d and d["relief_m"].any()))
    n, maxi = ql.shape[-1], float(ql.max())   # Unreal range la densite entre 0 et 1

    def prepare(q):
        q = cadre(q)
        return np.ascontiguousarray(np.where(q < SEUIL, 0, q / maxi).transpose(2, 1, 0), np.float32)   # z,y,x -> x,y,z

    sortie = os.path.join(ICI, "vdb")
    fige, anime = os.path.join(sortie, "fige"), os.path.join(sortie, "anime")
    shutil.rmtree(anime, ignore_errors=True)   # sinon une ancienne sequence plus longue se melangerait
    for x in (fige, anime): os.makedirs(x, exist_ok=True)
    for i, q in enumerate(ql):
        ecrit(prepare(q), taille, os.path.join(anime, f"nuage_{i:04d}.vdb"))
    f = os.path.join(fige, "nuage.vdb")
    ref = prepare(ql[m]); ecrit(ref, taille, f)

    lu, v = relit(f, ref.shape)
    assert abs(lu - ref).max() < 1e-3 and abs(v - taille) < 1e-3, "le VDB relu differe du nuage"
    octets = sum(os.path.getsize(os.path.join(anime, x)) for x in os.listdir(anime))
    print(f"{len(ql)} images dans vdb/anime ({octets/1e6:.0f} Mo), nuage fige a {d['minutes'][m]:.0f} min dans vdb/fige.")
    print(f"Domaine : {n*taille/1000:.1f} km de large, cellules de {taille:.0f} m, densite 1 = {maxi:.1f} g/kg. Relecture OK.")


if __name__ == "__main__":
    main()
