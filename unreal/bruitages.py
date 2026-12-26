#!/usr/bin/env python3
"""Les .wav que le moteur du plugin (Son.h) melange, dans Nuages/Donnees : python3 unreal/bruitages.py. A part des scenes : changer un son ne les fait pas recalculer."""
import glob, os, shutil, sys, wave
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))


def lit_son(nom, taux=44100, stereo=False):
    """Un enregistrement de sons/sources, en mono sauf demande, au bon debit, entre -1 et 1."""
    with wave.open(os.path.join(ICI, "sons/sources", nom + ".wav")) as f: x = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels()); r = f.getframerate()
    x = x if stereo else x.mean(1, keepdims=True); n = len(x) * taux // r; y = np.stack([np.interp(np.arange(n) * r / taux, np.arange(len(x)), v) for v in x.T], 1) / 32768; return y if stereo else y[:, 0]


def ecrit_son(x, fichier, taux=22050):
    with wave.open(fichier, "wb") as f: f.setnchannels(2); f.setsampwidth(2); f.setframerate(taux); f.writeframes((np.clip(x, -1, 1) * 32000).astype("<i2").tobytes())


def sons():
    """Les .wav que le moteur du plugin (Son.h) melange. Tonnerres, pluie et grele : de vrais enregistrements (sons/SOURCES.md). Le vent est calcule en direct."""
    d = os.path.join(ICI, "Nuages/Donnees"); os.makedirs(d, exist_ok=True)
    def boucle(x, f): r = np.linspace(0, 1, f)[:, None]; n = len(x) - f; y = x[:n].copy(); y[:f] = x[:f] * np.sqrt(r) + x[n:] * np.sqrt(1 - r); return y      # la fin se fond dans le debut
    from scipy.signal import butter, sosfilt
    g = sosfilt(butter(2, 220, "high", fs=44100, output="sos"), lit_son("grele", stereo=True), axis=0); ecrit_son(boucle(g / g.std() * .13, 44100), os.path.join(d, "son_grele.wav"), 44100)
    p = sosfilt(butter(2, 90, "high", fs=44100, output="sos"), lit_son("pluie")); m = len(p) // 2; ecrit_son(boucle(np.stack([p[:m], p[m:2 * m]], 1) / p.std() * .16, 44100), os.path.join(d, "son_pluie.wav"), 44100)      # deux moments du meme enregistrement, un par oreille
    for f in glob.glob(os.path.join(d, "son_tonnerre_*.wav")): os.remove(f)
    for f in sorted(glob.glob(os.path.join(ICI, "sons/sources/tonnerre_*.wav"))):      # entiers : seulement mis au meme niveau, le tiers de seconde le plus fort a -11 dB, sans depasser la pleine echelle
        x = sosfilt(butter(2, 24, "high", fs=44100, output="sos"), lit_son(os.path.basename(f)[:-4])); fort = np.sqrt(np.convolve(x**2, np.ones(13230) / 13230, "valid")[::441].max()); ecrit_son(np.stack([x * min(.28 / fort, .98 / abs(x).max())] * 2, 1), os.path.join(d, "son_" + os.path.basename(f)), 44100)
    for f in glob.glob(os.path.join(ICI, "sons/*.wav")): shutil.copy2(f, os.path.join(d, "son_" + os.path.basename(f)))      # un .wav a toi, du meme nom, passe devant : tonnerre_sec.wav, pluie.wav...


if __name__ == "__main__": sons()
