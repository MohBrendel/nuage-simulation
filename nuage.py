#!/usr/bin/env python3
"""Simulation d'un nuage : air humide, condensation, chaleur latente, pluie, glace, orage.

  python3 nuage.py          un cumulus -> nuage.png et nuage.npz
  python3 nuage.py orage    un orage : grand nuage, glace, forte pluie, eclairs
  python3 nuage.py --test   verifie la physique
  python3 nuage.py --equilibre   verifie que pluie et evaporation s'equilibrent (plus long)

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
    VENT              = 0,     # m/s   vent venu d'ailleurs, facultatif. A 0, tout le vent nait de la convection
    PLUIE             = 1,     # force de la pluie. 0 = aucune, 1 = normale, 3 = le nuage se vide vite
    SEUIL_PLUIE       = .7,    # g/kg  eau du nuage a partir de laquelle il pleut. Petit = pluie precoce
    INVERSION         = 0,     # degC  couche chaude vers 1500 m qui retient l'air du sol : seules les plus fortes bulles percent
    TROPOPAUSE        = 9500,  # m     couvercle d'air tres stable : etale les orages en enclume
    DUREE             = 60,    # minutes simulees
    INTERVALLE        = 10,    # s     entre deux images gardees : une par image de video
    RESOLUTION        = 96,    # cellules par cote. 64 = brouillon, 96 = normal, 192 = fin
    LARGEUR           = 6400,  # m
    HAUTEUR           = 6000,  # m
    GRAINE            = 1,     # change la forme du nuage, pas la meteo
)
ORAGE = dict(                  # remplace les valeurs ci-dessus avec : python3 nuage.py orage
    HUMIDITE_SOL=65, HUMIDITE_ALTITUDE=60, TEMPERATURE_SOL=28, STABILITE=3.5, RAYON_CHAUD=3000,
    INVERSION=1.5, SEUIL_PLUIE=1, DUREE=80, RESOLUTION=128, LARGEUR=16000, HAUTEUR=12500,
)
# ==================================================================

G, CP, RD, LV, P0, H = 9.81, 1005., 287., 2.5e6, 1e5, 2
CHARGE_PAR_ECLAIR = 3.5e4      # regle pour qu'un orage isole fasse une dizaine d'eclairs par minute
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
    if n % 2: sys.exit("RESOLUTION doit etre paire.")
    nz = 2 * round(c.HAUTEUR / d / 2)
    f32 = lambda a: np.ascontiguousarray(a, np.float32)
    dedans = (slice(H, -H),) * 3
    z = (np.arange(nz) + .5) * d

    # Atmosphere de depart : couche melangee de 1 km, puis air stable et plus sec
    t00 = c.TEMPERATURE_SOL + 273.15
    th0 = t00 + c.STABILITE * 1e-3 * np.maximum(z - 1000, 0) + .015 * np.maximum(z - c.TROPOPAUSE, 0)
    th0 += c.INVERSION * np.clip((z - 1000) / 500, 0, 1)
    ex = 1 - np.cumsum(G * d / (CP * th0)) + .5 * G * d / (CP * th0)
    p, T = P0 * ex**(CP / RD), th0 * ex
    q_sol = c.HUMIDITE_SOL / 100 * qsat(t00, P0)
    f = np.clip((z - 1000) / 500, 0, 1)
    q0 = np.minimum((1 - f) * q_sol + f * np.minimum(q_sol, c.HUMIDITE_ALTITUDE / 100 * qsat(T, p)),
                    .95 * qsat(T, p))
    rho = p / (RD * T)
    rhof = np.concatenate([[rho[0]], .5 * (rho[1:] + rho[:-1]), [rho[-1]]])
    exf, pf, rf, rff, tv0 = map(f32, (ex, p, rho, rhof, th0 * (1 + .61 * q0)))

    u, v, w, th, q, qr, qg, ql, dth = (np.zeros((nz + 2*H, n + 2*H, n + 2*H), np.float32) for _ in range(9))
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
    etat = (u, v, w, th, q, qr, qg)
    lib.pluie.restype = ctypes.c_double
    lib.vitesse.restype = cf

    # L'air perd par rayonnement ce que le sol lui apporte (chaleur + evaporation) : sans cela, pas d'equilibre
    # possible. Refroidissement reparti sur toute la masse d'air, quelques degres par jour.
    bilan = tache.mean() * (c.CHALEUR_SOL + c.EVAPORATION_SOL) / (rho.sum() * d * CP)          # K/s
    froid = f32(np.pad(bilan / ex, H))[:, None, None]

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
    condense = lambda: lib.condense(*dims, *ptr(th, q, ql, dth, pf, exf), cf(t00))
    eponge = np.clip(((np.arange(nz + 2*H) - H) * d / c.HAUTEUR - .8) / .2, 0, 1)[:, None, None].astype(np.float32) / 60
    haut_ep = slice(int(np.argmax(eponge > 0)), None)

    projette()
    eau = lambda: float((rho[:, None, None] * (q[dedans] + qr[dedans] + qg[dedans])).sum(dtype=np.float64) * d**3)
    eau0, apport, tombe = eau(), 0., 0.
    charge, charge_avant = ctypes.c_double(0), 0.
    glaces = []
    pluies, eclairs, cumul, vents = [], [], [], []
    t, pas, debut, images, temps, wmax, annonce = 0., 0, time.time(), [], [], 0., 0
    fin = c.DUREE * 60
    while True:
        if t >= len(images) * c.INTERVALLE - 1e-6:
            condense()
            images.append((ql[dedans] * 1000).astype(np.float16)); temps.append(t / 60)
            demi = lambda a: (a[dedans].reshape(nz // 2, 2, n // 2, 2, n // 2, 2).mean((1, 3, 5)) * 1000).astype(np.float16)
            y = int(ql[dedans].sum((0, 2)).argmax()); vents.append((y, u[dedans][:, y].copy(), w[dedans][:, y].copy()))
            pluies.append(demi(qr)); glaces.append(demi(qg)); cumul.append((apport / c.LARGEUR**2, tombe / c.LARGEUR**2))
            # Les chocs entre gresil et cristaux separent les charges : un eclair a chaque fois qu'il s'en accumule assez
            f = (charge.value - charge_avant) / CHARGE_PAR_ECLAIR * 60 / max(c.INTERVALLE, 1); charge_avant = charge.value
            eclairs.append(f)
            if bavard and t >= annonce - 1e-6:
                annonce += 300
                print(f"{t/60:4.0f} min | montee max {w.max():5.1f} m/s | eau liquide max "
                      f"{ql.max()*1000:4.2f} g/kg | glace {qg.max()*1000:4.1f} g/kg | pluie {tombe/c.LARGEUR**2:5.2f} mm | {f:4.1f} eclairs/min | {time.time()-debut:4.0f} s", flush=True)
        if t >= fin - 1e-6: break
        vit = lib.vitesse(*dims, *ptr(u, v, w))
        dt = min(1. * d / max(vit, 1e-6), 20., len(images) * c.INTERVALLE - t, fin - t)
        for a, b in zip(avant, etat): a[:] = b
        for a0, a1 in ((0, 1), (.75, .25), (1/3, 2/3)):   # Runge-Kutta d'ordre 3
            condense(); lib.bords(*dims, *ptr(ql), 0); lib.bords(*dims, *ptr(dth), 0)
            lib.tend(*dims, cf(d), *ptr(*etat, ql, dth, rf, rff, tv0), cf(t00), *ptr(*der))
            der[3][H, H:-H, H:-H] += dth_sol
            der[4][H, H:-H, H:-H] += dq_sol
            for a, b, e in zip(etat, avant, der):
                lib.melange(*dims, *ptr(a, b, e), cf(a0), cf(a1 * dt))
            if a0 == 1/3: w[haut_ep] *= 1 - np.float32(dt) * eponge[haut_ep]   # amortit les ondes sous le plafond
            projette()
        condense()
        tombe += lib.pluie(*dims, cf(d), cf(dt), *ptr(th, q, ql, dth, qr, qg, exf, pf, rf), cf(t00), cf(c.PLUIE), cf(c.SEUIL_PLUIE * 1e-3), ctypes.byref(charge)) * d**2
        th -= dt * froid
        for a in (th, q, qr, qg): lib.bords(*dims, *ptr(a), 0)
        apport += dt * float(dq_sol.sum(dtype=np.float64)) * rho[0] * d**3
        wmax = max(wmax, float(w.max()))
        if not np.isfinite(vit): sys.exit("Calcul instable : essaie des reglages moins extremes.")
        t += dt; pas += 1
    return SimpleNamespace(ql=np.array(images), temps=np.array(temps), z=z, d=d, rho=rho, c=c, wmax=wmax,
                           w=w[dedans].copy(), pas=pas, secondes=time.time() - debut,
                           T=T, vents=vents, pluie=np.array(pluies), glace=np.array(glaces), eclairs=np.array(eclairs), cumul=np.array(cumul),
                           erreur_eau=abs(eau() - eau0 - apport + tombe) / max(apport, 1e-3 * eau0),
                           div=float(abs(divergence()).max() * d / max(wmax, 1e-6)))


def recentre(ql, fondu=.08):
    """Le domaine est periodique : renvoie une fonction qui met le plus gros nuage au milieu
    et efface les petits pres des bords, pour qu'ils ne soient pas coupes net."""
    n = ql.shape[-1]
    m = int(np.argmax([q.sum(dtype=np.float64) for q in ql]))
    angle = np.exp(2j * np.pi * np.arange(n) / n)
    colonne = ql[m].sum(0, dtype=np.float64)
    decale = [2 * round((n / 2 - np.angle((colonne.sum(a) * angle).sum()) / (2 * np.pi) * n) / 2) for a in (1, 0)]
    f = np.clip(np.minimum(np.arange(n) + .5, n - np.arange(n) - .5) / (fondu * n), 0, 1)
    f = (f * f * (3 - 2 * f)).astype(np.float32)

    def cadre(q):
        s = n // q.shape[-1]         # 2 pour la pluie, gardee en demi-resolution
        return np.roll(q.astype(np.float32), [x // s for x in decale], (1, 2)) * f[s//2::s] * f[s//2::s, None]
    return m, cadre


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
        y, U, W = s.vents[i]; e = max(1, len(s.z) // 18)
        im = a[1].imshow(ql[:, y], origin="lower", extent=km, cmap="Blues", vmin=0,
                         vmax=float(s.ql.max()))
        P = np.repeat(np.repeat(s.pluie[i][:, y // 2].astype(np.float32), 2, 0), 2, 1)
        if P.max() > .1: a[1].contour(np.linspace(0, km[1], P.shape[1]), np.linspace(0, km[3], P.shape[0]), P, [.1, 1], colors="tab:purple", linewidths=.8)
        N = np.repeat(np.repeat(s.glace[i][:, y // 2].astype(np.float32), 2, 0), 2, 1)
        if N.max() > .1: a[1].contour(np.linspace(0, km[1], N.shape[1]), np.linspace(0, km[3], N.shape[0]), N, [.1, 1], colors="tab:cyan", linewidths=.8)
        x = (np.arange(U.shape[1]) + .5) * s.d / 1000
        a[1].quiver(x[e//2::e], s.z[e//2::e] / 1000, U[e//2::e, e//2::e], W[e//2::e, e//2::e], color=".35", scale=180, width=.003)
        a[1].axhline(base_theorique(s.c) / 1000, color="tab:red", ls="--", lw=1, label="base théorique")
        a[1].set_xlabel("km")
    ax[0, 0].set_ylabel("Aperçu, altitude (km)"); ax[1, 0].set_ylabel("Coupe : vent (flèches), pluie (violet), glace (cyan)")
    ax[1, 0].legend(loc="upper left")
    fig.colorbar(im, ax=ax[1], label="nuage : gouttelettes et cristaux (g/kg)", shrink=.8)
    fig.savefig(fichier, dpi=110)


def base_simulee(s):
    """Plus basse altitude nuageuse, mediane sur les images ou un vrai nuage existe."""
    b = [s.z[np.argmax((q > .05).sum((1, 2)) >= 3)] - s.d / 2 for q in s.ql if (q > .05).sum() > 50]
    return float(np.median(b)) if b else None


def tests():
    calme = simule(False, RESOLUTION=32, DUREE=20, CHALEUR_SOL=0, EVAPORATION_SOL=0, VENT=0)
    print(f"Air stable sans chauffage : vent max {calme.wmax:.1e} m/s"); assert calme.wmax < .01
    assert calme.ql.max() == 0
    energie()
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


def energie():
    """Les echanges entre vapeur, nuage, pluie et glace ne doivent ni creer ni detruire d'energie ou d'eau."""
    lib, n, a = charge_c(), 16, np.random.default_rng(0)
    champ = lambda bas, haut: a.uniform(bas, haut, (n + 2*H,) * 3).astype(np.float32)
    lib.pluie.restype = ctypes.c_double
    z = np.arange(n) * 700. + 300; ex = (1 - G * z / (CP * 315)).astype(np.float32); p = (P0 * ex**(CP / RD)).astype(np.float32)
    rho = (p / (RD * ex * 315)).astype(np.float32); th, q = champ(0, 30), champ(.0005, .02)
    q *= np.pad(ex, H, mode="edge")[:, None, None]**9; qr, qg, ql, dth = champ(0, .003), champ(0, .003), champ(0, 0), champ(0, 0)
    E = np.pad(ex, H, mode="edge")[:, None, None].astype(float)
    bilan = lambda: (CP * E * th + LV * q.astype(float) - 3.34e5 * qg, q.astype(float) + qr + qg)
    dims, cf, Q = [ctypes.c_int(n)] * 3, ctypes.c_float, ctypes.c_double(0)
    u = (slice(H, -H),) * 3; e0, m0 = (b[u] for b in bilan())
    for _ in range(50):
        lib.condense(*dims, *ptr(th, q, ql, dth, p, ex), cf(290))
        lib.pluie(*dims, cf(1e12), cf(5), *ptr(th, q, ql, dth, qr, qg, ex, p, rho), cf(290), cf(1), cf(7e-4), ctypes.byref(Q))   # cellules immenses : rien ne tombe
    e1, m1 = (b[u] for b in bilan())
    print(f"Changements d'etat : energie a {abs(e1-e0).max()/CP:.1e} degre pres, eau a {abs(m1-m0).max()*1000:.1e} g/kg pres")
    assert abs(e1 - e0).max() / CP < .02 and abs(m1 - m0).max() < 1e-6


def equilibre():
    """Quatre jours simules : a la longue, il doit pleuvoir autant que le sol evapore."""
    s = simule(False, RESOLUTION=32, DUREE=96 * 60, INTERVALLE=3600, SEUIL_PLUIE=.5)
    for j in range(4):
        entre, sort = s.cumul[24 * j + 24] - s.cumul[24 * j]
        print(f"Jour {j+1} : evapore {entre:.2f} mm, pluie {sort:.2f} mm")
    print(f"Eau perdue par le calcul : {s.erreur_eau:.0e}")
    assert abs(sort / entre - 1) < .3 and s.erreur_eau < .01
    print("Tout est bon.")


if __name__ == "__main__":
    if "--equilibre" in sys.argv: sys.exit(equilibre())
    if "--test" in sys.argv: sys.exit(tests())
    s = simule(**(ORAGE if "orage" in sys.argv else {}))
    print(f"{s.pas} pas, {s.secondes:.0f} s. Base du nuage : {base_simulee(s)} m (theorie : {base_theorique(s.c):.0f} m)")
    print(f"Eau evaporee par le sol : {s.cumul[-1,0]:.2f} mm, pluie tombee : {s.cumul[-1,1]:.2f} mm en moyenne sur le domaine")
    np.savez_compressed(os.path.join(ICI, "nuage.npz"), eau_liquide_g_kg=s.ql, minutes=s.temps, taille_cellule_m=s.d,
                        densite_air=s.rho,
                        pluie_g_kg=s.pluie, glace_g_kg=s.glace, eclairs_par_min=s.eclairs, temperature_K=s.T, cumul_mm=s.cumul)
    dessin(s, os.path.join(ICI, "nuage.png"))
