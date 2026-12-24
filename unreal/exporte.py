#!/usr/bin/env python3
"""Prepare l'etat de depart d'une scene pour le plugin Unreal : python3 unreal/exporte.py orage [resolution]  ->  Nuages/Donnees/orage.bin
Meme fonction de depart que nuage.py : on l'arrete juste avant le premier pas de temps."""
import glob, os, shutil, sys, wave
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


# Ce qui change pour Unreal : une cellule plus large, lancee par une bulle d'air chaud de 10 km. Enclume et foudre en 25 minutes au lieu de 55
RETOUCHES = {"orage": dict(LARGEUR=24000, RESOLUTION=160, HAUTEUR=12000, BULLE=2, RAYON_CHAUD=6000, CHALEUR_SOL=200, EVAPORATION_SOL=120)}


def domes(n=96):
    """Bourgeons : des spheres serrees les unes contre les autres (bruit de Worley), une grande taille et une petite. Se repete sans couture."""
    from scipy.spatial import cKDTree
    alea = np.random.default_rng(7); x = (np.arange(n) + .5) / n; p = np.stack(np.meshgrid(x, x, x, indexing="ij"), -1).reshape(-1, 3); w = 0
    for m, part in ((5, .72), (11, .28)):
        c = (np.stack(np.meshgrid(*[np.arange(m)] * 3, indexing="ij"), -1).reshape(-1, 3) + alea.random((m**3, 3))) / m; w = w + part * np.clip(1 - (cKDTree(c, boxsize=1).query(p)[0] * m)**2 / .9, 0, 1)
    return w.reshape(n, n, n)


def lit_son(nom, taux=44100):
    """Un enregistrement de sons/sources, en mono, au bon debit, entre -1 et 1."""
    with wave.open(os.path.join(ICI, "sons/sources", nom + ".wav")) as f: x = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels()).mean(1); r = f.getframerate()
    n = len(x) * taux // r; return np.interp(np.arange(n) * r / taux, np.arange(len(x)), x) / 32768


def eloigne(x, ton, grave, salle, graine, taux=44100):
    """Le meme tonnerre, d'ailleurs : ralenti, sans ses aigus (l'air les absorbe), brouille par les echos du relief, et etale en stereo."""
    from scipy.signal import butter, sosfilt, fftconvolve
    a = np.random.default_rng(graine); n = int(len(x) / ton); x = np.interp(np.arange(n) * ton, np.arange(len(x)), x); x = sosfilt(butter(2, 28, "high", fs=taux, output="sos"), x)
    if grave: x = sosfilt(butter(2, grave, fs=taux, output="sos"), x)
    t = np.arange(int(4 * taux)) / taux; e = sosfilt(butter(1, [60, 1200], "band", fs=taux, output="sos"), a.standard_normal((2, len(t))), axis=1) * np.exp(-t / (.5 + 1.2 * salle)) * np.minimum(t / .02, 1)
    m = np.stack([fftconvolve(x, c) for c in e], 1); s = np.zeros_like(m); s[:n] = x[:, None]; s = s / abs(s).max() + salle * m / abs(m).max()
    f = np.minimum(1, (len(s) - np.arange(len(s))) / (4. * taux)); s = (s * f[:, None]); s /= abs(s).max(); return np.sign(s) * abs(s)**.85 * .95


def sons():
    """Les .wav que scene.py donne a Unreal. Tonnerres et pluie : de vrais enregistrements (sons/SOURCES.md). Vent, grele et tempete : son.py."""
    from son import Ambiance, TAUX
    from visite import ecrit_son
    d = os.path.join(ICI, "Nuages/Donnees"); os.makedirs(d, exist_ok=True)
    def boucle(x, f): r = np.linspace(0, 1, f)[:, None]; n = len(x) - f; y = x[:n].copy(); y[:f] = x[:f] * np.sqrt(r) + x[n:] * np.sqrt(1 - r); return y      # la fin se fond dans le debut
    for nom, k in (("vent", dict(vent=20)), ("grele", dict(grele=20)), ("tempete", dict(vent=25, tornade=45))): a = Ambiance(4); a.morceau(TAUX, **k); ecrit_son(boucle(a.morceau(13 * TAUX, **k), TAUX), os.path.join(d, f"son_{nom}.wav"))
    from scipy.signal import butter, sosfilt
    p = sosfilt(butter(2, 90, "high", fs=44100, output="sos"), lit_son("pluie")); m = len(p) // 2; ecrit_son(boucle(np.stack([p[:m], p[m:2 * m]], 1) / p.std() * .16, 44100), os.path.join(d, "son_pluie.wav"), 44100)      # deux moments du meme enregistrement, un par oreille
    proche, long_, sec = (lit_son("tonnerre_" + n) for n in ("proche", "roulement", "sec")); deux = proche.copy(); deux[int(.9 * 44100):][:len(sec)] += .8 * sec[:len(deux) - int(.9 * 44100)]
    for i, q in enumerate(((proche, 1., 0, .12), (sec, 1.04, 0, .2), (deux, .93, 0, .15), (long_, 1., 1800, .25), (proche, .9, 700, .4), (deux, .85, 900, .4), (long_, .94, 260, .6), (proche, .8, 220, .8), (sec, .72, 200, .9))): ecrit_son(eloigne(*q, i), os.path.join(d, f"son_tonnerre{i}.wav"), 44100)
    for f in glob.glob(os.path.join(ICI, "sons/*.wav")): shutil.copy2(f, os.path.join(d, "son_" + os.path.basename(f)))      # un .wav a toi, du meme nom, passe devant : tonnerre0.wav, pluie.wav...


def exporte(nom, n=None):
    c = {**nuage.REGLAGES, **({} if nom == "nuage" else getattr(nuage, nom.upper())), "RESOLUTION": 128, **RETOUCHES.get(nom, {}), "RELIEF": 0, "CARTE": 2}; n = c["RESOLUTION"] = n or c["RESOLUTION"]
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
    b = bruit3d().astype(np.float32) / 255; b[..., 3] = domes(); b = np.pad(b, ((0, 1),) * 3 + ((0, 0),), mode="wrap")
    os.makedirs(os.path.join(ICI, "Nuages/Donnees"), exist_ok=True); chemin = os.path.join(ICI, "Nuages/Donnees", nom + ".bin")
    with open(chemin, "wb") as f:
        np.array([0x4E554131, n, g.nz, mer, bool(mer or c["PERTURBATION"]), g.phi.a.size, len(g.niveaux)], np.int32).tofile(f)
        np.array([[a[k] for k in ("m", "mz", "o_ici", "o_prof", "o_sol")] for a in g.niveaux], np.int32).tofile(f); np.array([a["h_max"] for a in g.niveaux], np.float32).tofile(f)
        np.array([*(u[k] for k in ("dx", "t00", "force", "seuil", "echelle", "Tmer")), corio, vent.sum(0).max()], np.float32).tofile(f)
        for a in (g.etat.a, g.profils.a, g.niv.a, g.surf.a, b.ravel()): np.array([a.size], np.int32).tofile(f); a.astype(np.float32).tofile(f)
    print(f"{nom} : {n}x{n}x{g.nz} mailles de {u['dx']:.0f} m, {os.path.getsize(chemin) / 1e6:.0f} Mo"); return chemin


if __name__ == "__main__": exporte(sys.argv[1] if len(sys.argv) > 1 else "orage", int(sys.argv[2]) if len(sys.argv) > 2 else None)
