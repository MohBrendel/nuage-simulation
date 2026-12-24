#!/usr/bin/env python3
"""Panneau de reglages dans le navigateur : choisir une scene, regler, calculer, visiter.

  python3 panneau.py        ouvre http://127.0.0.1:8765 (visible de cette machine seulement). Ctrl+C pour arreter.
"""
import json, os, re, subprocess, sys, threading, webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import atlas, electrique, nuage, scenes, visite

PORT, ICI = 8765, nuage.ICI
SCENES = {"cumulus": {}, "orage": nuage.ORAGE, "foehn": nuage.FOEHN, "journee": nuage.JOURNEE, "supercellule": nuage.SUPERCELLULE, "cyclone": nuage.CYCLONE}
# cle : (nom, unite, min, max, pas, aide). Les valeurs de depart viennent de nuage.py et visite.py.
AIR = {
    "TEMPERATURE_SOL": ("Température au sol", "°C", -10, 40, 1, "De l'air, au départ"),
    "HUMIDITE_SOL": ("Humidité près du sol", "%", 20, 98, 1, "Plus humide : base des nuages plus basse"),
    "HUMIDITE_ALTITUDE": ("Humidité en altitude", "%", 5, 90, 1, "Air sec : bords grignotés"),
    "STABILITE": ("Stabilité", "K/km", 2.5, 8, .1, "Faible : le nuage monte haut. Forte : il s'écrase"),
    "COUCHE_BRASSEE": ("Air brassé par le soleil", "m", 100, 2500, 100, "Épaisseur au départ, faible au petit matin"),
    "INVERSION": ("Couvercle d'air chaud", "°C", 0, 5, .1, "Retient les petites bulles, comme avant un orage"),
}
SOL = {
    "CHALEUR_SOL": ("Chaleur du sol", "W/m²", 0, 800, 10, "Soleil fort : 300 à 500"),
    "EVAPORATION_SOL": ("Évaporation", "W/m²", 0, 500, 10, "Humidité que le sol apporte à l'air"),
    "RAYON_CHAUD": ("Taille de la zone chaude", "m", 300, 12000, 100, "Au maximum, tout le sol chauffe pareil"),
    "HEURE": ("Heure de départ", "h", 0, 23, 1, "Heure solaire"),
    "JOUR": ("Jour de l'année", "", 1, 365, 1, "172 : 21 juin. 355 : 21 décembre"),
    "LATITUDE": ("Latitude", "°", -65, 65, 1, "France : 42 à 51"),
}
RELIEF = {
    "RELIEF": ("Hauteur des montagnes", "m", 0, 3000, 50, "0 : plaine"),
    "CHAINE": ("Chaîne en travers du vent", "", 0, 1, 1, "Sinon, un massif isolé"),
    "VENT": ("Vent venu d'ailleurs", "m/s", 0, 35, 1, "À 0, tout le vent naît de la convection"),
    "CISAILLEMENT": ("Écart de vent entre 0 et 6 km", "m/s", 0, 45, 1, "Dès 20, un orage peut se mettre à tourner"),
    "VENT_TOURNE": ("Vent qui tourne près du sol", "", 0, 1, .1, "1 : favorable aux tornades"),
    "BULLE": ("Bulle chaude au départ", "°C", 0, 6, .5, "Déclenche l'orage"),
}
MER = {
    "MER": ("Température de la mer", "°C", 15, 33, .5, "Elle nourrit le cyclone. Dès 26 en général"),
    "PERTURBATION": ("Tourbillon de départ", "m/s", 0, 30, 1, "Un cyclone ne naît pas de rien"),
    "TOURBILLON": ("Rayon du tourbillon", "km", 30, 300, 10, "Avant réduction. Large : œil plus grand"),
    "ECHELLE": ("Réduction", "×", 1, 20, 1, "Distances et durées divisées d'autant"),
}
PLUIE = {
    "PLUIE": ("Force de la pluie", "×", 0, 5, .1, "1 : normale. 3 : le nuage se vide vite"),
    "SEUIL_PLUIE": ("Eau avant la pluie", "g/kg", .1, 3, .1, "Petit : pluie précoce"),
}
CALCUL = {
    "DUREE": ("Durée simulée", "min", 10, 2880, 5, ""),
    "INTERVALLE": ("Une image toutes les", "s", 5, 600, 5, "Moins de 120 s : les détails suivent le vent"),
    "LARGEUR": ("Largeur du domaine", "m", 3200, 96000, 400, ""),
    "HAUTEUR": ("Plafond", "m", 3000, 16000, 500, "Au moins 12 000 m pour un orage"),
    "GRAINE": ("Tirage au hasard", "", 1, 99, 1, "Change la forme du nuage et des montagnes"),
}
RESOLUTIONS = [48, 64, 96, 128, 144, 160, 192]
VUE = {
    "SOLEIL_HAUTEUR": ("Hauteur du soleil", "°", -12, 85, 1, "Négatif : crépuscule et nuit"),
    "SOLEIL_COTE": ("Côté du soleil", "°", 0, 180, 5, "0 : dans le dos. 170 : contre-jour"),
    "DISTANCE": ("Recul de la caméra", "×", .2, 2, .05, "En largeurs de domaine"),
    "ALTITUDE": ("Hauteur de la caméra", "km", .02, 6, .02, "Au-dessus du sol"),
    "BRUME": ("Brume", "", 0, 10, .5, "Forte : rayons de soleil marqués"),
    "GOUTTES": ("Gouttes par cm³", "", 30, 800, 10, "Mer 50, campagne 150, ville polluée 600"),
    "ECLAIRS": ("Fréquence des éclairs", "×", 0, 10, .5, "1 : celle de la simulation"),
    "SON": ("Volume du son", "", 0, 2, .1, "Vent, pluie, grêle, tonnerre. 0 : muet"),
    "SECONDES": ("Durée de la vidéo", "s", 3, 60, 1, ""),
    "VITESSE": ("Vitesse du temps", "×", -8, 8, .25, "0,25 : ralenti. Négatif : à reculons"),
}
GROUPES = [("Air", AIR), ("Sol et soleil", SOL), ("Relief et vent", RELIEF), ("Mer", MER), ("Pluie", PLUIE), ("Calcul", CALCUL)]
BORNES = {k: v for _, g in GROUPES for k, v in g.items()}
TABLES = {"especes": atlas.ESPECES, "Variétés": atlas.VARIETES, "Particularités": atlas.PARTICULARITES, "Nuages annexes": atlas.ANNEXES, "Origine particulière": atlas.SPECIAUX}
ATLAS = {"genres": {g: {**{t: [k for k, v in table.items() if g in v] for t, table in TABLES.items()}, "usuelle": atlas.USUELLES.get(g),
                        "meres": [m[:-2] + "o" + s for i, s in enumerate(("genitus", "mutatus")) for m in atlas.GENRES if m in atlas._(atlas.MERES[g][i])]} for g in atlas.GENRES},
         "autres": [*atlas.HAUTS, *atlas.RELIEFS], "courants": list(atlas.COURANTS)}
taches, verrou = {}, threading.Lock()       # "calcul" et "visite" : un de chaque au plus


def nettoie(valeurs, bornes):
    """Ne garde que les reglages connus, en nombres, dans leurs bornes."""
    s = {}
    for k, v in valeurs.items():
        if k == "RESOLUTION" and bornes is BORNES:
            if v not in RESOLUTIONS: raise ValueError("résolution inconnue")
            s[k] = v
        elif k in bornes and isinstance(v, (int, float)) and not isinstance(v, bool):
            _, _, bas, haut, pas, _ = bornes[k]
            if not bas <= v <= haut: raise ValueError(f"{bornes[k][0]} : entre {bas} et {haut}")
            s[k] = int(v) if float(pas).is_integer() and float(v).is_integer() else v
            if k == "RAYON_CHAUD" and v >= haut: s[k] = 1e7                        # sol chauffe partout pareil
        else: raise ValueError(f"réglage inconnu : {k}")
    return s


def lance(nom, commande, duree=None):
    with verrou:
        t = taches.get(nom)
        if t and t["p"].poll() is None: raise ValueError("Un calcul tourne déjà" if nom == "calcul" else "Une visite ou un rendu est déjà ouvert")
        p = subprocess.Popen([sys.executable, "-u", "-W", "ignore", *commande], cwd=ICI, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        t = taches[nom] = {"p": p, "part": 0., "lignes": [], "arret": False, "genre": commande[0][:-3] if commande[0] in ("atlas.py", "scenes.py") else commande[1] if nom == "calcul" else ("--image" in commande and "image") or ("--video" in commande and "video") or "visite"}

    def suit():
        for ligne in p.stdout:
            t["lignes"] = (t["lignes"] + [ligne.rstrip()])[-40:]
            m = re.match(r"\s*(\d+) min \|", ligne) if duree else re.match(r"(\d+)/(\d+) images", ligne)
            if m: t["part"] = min(int(m[1]) / (duree or int(m[2])), 1)
    threading.Thread(target=suit, daemon=True).start()


def etat():
    s = {"nuage": os.path.exists(os.path.join(ICI, "nuage.npz"))}
    for nom, t in taches.items():
        code = t["p"].poll(); s[nom] = {"part": t["part"], "genre": t["genre"], "ligne": t["lignes"][-1] if t["lignes"] else "", "bilan": [l for l in t["lignes"] if re.match(r"Eau évap|Vers 300|\d+ pas", l)],
            "etat": "cours" if code is None else "arret" if t["arret"] else "fini" if code == 0 else "erreur", "erreur": "\n".join(t["lignes"][-6:]) if code else ""}
    return s


class Page(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def rend(self, code, corps, genre="application/json; charset=utf-8"):
        corps = corps if isinstance(corps, bytes) else json.dumps(corps, ensure_ascii=False).encode()
        self.send_response(code); self.send_header("Content-Type", genre); self.send_header("Content-Length", str(len(corps)))
        self.send_header("Cache-Control", "no-store"); self.end_headers(); self.wfile.write(corps)

    def permis(self):
        # Un autre site ouvert dans le navigateur ne doit pas pouvoir piloter le panneau
        return self.headers.get("Host") in (f"127.0.0.1:{PORT}", f"localhost:{PORT}")

    def do_GET(self):
        if not self.permis(): return self.rend(403, {})
        u = self.path.split("?")[0]
        if u == "/": return self.rend(200, open(os.path.join(ICI, "panneau.html"), "rb").read(), "text/html; charset=utf-8")
        if u == "/etat": return self.rend(200, etat())
        if u == "/choix":
            depart = {**nuage.REGLAGES}; vue = {k: getattr(visite, k) for k in VUE}
            return self.rend(200, {"scenes": {n: {**depart, **s} for n, s in SCENES.items()}, "groupes": GROUPES, "vue": VUE, "vue_depart": vue, "resolutions": RESOLUTIONS, "atlas": ATLAS, "observer": {k: [t, d, g, v.get("phenomene", "naturel")] for k, (t, d, g, _, v) in scenes.tout().items()}, "phenomenes": {k: v[0] for k, v in electrique.NOMS.items()}})
        f = {"/nuage.png": ("nuage.png", "image/png"), "/image.png": ("rendu/image.png", "image/png"), "/video.mp4": ("rendu/video.mp4", "video/mp4")}.get(u)
        if f and os.path.exists(os.path.join(ICI, f[0])): return self.rend(200, open(os.path.join(ICI, f[0]), "rb").read(), f[1])
        self.rend(404, {})

    def do_POST(self):
        if not self.permis() or self.headers.get("X-Nuage") != "1": return self.rend(403, {})
        try:
            d = json.loads(self.rfile.read(min(int(self.headers.get("Content-Length", 0)), 20000)) or "{}")
            if self.path == "/calcul":
                scene, r = d["scene"], nettoie(d["reglages"], BORNES)
                if scene not in SCENES: raise ValueError("scène inconnue")
                lance("calcul", ["nuage.py", scene, "--reglages", json.dumps(r)], r.get("DUREE") or {**nuage.REGLAGES, **SCENES[scene]}["DUREE"])
            elif self.path == "/atlas": lance("calcul", ["atlas.py", *atlas.analyse(str(d["nom"])[:200]).nom.split()])        # analyse refuse tout mot inconnu
            elif self.path == "/scene":
                nom = d["nom"]; toutes = scenes.tout()
                if nom not in toutes: raise ValueError("scène inconnue")
                commande = toutes[nom][3]; lance("calcul", ["scenes.py", nom], {**nuage.REGLAGES, **SCENES.get(commande[1], {}), **json.loads(commande[-1])}["DUREE"] if commande[0] == "nuage.py" else None)
            elif self.path == "/visite":
                ph = d.get("phenomene", "naturel")
                if ph not in electrique.NOMS: raise ValueError("phénomène inconnu")
                mode = {"visite": [], "image": ["--image"], "video": ["--video"]}[d["mode"]]
                lance("visite", ["visite.py", *mode, "--reglages", json.dumps({**nettoie(d["reglages"], VUE), "PHENOMENE": ph})])
            elif self.path == "/arret":
                t = taches.get(d["nom"])
                if t and t["p"].poll() is None: t["arret"] = True; t["p"].terminate()
            else: return self.rend(404, {})
            self.rend(200, etat())
        except (ValueError, KeyError, TypeError) as e: self.rend(400, {"erreur": str(e)})


if __name__ == "__main__":
    try: serveur = ThreadingHTTPServer(("127.0.0.1", PORT), Page)
    except OSError: sys.exit(f"Le panneau tourne sans doute deja : ouvre http://127.0.0.1:{PORT}")
    print(f"Panneau : http://127.0.0.1:{PORT}   (Ctrl+C pour arreter)")
    if "--sans-navigateur" not in sys.argv: threading.Timer(.4, webbrowser.open, [f"http://127.0.0.1:{PORT}"]).start()
    try: serveur.serve_forever()
    except KeyboardInterrupt: pass
    finally:
        for t in taches.values():
            if t["p"].poll() is None: t["p"].terminate()
