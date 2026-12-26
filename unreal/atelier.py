#!/usr/bin/env python3
"""L'atelier du jeu : on y regle l'air d'une scene, et ce programme calcule le nuage qui en nait. Le jeu le lance tout seul ; a la main :

  python3 unreal/atelier.py demande.json      {"nom": "Ma tornade", "base": "tornade", "valeurs": {"HUMIDITE_SOL": 90}, "vue": {}}
  python3 unreal/atelier.py --test

Les recettes restent dans unreal/mes_scenes, une par fichier : en effacer une retire la scene a la prochaine installation."""
import glob, json, os, re, sys, time, unicodedata
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, ICI)
import exporte
from catalogue import COMMUN, SIMULEES
MIENNES = os.path.join(ICI, "mes_scenes"); GROUPE = "Mes scènes"; PLUS = 12e6      # mailles : au-dela, 8 Go de memoire video ne suffisent plus

# cle, groupe, nom, unite, minimum, maximum, decimales. En majuscules : un reglage de nuage.py ; en minuscules : la vue ; SONDE_ : ce qu'on change au sondage d'une couche
REGLAGES = [
    ("TEMPERATURE_SOL", "Air", "Température au sol", "°C", 0, 38, 0), ("HUMIDITE_SOL", "Air", "Humidité au sol", "%", 30, 96, 0), ("HUMIDITE_ALTITUDE", "Air", "Humidité en altitude", "%", 10, 95, 0),
    ("STABILITE", "Air", "Stabilité", "K/km", 3, 7, 1), ("INVERSION", "Air", "Couvercle d'air chaud", "°C", 0, 6, 1), ("MER", "Air", "Température de la mer", "°C", 24, 33, 0),
    ("SONDE_EAU", "Air", "Eau de la couche", "%", 70, 130, 0), ("SONDE_CHAUD", "Air", "Écart de température", "°C", -8, 8, 1),
    ("CHALEUR_SOL", "Ce qui le fait naître", "Chaleur du sol", "W/m²", 0, 600, 0), ("EVAPORATION_SOL", "Ce qui le fait naître", "Évaporation du sol", "W/m²", 0, 500, 0), ("BULLE", "Ce qui le fait naître", "Bulle d'air chaud", "°C", 0, 5, 1),
    ("SONDE_RAYONNE", "Ce qui le fait naître", "Froid rayonné par le sommet", "W/m²", 0, 120, 0), ("SOULEVEMENT", "Ce qui le fait naître", "Soulèvement d'un front", "m/s", 0, .3, 2), ("RELIEF", "Ce qui le fait naître", "Montagne", "m", 0, 2500, 0),
    ("CISAILLEMENT", "Vent", "Cisaillement sur 6 km", "m/s", 0, 45, 0), ("VENT_TOURNE", "Vent", "Vent qui tourne avec l'altitude", "", 0, 1, 1), ("PERTURBATION", "Vent", "Rotation de départ", "m/s", 0, 30, 0), ("TOURBILLON", "Vent", "Largeur de cette rotation", "km", .5, 5, 1), ("SONDE_VENT", "Vent", "Force du vent", "%", 0, 250, 0),
    ("PLUIE", "Pluie", "Force de la pluie", "", 0, 3, 1), ("SEUIL_PLUIE", "Pluie", "Eau avant qu'il pleuve", "g/kg", .1, 4, 1),
    ("LARGEUR", "Finesse du calcul", "Largeur du domaine", "km", 2, 100, 1), ("HAUTEUR", "Finesse du calcul", "Hauteur du domaine", "km", .5, 18, 1), ("RESOLUTION", "Finesse du calcul", "Mailles par côté", "", 64, 256, 0),
    ("ETIRE", "Finesse du calcul", "Resserrement au centre", "", 0, 7, 1), ("ETIRE_Z", "Finesse du calcul", "Resserrement près du sol", "", 0, 3.5, 1), ("GRAINE", "Finesse du calcul", "Variante", "", 1, 50, 0),
    ("formation", "Finesse du calcul", "Âge du nuage à l'ouverture", "min", 1, 360, 0), ("ebauche", "Finesse du calcul", "Dont ébauche rapide", "min", 0, 360, 0),
    ("relief", "Aspect, tout de suite", "Relief des bourgeons", "", 0, 1.2, 2), ("bourgeons", "Aspect, tout de suite", "Taille des bourgeons", "", .1, 3, 2), ("vapeur", "Aspect, tout de suite", "Bords vaporeux", "", 0, 1, 2), ("opacite", "Aspect, tout de suite", "Opacité", "1/m", .0003, .3, 4)]
BORNES = {r[0]: r[4:6] for r in REGLAGES}
KM = "LARGEUR", "HAUTEUR"


def valeurs(cle):
    """Les reglages d'une scene, dans les unites de l'atelier. Seuls ceux qui agissent sur elle."""
    _, _, base, reglages, v = SIMULEES[cle]; nuage = exporte.nuage; c = {**nuage.REGLAGES, **(getattr(nuage, base.upper()) if base else {}), "RELIEF": 0, **reglages}; v = {**COMMUN, **v}; couche, mer = c["SONDAGE"] is not None, c["MER"] is not None; r = {}
    for k in BORNES:
        if k.startswith("SONDE_"): x = {"SONDE_EAU": 100., "SONDE_CHAUD": 0., "SONDE_VENT": 100., "SONDE_RAYONNE": c["RAYONNEMENT"][0]}[k] if couche else None
        elif k.islower(): x = v[k]
        elif k in ("TEMPERATURE_SOL", "HUMIDITE_SOL", "HUMIDITE_ALTITUDE", "STABILITE", "INVERSION", "BULLE", "CISAILLEMENT", "VENT_TOURNE", "PERTURBATION"): x = None if couche or (mer and k in ("BULLE", "VENT_TOURNE")) else c[k]
        elif k == "TOURBILLON": x = None if couche or mer else c[k] if c[k] <= 5 else 1.5      # sans rotation de depart, la valeur de nuage.py est celle d'un cyclone
        elif k == "MER": x = c[k]
        elif k in ("ETIRE", "ETIRE_Z"): x = c[k] if v["tuiles"] == 1 else None      # une couche se repete : ses mailles restent egales
        elif k == "RELIEF": x = c[k] or None
        elif k == "SOULEVEMENT": x = c[k] if couche else None
        elif k in ("CHALEUR_SOL", "EVAPORATION_SOL") and mer: x = None
        else: x = c[k] / (1000 if k in KM else 1)
        if x is not None: r[k] = float(x)
    return r


def nom_cle(nom): return "perso_" + (re.sub(r"[^a-z0-9]+", "_", unicodedata.normalize("NFKD", nom).encode("ascii", "ignore").decode().lower()).strip("_") or "scene")


def ajoute(d):
    """Inscrit une recette parmi les scenes. Tout ce qui vient du fichier est verifie : nombres dans leurs bornes, base connue. Rend sa cle."""
    nom = re.sub(r"[|\r\n]", " ", str(d.get("nom", ""))).strip()[:40] or "Ma scène"; base = str(d.get("base", "")); cle = nom_cle(nom)
    if base not in SIMULEES: raise ValueError(f"scène de base inconnue : {base}")
    titre, _, socle, reglages, v = SIMULEES[base]; defaut = valeurs(base); reglages, v = dict(reglages), dict(v); c = {**exporte.nuage.REGLAGES, **reglages}; dit = []
    for k, x in d.get("valeurs", {}).items():
        if k not in defaut: continue
        x = float(x)
        if x != x: raise ValueError(f"valeur illisible : {k}")
        x = min(max(x, BORNES[k][0]), BORNES[k][1]) if abs(x - defaut[k]) > 1e-6 * max(abs(x), 1) else defaut[k]      # une scene d'origine peut depasser les curseurs
        if x == defaut[k]: continue
        dit.append(k)
        if k == "SONDE_RAYONNE": reglages["RAYONNEMENT"] = x, c["RAYONNEMENT"][1]
        elif k.startswith("SONDE_"): eau, chaud, vent = (x / 100 if k == "SONDE_EAU" else 1), (x if k == "SONDE_CHAUD" else 0), (x / 100 if k == "SONDE_VENT" else 1); reglages["SONDAGE"] = [(z, th + chaud, q * eau, u * vent) for z, th, q, u in reglages["SONDAGE"]]
        elif k.islower(): v[k] = x
        else: reglages[k] = 16 * max(4, round(x / 16)) if k == "RESOLUTION" else int(x) if k == "GRAINE" else x * (1000 if k in KM else 1)
    if "PERTURBATION" in dit and "TOURBILLON" in defaut: reglages["TOURBILLON"] = min(max(float(d["valeurs"].get("TOURBILLON", defaut["TOURBILLON"])), .5), 5)
    for k, n in (("camera", 3), ("regard", 2), ("soleil", 2)):
        if k in d.get("vue", {}): v[k] = tuple(float(x) for x in d["vue"][k])[:n]
    if "vitesse" in d.get("vue", {}): v["vitesse"] = float(d["vue"]["vitesse"])
    v["ebauche"] = min(v.get("ebauche", 0), .9 * v["formation"])
    SIMULEES[cle] = nom, f"D'après {titre.lower()}", socle, reglages, v; return cle


def lit():
    """Toutes les recettes gardees, inscrites parmi les scenes. Une recette abimee est signalee, pas fatale."""
    cles, reste = [], sorted(glob.glob(os.path.join(MIENNES, "*.json")), key=os.path.getmtime)
    for _ in range(len(reste)):                                 # une recette peut partir d'une autre
        for f in list(reste):
            try: d = json.load(open(f, encoding="utf-8")); assert d["base"] in SIMULEES; cles.append(ajoute(d)); reste.remove(f)
            except AssertionError: pass
            except Exception as e: print(f"Recette ignorée : {os.path.basename(f)} ({e})"); reste.remove(f)
    return cles


def decrit(dossier, cles):
    """Ce que le jeu doit savoir pour montrer l'atelier : comment lancer ce programme, les curseurs, et leur valeur dans chaque scene."""
    with open(os.path.join(dossier, "atelier.txt"), "w", encoding="utf-8-sig") as f:
        f.write(f"X|{sys.executable}|{os.path.abspath(__file__)}\n"); f.writelines("P|" + "|".join(map(str, r)) + "\n" for r in REGLAGES)
        f.writelines(f"S|{k}|{r}|{x:.6g}\n" for k in cles for r, x in valeurs(k).items())


def scenes(dossier, cles):
    """Remplace dans la liste du menu les scenes personnelles par celles-ci."""
    f = os.path.join(dossier, "scenes.txt"); lignes = [l for l in open(f, encoding="utf-8-sig") if f"|{GROUPE}|" not in l]
    with open(f, "w", encoding="utf-8-sig") as g: g.writelines([f"{k}|{GROUPE}|{SIMULEES[k][0]}|{SIMULEES[k][1]}\n" for k in cles] + lignes)


def genere(demande, dossier):
    exporte.DONNEES = dossier; suivi, t0, dernier = os.path.join(dossier, "progres.txt"), time.time(), [0.]
    def dit(part, texte):
        with open(suivi + ".tmp", "w", encoding="utf-8") as f: f.write(f"{part:.3f}|{texte}")
        os.replace(suivi + ".tmp", suivi)
    def avance(part):
        if time.time() - dernier[0] < .5: return
        dernier[0] = time.time(); reste = (dernier[0] - t0) * (1 / max(part, 1e-3) - 1); dit(.98 * part, "Le nuage se forme" + (f", encore {reste / 60:.0f} min" if part > .05 and reste > 90 else f", encore {reste:.0f} s" if part > .05 else ""))
    try:
        dit(0, "Préparation de l'air"); lit(); d = json.load(open(demande, encoding="utf-8")); cle = ajoute(d); g, c, _ = exporte.depart(cle)
        if g.N > PLUS: raise ValueError(f"{g.N / 1e6:.0f} millions de mailles, c'est trop pour la carte : au plus {PLUS / 1e6:.0f}")
        exporte.AVANCE = avance; exporte.exporte_simulee(cle)
        os.makedirs(MIENNES, exist_ok=True); f = os.path.join(MIENNES, cle + ".json"); json.dump(d, open(f + ".tmp", "w", encoding="utf-8"), ensure_ascii=False, indent=1); os.replace(f + ".tmp", f)
        mes = [k for k in SIMULEES if k.startswith("perso_") and os.path.isfile(os.path.join(dossier, k + ".bin"))]; scenes(dossier, mes); decrit(dossier, [k for k in SIMULEES if not k.startswith("perso_") or k in mes]); dit(1, cle)
    except (Exception, SystemExit) as e: dit(-1, str(e) or type(e).__name__); raise


def verifie():
    import tempfile
    for k in SIMULEES:                                          # sans rien changer, une recette redonne exactement la scene d'origine
        x = SIMULEES[ajoute(dict(nom="copie", base=k, valeurs=valeurs(k)))]; assert x[3] == SIMULEES[k][3] and {**COMMUN, **x[4]} == {**COMMUN, **SIMULEES[k][4]}, (k, x, SIMULEES[k]); del SIMULEES["perso_copie"]
    k = ajoute(dict(nom="Été | n°1", base="altocumulus", valeurs=dict(SONDE_EAU=110, HAUTEUR=99, RESOLUTION=90, HUMIDITE_SOL=3), vue=dict(camera=[1, 2, 3]))); x = SIMULEES[k]; o = SIMULEES["altocumulus"]
    assert k == "perso_ete_n1" and "|" not in x[0] and abs(x[3]["SONDAGE"][2][2] / o[3]["SONDAGE"][2][2] - 1.1) < 1e-9 and x[3]["HAUTEUR"] == 18000 and x[3]["RESOLUTION"] == 96 and "HUMIDITE_SOL" not in x[3] and x[4]["camera"] == (1., 2., 3.)
    k = ajoute(dict(nom="tourne", base="orage", valeurs=dict(valeurs("orage"), PERTURBATION=10))); assert SIMULEES[k][3]["TOURBILLON"] == 1.5
    for faux in (dict(base="../x"), dict(base="orage", valeurs=dict(BULLE="nan"))):
        try: ajoute(faux); assert False, faux
        except ValueError: pass
    global MIENNES; d = tempfile.mkdtemp(); garde, MIENNES = MIENNES, d + "/mes"; open(d + "/scenes.txt", "w", encoding="utf-8-sig").write("orage|G|Orage|x\n"); json.dump(dict(nom="Petit orage", base="orage", valeurs=dict(RESOLUTION=64, HAUTEUR=8, formation=1)), open(d + "/d.json", "w"))
    genere(d + "/d.json", d); MIENNES = garde; assert open(d + "/progres.txt").read() == "1.000|perso_petit_orage" and os.path.getsize(d + "/perso_petit_orage.bin") > 1e4 and open(d + "/scenes.txt", encoding="utf-8-sig").read().count("\n") == 2; print("Tout est bon.")


if __name__ == "__main__":
    if "--test" in sys.argv: verifie()
    elif len(sys.argv) == 3: genere(sys.argv[1], sys.argv[2])
    elif len(sys.argv) == 2: genere(sys.argv[1], exporte.DONNEES)
    else: sys.exit(__doc__)
