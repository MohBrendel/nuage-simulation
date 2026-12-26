"""Les scenes du menu d'Unreal, une par type de nuage. Toutes sont simulees : le nuage nait des conditions de l'air, rien n'est dessine.
Les couches (stratus, altocumulus, cirrus...) partent d'un sondage : l'air mesure ou publie a chaque altitude. Leur sommet se refroidit en rayonnant, un front souleve l'air, le vent l'etire.
FINESSE=1.5 python3 unreal/installe.py : mailles 1,5 fois plus fines dans toutes les scenes, si ta carte suit ; 0.75 : plus fluide.

Vue commune : camera (x, y, altitude en m), regard (cap, site en degres), soleil (hauteur, azimut en degres), vitesse (secondes de meteo par seconde), relief (0 lisse, 1 choux-fleurs), opacite (1/m), flou du bord (m), vapeur (0 bourgeons nets, 1 meches effilochees), suivi (altitude de l'ascendance que le domaine suit), seuil (1/m) : opacite a partir de laquelle l'air compte comme du nuage. tuiles : combien de fois la couche se repete, jusqu'a l'horizon. voile : altitude au-dessus de laquelle il n'y a que des cirrus, dans un ciel a plusieurs etages. guette : les mailles larges sur lesquelles l'orage vit d'abord, jusqu'a ce que sa rotation touche le sol ; formation est alors le temps qu'on lui laisse. pose : 1, la camera reste posee au sol pendant que l'orage passe. heure : heure solaire du depart, si la scene suit une journee. ebauche : minutes calculees d'abord sur des mailles 1,5 fois plus larges."""
import math
COMMUN = dict(regard=(0, 5), soleil=(32, 120), vitesse=10, formation=0, tuiles=1, relief=1., opacite=.15, flou=0., bourgeons=1., decale=0., vapeur=0., suivi=4000, seuil=.02, ebauche=0, terre=0, voile=0, heure=0, pose=0, guette=None)



def sondage(*points):
    """(altitude m, temperature potentielle K, humidite %, vent m/s) -> eau en g/kg, ce que veut SONDAGE. Au-dela de 100 %, l'exces est l'eau du nuage."""
    def eau(z, th, h):
        p = 101325 * (1 - 2.25577e-5 * z)**5.2559; T = th * (p / 1e5)**.2857; f = min(max((T - 238.15) / 30, 0), 1); e, g = 610.94 * math.exp(17.625 * (T - 273.15) / (T - 30.11)), 611.21 * math.exp(22.587 * (T - 273.15) / (T + .7))
        return 10 * h * (f * .622 * e / (p - .378 * e) + (1 - f) * .622 * g / (p - .378 * g))
    return [(z, th, eau(z, th, h), u) for z, th, h, u in points]


AIR = dict(RAYON_CHAUD=1e7, CHALEUR_SOL=0, EVAPORATION_SOL=0)
SEC = (11000, 349, 10, 10), (12500, 363, 5, 12)                    # la stratosphere, au-dessus des cirrus
VOILE = dict(tuiles=0, regard=(30, 26), soleil=(20, 215))
SC = dict(AIR, LARGEUR=6400, RESOLUTION=192, HAUTEUR=1600, CHALEUR_SOL=15, EVAPORATION_SOL=60, SONDAGE=[(0, 288.6, 8.8, -2), (800, 288.6, 8.6, 2), (860, 297, 2.5, 3), (1500, 300.5, 2., 4), (2500, 305, 1.5, 5)], RAYONNEMENT=(70, 22), RAPPEL=3)      # d'apres DYCOMS-II, Stevens et al. 2005

SIMULEES = {   # cle : (titre, phrase, preréglage de nuage.py, reglages, vue)
    "cumulus": ("Cumulus", "Beau temps : des bulles d'air chaud s'élèvent et se condensent", None,
                dict(LARGEUR=12800, RESOLUTION=160, HAUTEUR=5120, RAYON_CHAUD=1e7, CHALEUR_SOL=260, EVAPORATION_SOL=160, HUMIDITE_SOL=62, HUMIDITE_ALTITUDE=45, STABILITE=4.5, INVERSION=1.5, PLUIE=1),
                dict(vapeur=0.15, formation=26, tuiles=0, camera=(-5000, 0, 350), regard=(0, 13), soleil=(38, 130), bourgeons=.45)),
    "etages": ("Ciel à trois étages", "Des cumulus, un banc d'altocumulus et des cirrus, chacun né de sa couche d'air humide", None,      # un seul calcul : l'ombre, le vent et l'eau passent d'un etage a l'autre
               dict(RAYON_CHAUD=1e7, CHALEUR_SOL=240, EVAPORATION_SOL=140, LARGEUR=14400, RESOLUTION=160, HAUTEUR=11520, RAYONNEMENT=(60, 30), RAPPEL=2,
                    SONDAGE=[(0, 296, 10.3, -4), (1000, 296, 10.1, -3), *sondage((1300, 297.3, 75, -2), (2300, 302, 45, 0), (2600, 304.5, 25, 0), (4000, 310, 60, 1), (4200, 311, 94, 2), (4560, 311, 111, 3), (4680, 314, 35, 4), (6500, 319.5, 20, 6), (7600, 324, 60, 6), (8300, 328.2, 80, 8), (8400, 328.6, 80, 9), (9300, 327.8, 108, 14), (9450, 332, 35, 15), (11000, 349, 10, 15), (12500, 363, 5, 17))]),
               dict(vapeur=.3, formation=45, tuiles=0, camera=(-5000, 0, 300), regard=(0, 24), soleil=(34, 130), bourgeons=.45, vent=6, voile=6500)),
    "journee": ("Une journée d'été", "Matin clair, cumulus vers 9 h, tours vers midi, orages l'après-midi, enclumes le soir", None,      # rien n'est calcule d'avance : le soleil chauffe le sol, le reste suit
                dict(LARGEUR=40000, RESOLUTION=160, HAUTEUR=13000, RAYON_CHAUD=1e7, TEMPERATURE_SOL=18, HUMIDITE_SOL=80, HUMIDITE_ALTITUDE=60, STABILITE=3.6, INVERSION=1, COUCHE_BRASSEE=300, TROPOPAUSE=10500, CHALEUR_SOL=300, EVAPORATION_SOL=220),
                dict(vapeur=.15, formation=0, tuiles=0, vitesse=40, heure=7, camera=(-12000, 0, 400), regard=(0, 12), soleil=(65, 180), bourgeons=.6)),
    "averse": ("Cumulus congestus", "Il grandit d'un coup, puis se vide en rideaux de pluie", "orage",
               dict(LARGEUR=30000, RESOLUTION=160, ETIRE=4, HAUTEUR=9600, STABILITE=4.3, INVERSION=1, BULLE=1.6, RAYON_CHAUD=6000, CHALEUR_SOL=200, EVAPORATION_SOL=130, CISAILLEMENT=8), dict(vapeur=0.1, formation=11, camera=(-11000, -2000, 300), regard=(8, 14), soleil=(24, 130))),
    "orage": ("Cumulonimbus", "Une tour, une enclume, la foudre et la grêle", "orage",
              dict(LARGEUR=54000, RESOLUTION=192, ETIRE=4, HAUTEUR=13700, BULLE=2, RAYON_CHAUD=9000, CHALEUR_SOL=200, EVAPORATION_SOL=120, CISAILLEMENT=7), dict(formation=20, camera=(-3000, -27000, 500), regard=(86, 12), soleil=(26, 215))),
    "supercellule": ("Supercellule", "L'orage entier tourne sur lui-même", "supercellule", dict(LARGEUR=54000, RESOLUTION=160, ETIRE=6, ETIRE_Z=2.5, CREUX=1, FREIN=.01, ASSECHE=1, HUMIDITE_ALTITUDE=25), dict(formation=40, suivi=2500, camera=(-6000, -31000, 500), regard=(80, 13), soleil=(16, 205))),
    "tornade": ("Tornade", "Le tourbillon se resserre, la pression chute et le nuage descend", "tornade",      # mailles de 20 m au coeur. Le tourbillon se noue d'abord sur des mailles de 30 m (ebauche) : a 20 m des le depart, la trompe tarde. Air humide : base basse. Frottement de Roberts et Xue 2017
                dict(RESOLUTION=144, ETIRE=6, ETIRE_Z=3, CREUX=1, FREIN=.01, CISAILLEMENT=10, CHALEUR_SOL=40, EVAPORATION_SOL=100, HUMIDITE_SOL=83),
                dict(formation=12, ebauche=10.5, vitesse=1.5, suivi=1000, camera=(-1500, -500, 70), regard=(18, 12), soleil=(18, 150), bourgeons=.7)),
    "cyclone": ("Cyclone", "Vu de haut, des orages s'assemblent et s'enroulent sur une mer chaude", "cyclone",      # reduit deux fois, pas dix : l'oeil doit etre bien plus gros qu'un orage. Mailles serrees au centre. Il part d'une large tempete ; la mer fait le reste
                dict(LARGEUR=400000, RESOLUTION=192, ETIRE=7, ETIRE_Z=1.5, HAUTEUR=21000, ECHELLE=2, PERTURBATION=35, TOURBILLON=120, HUMIDITE_ALTITUDE=75, CREUX=1),
                dict(vapeur=0.3, formation=360, vitesse=40, camera=(-75000, 0, 40000), regard=(0, -24), soleil=(34, 130), bourgeons=2.2, relief=.7)),
    "bac": ("Bac à sable", "Pose de la chaleur, de l'humidité, des dépressions, des montagnes et des lacs", None,      # terre : le sol a sa propre temperature, menee par le soleil. suivi 0 : le domaine ne bouge pas, le relief non plus
            dict(LARGEUR=20480, RESOLUTION=160, HAUTEUR=10240, RAYON_CHAUD=1e7, CHALEUR_SOL=60, EVAPORATION_SOL=40, TEMPERATURE_SOL=24, HUMIDITE_SOL=62, HUMIDITE_ALTITUDE=50, STABILITE=4.3, VENT=3, VENT_TOURNE=0, FREIN=.01),
            dict(formation=0, vapeur=.15, terre=1, suivi=0, vitesse=20, camera=(-9500, -7000, 2600), regard=(38, -6), soleil=(45, 130), bourgeons=.45)),
}
COUCHES = {
    "stratocumulus": ("Stratocumulus", "Le sommet rayonne, se refroidit et coule : la couche se brasse en galets", None, SC,
                      dict(VOILE, vapeur=.35, camera=(0, 0, 250), regard=(30, 13), soleil=(26, 215), relief=.7, opacite=.08, flou=20, bourgeons=.35, formation=55, vent=5)),
    "mer": ("Mer de nuages", "La même couche, vue d'au-dessus au petit matin", None, SC,
            dict(VOILE, vapeur=.25, camera=(0, 0, 1350), regard=(30, -7), soleil=(9, 215), relief=.7, opacite=.08, flou=20, bourgeons=.35, formation=25, vent=4)),
    "stratus": ("Stratus", "Un brouillard décollé du sol, retenu par l'air chaud du dessus", None,
                dict(AIR, LARGEUR=3840, RESOLUTION=160, HAUTEUR=768, CHALEUR_SOL=5, EVAPORATION_SOL=15, SONDAGE=[(0, 280.5, 6.0, -1), (330, 280.5, 5.95, 2), (380, 286, 4, 3), (1000, 290, 3, 5)], RAYONNEMENT=(60, 20), RAPPEL=1),
                dict(VOILE, vapeur=1, camera=(0, 0, 40), regard=(30, 8), soleil=(24, 215), relief=.5, opacite=.03, flou=40, bourgeons=.3, formation=30, vent=3)),
    "nimbostratus": ("Nimbostratus", "Un front soulève l'air sur 5 km : la pluie grise de toute une journée", None,
                     dict(AIR, LARGEUR=12800, RESOLUTION=128, HAUTEUR=6400, EVAPORATION_SOL=30, SONDAGE=sondage((0, 285, 80, -6), (600, 286.4, 96, -4), (3000, 297.5, 106, 2), (5000, 306.5, 106, 8), (5400, 310, 50, 9), (8000, 328, 20, 12)), RAYONNEMENT=(60, 20), SOULEVEMENT=.08, RAPPEL=1),
                     dict(VOILE, vapeur=1, camera=(0, 0, 60), regard=(30, 10), soleil=(35, 215), relief=.35, opacite=.03, flou=200, formation=30, vent=6)),
    "altocumulus": ("Altocumulus", "Un ciel moutonné vers 4 km, entamé d'en haut par l'air sec", None,
                    dict(AIR, LARGEUR=6400, RESOLUTION=192, HAUTEUR=1600, SONDAGE=sondage((3000, 307, 45, -2), (3500, 310, 70, 0), (3600, 310.6, 100, 0), (3950, 310.6, 125, 1), (4000, 313, 40, 2), (4600, 317, 25, 3)), RAYONNEMENT=(60, 20), RAPPEL=.4),
                    dict(VOILE, vapeur=.5, camera=(0, 0, 200), relief=.7, opacite=.05, flou=20, bourgeons=.35, formation=35, vent=8)),
    "lenticulaire": ("Altocumulus lenticulaire", "Le vent ondule derrière une montagne ; le nuage reste, l'air le traverse", None,      # RELIEF : la montagne agit sur l'air mais Unreal ne la montre pas encore
                     dict(AIR, LARGEUR=24000, RESOLUTION=160, HAUTEUR=12000, RELIEF=1300, VENT=1, SONDAGE=sondage((0, 288, 55, 9), (2500, 296, 45, 14), (3800, 302.5, 80, 18), (4300, 305, 93, 19), (5200, 308.5, 93, 21), (5700, 311, 45, 22), (9000, 326, 25, 28), (12000, 350, 10, 30))),
                     dict(camera=(-5200, -2500, 900), regard=(24, 30), soleil=(9, 130), opacite=.04, flou=60, seuil=.012, formation=50)),
    "altostratus": ("Altostratus", "Un voile gris : le soleil au travers d'un verre dépoli", None,
                    dict(AIR, LARGEUR=12800, RESOLUTION=128, HAUTEUR=4800, SONDAGE=sondage((2500, 304, 55, -4), (3900, 311, 85, 1), (4300, 313, 101, 2), (5200, 317, 102, 6), (5800, 321, 60, 8), (7300, 331, 20, 10)), RAYONNEMENT=(40, 20), SOULEVEMENT=.03, RAPPEL=.7),
                    dict(VOILE, vapeur=1, camera=(0, 0, 200), regard=(200, 20), soleil=(24, 215), relief=.12, opacite=.004, flou=300, seuil=.004, formation=30, vent=8)),
    "cirrus": ("Cirrus", "De petites cellules sèment des cristaux de glace que le vent étire en tombant", None,
               dict(AIR, LARGEUR=9600, RESOLUTION=160, HAUTEUR=4800, SONDAGE=sondage((6000, 317, 25, -22), (7400, 323, 60, -10), (8300, 328.2, 80, 0), (8400, 328.6, 80, 1), (9300, 327.8, 108, 8), (9450, 332, 35, 10), *SEC), RAYONNEMENT=(25, 40), RAPPEL=.7),
               dict(VOILE, camera=(0, 0, 200), regard=(30, 30), soleil=(24, 215), relief=0, opacite=.0022, flou=200, seuil=.0003, formation=45, vent=15)),
    "cirrocumulus": ("Cirrocumulus", "Un ciel pommelé : une couche mince, vers 7 km, brassée grain par grain", None,
                     dict(AIR, LARGEUR=3840, RESOLUTION=192, HAUTEUR=960, SONDAGE=sondage((6900, 321, 40, -2), (7300, 323, 85, 0), (7350, 323.4, 90, 0), (7500, 323, 112, 1), (7530, 325, 35, 1), (7900, 328, 15, 2)), RAYONNEMENT=(40, 15), RAPPEL=.2),
                     dict(VOILE, vapeur=.5, camera=(0, 0, 200), regard=(30, 34), soleil=(24, 215), relief=.45, opacite=.01, flou=20, bourgeons=.2, seuil=.006, formation=22, vent=12)),
    "cirrostratus": ("Cirrostratus", "Un voile si fin qu'il ne se voit qu'à son halo", None,
                     dict(AIR, LARGEUR=12800, RESOLUTION=128, HAUTEUR=3200, SONDAGE=sondage((7800, 325, 60, -4), (8600, 329, 102, 0), (9400, 333, 106, 3), (9600, 336, 40, 4), *SEC), SOULEVEMENT=.01, RAPPEL=1),
                     dict(VOILE, camera=(0, 0, 200), regard=(207, 22), soleil=(28, 215), relief=0., opacite=.00035, flou=300, seuil=.0002, formation=30, vent=12)),
    "mamma": ("Mamma", "La neige d'une enclume s'évapore dans l'air sec : l'air refroidi pend en poches", None,      # Kanak et Straka 2008
              dict(AIR, LARGEUR=6400, RESOLUTION=128, HAUTEUR=4800, SONDAGE=sondage((4000, 315.5, 12, -3), (6500, 325.4, 15, 0), (6600, 326, 20, 0), (6700, 327, 100, 0), (6800, 327.5, 280, 0), (8200, 334, 320, 3), (8300, 338, 30, 4), (9500, 350, 10, 6)), RAPPEL=.5),
              dict(VOILE, vapeur=.35, camera=(0, 0, 2500), regard=(30, 40), soleil=(12, 215), relief=.3, opacite=.06, flou=40, seuil=.004, formation=14)),
}
VARIANTES = {   # cle de la scene mere, un tiret, puis le nom : le menu ne les montre que sous leur mere. Meme physique, un autre air au depart ; reglages et vue ne disent que ce qui change
    "cumulus-petits": ("Petits cumulus", "Un couvercle d'air chaud les arrête à peine nés", dict(HUMIDITE_SOL=68, HUMIDITE_ALTITUDE=35, INVERSION=4, CHALEUR_SOL=220, EVAPORATION_SOL=120), dict(formation=30)),
    "cumulus-serres": ("Cumulus bourgeonnants", "Un air humide et sans couvercle : ils se pressent et montent", dict(HUMIDITE_SOL=74, HUMIDITE_ALTITUDE=52, INVERSION=0, STABILITE=4.9, CHALEUR_SOL=260, EVAPORATION_SOL=180), dict(bourgeons=.6)),
    "averse-tropicale": ("Averse tropicale", "Un air à 29 °C, chargé d'eau : des tours serrées, une base basse, des rideaux de pluie", dict(TEMPERATURE_SOL=29, HUMIDITE_SOL=82, HUMIDITE_ALTITUDE=80, STABILITE=4.4, HAUTEUR=12000, BULLE=.5, CISAILLEMENT=5), dict(formation=26, camera=(-15000, -3000, 300), regard=(11, 14))),
    "averse-neige": ("Averse de neige", "Un air polaire sur un sol à peine moins froid : les flocons ne fondent pas", dict(TEMPERATURE_SOL=-1, HUMIDITE_SOL=90, HUMIDITE_ALTITUDE=75, STABILITE=3, INVERSION=0, BULLE=1.5, COUCHE_BRASSEE=700, TROPOPAUSE=3500, CHALEUR_SOL=250, EVAPORATION_SOL=150, HAUTEUR=7200, LARGEUR=24000), dict(formation=42, soleil=(14, 130), suivi=2000)),
    "averse-gresil": ("Giboulée de grésil", "L'air froid de mars : la glace touche le sol avant d'avoir fondu", dict(TEMPERATURE_SOL=6, HUMIDITE_SOL=82, HUMIDITE_ALTITUDE=70, STABILITE=2.8, INVERSION=0, BULLE=2, COUCHE_BRASSEE=800, TROPOPAUSE=5500, CHALEUR_SOL=250), dict(formation=32, soleil=(20, 130))),
    "orage-violent": ("Orage violent", "Plus d'humidité, plus de vent en altitude : il penche et dure", dict(HUMIDITE_SOL=80, BULLE=3, CISAILLEMENT=16), dict(formation=30)),
    "orage-grele": ("Orage de grêle", "Un air frais sous un orage puissant : les plus gros grêlons arrivent au sol", dict(TEMPERATURE_SOL=20, HUMIDITE_SOL=80, STABILITE=3, BULLE=3, INVERSION=0, CISAILLEMENT=14), dict(formation=37)),
    "orage-sec": ("Orage sec", "Base à 2 km sur un sol brûlant : une partie de la pluie s'évapore avant le sol", dict(TEMPERATURE_SOL=34, HUMIDITE_SOL=40, HUMIDITE_ALTITUDE=45, STABILITE=3.4, BULLE=4, INVERSION=0, COUCHE_BRASSEE=2300), dict(formation=24, soleil=(12, 215))),
    "supercellule-front": ("Passage du front", "Posé au sol, l'orage te passe dessus : l'étagère, le ciel déchiré, la pénombre, la rafale, puis la pluie", {}, dict(formation=40, pose=1, vitesse=12, camera=(1000, -15500, 3), regard=(95, 14), soleil=(24, 60))),
    "supercellule-tornade": ("Supercellule à tornade", "Le vent tourne près du sol : le calcul guette la rotation, puis resserre ses mailles dessus. Elle touche terre, ou non", dict(HUMIDITE_SOL=70, TOURNANT=800, VENT_TOURNE=1.4, ETIRE=8.5, ETIRE_Z=3.5),      # vent des supercellules a tornade de VORTEX2 : enroulement de 161 m2/s2 sur 500 m, 214 sur 1 km (Coffer et Parker 2017)
                             dict(formation=90, guette=dict(RESOLUTION=160, ETIRE=6, ETIRE_Z=2.5), suivi=400, vitesse=3, camera=(-1200, -2000, 30), regard=(60, 12))),
    "supercellule-seche": ("Supercellule sèche", "Un air sec, un vent fort en altitude : peu de pluie, une base haute, et l'on voit la colonne tourner", dict(HUMIDITE_SOL=58, ASSECHE=0, HUMIDITE_ALTITUDE=35, CISAILLEMENT=35, STABILITE=3.4, BULLE=3), dict(formation=45, camera=(7000, 12100, 200), regard=(256, 16))),
    "supercellule-noyee": ("Supercellule noyée", "Un air gorgé d'eau : la pluie cache presque tout, et le dessous vire au bleu-vert", dict(HUMIDITE_SOL=80, HUMIDITE_ALTITUDE=50, CISAILLEMENT=28), dict(formation=45, camera=(14000, 0, 200), regard=(180, 16))),
    "nimbostratus-neige": ("Neige continue", "Le même front dans l'air froid : une neige fine, sans un bruit, toute la journée", dict(EVAPORATION_SOL=10, SONDAGE=sondage((0, 271, 82, -5), (700, 272.6, 88, -3), (1300, 276, 101, -1), (3000, 284.5, 106, 3), (4500, 292, 106, 8), (4900, 296, 50, 9), (8000, 318, 20, 12))), dict(formation=45, soleil=(18, 215))),
    "nimbostratus-blizzard": ("Blizzard", "La neige et 50 km/h de vent au sol, qui relève celle déjà tombée", dict(EVAPORATION_SOL=10, SONDAGE=sondage((0, 267, 82, 14), (500, 268, 88, 17), (1000, 271, 101, 19), (2500, 279, 106, 21), (4000, 287, 106, 23), (4500, 291, 50, 23), (8000, 314, 20, 25))), dict(formation=45, soleil=(14, 215), vent=0)),
}
def variante(k, titre, phrase, reglages, vue): _, _, base, r, v = {**SIMULEES, **COUCHES}[k.split("-")[0]]; return titre, phrase, base, {**r, **reglages}, {**v, **vue}
def famille(d): return {c: x for k in d for c, x in [(k, d[k])] + [(c, variante(c, *a)) for c, a in VARIANTES.items() if c.split("-")[0] == k]}
SIMULEES, COUCHES = famille(SIMULEES), famille(COUCHES); SIMULEES.update(COUCHES)
