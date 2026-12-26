#!/usr/bin/env python3
"""Tous les essais, sans Unreal : python3 unreal/essaie.py [rapide]. Le plugin est aussi compile et execute avec un faux moteur (essais/Faux.h). Besoin de g++, zlib, glslang-tools et spirv-cross ; « rapide » saute les simulations."""
import os, re, subprocess, sys, tempfile, time
ICI = os.path.dirname(os.path.abspath(__file__)); RACINE = os.path.dirname(ICI); ESSAIS = ICI + "/essais"


def lance(nom, *commande, **env):
    t = time.time(); r = subprocess.run(commande, cwd=RACINE, capture_output=True, text=True, errors="replace", env={**os.environ, **env}); print(f"{'bon ' if not r.returncode else 'RATE'} {nom:28} {time.time() - t:4.0f} s", flush=True)
    if r.returncode: lignes = (r.stdout + r.stderr).splitlines(); print("\n".join(x[:300] for x in [x for x in lignes if "error" in x][:12] or lignes[-12:]))
    avis = [x for x in r.stderr.splitlines() if re.search(r"Source/Nuages/\w+\.\w+:\d+:\d+: warning", x)]; print(*avis, sep="\n", end="\n" if avis else ""); return not r.returncode and not avis


def moteur():
    """Compile le C++ du plugin, sans un avertissement, puis le fait tourner."""
    d = tempfile.mkdtemp(); bon = True
    for f in os.listdir(f"{ICI}/Nuages/Source/Nuages"):       # un fichier par « include » d'Unreal, qui renvoie au faux moteur
        for i in re.findall(r'#include "([\w/.]+)"', open(f"{ICI}/Nuages/Source/Nuages/{f}", encoding="utf-8").read()):
            if not os.path.isfile(f"{ICI}/Nuages/Source/Nuages/{i}"): os.makedirs(os.path.dirname(f"{d}/{i}"), exist_ok=True); open(f"{d}/{i}", "w").write('#include "Faux.h"\n')
    options = ["-std=c++20", "-O1", "-Wall", "-Wextra", "-Wshadow", "-Wno-unused-parameter", f"-I{d}", f"-I{ESSAIS}", f'-DRACINE="{ICI}"', f'-DDOSSIER="{d}"', "-lz"]
    for nom, editeur in (("essai", 1), ("essai", 0), ("bac", 1), ("foudre", 1), ("suite", 1)): bon &= lance(f"compile {nom}{'' if editeur else ' (jeu)'}", "g++", f"{ESSAIS}/{nom}.cpp", "-o", f"{d}/{nom}{editeur}", f"-DWITH_EDITOR={editeur}", *options)
    if not bon: return False
    return all([lance("memes calculs que carte.py", sys.executable, ESSAIS + "/compare.py", ESSAI=d + "/essai1")] + [lance(n, f"{d}/{n}1", d + "/bac.bin") for n in ("suite", "bac", "foudre")])      # la comparaison d'abord : les autres modifient le bac a sable enregistre


if __name__ == "__main__":
    python = lambda f: lance(f, sys.executable, f, "--test"); lourds = [] if "rapide" in sys.argv else ["unreal/exporte.py", "unreal/atelier.py", "carte.py"]
    bons = [moteur(), *(python(f) for f in ["unreal/traduit.py", "unreal/apercu.py", "unreal/ecoute.py", *lourds])]; sys.exit(0 if all(bons) else "Des essais ont rate.")
