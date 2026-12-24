"""Bruit de fond synthetise d'apres ce qui se passe autour de la camera : vent, pluie, grele, grondement d'une tornade. Aucun enregistrement.
Le tonnerre est dans visite.py : il suit la forme de chaque eclair."""
import shutil, subprocess, threading, time
import numpy as np

TAUX = 22050
BANDES = ((25, 90), (90, 260), (260, 700), (700, 1900), (1900, 5000), (5000, 10000))      # Hz


class Ambiance:
    def __init__(self, graine=0):
        from scipy.signal import butter
        self.a = np.random.default_rng(graine); self.filtres = [butter(2, b, "band", fs=TAUX, output="sos") for b in BANDES]
        self.etats = [np.zeros((len(f), 2, 2)) for f in self.filtres]; self.t = 0; self.avant = None
        self.reste = np.zeros((TAUX, 2)); self.phase = self.a.uniform(0, 6.28, (4, 2))
        t = np.arange(int(.05 * TAUX)) / TAUX; bruit = self.a.standard_normal(len(t))
        self.goutte = [np.sin(2 * np.pi * f * t) * np.exp(-t * 900) for f in (3200, 4600, 6300)]                       # petit choc d'une goutte
        self.grelon = [(np.sin(2 * np.pi * f * t) + .5 * bruit) * np.exp(-t * d) for f, d in ((900, 160), (1700, 240), (2600, 330))]      # choc sourd d'un glacon

    def chocs(self, sortie, nombre, modeles, force):
        """Seme des chocs isoles, a droite et a gauche. Au-dela de 400 par morceau, ils se fondent dans le souffle."""
        m = min(self.a.poisson(nombre), 400)
        for d, k, v, c in zip(self.a.integers(0, len(sortie) - len(modeles[0]), m), self.a.integers(0, len(modeles), m), self.a.pareto(2.5, m) + .3, self.a.random(m)):
            x = modeles[k] * min(v, 5) * force; sortie[d:d + len(x)] += np.stack([x * (1 - c), x * c], 1)

    def morceau(self, n, vent=0., pluie=0., grele=0., tornade=0.):
        """n echantillons stereo. vent en m/s, pluie et grele en mm/h, tornade : vent du tourbillon (m/s) attenue par la distance."""
        from scipy.signal import sosfilt
        cible = np.array([vent, pluie, grele, tornade], float); avant = cible if self.avant is None else self.avant; self.avant = cible
        r = np.linspace(0, 1, n)[:, None]; v, p, g, o = ((avant * (1 - r) + cible * r)[:, k:k + 1] for k in range(4)); t = (self.t + np.arange(n))[:, None] / TAUX; self.t += n
        rafale = 1 + sum(.17 * np.sin(2 * np.pi * f * t + q) for f, q in zip((.07, .19, .43, 1.1), self.phase)); v = v * np.clip(rafale, .3, 2)
        x = np.zeros((n, 2)); b = self.a.standard_normal((n, 2))
        # Le vent : plus il est fort, plus il est puissant et aigu. La pluie : un souffle clair. La tornade : un grondement grave, continu
        doux = lambda s: 1 / (1 + np.exp(-(v - s) / (.18 * s)))
        gains = (.10 * (v / 20)**1.3 + .9 * (o / 50)**2, .16 * (v / 20)**1.5 + 1.0 * (o / 50)**2, .20 * (v / 20)**1.8 * doux(6) + .5 * (o / 50)**2, .16 * (v / 20)**2 * doux(12) + .05 * (p / 20)**.5,
                 .08 * (v / 25)**2.5 * doux(22) + .16 * (p / 20)**.55 + .05 * (g / 20)**.5, .20 * (p / 20)**.6)
        for k, (f, y) in enumerate(zip(self.filtres, gains)): s, self.etats[k] = sosfilt(f, b, 0, self.etats[k]); x += s * y
        large = np.zeros((n + 2 * len(self.goutte[0]), 2)); s = n / TAUX
        if pluie > .1: self.chocs(large, 25 * pluie**.7 * s, self.goutte, .035)
        if grele > .1: self.chocs(large, 9 * grele**.7 * s, self.grelon, .16)
        q = min(len(large), len(self.reste)); large[:q] += self.reste[:q]; self.reste = np.zeros((TAUX, 2)); self.reste[:len(large) - n] = large[n:]
        return np.tanh(2.5 * (x + large[:n])).astype(np.float32)


def diffuse(ecoute, volume, fini):
    """Joue l'ambiance en continu dans un fil a part. ecoute() rend les niveaux du moment ; fini() dit quand s'arreter."""
    for nom, options in (("pacat", ["--playback", "--raw", "--format=s16le", f"--rate={TAUX}", "--channels=2", "--latency-msec=200"]), ("aplay", ["-q", "-t", "raw", "-f", "S16_LE", "-r", str(TAUX), "-c", "2", "-B", "300000", "-"])):
        if shutil.which(nom): break
    else: return
    if not volume: return

    def joue():
        a, n = Ambiance(), TAUX // 5; p = subprocess.Popen([nom, *options], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); debut, faits = time.time(), 0
        try:
            while not fini():
                p.stdin.write((np.clip(a.morceau(n, **ecoute()) * volume, -1, 1) * 32000).astype("<i2").tobytes()); p.stdin.flush(); faits += n
                time.sleep(max(0, faits / TAUX - .4 - (time.time() - debut)))                  # 0,4 s d'avance au plus : le son suit la camera
        except (BrokenPipeError, OSError): pass
        finally: p.kill()
    threading.Thread(target=joue, daemon=True).start()


def tests():
    niveau = lambda **k: float(np.sqrt((Ambiance(1).morceau(TAUX * 2, **k)**2).mean())); aigu = lambda **k: (lambda F: float((F * np.fft.rfftfreq(TAUX * 2, 1 / TAUX)[:, None]).sum() / F.sum()))(abs(np.fft.rfft(Ambiance(1).morceau(TAUX * 2, **k), axis=0)))
    v = [niveau(vent=x) for x in (0, 5, 15, 35)]; print("Vent 0, 5, 15, 35 m/s :", np.round(v, 3)); assert v[0] == 0 and v[0] < v[1] < v[2] < v[3] < .8
    print(f"Hauteur du son (Hz) : tornade {aigu(tornade=60):.0f}, vent {aigu(vent=15):.0f}, grele {aigu(grele=20):.0f}, pluie {aigu(pluie=20):.0f}"); assert aigu(tornade=60) < aigu(vent=15) < aigu(grele=20) < aigu(pluie=20)
    a = Ambiance(2); x = np.concatenate([a.morceau(4410, vent=20, pluie=10, grele=5) for _ in range(6)]); s = abs(np.diff(x, axis=0)); assert s[4408::4410].max() <= s.max()       # pas de claquement entre les morceaux
    print("Tout est bon.")


if __name__ == "__main__": tests()
