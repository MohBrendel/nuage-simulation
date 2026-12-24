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


def tonnerre(D, graine=0, taux=44100):
    """Coup de tonnerre entendu a D metres, stereo. Le canal, sinueux et ramifie, claque sur toute sa longueur ; le son arrive dans le desordre, l'air mange les aigus, le relief
    renvoie des echos. Reperes mesures : claquements vers 100 Hz, roulement vers 50 Hz, 5 a 30 s (Few 1969 ; Bhartendu ; Zhu et Stensrud 2019). Compression et souffle : Fineberg 2022."""
    from scipy.signal import butter, sosfilt, fftconvolve
    a = np.random.default_rng(graine); passe = lambda x, bas, haut: sosfilt(butter(2, [bas, min(haut, taux * .45)], "band", fs=taux, output="sos"), x, axis=0)
    def marche(p, vise, pas, tord):                               # le canal avance vers son but en zigzaguant, a deux echelles
        pts, derive = [p], np.zeros(3)
        while np.linalg.norm(vise - pts[-1]) > pas and len(pts) < 4000:
            u = vise - pts[-1]; derive = .93 * derive + a.normal(0, .22, 3) * tord; u = u / np.linalg.norm(u) + derive + a.normal(0, .5, 3) * tord; pts.append(pts[-1] + pas * u / np.linalg.norm(u))
        return np.array(pts)
    pied, haut = np.array([D, 0., 0.]), np.array([D + a.normal(0, 900), a.normal(0, 900), a.uniform(4500, 6500)]); o = a.uniform(-1, 1, 2); canaux = [(marche(haut, pied, 9., 1.), 1.)]
    for _ in range(2): canaux.append((marche(haut, haut + [*(a.normal(0, 1, 2) * 4500), a.normal(0, 700)], 14., 1.), .5))      # la partie cachee dans le nuage fait durer le roulement
    for _ in range(5): c = canaux[0][0]; q = c[a.integers(len(c) // 4, len(c) - 5)]; canaux.append((marche(q, q + [*a.normal(0, 700, 2), -a.uniform(200, 900)], 9., 1.), .3))
    P = np.concatenate([(c[1:] + c[:-1]) / 2 for c, _ in canaux]); A = np.concatenate([np.diff(c, axis=0) for c, _ in canaux]); F = np.concatenate([np.full(len(c) - 1, f) for c, f in canaux])
    r = np.maximum(np.linalg.norm(P, axis=1), 40.); l = np.linalg.norm(A, axis=1); cote = np.sqrt(np.maximum(1 - ((A * P).sum(1) / (l * r))**2, 0)); force = F * l * (.05 + cote**10) / r      # un segment vu de cote claque bien plus fort
    t0 = r.min() / 340; duree = min(np.ptp(r) / 340 + 6, 28); n = int(duree * taux); x = np.zeros((n, 2)); quand = r / 340 - t0
    for coup, puissance in zip(np.cumsum([0, *a.uniform(.04, .16, a.integers(1, 4))]), (1., .6, .5, .4)):
        ii = ((quand + coup) * taux).astype(int); ok = ii < n - 1; g = force * puissance * np.repeat(a.lognormal(0, 1.1, len(r) // 22 + 1), 22)[:len(r)] * a.lognormal(0, .4, len(r)); pan = .5 + .35 * np.clip(P[:, 1] / r + a.normal(0, .15, len(r)), -1, 1)
        for v in (0, 1): x[:, v] += np.bincount(ii[ok], (g * (pan if v else 1 - pan))[ok], n)
    m = int((.0075 if D < 1500 else .0095) * taux); u = np.linspace(0, 1, m); onde = (1 - 2 * u) * np.minimum(1, np.minimum(u, 1 - u) * 25); x = fftconvolve(x, onde[:, None], axes=0)[:n]      # onde de choc en N, 8 a 10 ms : un pic vers 100 Hz
    brut = x / abs(x).max(); souffle = a.standard_normal((n, 2)); env = np.sqrt(fftconvolve(brut**2, np.exp(-np.arange(int(.12 * taux)) / (.03 * taux))[:, None], axes=0)[:n].clip(0)); env /= env.max()
    f = np.fft.rfftfreq(2 * n, 1 / taux)[:, None]; air = np.exp(-(D + 300) * (f / 1000)**1.4 * 6e-4 - (f / (300 + 1.6e6 / (D + 250)))**1.5 * .5); perd = lambda s: np.fft.irfft(np.fft.rfft(s, 2 * n, axis=0) * air, 2 * n, axis=0)[:n]
    s = brut + .55 * env * passe(souffle, 120, 900) + .35 * env**1.5 * passe(souffle, 900, 7000)                   # le front de choc, froisse par la turbulence, siffle et craque
    if D < 1500:                                                  # tout pres : l'air se dechire juste avant le coup
        k = int(.22 * taux); d = passe(a.standard_normal((n, 2)) * (a.random((n, 1)) < .06) * 5, 1500, 9000); rampe = np.zeros((n, 1)); rampe[:k, 0] = np.linspace(.05, 1, k)**2; s = np.concatenate([.5 * d[:k] * rampe[:k], s[:-k]])
    s = perd(s); s = s + .8 * passe(s, 150, 900); echo = np.zeros((int(5 * taux), 2)); tt = np.arange(len(echo)) / taux; echo[:] = passe(a.standard_normal(echo.shape), 40, 700) * np.exp(-tt / (.9 + D / 9000))[:, None]
    for _ in range(6): k = int(a.uniform(.35, 3.2) * taux); echo[k:k + 400] += a.normal(0, 6, 2) * np.hanning(400)[:, None]                 # collines et nuages renvoient le son
    mouille = np.stack([fftconvolve(s[:, v], echo[:, v])[:n] for v in (0, 1)], 1); s = s / abs(s).max() + (.12 + .28 * min(D / 6000, 1)) * mouille / abs(mouille).max()
    gronde = passe(a.standard_normal((n, 2)), 35, 110); e2 = fftconvolve(env.mean(1), np.exp(-np.arange(3 * taux) / (1.1 * taux)))[:n]; e2 /= e2.max(); lent = np.interp(np.arange(n) / taux, np.arange(0, duree + 1, .23), a.uniform(.25, 1, len(np.arange(0, duree + 1, .23))))
    s = s + .28 * (gronde / gronde.std() * .33) * (e2 * lent)[:, None]; s /= abs(s).max(); s = np.sign(s) * abs(s)**.8                         # nos enceintes n'ont pas la dynamique du ciel
    s = sosfilt(butter(2, 32, "high", fs=taux, output="sos"), s, axis=0); s *= np.minimum(1, (n - np.arange(n)) / (2.5 * taux))[:, None]; return (s / abs(s).max() * .95).astype(np.float32)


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
    for D, haut in ((500, 260), (8000, 130)):                      # le tonnerre : audible sur de petites enceintes, plus grave et plus long au loin
        x = tonnerre(D, 1).mean(1); F = abs(np.fft.rfft(x))**2; f = np.fft.rfftfreq(len(x), 1 / 44100); p = lambda a, b: F[(f >= a) & (f < b)].sum() / F.sum(); c = f[np.cumsum(F).searchsorted(F.sum() / 2)]
        print(f"Tonnerre a {D} m : {len(x) / 44100:.0f} s, moitie de l'energie sous {c:.0f} Hz, {100 * p(100, 1000):.0f} % entre 100 et 1000 Hz, {100 * p(1000, 9000):.1f} % au-dessus"); e = np.sqrt(np.convolve(x**2, np.ones(8820) / 8820)[::4410]); assert 45 < c < haut and p(100, 1000) > .15 and e.max() > 3 * np.median(e)
    print("Tout est bon.")


if __name__ == "__main__": tests()
