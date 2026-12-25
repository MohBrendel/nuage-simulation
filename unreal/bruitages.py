#!/usr/bin/env python3
"""Les .wav que le moteur du plugin (Son.h) melange, dans Nuages/Donnees : python3 unreal/bruitages.py. A part des scenes : changer un son ne les fait pas recalculer."""
import glob, os, shutil, sys, wave
import numpy as np
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(ICI))


def lit_son(nom, taux=44100):
    """Un enregistrement de sons/sources, en mono, au bon debit, entre -1 et 1."""
    with wave.open(os.path.join(ICI, "sons/sources", nom + ".wav")) as f: x = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels()).mean(1); r = f.getframerate()
    n = len(x) * taux // r; return np.interp(np.arange(n) * r / taux, np.arange(len(x)), x) / 32768


def ecrit_son(x, fichier, taux=22050):
    with wave.open(fichier, "wb") as f: f.setnchannels(2); f.setsampwidth(2); f.setframerate(taux); f.writeframes((np.clip(x, -1, 1) * 32000).astype("<i2").tobytes())


def sons():
    """Les .wav que le moteur du plugin (Son.h) melange. Tonnerres et pluie : de vrais enregistrements (sons/SOURCES.md). Le vent est calcule en direct."""
    d = os.path.join(ICI, "Nuages/Donnees"); os.makedirs(d, exist_ok=True)
    def boucle(x, f): r = np.linspace(0, 1, f)[:, None]; n = len(x) - f; y = x[:n].copy(); y[:f] = x[:f] * np.sqrt(r) + x[n:] * np.sqrt(1 - r); return y      # la fin se fond dans le debut
    shutil.copy2(os.path.join(ICI, "sons/sources/grele.wav"), os.path.join(d, "son_grele.wav"))
    from scipy.signal import butter, sosfilt
    p = sosfilt(butter(2, 90, "high", fs=44100, output="sos"), lit_son("pluie")); m = len(p) // 2; ecrit_son(boucle(np.stack([p[:m], p[m:2 * m]], 1) / p.std() * .16, 44100), os.path.join(d, "son_pluie.wav"), 44100)      # deux moments du meme enregistrement, un par oreille
    for n in ("proche", "roulement", "sec"): ecrit_son(np.stack([sosfilt(butter(2, 24, "high", fs=44100, output="sos"), lit_son("tonnerre_" + n))] * 2, 1) * .95, os.path.join(d, f"son_tonnerre_{n}.wav"), 44100)      # tels quels : Son.h les decoupe et les place
    for f in glob.glob(os.path.join(ICI, "sons/*.wav")): shutil.copy2(f, os.path.join(d, "son_" + os.path.basename(f)))      # un .wav a toi, du meme nom, passe devant : tonnerre_sec.wav, pluie.wav...


if __name__ == "__main__": sons()
