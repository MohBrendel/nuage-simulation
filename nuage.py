#!/usr/bin/env python3
"""Simulation d'un cumulus : air humide, condensation, chaleur latente, evaporation.

  python3 nuage.py          lance la simulation -> nuage.png et nuage.npz
  python3 nuage.py --test   verifie la physique

Besoin de : gcc, et des modules Python numpy, scipy, matplotlib.
"""
import ctypes, os, subprocess, sys, time
from types import SimpleNamespace
import numpy as np

# ============================ REGLAGES ============================
REGLAGES = dict(
    HUMIDITE_SOL      = 60,    # %     plus humide = base du nuage plus basse
    HUMIDITE_ALTITUDE = 50,    # %     air sec = bords grignotes, nuage plus petit
    TEMPERATURE_SOL   = 25,    # degC
    CHALEUR_SOL       = 400,   # W/m2  au centre de la zone chaude (soleil fort : 300 a 500)
    EVAPORATION_SOL   = 200,   # W/m2  humidite apportee par le sol
    RAYON_CHAUD       = 1000,  # m     taille de la zone chaude
    STABILITE         = 4.5,   # K/km  petit (3.5) = tour, augmente alors HAUTEUR ; grand (6) = nuage ecrase
    VENT              = 3,     # m/s   en haut du domaine, nul au sol : penche le nuage
    DUREE             = 60,    # minutes simulees
    INTERVALLE        = 10,    # s     entre deux images gardees : une par image de video
    RESOLUTION        = 96,    # cellules par cote. 64 = brouillon, 96 = normal, 192 = fin
    LARGEUR           = 6400,  # m
    HAUTEUR           = 6000,  # m
    GRAINE            = 1,     # change la forme du nuage, pas la meteo
)
# ==================================================================

G, CP, RD, LV, P0, H = 9.81, 1005., 287., 2.5e6, 1e5, 2
ICI = os.path.dirname(os.path.abspath(__file__))
FP = ctypes.POINTER(ctypes.c_float)


def charge_c(nom="nuage"):
    src, so = os.path.join(ICI, nom + ".c"), os.path.join(ICI, f"lib{nom}.so")
    if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(src):
        subprocess.run(["gcc", "-O3", "-march=native", "-ffast-math", "-fopenmp", "-shared", "-fPIC",
                        src, "-o", so, "-lm"], check=True)
    return ctypes.CDLL(so)


def ptr(*tableaux):
    return [a.ctypes.data_as(FP) for a in tableaux]


def qsat(T, p):
    e = 610.94 * np.exp(17.625 * (T - 273.15) / (T - 30.11))
    return .622 * e / (p - .378 * e)


def simule(bavard=True, **modifs):
    from scipy import fft
    c = SimpleNamespace(**{**REGLAGES, **modifs})
    lib = charge_c()
    n, d = c.RESOLUTION, c.LARGEUR / c.RESOLUTION
    nz = round(c.HAUTEUR / d)
    f32 = lambda a: np.ascontiguousarray(a, np.float32)
    dedans = (slice(H, -H),) * 3
    z = (np.arange(nz) + .5) * d

    # Atmosphere de depart : couche melangee de 1 km, puis air stable et plus sec
    t00 = c.TEMPERATURE_SOL + 273.15
    th0 = t00 + c.STABILITE * 1e-3 * np.maximum(z - 1000, 0)
    ex = 1 - np.cumsum(G * d / (CP * th0)) + .5 * G * d / (CP * th0)
    p, T = P0 * ex**(CP / RD), th0 * ex
    q_sol = c.HUMIDITE_SOL / 100 * qsat(t00, P0)
    f = np.clip((z - 1000) / 500, 0, 1)
    q0 = np.minimum((1 - f) * q_sol + f * np.minimum(q_sol, c.HUMIDITE_ALTITUDE / 100 * qsat(T, p)),
                    .95 * qsat(T, p))
    rho = p / (RD * T)
    rhof = np.concatenate([[rho[0]], .5 * (rho[1:] + rho[:-1]), [rho[-1]]])
    exf, pf, rf, rff, tv0 = map(f32, (ex, p, rho, rhof, th0 * (1 + .61 * q0)))

    u, v, w, th, q, ql = (np.zeros((nz + 2*H, n + 2*H, n + 2*H), np.float32) for _ in range(6))
    alea = np.random.default_rng(c.GRAINE)
    u[dedans] = (c.VENT * z / c.HAUTEUR)[:, None, None]
    th[dedans] = (th0 - t00)[:, None, None]
    q[dedans] = q0[:, None, None]
    if c.CHALEUR_SOL:
        th[dedans] += .1 * alea.uniform(-1, 1, (nz, n, n)) * (z < 800)[:, None, None]

    # Sol : zone chaude au centre, 30 % de cette chaleur ailleurs
    x = (np.arange(n) + .5) * d - c.LARGEUR / 2
    tache = .3 + .7 * np.exp(-(x**2 + x[:, None]**2) / c.RAYON_CHAUD**2)
    dth_sol = f32(c.CHALEUR_SOL * tache / (rho[0] * CP * ex[0] * d))
    dq_sol = f32(c.EVAPORATION_SOL * tache / (rho[0] * LV * d))

    dims = [ctypes.c_int(m) for m in (n, n, nz)]
    cf = ctypes.c_float
    etat = (u, v, w, th, q)
    lib.vitesse.restype = cf

    # Pression : Fourier a l'horizontale, systeme tridiagonal a la verticale
    lam = lambda k: (2 * np.cos(2 * np.pi * k) - 2) / d**2
    L = lam(fft.fftfreq(n))[:, None] + lam(fft.rfftfreq(n))
    bas, haut = rhof[:-1] / d**2, rhof[1:] / d**2
    bas[0] = haut[-1] = 0
    diag = rho[:, None, None] * L - (bas + haut)[:, None, None]
    diag[0, 0, 0] *= 2   # fixe la constante arbitraire de la pression
    cp = np.zeros_like(diag); den = np.zeros_like(diag)
    for k in range(nz):
        den[k] = 1 / (diag[k] - (bas[k] * cp[k-1] if k else 0))
        cp[k] = haut[k] * den[k]
    cp, den, bas = map(f32, (cp, den, bas))
    div = np.zeros((nz, n, n), np.float32)

    def divergence():
        lib.divergence(*dims, cf(d), *ptr(u, v, w, rf, rff, div))
        return div

    def projette():
        """Retire la partie du vent qui comprimerait l'air."""
        for a in (u, v, w): lib.bords(*dims, *ptr(a), a is w)
        s = fft.rfft2(divergence(), workers=-1, overwrite_x=True)
        lib.tridiag(2 * (n // 2 + 1), n, nz, *ptr(s, den, cp, bas))
        phi = fft.irfft2(s, (n, n), workers=-1, overwrite_x=True)
        lib.corrige(*dims, cf(d), *ptr(phi, u, v, w))
        for a in etat: lib.bords(*dims, *ptr(a), a is w)

    der = [np.zeros_like(u) for _ in etat]
    avant = [np.zeros_like(u) for _ in etat]
    condense = lambda: lib.condense(*dims, *ptr(th, q, ql, pf, exf), cf(t00))
    eponge = np.clip(((np.arange(nz + 2*H) - H) * d / c.HAUTEUR - .8) / .2, 0, 1)[:, None, None].astype(np.float32) / 60
    haut_ep = slice(int(np.argmax(eponge > 0)), None)

    projette()
    eau = lambda: float((rho[:, None, None] * q[dedans]).sum(dtype=np.float64) * d**3)
    eau0, apport = eau(), 0.
    t, pas, debut, images, temps, wmax, annonce = 0., 0, time.time(), [], [], 0., 0
    fin = c.DUREE * 60
    while True:
        if t >= len(images) * c.INTERVALLE - 1e-6:
            condense()
            images.append((ql[dedans] * 1000).astype(np.float16)); temps.append(t / 60)
            if bavard and t >= annonce - 1e-6:
                annonce += 300
                print(f"{t/60:4.0f} min | montee max {w.max():5.1f} m/s | eau liquide max "
                      f"{ql.max()*1000:4.2f} g/kg | {time.time()-debut:4.0f} s de calcul", flush=True)
        if t >= fin - 1e-6: break
        vit = lib.vitesse(*dims, *ptr(u, v, w))
        dt = min(1. * d / max(vit, 1e-6), 10., len(images) * c.INTERVALLE - t, fin - t)
        for a, b in zip(avant, etat): a[:] = b
        for a0, a1 in ((0, 1), (.75, .25), (1/3, 2/3)):   # Runge-Kutta d'ordre 3
            condense(); lib.bords(*dims, *ptr(ql), 0)
            lib.tend(*dims, cf(d), *ptr(*etat, ql, exf, rf, rff, tv0), cf(t00), *ptr(*der))
            der[3][H, H:-H, H:-H] += dth_sol
            der[4][H, H:-H, H:-H] += dq_sol
            for a, b, e in zip(etat, avant, der):
                lib.melange(*dims, *ptr(a, b, e), cf(a0), cf(a1 * dt))
            if a0 == 1/3: w[haut_ep] *= 1 - np.float32(dt) * eponge[haut_ep]   # amortit les ondes sous le plafond
            projette()
        apport += dt * float(dq_sol.sum(dtype=np.float64)) * rho[0] * d**3
        wmax = max(wmax, float(w.max()))
        if not np.isfinite(vit): sys.exit("Calcul instable : essaie des reglages moins extremes.")
        t += dt; pas += 1
    return SimpleNamespace(ql=np.array(images), temps=np.array(temps), z=z, d=d, rho=rho, c=c, wmax=wmax,
                           w=w[dedans].copy(), pas=pas, secondes=time.time() - debut,
                           erreur_eau=abs(eau() - eau0 - apport) / max(apport, 1e-3 * eau0),
                           div=float(abs(divergence()).max() * d / max(wmax, 1e-6)))


def recentre(ql, fondu=.08):
    """Le domaine est periodique : renvoie une fonction qui met le plus gros nuage au milieu
    et efface les petits pres des bords, pour qu'ils ne soient pas coupes net."""
    n = ql.shape[-1]
    m = int(np.argmax([q.sum(dtype=np.float64) for q in ql]))
    angle = np.exp(2j * np.pi * np.arange(n) / n)
    colonne = ql[m].sum(0, dtype=np.float64)
    decale = [round(n / 2 - np.angle((colonne.sum(a) * angle).sum()) / (2 * np.pi) * n) for a in (1, 0)]
    f = np.clip(np.minimum(np.arange(n) + .5, n - np.arange(n) - .5) / (fondu * n), 0, 1)
    f = (f * f * (3 - 2 * f)).astype(np.float32)
    return m, lambda q: np.roll(q.astype(np.float32), decale, (1, 2)) * f * f[:, None]


def base_theorique(c):
    """Altitude ou l'air du sol, en montant, commence a condenser."""
    t0 = c.TEMPERATURE_SOL + 273.15
    q = c.HUMIDITE_SOL / 100 * qsat(t0, P0)
    z = np.arange(0, 6000, 5.); T = t0 - G / CP * z
    return z[np.argmax(q > qsat(T, P0 * (T / t0)**(CP / RD)))]


def dessin(s, fichier):
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    masse = s.ql.astype(np.float32).sum((1, 2, 3))
    if not masse.max(): return print("Aucun nuage : augmente l'humidite ou la chaleur du sol.")
    m = int(masse.argmax()); debut = int(np.argmax(masse > 0))
    choix = sorted({debut + (m - debut) // 3, debut + 2 * (m - debut) // 3, m})
    km = [0, s.c.LARGEUR / 1000, 0, s.c.HAUTEUR / 1000]
    fig, ax = plt.subplots(2, len(choix), figsize=(5 * len(choix), 9.4), squeeze=False, layout="constrained")
    ciel = np.linspace(0, 1, len(s.z))[:, None, None]
    ciel = (1 - ciel) * np.array([.72, .83, .93]) + ciel * np.array([.20, .42, .72])
    for a, i in zip(ax.T, choix):
        ql = s.ql[i].astype(np.float32)
        tau = ql * s.rho[:, None, None] * .15 * s.d            # opacite, gouttes de 10 microns
        diff = .12 * tau                                       # la lumiere est surtout diffusee vers l'avant
        cote = np.exp(-(np.cumsum(diff, 2) - diff / 2))        # soleil a gauche
        dessus = np.exp(-(np.cumsum(diff[::-1], 0)[::-1] - diff / 2))
        lum = .75 * cote + .35 * dessus
        opa = 1 - np.exp(-tau)
        reste = np.cumprod(1 - opa, 1); vu = opa * np.concatenate([np.ones_like(opa[:, :1]), reste[:, :-1]], 1)
        L = (vu * lum).sum(1)[..., None]; A = 1 - reste[:, -1][..., None]
        img = ciel * (1 - A) + L * np.array([.95, .88, .78]) + A * np.array([.20, .25, .33])
        a[0].imshow(np.clip(img, 0, 1), origin="lower", extent=km, interpolation="bicubic")
        a[0].set_title(f"{s.temps[i]:.0f} min")
        im = a[1].imshow(ql[:, ql.sum((0, 2)).argmax()], origin="lower", extent=km, cmap="Blues", vmin=0,
                         vmax=float(s.ql.max()))
        a[1].axhline(base_theorique(s.c) / 1000, color="tab:red", ls="--", lw=1, label="base théorique")
        a[1].set_xlabel("km")
    ax[0, 0].set_ylabel("Aperçu, altitude (km)"); ax[1, 0].set_ylabel("Coupe, altitude (km)")
    ax[1, 0].legend(loc="upper left")
    fig.colorbar(im, ax=ax[1], label="eau liquide (g/kg)", shrink=.8)
    fig.savefig(fichier, dpi=110)


def base_simulee(s):
    """Plus basse altitude nuageuse, mediane sur les images ou un vrai nuage existe."""
    b = [s.z[np.argmax((q > .05).sum((1, 2)) >= 3)] - s.d / 2 for q in s.ql if (q > .05).sum() > 50]
    return float(np.median(b)) if b else None


def tests():
    calme = simule(False, RESOLUTION=32, DUREE=20, CHALEUR_SOL=0, EVAPORATION_SOL=0, VENT=0)
    print(f"Air stable sans chauffage : vent max {calme.wmax:.1e} m/s"); assert calme.wmax < .01
    assert calme.ql.max() == 0
    bases = []
    for hum in (50, 60, 70):
        s = simule(False, RESOLUTION=64, HUMIDITE_SOL=hum); b, th = base_simulee(s), base_theorique(s.c)
        print(f"Humidite {hum} % : base {b} m, theorie {th:.0f} m | eau perdue {s.erreur_eau:.1e} "
              f"| divergence {s.div:.1e} | {s.secondes:.0f} s", flush=True)
        assert s.erreur_eau < .01 and s.div < 1e-3
        assert b is not None and abs(b - th) < 300
        bases.append(b)
    assert bases[0] > bases[1] > bases[2]
    print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: sys.exit(tests())
    s = simule()
    print(f"{s.pas} pas, {s.secondes:.0f} s. Base du nuage : {base_simulee(s)} m (theorie : {base_theorique(s.c):.0f} m)")
    np.savez_compressed(os.path.join(ICI, "nuage.npz"), eau_liquide_g_kg=s.ql, minutes=s.temps, taille_cellule_m=s.d,
                        densite_air=s.rho)
    dessin(s, os.path.join(ICI, "nuage.png"))
