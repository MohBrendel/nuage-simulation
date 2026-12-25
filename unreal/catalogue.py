"""Les scenes du menu d'Unreal, une par type de nuage. Simulees : le nuage nait des conditions, sous tes yeux. Dessinees par atlas.py : les couches, qui s'etendent jusqu'a l'horizon et evoluent.

Vue commune : camera (x, y, altitude en m), regard (cap, site en degres), soleil (hauteur, azimut en degres), vitesse (secondes de meteo par seconde), relief (0 lisse, 1 choux-fleurs), opacite (1/m), flou du bord (m), vapeur (0 bourgeons nets, 1 meches effilochees), suivi (altitude de l'ascendance que le domaine suit), trous (1 couche telle quelle, plus : des trouees)."""
COMMUN = dict(regard=(0, 5), soleil=(32, 120), vitesse=10, formation=0, tuiles=1, relief=1., opacite=.15, flou=0., bourgeons=1., decale=0., vapeur=0., suivi=4000)

SIMULEES = {   # cle : (titre, phrase, preréglage de nuage.py, reglages, vue)
    "cumulus": ("Cumulus", "Beau temps : des bulles d'air chaud s'élèvent et se condensent", None,
                dict(LARGEUR=12800, RESOLUTION=128, HAUTEUR=5120, RAYON_CHAUD=1e7, CHALEUR_SOL=260, EVAPORATION_SOL=160, HUMIDITE_SOL=62, HUMIDITE_ALTITUDE=45, STABILITE=4.5, INVERSION=1.5, PLUIE=1),
                dict(vapeur=0.15, formation=26, tuiles=7, camera=(-5000, 0, 350), regard=(0, 13), soleil=(38, 130), bourgeons=.45)),
    "averse": ("Cumulus congestus", "Il grandit d'un coup, puis se vide en rideaux de pluie", "orage",
               dict(LARGEUR=30000, RESOLUTION=128, ETIRE=4, HAUTEUR=9600, STABILITE=4.3, INVERSION=1, BULLE=1.6, RAYON_CHAUD=6000, CHALEUR_SOL=200, EVAPORATION_SOL=130, CISAILLEMENT=8), dict(vapeur=0.1, formation=11, camera=(-11000, -2000, 300), regard=(8, 14), soleil=(24, 130))),
    "orage": ("Cumulonimbus", "Une tour, une enclume, la foudre et la grêle", "orage",
              dict(LARGEUR=54000, RESOLUTION=144, ETIRE=4, HAUTEUR=13700, BULLE=2, RAYON_CHAUD=9000, CHALEUR_SOL=200, EVAPORATION_SOL=120, CISAILLEMENT=7), dict(formation=20, camera=(-3000, -27000, 500), regard=(86, 12), soleil=(26, 215))),
    "supercellule": ("Supercellule", "L'orage entier tourne sur lui-même", "supercellule", dict(LARGEUR=54000, RESOLUTION=128, ETIRE=4, CREUX=1), dict(formation=25, camera=(-6000, -31000, 500), regard=(80, 13), soleil=(16, 205))),
    "tornade": ("Tornade", "Le tourbillon se resserre, la pression chute et le nuage descend", "tornade",      # mailles de 30 m au coeur ; a 20 m (RESOLUTION=144) le tourbillon est plus turbulent et la trompe plus tardive. Air humide : base basse. Frottement de Roberts et Xue 2017
                dict(RESOLUTION=96, ETIRE=6, ETIRE_Z=3, CREUX=1, FREIN=.01, CISAILLEMENT=10, CHALEUR_SOL=40, EVAPORATION_SOL=100, HUMIDITE_SOL=83),
                dict(formation=10, vitesse=1.5, suivi=1000, camera=(-1500, -500, 70), regard=(18, 12), soleil=(18, 150), bourgeons=.7)),
    "cyclone": ("Cyclone", "Vu de haut, des orages s'assemblent et s'enroulent sur une mer chaude", "cyclone", {}, dict(vapeur=0.3, formation=300, vitesse=120, camera=(-46000, 0, 30000), regard=(0, -24), soleil=(34, 130), bourgeons=2.2, relief=.8)),
}
DESSINEES = {   # cle : (titre, phrase, nom pour atlas.py, vue). vent en m/s, minutes entre deux images
    "stratocumulus": ("Stratocumulus", "Un plafond de galets, troué de bleu", "stratocumulus", dict(trous=3, vapeur=0.9, camera=(0, 0, 250), regard=(30, 13), soleil=(26, 215), relief=.55, opacite=.06, flou=30, vent=7)),
    "mer": ("Mer de nuages", "Le même plafond, vu d'au-dessus au petit matin", "mer de nuages", dict(vapeur=0.25, camera=(0, 0, 2300), regard=(30, -7), soleil=(9, 215), relief=0.55, opacite=.06, flou=40, vent=5)),
    "stratus": ("Stratus", "Un brouillard décollé du sol", "stratus", dict(vapeur=1, camera=(0, 0, 60), regard=(30, 8), soleil=(24, 215), relief=0.5, opacite=.02, flou=120, vent=5)),
    "nimbostratus": ("Nimbostratus", "La pluie grise qui dure toute la journée", "nimbostratus", dict(vapeur=1, camera=(0, 0, 300), regard=(30, 10), soleil=(35, 215), relief=.35, opacite=.03, flou=200, vent=8)),
    "altocumulus": ("Altocumulus", "Un ciel moutonné, vers 4 km", "altocumulus", dict(vapeur=0.9, camera=(0, 0, 200), regard=(30, 26), soleil=(20, 215), relief=1, opacite=0.04, flou=20, vent=10)),
    "lenticulaire": ("Altocumulus lenticulaire", "Des soucoupes lisses, posées sur l'onde d'une montagne", "altocumulus lenticularis", dict(vapeur=1, tuiles=1, camera=(-5200, -2500, 900), regard=(24, 30), soleil=(9, 130), relief=0.12, opacite=.04, flou=60, vent=0)),
    "altostratus": ("Altostratus", "Un voile gris : le soleil au travers d'un verre dépoli", "altostratus", dict(vapeur=1, camera=(0, 0, 200), regard=(200, 20), soleil=(24, 215), relief=.12, opacite=.008, flou=400, vent=10)),
    "cirrus": ("Cirrus", "Des cristaux de glace peignés par le vent", "cirrus", dict(camera=(0, 0, 200), regard=(30, 30), soleil=(24, 215), relief=.06, opacite=.0022, flou=300, vent=18)),
    "cirrocumulus": ("Cirrocumulus", "Un ciel pommelé, en grains minuscules", "cirrocumulus", dict(vapeur=0.8, camera=(0, 0, 200), regard=(30, 34), soleil=(24, 215), relief=0.45, opacite=.004, flou=40, vent=15)),
    "cirrostratus": ("Cirrostratus", "Un voile si fin qu'il ne se voit qu'à son halo", "cirrostratus", dict(camera=(0, 0, 200), regard=(207, 22), soleil=(28, 215), relief=0., opacite=.00035, flou=300, vent=15)),
    "mamma": ("Mamma", "Des poches qui pendent sous l'enclume", "cumulonimbus capillatus incus mamma", dict(vapeur=0.35, camera=(9000, -3500, 2500), regard=(155, 44), soleil=(9, 20), relief=.5, opacite=.1, flou=30, vent=0, tuiles=1)),
}
