#!/usr/bin/env python3
"""Scenes pretes a observer : une par phenomene, avec les bonnes conditions, la camera bien placee, le bon soleil et le bon moment.

  python3 scenes.py                 la liste
  python3 scenes.py tornade         prepare la scene, puis : python3 visite.py
  python3 scenes.py farfadet

Les tempetes et la pluie sont simulees : le phenomene nait des conditions, il n'est pas dessine. Les phenomenes electriques se montrent
sur un orage de l'atlas, pret en quelques secondes.
"""
import json, os, signal, subprocess, sys, zipfile
import numpy as np
import electrique, nuage
from nuage import ICI, options

# nom : (titre, ce qu'on voit, scene de depart ou nuage de l'atlas, reglages changes, vue)
# Vue : camera (recul en largeurs du domaine, altitude en km, tangage en degres ou None pour viser), soleil (hauteur, cote), cible : le tourbillon suivi des yeux,
# vers : altitude visee (m), avant et apres : minutes montrees autour du moment le plus fort
SIMULEES = {
    "averse": ("Averse", "Un cumulus grossit, puis se vide en rideaux de pluie", "orage", dict(RELIEF=0, STABILITE=4.2, INVERSION=1, DUREE=70), dict(cible="pluie", camera=[.09, .02, 14], soleil=[24, 70], avant=20, apres=10)),
    "grele": ("Giboulée de grésil", "Air froid de mars : la glace touche le sol avant de fondre", "orage", dict(RELIEF=0, TEMPERATURE_SOL=7, HUMIDITE_SOL=80, STABILITE=2.6, INVERSION=0, HAUTEUR=9000, LARGEUR=12800, DUREE=75), dict(cible="pluie", camera=[.10, .02, 14], soleil=[24, 70], avant=20, apres=10)),
    "orage": ("Orage de montagne", "Le relief déclenche l'orage : enclume, pluie, éclairs", "orage", {}, dict(camera=[1.25, .6, None], soleil=[16, 65])),
    "orage de nuit": ("Orage de nuit", "Seuls les éclairs montrent le nuage", "orage", {}, dict(camera=[1.1, .3, None], soleil=[-9, 65])),
    "supercellule": ("Supercellule", "L'orage entier tourne, vu de loin", "supercellule", {}, dict(camera=[.95, .3, None], soleil=[14, 60])),
    "tornade": ("Tornade", "L'air se resserre sous un orage qui tourne, et l'entonnoir descend", "tornade", {}, dict(cible="tornade", vers=420, camera=[.22, .03, None], soleil=[18, 60], avant=4, apres=9)),
    "cyclone": ("Cyclone vu de haut", "Les nuages s'enroulent autour de l'œil", "cyclone", {}, dict(cible="cyclone", vers=3000, camera=[.40, 46, None], soleil=[28, 70])),
    "foehn": ("Foehn", "Nuages au vent, air sec derrière la chaîne", "foehn", {}, {}),
    "journee": ("Une journée", "Du lever du soleil à la nuit, les nuages suivent", "journee", {}, {}),
}
ORAGE = "cumulonimbus capillatus incus"


def tout():
    """Toutes les scenes : nom -> (titre, texte, groupe, commande, vue)."""
    s = {k: (t, d, "Simulées", ["nuage.py", base, "--reglages", json.dumps(r)], v) for k, (t, d, base, r, v) in SIMULEES.items()}
    for k, (titre, loin) in electrique.NOMS.items():
        if k != "naturel": s[k] = titre, "Haute atmosphère, de nuit" if loin == 1 else "En plein jour" if k == "ciel_bleu" else "De nuit", "Électriques", ["atlas.py", *("pyrocumulonimbus" if k == "volcanique" else ORAGE).split()], dict(phenomene=k, soleil=[40, 60] if k == "ciel_bleu" else [-9, 70], camera=[.7, .08, 13] if k in ("sol", "positif", "chapelet", "ascendant", "araignee", "ciel_bleu") else [1.1, .4, None])
    return s


def prepare(nom, reglages):
    """Lance le calcul, puis note la vue dans nuage.npz."""
    titre, _, _, commande, vue = tout()[nom]
    if commande[0] == "nuage.py": commande = [*commande[:-1], json.dumps({**json.loads(commande[-1]), **reglages})]
    p = subprocess.Popen([sys.executable, "-u", *commande], cwd=ICI)
    signal.signal(signal.SIGTERM, lambda *_: (p.terminate(), sys.exit(1)))               # arret demande par le panneau : le calcul s'arrete aussi
    code = p.wait()
    if code: sys.exit(code)
    with zipfile.ZipFile(os.path.join(ICI, "nuage.npz"), "a") as z, z.open("vue.npy", "w") as f: np.save(f, json.dumps({**vue, "nom": titre}))
    print(f"{titre} : pret. python3 visite.py")


def tests():
    import atlas
    s = tout(); assert len(s) == len(SIMULEES) + len(electrique.NOMS) - 1
    for nom, (_, _, _, commande, vue) in s.items():
        if commande[0] == "atlas.py": atlas.analyse(" ".join(commande[1:]))
        else: assert set(json.loads(commande[-1])) <= set(nuage.REGLAGES), nom
        assert set(vue) <= {"cible", "vers", "camera", "soleil", "avant", "apres", "phenomene"}, nom
    print("Tout est bon.")


if __name__ == "__main__":
    nom = " ".join(m for i, m in enumerate(sys.argv[1:], 1) if not m.startswith("--") and sys.argv[i - 1] != "--reglages")
    if "--test" in sys.argv: tests()
    elif nom in tout(): prepare(nom, options())
    else:
        if nom: print(f"Scene inconnue : {nom}\n")
        for k, (t, d, g, _, _) in tout().items(): print(f"  {k:16} {t}. {d}")
        sys.exit(bool(nom))
