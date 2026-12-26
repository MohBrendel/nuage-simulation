#!/usr/bin/env python3
"""Simulation d'un nuage : air humide, condensation, chaleur latente, pluie, glace, orage.

  python3 nuage.py          un cumulus -> nuage.png et nuage.npz
  python3 nuage.py orage    un orage : grand nuage, glace, forte pluie, eclairs
  python3 nuage.py foehn    un vent humide franchit une chaine : mur de nuages et pluie d'un cote, air sec et chaud de l'autre
  python3 nuage.py journee  une journee entiere : soleil qui tourne, brises de pente, nuages d'apres-midi, nuit
  python3 nuage.py --test   verifie la physique
  python3 nuage.py --equilibre   verifie que pluie et evaporation s'equilibrent (plus long)

Besoin de : gcc, et des modules Python numpy, scipy, matplotlib.
"""
import ctypes, json, os, subprocess, sys, time
from types import SimpleNamespace
import numpy as np
import carte

# ============================ REGLAGES ============================
REGLAGES = dict(
    HUMIDITE_SOL      = 60,    # %     plus humide = base du nuage plus basse
    HUMIDITE_ALTITUDE = 50,    # %     air sec = bords grignotes, nuage plus petit
    ASSECHE           = 0,     # 1 : l'air s'asseche peu a peu jusqu'a la tropopause, ou il n'a plus que HUMIDITE_ALTITUDE (Weisman et Klemp 1982). 0 : HUMIDITE_ALTITUDE des 1500 m
    TEMPERATURE_SOL   = 25,    # degC
    CHALEUR_SOL       = 400,   # W/m2  au centre de la zone chaude (soleil fort : 300 a 500)
    EVAPORATION_SOL   = 200,   # W/m2  humidite apportee par le sol
    RAYON_CHAUD       = 1000,  # m     taille de la zone chaude
    STABILITE         = 4.5,   # K/km  petit (3.5) = tour, augmente alors HAUTEUR ; grand (6) = nuage ecrase
    RELIEF            = 700,   # m     hauteur de la montagne au centre. 0 = plaine
    CHAINE            = 0,     # 1 : chaine de montagnes en travers du vent, au lieu d'un massif isole
    VENT              = 0,     # m/s   vent venu d'ailleurs (de gauche a droite) au-dessus de 1000 m. A 0, tout le vent nait de la convection
    CISAILLEMENT      = 0,     # m/s   ecart de vent entre le sol et 6 km. Au-dela de 20, un orage peut se mettre a tourner
    VENT_TOURNE       = 0,     # 0 a 1,5 : le vent change aussi de direction pres du sol. 1 : supercellule
    TOURNANT          = 2000,  # m     hauteur sur laquelle le vent tourne. Pres du sol (800), l'air qui entre dans l'orage tourne deja : c'est ce qui separe les orages a tornade des autres (Coffer et Parker 2017)
    MER               = None,  # degC  temperature de la mer. None : terre ferme. 26 et plus nourrit un cyclone
    PERTURBATION      = 0,     # m/s   large tourbillon deja present au depart. Un cyclone ne nait pas de rien, une tornade non plus
    TOURBILLON        = 100,   # km    rayon de ce tourbillon, avant reduction. 100 pour un cyclone, 2 sous un orage qui tourne
    ECHELLE           = 1,     # cyclone reduit : distances et durees divisees par ce nombre, rotation de la Terre et echanges avec la mer multiplies d'autant
    BULLE             = 0,     # degC  masse d'air plus chaude au centre, qui declenche l'orage
    PLUIE             = 1,     # force de la pluie. 0 = aucune, 1 = normale, 3 = le nuage se vide vite
    SEUIL_PLUIE       = .7,    # g/kg  eau du nuage a partir de laquelle il pleut. Petit = pluie precoce
    COUCHE_BRASSEE    = 1000,  # m     epaisseur d'air melange par le soleil au-dessus du sol. Petit = nuit, hiver
    INVERSION         = 0,     # degC  couche chaude vers 1500 m qui retient l'air du sol : seules les plus fortes bulles percent
    TROPOPAUSE        = 9500,  # m     couvercle d'air tres stable : etale les orages en enclume
    HEURE             = None,  # heure solaire de depart (6.5 = 6 h 30). None : soleil fixe, chauffage constant ci-dessus
    LATITUDE          = 45,    # degres
    JOUR              = 172,   # jour de l'annee. 172 = 21 juin, 355 = 21 decembre
    DUREE             = 60,    # minutes simulees
    INTERVALLE        = 10,    # s     entre deux images gardees : une par image de video
    RESOLUTION        = 96,    # cellules par cote. multiple de 16 : 64 = brouillon, 96 = normal, 192 = fin
    LARGEUR           = 6400,  # m
    ETIRE             = 0,     #       mailles plus larges vers les bords, pour Unreal seulement : 0 toutes egales, 4 quatre fois plus larges au bord
    ETIRE_Z           = 0,     #       couches plus epaisses vers le haut, pour Unreal seulement : 0 toutes egales, 3 dix fois plus epaisses au plafond
    CREUX             = 0,     #       1 : la baisse de pression du vent compte dans la condensation (entonnoir des tornades). Carte graphique seulement
    FREIN             = .02,   #       coefficient de frottement au sol. Carte graphique seulement
    HAUTEUR           = 6000,  # m
    SONDAGE           = None,  #       air de depart, pour Unreal seulement : liste de (altitude m, temperature potentielle K, eau totale g/kg, vent m/s). Le premier point est le plancher du domaine
    RAYONNEMENT       = (0, 0),# W/m2  perdus par le sommet des nuages, gagnes par leur base. Carte graphique seulement
    SOULEVEMENT       = 0,     # m/s   lente montee de toute la couche (front, depression) : elle refroidit l'air. Avec SONDAGE seulement
    RAPPEL            = 0,     # h     duree en laquelle l'air des environs renouvelle la couche. 0 : jamais. Carte graphique seulement
    CARTE             = 1,     # 1 : calcul sur la carte graphique si elle le permet, sinon processeur. 0 : toujours le processeur
    GRAINE            = 1,     # change la forme du nuage, pas la meteo
)
ORAGE = dict(                  # remplace les valeurs ci-dessus avec : python3 nuage.py orage
    HUMIDITE_SOL=65, HUMIDITE_ALTITUDE=60, TEMPERATURE_SOL=28, STABILITE=3.5, RAYON_CHAUD=3000,
    INVERSION=1.5, RELIEF=1500, SEUIL_PLUIE=1, DUREE=90, RESOLUTION=128, LARGEUR=16000, HAUTEUR=12500,
)
FOEHN = dict(                  # python3 nuage.py foehn
    HUMIDITE_SOL=85, HUMIDITE_ALTITUDE=70, TEMPERATURE_SOL=14, CHALEUR_SOL=40, EVAPORATION_SOL=40, RAYON_CHAUD=1e7, STABILITE=4, COUCHE_BRASSEE=200,
    RELIEF=2000, CHAINE=1, VENT=22, SEUIL_PLUIE=.3, DUREE=90, INTERVALLE=15, RESOLUTION=128, LARGEUR=24000, HAUTEUR=10000,
)
JOURNEE = dict(                # python3 nuage.py journee. CHALEUR_SOL et EVAPORATION_SOL sont alors calcules, pas imposes
    HEURE=5, DUREE=24 * 60, INTERVALLE=120, HUMIDITE_SOL=75, HUMIDITE_ALTITUDE=50, TEMPERATURE_SOL=16, STABILITE=4, COUCHE_BRASSEE=200, SEUIL_PLUIE=.5,
    RELIEF=1500, RESOLUTION=96, LARGEUR=16000, HAUTEUR=10000,
)
SUPERCELLULE = dict(           # python3 nuage.py supercellule. Une tornade peut y naitre, rien ne l'impose. Conditions de Weisman et Klemp 1982, vent de Toy 2012
    TEMPERATURE_SOL=28, HUMIDITE_SOL=70, HUMIDITE_ALTITUDE=55, STABILITE=3.6, COUCHE_BRASSEE=1000, TROPOPAUSE=12000, CHALEUR_SOL=0, EVAPORATION_SOL=0, RELIEF=0,
    CISAILLEMENT=31, VENT_TOURNE=1, BULLE=2, SEUIL_PLUIE=1, DUREE=120, INTERVALLE=30, RESOLUTION=160, LARGEUR=32000, HAUTEUR=16000,
)
TORNADE = dict(                # python3 nuage.py tornade. On regarde de pres sous un orage qui tourne : seuls l'air instable et cette large rotation sont donnes, le tourbillon se resserre seul
    TEMPERATURE_SOL=28, HUMIDITE_SOL=80, HUMIDITE_ALTITUDE=80, STABILITE=3.5, COUCHE_BRASSEE=1000, CHALEUR_SOL=300, EVAPORATION_SOL=150, RAYON_CHAUD=1500, RELIEF=0,
    PERTURBATION=12, TOURBILLON=1.5, BULLE=2, SEUIL_PLUIE=2, DUREE=25, INTERVALLE=5, RESOLUTION=128, LARGEUR=9600, HAUTEUR=9600,
)
CYCLONE = dict(                # python3 nuage.py cyclone. Il se forme, ou non, selon la mer, la latitude et le cisaillement
    TEMPERATURE_SOL=27, HUMIDITE_SOL=82, HUMIDITE_ALTITUDE=65, STABILITE=3.9, COUCHE_BRASSEE=500, TROPOPAUSE=14500, CHALEUR_SOL=0, EVAPORATION_SOL=0, RELIEF=0,
    MER=30, LATITUDE=20, PERTURBATION=20, TOURBILLON=150, ECHELLE=10, SEUIL_PLUIE=.7, DUREE=6 * 60, INTERVALLE=120, RESOLUTION=128, LARGEUR=80000, HAUTEUR=16000,
)
# ==================================================================

G, CP, RD, LV, P0, H = 9.81, 1005., 287., 2.5e6, 1e5, 2
CHARGE_PAR_ECLAIR = 3.5e4      # regle pour qu'un orage isole fasse une dizaine d'eclairs par minute
ICI = os.path.dirname(os.path.abspath(__file__))
FP = ctypes.POINTER(ctypes.c_float)


def options():
    """Reglages donnes sur la ligne de commande : --reglages '{"VENT": 5}'. """
    return json.loads(sys.argv[sys.argv.index("--reglages") + 1]) if "--reglages" in sys.argv else {}


def charge_c(nom="nuage"):
    src, so = os.path.join(ICI, nom + ".c"), os.path.join(ICI, f"lib{nom}.so")
    if not os.path.exists(so) or os.path.getmtime(so) < max(os.path.getmtime(f) for f in (src, os.path.join(ICI, "simd.h"))):
        subprocess.run(["gcc", "-O3", "-march=native", "-ffast-math", "-fopenmp", "-shared", "-fPIC",
                        src, "-o", so, "-lm"], check=True)
    return ctypes.CDLL(so)


def ptr(*tableaux):
    return [a.ctypes.data_as(FP) for a in tableaux]


def qsat(T, p):
    e = 610.94 * np.exp(17.625 * (T - 273.15) / (T - 30.11))
    return .622 * e / (p - .378 * e)


def montagnes(c, n=1024):
    """Carte des altitudes sur 4 fois la largeur du domaine : un massif au centre, une plaine et des lacs autour (le domaine
    se repete, ses bords doivent se raccorder), puis des chaines au loin. Sculptee par l'erosion."""
    if not c.RELIEF: return np.zeros((n, n), np.float32)
    alea = np.random.default_rng(c.GRAINE + 100); k = np.fft.fftfreq(n) * n; r = np.hypot(k[:, None], k[:n//2 + 1])
    def champ(bas, pente):
        a = np.fft.irfft2(np.fft.rfft2(alea.standard_normal((n, n))) * np.where(r >= bas, np.maximum(r, 1)**-pente, 0), (n, n)); return a / a.std()
    x = (np.arange(n) + .5) / n * 4 - 2; loin = np.hypot(x, x[:, None])                      # en largeurs de domaine
    doux = lambda a, b, v: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))
    massif = 1 - doux(.05, .42, loin + .05 * champ(3, 2.2)); chaines = .8 * doux(1.35, 1.75, loin + .08 * champ(2, 2.2))
    crete = lambda bas: (1 - np.minimum(abs(champ(bas, 3.3)) * .55, 1))**1.4                  # lignes de crete, de plus en plus fines
    g, m, f = crete(5), crete(13), crete(30)
    motif = .12 + g * (.5 + .28 * m + .22 * m * f)
    if c.CHAINE:                                                                            # crete continue, lisse aux bords du domaine pour se raccorder
        lx, ly = x[None, :], abs(x[:, None]); massif = np.maximum(1 - doux(.02, .22, abs(lx)), 0) * (1 - doux(1.0, 1.5, ly))
        motif = .62 + .75 * (motif - .4) * doux(.0, .12, abs(ly - .5))                      # cols hauts : l'air doit passer par-dessus
    h = (massif + chaines) * motif + .035 * (champ(3, 2.4) + .35) * (1 - massif)
    maille = 4 * c.LARGEUR / n; h = np.ascontiguousarray(h * c.RELIEF / maille, np.float32)
    charge_c().erosion(n, *ptr(h), 400000, ctypes.c_uint(c.GRAINE))
    h *= maille; coeur = h[loin < .45]; h *= np.where(h > 0, 1 + (c.RELIEF / coeur.max() - 1) * np.minimum(massif * 2, 1), 1)
    return h.astype(np.float32)


def position_soleil(heure, latitude, jour):
    """Hauteur (degres), azimut (degres depuis le nord, vers l'est) et direction du soleil. x : est, y : nord."""
    d = np.radians(23.44) * np.sin(2 * np.pi * (284 + jour) / 365); l = np.radians(latitude); a = np.radians(15 * (heure - 12))
    est, nord, haut = -np.cos(d) * np.sin(a), np.sin(d) * np.cos(l) - np.cos(d) * np.sin(l) * np.cos(a), np.sin(l) * np.sin(d) + np.cos(l) * np.cos(d) * np.cos(a)
    return np.degrees(np.arcsin(haut)), np.degrees(np.arctan2(est, nord)) % 360, np.array([est, nord, haut])


def vent_de_base(c, z):
    """Vent a chaque altitude, vu depuis l'orage qui se deplace (sinon il sortirait du domaine), et vitesse de ce point de vue. Cisaillement en quart de cercle de Toy 2012."""
    a = c.CISAILLEMENT / 31; bas = np.minimum(z, c.TOURNANT) * np.pi / 2 / c.TOURNANT
    u = a * (-8 * np.cos(bas) + 22 * np.clip((z - 2000) / 4000, 0, 1)); v = a * 8 * np.sin(bas) * c.VENT_TOURNE; F = np.zeros(2, np.float32)
    if a and c.MER is None and not c.RELIEF:                                                                 # l'orage suit le vent moyen, un peu a droite du cisaillement (Bunkers 2000)
        m = z < 6000; mu, mv = u[m].mean(), v[m].mean(); du, dv = np.interp(6000, z, u) - u[0], np.interp(6000, z, v) - v[0]; l = np.hypot(du, dv); F[:] = mu + 7.5 * min(a, 1) * dv / l, mv - 7.5 * min(a, 1) * du / l; u -= F[0]; v -= F[1]
    elif a: u -= u[0]
    return np.ascontiguousarray(u + c.VENT * np.clip(z / 1000, .2, 1), np.float32), np.ascontiguousarray(v, np.float32), F


def axe_tourbillon(u, v, d, hauteurs, z):
    """Suit le tourbillon le plus fort depuis le sol vers le haut. Rend, a chaque hauteur : x, y (en mailles) et sa circulation / 2 pi (m2/s)."""
    from scipy.ndimage import uniform_filter
    s, avant = [], None
    for h in hauteurs:
        k = int(np.argmin(abs(z - h))) + H; a, b = u[k, H:-H, H:-H], v[k, H:-H, H:-H]
        r = np.gradient(b, d, axis=1) - np.gradient(a, d, axis=0); m = uniform_filter(r, 3, mode="constant")
        y, x = np.ogrid[:len(r), :len(r)]
        if avant: m = np.where((x - avant[1])**2 + (y - avant[0])**2 < 9, m, -1)
        avant = np.unravel_index(m.argmax(), m.shape); p = np.maximum(m, 0) * ((x - avant[1])**2 + (y - avant[0])**2 < 6)      # centre de gravite : moins saccade que la maille la plus forte
        s.append(((p * x).sum() / max(p.sum(), 1e-9) + .5, (p * y).sum() / max(p.sum(), 1e-9) + .5, max(float(r[(x - avant[1])**2 + (y - avant[0])**2 < 6.5].sum()) * d * d / 6.283, 0)))
    return np.array(s, np.float32)


def simule(bavard=True, **modifs):
    from scipy import fft
    c = SimpleNamespace(**{**REGLAGES, **modifs})
    lib = charge_c()
    n = c.RESOLUTION; mailles = carte.largeurs(n, c.ETIRE); d = c.LARGEUR / mailles.sum(); x = (np.cumsum(mailles) - .5 * mailles) * d - c.LARGEUR / 2      # d : au centre, et a la verticale
    if n % 16: sys.exit("RESOLUTION doit etre un multiple de 16.")
    nz = 4 * round(c.HAUTEUR / d / (np.sinh(c.ETIRE_Z) / c.ETIRE_Z if c.ETIRE_Z else 1) / 4); dz = carte.couches(nz, c.ETIRE_Z) * d
    f32 = lambda a: np.ascontiguousarray(a, np.float32)
    dedans = (slice(H, -H),) * 3
    z = np.cumsum(dz) - .5 * dz

    # Atmosphere de depart : couche melangee de 1 km, puis air stable et plus sec
    t00 = c.TEMPERATURE_SOL + 273.15
    th0 = t00 + c.STABILITE * 1e-3 * np.maximum(z - c.COUCHE_BRASSEE, 0) + .015 * np.maximum(z - c.TROPOPAUSE, 0)
    th0 += c.INVERSION * np.clip((z - 1000) / 500, 0, 1)
    ex = 1 - np.cumsum(G * dz / (CP * th0)) + .5 * G * dz / (CP * th0)
    p, T = P0 * ex**(CP / RD), th0 * ex
    q_sol = c.HUMIDITE_SOL / 100 * qsat(t00, P0)
    f = np.clip((z - c.COUCHE_BRASSEE) / 500, 0, 1)
    liq = np.clip((T - 238.15) / 30, 0, 1); eg = 611.21 * np.exp(22.587 * (T - 273.15) / (T + .7))     # sature plus tot sur la glace
    q_max = liq * qsat(T, p) + (1 - liq) * np.minimum(.622 * eg / (p - .378 * eg), qsat(T, p))
    haut = 1 - (1 - c.HUMIDITE_ALTITUDE / 100) * (np.minimum(z / c.TROPOPAUSE, 1)**1.25 if c.ASSECHE else 1)
    q0 = np.minimum((1 - f) * q_sol + f * np.minimum(q_sol, haut * qsat(T, p)),
                    np.where(T < 268, .8, .95) * q_max)
    if c.SONDAGE:                                                                           # la temperature transportee est celle d'avant condensation : c'est elle que donnent les etudes
        a = np.array(c.SONDAGE, float); t00 = a[0, 1]; th0, q0, u_ = (np.interp(z + a[0, 0], a[:, 0], a[:, m]) for m in (1, 2, 3)); q0 *= 1e-3
        ex = (1 - 2.25577e-5 * a[0, 0])**(5.2559 * RD / CP) - np.cumsum(G * dz / (CP * th0)) + .5 * G * dz / (CP * th0); p, T = P0 * ex**(CP / RD), th0 * ex
    rho = p / (RD * T)
    rhof = np.concatenate([[rho[0]], .5 * (rho[1:] + rho[:-1]), [rho[-1]]])
    exf, pf, rf, rff, tv0 = map(f32, (ex, p, rho, rhof, th0 * (1 + .61 * q0)))

    u, v, w, th, q, qr, qg, ql, dth = (np.zeros((nz + 2*H, n + 2*H, n + 2*H), np.float32) for _ in range(9))
    alea = np.random.default_rng(c.GRAINE)
    u0, v0, F = vent_de_base(c, z); lieu = None; u0 = f32(u_) if c.SONDAGE else u0; u[dedans], v[dedans] = u0[:, None, None], v0[:, None, None]
    th[dedans] = (th0 - t00)[:, None, None]
    q[dedans] = q0[:, None, None]
    if c.SONDAGE: th[dedans] += .1 * alea.uniform(-1, 1, (nz, n, n))
    elif c.CHALEUR_SOL:
        th[dedans] += .1 * alea.uniform(-1, 1, (nz, n, n)) * (z < 800)[:, None, None]

    X, Y = np.meshgrid(x, x)
    if c.BULLE:                                                                             # large de 10 km, centree a 1,4 km
        th[dedans] += c.BULLE * np.cos(np.pi / 2 * np.minimum(np.sqrt((X**2 + Y**2) / 1e8 * 4 + ((z[:, None, None] - 1400) / 1400)**2), 1))**2
    if c.PERTURBATION:                                                                      # vent maximal a TOURBILLON km du centre, 
        rayon = c.TOURBILLON * 1e3 / c.ECHELLE
        haut = np.cos(np.pi / 2 * np.clip(z / 13000, 0, 1)) if c.MER is not None else np.interp(z, [0, 3000, 10000], [.4, 1, 0])      # sous un orage, la rotation est plus forte a 3 km qu'au sol
        for a, champ, signe in ((Y, u, -1), (X, v, 1)):
            e = np.hypot(X - (mailles * d / 2 if champ is u else 0), Y - (mailles[:, None] * d / 2 if champ is v else 0)) / rayon
            champ[dedans] += (signe * c.PERTURBATION * a / rayon * np.exp(.5 * (1 - e**2)) * haut[:, None, None]).astype(np.float32)
        th[dedans] += .3 * alea.uniform(-1, 1, (nz, n, n)).astype(np.float32) * (z < 1500)[:, None, None]
    coriolis = 2 * 7.292e-5 * np.sin(np.radians(c.LATITUDE)) * c.ECHELLE if c.MER is not None else 0.

    # Sol : zone chaude au centre, 30 % de cette chaleur ailleurs
    tache = .3 + .7 * np.exp(-(x**2 + x[:, None]**2) / c.RAYON_CHAUD**2)
    chaleur, vapeur = f32(c.CHALEUR_SOL * tache), f32(c.EVAPORATION_SOL * tache / LV)
    # Relief vu par l'air : en escalier, une marche par cellule
    relief = montagnes(c); m = len(relief); i = (m * 3 // 8 + (np.arange(n) + .5) * m / 4 / n).astype(int); w4 = max(1, m // 4 // n)
    lisse = sum(np.roll(relief, (a, b), (0, 1)) for a in range(-(w4 // 2), w4 - w4 // 2) for b in range(-(w4 // 2), w4 - w4 // 2)) / w4**2
    sol = np.ascontiguousarray(np.clip(np.round(lisse[np.ix_(i, i)] / d), 0, nz - 8), np.int32); ksol = int(sol.max())
    # Journee : le sol a sa propre temperature, et les pentes recoivent le soleil selon leur orientation
    jour = c.HEURE is not None
    if jour:
        pente = [np.gradient(lisse, 4 * c.LARGEUR / m)[a][np.ix_(i, i)] for a in (1, 0)]; norme = np.sqrt(1 + pente[0]**2 + pente[1]**2)
        eau_libre = relief[np.ix_(i, i)] < 0; mouille = f32(np.where(eau_libre, 1, np.clip(.45 - .9 * (norme - 1) * 4, .12, .45)))
        capacite = f32(np.where(eau_libre, 1e9, 1.3e5)); Ts = f32(np.full((n, n), t00 - .5) + np.where(eau_libre, 2.5, 0) - .0065 * np.maximum(sol * d, 0) * ~eau_libre)
        profond = Ts.copy(); montee_x, montee_y = (f32(a / np.maximum(np.hypot(*pente), 1e-6)) for a in pente); versant = np.hypot(*pente) > .12
        petit = np.ascontiguousarray(relief[::m // 256, ::m // 256], np.float32); ombre = np.empty_like(petit); brises, quand = [], -1e9; vers_petit = i * 256 // m
    tempete = c.CISAILLEMENT or c.PERTURBATION or c.MER is not None; plaine = np.full((n, n), .15, np.float32)
    psol = sol.ctypes.data_as(ctypes.POINTER(ctypes.c_int)); lib.fuite.restype = ctypes.c_float

    dims = [ctypes.c_int(m) for m in (n, n, nz)]
    cf = ctypes.c_float
    etat = [u, v, w, th, q, qr, qg]
    A, B = ([np.zeros_like(u) for _ in etat] for _ in range(2))       # etapes intermediaires : on echange les roles, on ne copie jamais
    liste = lambda t: (FP * 7)(*ptr(*t))
    lib.pluie.restype = ctypes.c_double
    lib.vitesse.restype = cf

    # L'air perd par rayonnement ce que le sol lui apporte (chaleur + evaporation) : sans cela, pas d'equilibre
    # possible. Refroidissement reparti sur toute la masse d'air, quelques degres par jour.
    bilan = 1.7 / 86400 if jour else tache.mean() * (c.CHALEUR_SOL + c.EVAPORATION_SOL) / ((rho * dz).sum() * CP)          # K/s
    if c.MER is not None: bilan = 1.7 / 86400 * c.ECHELLE * np.clip((c.TROPOPAUSE - z) / 2000, 0, 1)          # l'air des tropiques rayonne vers l'espace
    if c.SONDAGE: bilan = c.SOULEVEMENT * G / CP
    froid = f32(bilan / ex)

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

    def divergence(etat):
        lib.divergence(*dims, cf(d), *ptr(*etat[:3], rf, rff, div))
        return div

    presse, pas_p = [None], 1.
    def projette(etat):
        """Retire la partie du vent qui comprimerait l'air."""
        if ksol: lib.masque(*dims[:2], psol, ksol, *ptr(*etat[:3]))
        for m in range(3): lib.bords(*dims, *ptr(etat[m]), m == 2)
        s = fft.rfft2(divergence(etat), workers=-1, overwrite_x=True)
        lib.tridiag(2 * (n // 2 + 1), n, nz, *ptr(s, den, cp, bas))
        phi = fft.irfft2(s, (n, n), workers=-1, overwrite_x=True); presse[0] = phi
        lib.corrige(*dims, cf(d), *ptr(phi, *etat[:3]))
        for m, a in enumerate(etat): lib.bords(*dims, *ptr(a), m == 2)

    condense = lambda e: lib.condense(*dims, *ptr(e[3], e[4], ql, dth, pf, exf), cf(t00))
    eponge = f32(np.clip(((np.cumsum(dz) - dz) / c.HAUTEUR - .8) / .2, 0, 1) / 60)      # amortit les ondes sous le plafond

    if not c.ETIRE: projette(etat)      # sinon la carte s'en charge au premier pas, avec ses mailles inegales
    eau = lambda: float((rho[:, None, None] * sum(a[dedans].astype(np.float64) for a in etat[4:])).sum() * d**3)
    ctx = carte.contexte() if c.CARTE else None
    if ctx and (c.CARTE == 2 or not any(m in ctx.info["GL_RENDERER"] for m in ("llvmpipe", "softpipe"))):         # une carte simulee par le processeur serait plus lente que nuage.c
        nul = np.zeros((n, n), np.float32)
        gpu = carte.Carte(ctx, etat, (rf, rff, tv0, exf, pf, froid, eponge, u0, v0, th0 - t00, q0), (chaleur, vapeur, mouille, Ts, profond, capacite, nul) if jour else (chaleur, vapeur, plaine, nul, nul, nul + 1, nul), sol, nz, n, H,
                          mer=c.MER is not None, etire=c.ETIRE, etire_z=c.ETIRE_Z, pression=c.CREUX, frein=c.FREIN, rayon=tuple(map(float, c.RAYONNEMENT)), rappel=1 / (3600 * c.RAPPEL) if c.RAPPEL else 0., chauffe=1., dx=d, t00=t00, force=c.PLUIE, seuil=c.SEUIL_PLUIE * 1e-3, echelle=c.ECHELLE, Tmer=0. if c.MER is None else c.MER + 273.15, diffus=0.)
        if bavard: print("Calcul sur la carte graphique :", ctx.info["GL_RENDERER"], flush=True)
    else: gpu = None
    if c.ETIRE or c.SONDAGE: sys.exit("ETIRE et SONDAGE ne servent que pour Unreal : unreal/exporte.py.")
    eau0, apport, tombe, neuf = eau(), 0., 0., 0.; lib.renouvelle.restype = ctypes.c_double
    charge, charge_avant = ctypes.c_double(0), 0.
    # Champs gardes pour la visite : nuage, pluie et glace (moitie de resolution), vent (quart)
    nb = int(c.DUREE * 60 / c.INTERVALLE + 1e-6) + 1
    images = np.zeros((nb, nz, n, n), np.float16)
    pluies, glaces = (np.zeros((nb, nz // 2, n // 2, n // 2), np.float16) for _ in range(2))
    vent = np.zeros((nb, 3, nz // 4, n // 4, n // 4), np.float16); humide = np.zeros((nb, nz // 4, n // 4, n // 4), np.float16)
    garde = lambda a, m, f, s: lib.garde(*dims, m, cf(f), *ptr(a), s.ctypes.data_as(ctypes.POINTER(ctypes.c_ushort)))
    def suit(tranche):
        """Suit l'ascendance qui tourne le plus, pour qu'elle reste au milieu. Rend le changement de vitesse du point de vue."""
        nonlocal lieu
        a, b, e = tranche; ou = lieu[0] if lieu else (0, 0); poids = (np.maximum(e, 0) * np.maximum(np.gradient(b, axis=1) - np.gradient(a, axis=0), 0))**2 * np.exp(-(np.hypot(X - ou[0], Y - ou[1]) / 5000)**2 / 2); m = poids.sum()
        ici = (np.array([(X * poids).sum(), (Y * poids).sum()]) / m if m > 0 else np.zeros(2)) if t > 600 else np.zeros(2); duree = max(t - (lieu[1] if lieu else -1), 1)
        vite = (ici - lieu[0]) / duree if lieu else np.zeros(2); lieu = ici, t
        dF = np.clip(duree * (ici / 400**2 + 2 * np.clip(vite, -15, 15) / 400), -.03 * duree, .03 * duree).astype(np.float32); F[:] += dF; u0[:] -= dF[0]; v0[:] -= dF[1]
        return dF

    eclairs, cumul, vents, resume, suivi, axes, bases = [], [], [], [], [], [], []
    t, pas, debut, temps, wmax, annonce = 0., 0, time.time(), [], 0., 0
    fin = c.DUREE * 60
    while True:
        if t >= len(temps) * c.INTERVALLE - 1e-6:
            if gpu:
                presse[0] = gpu.lit(etat, ql, dth); tombe, charge.value, neuf, recu = gpu.comptes() * d**2; wmax = max(wmax, float(etat[2].max())); apport = recu if jour or c.MER is not None else t * float(vapeur.sum(dtype=np.float64)) * d**2
                if jour: Ts[:] = np.frombuffer(gpu.surf.read(), np.float32).reshape(7, n, n)[3]
            else: condense(etat)
            u, v, w, th, q, qr, qg = etat
            m = len(temps); temps.append(t / 60)
            if not np.isfinite(w.sum(dtype=np.float64)): sys.exit("Calcul instable : essaie des reglages moins extremes.")
            resume.append((float(ql[dedans].sum(dtype=np.float32)) * 1000, float(ql.max()) * 1000))         # masse et maximum du nuage
            # Au coeur d'un tourbillon la pression chute : l'air s'y detend, refroidit, et se condense plus bas. C'est l'entonnoir d'une tornade.
            K = min(nz, int(3000 / d)); dp = (presse[0][:K] - presse[0][:K].mean((1, 2), keepdims=True)) * rho[:K, None, None] / pas_p; g = (slice(H, H + K), *dedans[1:])
            if tempete:
                P = p[:K, None, None] + dp; T_ = (th[g] + dth[g] + t00) * ex[:K, None, None] * (1 + RD / CP * dp / P); s = qsat(T_, P); ql[g] += np.maximum(q[g] - ql[g] - s, 0) / (1 + LV**2 * s / (CP * 461.5 * T_**2)) * (dp < -50)
            uc, vc = .5 * (u[H, H:-H, H:-H] + u[H, H:-H, H+1:n+H+1]), .5 * (v[H, H:-H, H:-H] + v[H, H+1:n+H+1, H:-H]); tourb = (v[H, H:-H, H:-H] - v[H, H:-H, H-1:-H-1] - u[H, H:-H, H:-H] + u[H, H-1:-H-1, H:-H]) / d
            suivi.append((float(np.hypot(uc + F[0], vc + F[1]).max()), float(dp[0].min()) / 100, float(tourb.max()), *(((c_ + .5) * d - c.LARGEUR / 2) for c_ in np.unravel_index(dp[0].argmin(), (n, n))[::-1]), *F))
            if tempete and c.MER is None:
                axes.append(axe_tourbillon(u, v, d, np.arange(12) * 150., z) * [d, d, 1] - [c.LARGEUR / 2, c.LARGEUR / 2, 0])
                a = float(np.median(q[H, H:-H, H:-H])) * 1e5 / .622 / 610.94; a = np.log(a); bases.append(max(125 * (float(np.median(th[H, H:-H, H:-H])) + t00 - 273.15 - 243.04 * a / (17.625 - a)), 100))      # base des nuages : 125 m par degre d'ecart avec le point de rosee
            # et ou se trouve le creux de pression
            garde(ql, 1, 1000, images[m]); garde(qr, 2, 1000, pluies[m]); garde(qg, 2, 1000, glaces[m])
            for a in range(3): garde(etat[a], 4, 1, vent[m, a])
            lib.humidite(*dims, *ptr(th, q, ql, dth, pf, exf), cf(t00), *ptr(B[0])); garde(B[0], 4, 1, humide[m])     # B : tampon libre entre deux pas
            y = int(images[m].sum((0, 2), dtype=np.float32).argmax()); vents.append((y, u[dedans][:, y].copy(), w[dedans][:, y].copy()))
            cumul.append((apport / c.LARGEUR**2, tombe / c.LARGEUR**2))
            # Les chocs entre gresil et cristaux separent les charges : un eclair a chaque fois qu'il s'en accumule assez
            f = (charge.value - charge_avant) / CHARGE_PAR_ECLAIR * 60 / max(c.INTERVALLE, 1); charge_avant = charge.value
            eclairs.append(f)
            if jour:                                                                    # vent le long de la pente, au ras du sol : positif quand il monte
                x, y = np.meshgrid(np.arange(n), np.arange(n)); a = .5 * ((etat[0][sol + H, y + H, x + H] + etat[0][sol + H, y + H, x + H + 1]) * montee_x + (etat[1][sol + H, y + H, x + H] + etat[1][sol + H, y + H + 1, x + H]) * montee_y)[versant]
                moyen = lambda a: float(a.mean()) if a.size else 0.; ecart = moyen((Ts - ((etat[3] + dth)[sol + H, y + H, x + H] + t00) * ex[sol])[versant]); brises.append((c.HEURE + t / 3600, moyen(a), moyen(Ts[~eau_libre] - 273.15), (moyen((etat[3] + dth)[sol + H, y + H, x + H][~versant]) + t00) * ex[0] - 273.15, ecart))
            if bavard and t >= annonce - 1e-6:
                annonce += 300
                print(f"{t/60:4.0f} min | montee max {w.max():5.1f} m/s | eau liquide max "
                      f"{ql.max()*1000:4.2f} g/kg | glace {qg.max()*1000:4.1f} g/kg | pluie {tombe/c.LARGEUR**2:5.2f} mm | {f:4.1f} eclairs/min | au sol : vent {suivi[-1][0]:3.0f} m/s, pression {suivi[-1][1]:+5.1f} hPa, rotation {suivi[-1][2]:.3f} /s | {time.time()-debut:4.0f} s", flush=True)
        if t >= fin - 1e-6: break
        vit = gpu.vitesse() if gpu else lib.vitesse(*dims, *ptr(*etat[:3]))
        if jour:
            if t - quand >= 300:                                                        # soleil et ombres des montagnes, toutes les 5 minutes
                quand = t; haut, _, s = position_soleil(c.HEURE + t / 3600, c.LATITUDE, c.JOUR); direct = np.zeros((n, n), np.float32); diffus = 0.
                if haut > 0:
                    lib.ombre_relief(ctypes.c_int(256), cf(4 * c.LARGEUR / 256), *ptr(petit, f32(s), ombre))
                    masse_air = 1 / (s[2] + .15 * (haut + 3.885)**-1.253); fort = 1361 * .7**(masse_air**.678)
                    direct = f32(fort * np.maximum(s[2] - s[0] * pente[0] - s[1] * pente[1], 0) * ombre[np.ix_(vers_petit, vers_petit)]); diffus = .12 * 1361 * s[2] + 5
                if gpu: gpu.surf.write(direct, 24 * n * n); [gpu.regle(q_, {"diffus": diffus}) for q_ in gpu.p.values()]
            if not gpu: condense(etat)
        dt = min(1. * d / max(vit, 1e-6), 20., len(temps) * c.INTERVALLE - t, fin - t)
        if gpu:
            if F.any() and tempete and not jour and pas % 10 == 0: dF = suit(gpu.tranche(int(4000 / d))); gpu.decale(dF)
            gpu.pas(dt, terre=jour, frotte=bool(tempete or jour), corio=coriolis, repere=F, bords=0 if c.MER is not None or not (c.VENT or c.CISAILLEMENT) else 2 if c.CISAILLEMENT else 1)
            if not np.isfinite(vit): sys.exit("Calcul instable : essaie des reglages moins extremes.")
            t += dt; pas += 1; pas_p = 2 / 3 * dt; continue
        if jour: lib.surface(*dims, cf(d), cf(dt), psol, *ptr(etat[0], etat[1], etat[3], dth, etat[4], ql, exf, pf, rf), cf(t00), *ptr(direct), cf(diffus),
                             *ptr(profond, mouille, capacite, Ts, chaleur, vapeur))
        if c.MER is not None: lib.mer(*dims[:2], cf(d), cf(dt), cf(c.ECHELLE), cf(c.MER + 273.15), cf(t00), cf(ex[0]), cf(p[0]), cf(rho[0]), *ptr(etat[0], etat[1], etat[3], dth, etat[4], ql, chaleur, vapeur))
        elif tempete and not jour:                                                                  # le sol freine l'air qui bouge par rapport a lui, pas par rapport a l'orage
            etat[0][H] += F[0]; etat[1][H] += F[1]; lib.frottement(*dims[:2], cf(d), cf(dt), psol, *ptr(plaine, etat[0], etat[1])); etat[0][H] -= F[0]; etat[1][H] -= F[1]
            if F.any() and pas % 10 == 0:                                                       # on suit l'ascendance qui tourne le plus, pour qu'elle reste au milieu
                dF = suit([q[H + int(4000 / d), H:-H, H:-H] for q in etat[:3]]); etat[0] -= dF[0]; etat[1] -= dF[1]
        if coriolis: lib.coriolis(*dims, cf(coriolis * dt), *ptr(etat[0], etat[1], u0, v0))
        if jour: lib.frottement(*dims[:2], cf(d), cf(dt), psol, *ptr(mouille, etat[0], etat[1])); [lib.bords(*dims, *ptr(etat[a]), 0) for a in (0, 1)]
        for depart, sortie, a0 in ((etat, A, 0), (A, B, .75), (B, A, 1/3)):               # Runge-Kutta d'ordre 3
            condense(depart)
            lib.etape(*dims, cf(d), cf(dt), cf(a0), liste(depart), liste(etat), liste(sortie), *ptr(ql, dth, rf, rff, tv0), cf(t00),
                      *ptr(exf), psol, ksol, *ptr(chaleur, vapeur), *(ptr(eponge) if a0 == 1/3 else [None]))
            projette(sortie)
            if ksol and a0 == 1/3: projette(sortie)              # la pression repousse un peu d'air dans la roche : second passage
        etat, A = A, etat; pas_p = 2 / 3 * dt
        condense(etat)
        tombe += lib.pluie(*dims, cf(d), cf(dt), *ptr(etat[3], etat[4], ql, dth, etat[5], etat[6], exf, pf, rf), cf(t00), cf(c.PLUIE),
                           cf(c.SEUIL_PLUIE * 1e-3), cf(c.ECHELLE), *ptr(froid), psol, ctypes.byref(charge)) * d**2
        if c.MER is None and (c.VENT or c.CISAILLEMENT): neuf += lib.renouvelle(*dims, cf(d), cf(dt), liste(etat), *ptr(rf, u0, v0, f32(th0 - t00), f32(q0)), int(c.CISAILLEMENT > 0)) * d**2; projette(etat)
        else:
            for m in range(3, 7): lib.bords(*dims, *ptr(etat[m]), 0)
        apport += dt * float(vapeur.sum(dtype=np.float64)) * d**2
        wmax = max(wmax, float(etat[2].max()))
        if not np.isfinite(vit): sys.exit("Calcul instable : essaie des reglages moins extremes.")
        t += dt; pas += 1
    return SimpleNamespace(axes=np.array(axes), bases=np.array(bases), ql=images, temps=np.array(temps), z=z, d=d, rho=rho, c=c, wmax=wmax,
                           relief=relief, sol=sol, Ts=Ts.copy() if jour else None, pente=pente if jour else None, resume=np.array(resume), suivi=np.array(suivi) if tempete else np.zeros((0, 7)), brises=np.array(brises) if jour else np.zeros((0, 5)), fuite=lib.fuite(*dims[:2], psol, ksol, *ptr(etat[2])),
                           w=etat[2][dedans].copy(), pas=pas, secondes=time.time() - debut,
                           T=T, cotes=cotes(etat, ql, dth, ex, p, t00, sol, z), vents=vents, pluie=pluies, glace=glaces, vent=vent, humide=humide, eclairs=np.array(eclairs), cumul=np.array(cumul),
                           erreur_eau=abs(eau() - eau0 - apport - neuf + tombe) / max(apport, 1e-3 * eau0),
                           div=float(abs(divergence(etat)).max() * d / max(wmax, 1e-6)))


def recentre(ql, fondu=.08, bouge=True, masse=None):
    """Le domaine est periodique : renvoie une fonction qui met le plus gros nuage au milieu
    et efface les petits pres des bords, pour qu'ils ne soient pas coupes net."""
    n = ql.shape[-1]
    m = int(np.argmax([q.sum(dtype=np.float32) for q in ql] if masse is None else masse))
    angle = np.exp(2j * np.pi * np.arange(n) / n)
    colonne = ql[m].sum(0, dtype=np.float64)
    decale = [4 * round((n / 2 - np.angle((colonne.sum(a) * angle).sum()) / (2 * np.pi) * n) / 4) for a in (1, 0)]
    if not bouge: decale = [0, 0]
    f = np.clip(np.minimum(np.arange(n) + .5, n - np.arange(n) - .5) / (fondu * n), 0, 1)
    f = (f * f * (3 - 2 * f)).astype(np.float32)

    def cadre(q, efface=True):
        s = n // q.shape[-1]         # 1 pour le nuage, 2 pour la pluie, 4 pour le vent
        q = np.roll(q.astype(np.float32), [x // s for x in decale], (-2, -1))
        return q * f[s//2::s] * f[s//2::s, None] if efface else q
    cadre.decale, cadre.fondu = decale, f
    return m, cadre


def cotes(etat, ql, dth, ex, p, t00, sol, z):
    """Temperature (degC) et humidite (%) de l'air vers 300 m d'altitude, au vent puis sous le vent de la chaine."""
    n = sol.shape[1]; k = int(np.argmin(abs(z - 300))); s = []
    for a, b in ((.12, .22), (.72, .82)):
        zone = (k + H, slice(H, -H), slice(H + int(a * n), H + int(b * n))); libre = sol[:, int(a * n):int(b * n)] <= k
        T = (etat[3][zone] + dth[zone] + t00)[libre] * ex[k]; q = (etat[4][zone] - ql[zone])[libre]
        s.append((float(T.mean() - 273.15), float(100 * (q / qsat(T, p[k])).mean())))
    return s


def base_theorique(c):
    """Altitude ou l'air du sol, en montant, commence a condenser."""
    t0 = c.TEMPERATURE_SOL + 273.15
    q = c.HUMIDITE_SOL / 100 * qsat(t0, P0)
    z = np.arange(0, 6000, 5.); T = t0 - G / CP * z
    return z[np.argmax(q > qsat(T, P0 * (T / t0)**(CP / RD)))]


def dessin(s, fichier):
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    masse = s.resume[:, 0]
    if not masse.max(): return print("Aucun nuage : augmente l'humidite ou la chaleur du sol.")
    m = int(masse.argmax()); debut = int(np.argmax(masse > 0))
    choix = sorted({debut + (m - debut) // 3, debut + 2 * (m - debut) // 3, m})
    km = [0, s.c.LARGEUR / 1000, 0, s.c.HAUTEUR / 1000]
    plt.rcParams.update({"font.size": 10, "axes.edgecolor": "#8a9099", "axes.labelcolor": "#4a5058", "xtick.color": "#4a5058", "ytick.color": "#4a5058"})
    l = 4.4                                                    # largeur d'une vignette, en pouces : la hauteur suit le domaine
    fig, ax = plt.subplots(2, len(choix), figsize=(l * len(choix) + 1.4, 2 * l * km[3] / km[1] + 1.5), squeeze=False,
                           sharex=True, sharey=True, layout="constrained")
    pluie, glace, base = "#5b4bb0", "#12859a", "#b4532a"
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
        a[0].set_title(f"{s.temps[i]:.0f} min", loc="left")
        y, U, W = s.vents[i]; e = max(1, len(s.z) // 18)
        im = a[1].imshow(ql[:, y], origin="lower", extent=km, cmap="Blues", vmin=0,
                         vmax=float(s.ql.max()))
        P = np.repeat(np.repeat(s.pluie[i][:, y // 2].astype(np.float32), 2, 0), 2, 1)
        if P.max() > .1: a[1].contour(np.linspace(0, km[1], P.shape[1]), np.linspace(0, km[3], P.shape[0]), P, [.1, 1], colors=pluie, linewidths=.8)
        N = np.repeat(np.repeat(s.glace[i][:, y // 2].astype(np.float32), 2, 0), 2, 1)
        if N.max() > .1: a[1].contour(np.linspace(0, km[1], N.shape[1]), np.linspace(0, km[3], N.shape[0]), N, [.1, 1], colors=glace, linewidths=.8)
        x = (np.arange(U.shape[1]) + .5) * s.d / 1000
        a[1].quiver(x[e//2::e], s.z[e//2::e] / 1000, U[e//2::e, e//2::e], W[e//2::e, e//2::e], color=".35", scale=max(180, 14 * float(abs(U).max())), width=.003)
        x = np.arange(U.shape[1] + 1) * s.d / 1000
        a[1].stairs(s.sol[y] * s.d / 1000, x, fill=True, color="#6b6257", zorder=3)          # la montagne
        a[1].axhline(base_theorique(s.c) / 1000, color=base, ls="--", lw=1)
        a[1].set_xlabel("km")
    ax[0, 0].set_ylabel("Altitude (km)"); ax[1, 0].set_ylabel("Altitude (km)")
    trait = lambda couleur, nom, **k: plt.Line2D([], [], color=couleur, label=nom, **k)
    fig.legend(handles=[trait(".35", "Vent dans la coupe", marker=r"$\rightarrow$", ls="", ms=12), trait(pluie, "Pluie, 0,1 et 1 g/kg"),
                        trait(glace, "Neige et grésil, 0,1 et 1 g/kg"), trait(base, "Base théorique du nuage", ls="--")],
               loc="outside lower center", ncols=4, frameon=False)
    fig.colorbar(im, ax=ax[1], label="Gouttelettes et cristaux (g/kg)", shrink=.9)
    fig.savefig(fichier, dpi=110)


def base_simulee(s):
    """Plus basse altitude nuageuse, mediane sur les images ou un vrai nuage existe."""
    b = [s.z[np.argmax((q > .05).sum((1, 2)) >= 3)] - s.d / 2 for q in s.ql if (q > .05).sum() > 50]
    return float(np.median(b)) if b else None


def tests():
    REGLAGES["CARTE"] = 0                                    # la carte graphique a ses propres tests : carte.py --test
    # Valeurs de reference de l'atlas (document de conception), a 1 % pres : saturation, condensation, chute de la pluie
    melange = lambda q: 1e3 * q / (1 - q)
    for t, attendu in ((20, 14.88), (30, 27.58)): x = melange(qsat(t + 273.15, 1e5)); print(f"Vapeur maximale a {t} degC : {x:.2f} g/kg (attendu {attendu})"); assert abs(x / attendu - 1) < .01
    lib_, a = charge_c(), [np.zeros((8, 20, 20), np.float32) for _ in range(4)]; e_ = np.full(4, .9**(RD / CP), np.float32); a[0][:] = 283.15 / e_[0] - 288; a[1][:] = .010
    lib_.condense(*map(ctypes.c_int, (16, 16, 4)), *ptr(*a, np.full(4, 9e4, np.float32), e_), ctypes.c_float(288)); x = (float((a[0] + a[3])[4, 8, 8] + 288) * e_[0] - 273.15, float(a[2][4, 8, 8]) * 1e3)
    print(f"Air a 10 degC, 10 g/kg, 900 hPa : {x[0]:.2f} degC et {x[1]:.2f} g/kg de nuage (attendu 11.39 et 0.56)"); assert abs(x[0] - 11.39) < .12 and abs(x[1] - .56) < .06
    assert abs(14.16 * (1e-3 * 1.2)**.1364 / 5.66 - 1) < .01
    calme = simule(False, RESOLUTION=32, DUREE=20, CHALEUR_SOL=0, EVAPORATION_SOL=0, VENT=0, RELIEF=700)
    print(f"Air stable sans chauffage, autour d'une montagne : vent max {calme.wmax:.1e} m/s"); assert calme.wmax < .01
    assert calme.ql.max() == 0
    energie()
    bases = []
    for hum in (50, 60, 70):
        s = simule(False, RESOLUTION=64, HUMIDITE_SOL=hum, RELIEF=0); b, th = base_simulee(s), base_theorique(s.c)
        print(f"Humidite {hum} % : base {b} m, theorie {th:.0f} m | eau perdue {s.erreur_eau:.1e} "
              f"| divergence {s.div:.1e} | {s.secondes:.0f} s", flush=True)
        assert s.erreur_eau < .01 and s.div < 1e-3
        assert b is not None and abs(b - th) < 300
        bases.append(b)
    assert bases[0] > bases[1] > bases[2]
    s = simule(False, **{**FOEHN, "RESOLUTION": 64, "DUREE": 60}); (ta, ha), (tb, hb) = s.cotes
    print(f"Foehn : {ta:.1f} degC et {ha:.0f} % au vent, {tb:.1f} degC et {hb:.0f} % sous le vent | eau perdue {s.erreur_eau:.1e}")
    assert tb > ta + .5 and hb < ha - 10 and s.erreur_eau < .01
    brise = [simule(False, **{**JOURNEE, "RESOLUTION": 64, "HEURE": h, "DUREE": 240, "INTERVALLE": 1200}).brises[-1, 1] for h in (7, 21)]
    print(f"Brise de pente : {brise[0]:+.2f} m/s a 11 h, {brise[1]:+.2f} m/s a 1 h du matin"); assert brise[0] > .2 and brise[1] < -.03
    # Tourbillon de circulation connue : retrouve a sa place et avec sa force
    n, d = 48, 60.; Y, X = np.mgrid[:n, :n] + .5; e = lambda a, b: (a - 30) * d * 2000 / np.maximum(((X - b[0]) * d)**2 + ((Y - b[1]) * d)**2, 90**2)
    u, v = (np.zeros((8, n + 2 * H, n + 2 * H), np.float32) for _ in range(2)); u[:, H:-H, H:-H] = -e(Y + 10, (24, 20)); v[:, H:-H, H:-H] = e(X + 6, (24, 20))
    a = axe_tourbillon(u, v, d, [30.], (np.arange(4) + .5) * d)[0]; print(f"Tourbillon : centre {a[0]:.1f}, {a[1]:.1f} (attendu 24, 20), circulation {a[2]:.0f} (attendu 2000)"); assert abs(a[0] - 24) < .6 and abs(a[1] - 20) < .6 and abs(a[2] - 2000) < 300
    # La tornade nait des conditions : sans la rotation de l'orage, ou dans l'air sec, rien
    f = lambda **k: simule(False, **{**TORNADE, "RESOLUTION": 64, "DUREE": 13, "INTERVALLE": 60, **k}).suivi[:, 1].min()
    a, b, c = f(), f(PERTURBATION=.01), f(HUMIDITE_SOL=35, HUMIDITE_ALTITUDE=20, BULLE=0, CHALEUR_SOL=0); print(f"Creux de pression : {a:.1f} hPa, {b:.1f} sans rotation, {c:.1f} dans l'air sec et sans chaleur"); assert a < 1.5 * min(b, c)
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
        lib.pluie(*dims, cf(1e12), cf(5), *ptr(th, q, ql, dth, qr, qg, ex, p, rho), cf(290), cf(1), cf(7e-4), *ptr(np.zeros(n, np.float32)), np.zeros((n, n), np.int32).ctypes.data_as(ctypes.POINTER(ctypes.c_int)), ctypes.byref(Q))   # cellules immenses : rien ne tombe
    e1, m1 = (b[u] for b in bilan())
    print(f"Changements d'etat : energie a {abs(e1-e0).max()/CP:.1e} degre pres, eau a {abs(m1-m0).max()*1000:.1e} g/kg pres")
    assert abs(e1 - e0).max() / CP < .02 and abs(m1 - m0).max() < 1e-6


def equilibre():
    """Quatre jours simules : a la longue, il doit pleuvoir autant que le sol evapore."""
    s = simule(False, RESOLUTION=32, DUREE=96 * 60, INTERVALLE=3600, SEUIL_PLUIE=.5, RELIEF=0)
    for j in range(4):
        entre, sort = s.cumul[24 * j + 24] - s.cumul[24 * j]
        print(f"Jour {j+1} : evapore {entre:.2f} mm, pluie {sort:.2f} mm")
    print(f"Eau perdue par le calcul : {s.erreur_eau:.0e}")
    assert abs(sort / entre - 1) < .3 and s.erreur_eau < .01
    print("Tout est bon.")


if __name__ == "__main__":
    if "--equilibre" in sys.argv: sys.exit(equilibre())
    if "--test" in sys.argv: sys.exit(tests())
    s = simule(**{**(ORAGE if "orage" in sys.argv else FOEHN if "foehn" in sys.argv else JOURNEE if "journee" in sys.argv else SUPERCELLULE if "supercellule" in sys.argv else TORNADE if "tornade" in sys.argv else CYCLONE if "cyclone" in sys.argv else {}), **options()})
    print(f"{s.pas} pas, {s.secondes:.0f} s. Base du nuage : {base_simulee(s)} m (theorie : {base_theorique(s.c):.0f} m)")
    if s.c.CHAINE: print("Vers 300 m : %.1f °C et %.0f %% d'humidité au vent, %.1f °C et %.0f %% sous le vent" % (*s.cotes[0], *s.cotes[1]))
    for h, b, sol, air, _ in s.brises[::max(1, round(7200 / s.c.INTERVALLE))]: print(f"{h % 24:4.0f} h : brise de pente {b:+.2f} m/s, sol {sol:4.1f} degC, air de la plaine {air:4.1f} degC")
    print(f"Eau évaporée par le sol : {s.cumul[-1,0]:.2f} mm, pluie tombée : {s.cumul[-1,1]:.2f} mm en moyenne sur le domaine")
    provisoire = os.path.join(ICI, "nuage_provisoire.npz")           # un calcul interrompu n'abime pas le nuage precedent
    np.savez_compressed(provisoire, eau_liquide_g_kg=s.ql, minutes=s.temps, taille_cellule_m=s.d,
                        densite_air=s.rho,
                        pluie_g_kg=s.pluie, glace_g_kg=s.glace, vent_m_s=s.vent, humidite=s.humide, eclairs_par_min=s.eclairs, temperature_K=s.T, cumul_mm=s.cumul, relief_m=s.relief if s.c.MER is None else s.relief * 0 - 30, chaine=s.c.CHAINE, heure=-1 if s.c.HEURE is None else s.c.HEURE, latitude=s.c.LATITUDE, jour=s.c.JOUR, resume=s.resume, suivi=s.suivi, axes=s.axes, bases=s.bases)
    os.replace(provisoire, os.path.join(ICI, "nuage.npz"))
    dessin(s, os.path.join(ICI, "nuage.png"))
