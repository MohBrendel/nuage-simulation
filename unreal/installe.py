#!/usr/bin/env python3
"""Installe le plugin dans ton projet Unreal, le compile, prepare la scene et ouvre l'editeur. Ferme Unreal avant.

  python3 unreal/installe.py                              projet et moteur aux endroits habituels
  python3 unreal/installe.py chemin/Nuage.uproject        autre projet (moteur ailleurs : UE=chemin python3 ...)
  python3 unreal/installe.py --scene                      recree aussi la carte Ciel, en perdant ce que tu y as change

A relancer apres chaque git pull. Le plugin reste dans ce depot : rien n'est copie dans ton projet."""
import glob, json, os, shutil, subprocess, sys
ICI = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, ICI)


def inscrit(texte, dossier):
    """Le .uproject, avec le plugin et ce dont scene.py a besoin. Ne touche a rien d'autre."""
    p = json.loads(texte); lieux = p.setdefault("AdditionalPluginDirectories", []); lieux.append(dossier) if dossier not in lieux else None
    plugins = p.setdefault("Plugins", [])
    for nom in ("Nuages", "PythonScriptPlugin", "EditorScriptingUtilities"):
        deja = next((x for x in plugins if x["Name"] == nom), None)
        if deja: deja["Enabled"] = True
        else: plugins.append({"Name": nom, "Enabled": True})
    return json.dumps(p, indent="\t", ensure_ascii=False) + "\n"


def moteur(maison):
    """Le dossier qui contient Engine : celui de UE s'il est donne, sinon le plus recent des endroits habituels."""
    choix = os.environ.get("UE"); lieux = [os.path.expanduser(choix), os.path.dirname(os.path.expanduser(choix).rstrip("/"))] if choix else [d for r in (maison, "") for m in ("UnrealEngine", "UnrealEngine/*") for d in sorted(glob.glob(f"{r}/{m}"), reverse=True)]
    return next((d.rstrip("/") for d in lieux if os.path.isfile(f"{d}/Engine/Binaries/Linux/UnrealEditor")), None)


def lance(quoi, *commande):
    print(f"\n== {quoi}", flush=True); r = subprocess.run(commande)
    if r.returncode: sys.exit(f"\nEchec : {quoi}. Envoie-moi les 40 dernieres lignes ci-dessus.")


def main():
    choix = [a for a in sys.argv[1:] if not a.startswith("--")]; maison = os.path.expanduser("~")
    projets = choix or [p for d in ("Documents/Unreal Projects", "Documents/UnrealProjects", "UnrealProjects", "Unreal Projects", "Documents") for p in glob.glob(f"{maison}/{d}/*/*.uproject")]
    if len(projets) != 1 or not os.path.isfile(projets[0]): sys.exit("Donne le chemin du projet : python3 unreal/installe.py \"chemin/Nuage.uproject\"" + "".join("\n  trouve : " + p for p in projets if os.path.isfile(p)))
    projet = os.path.abspath(projets[0]); ue = moteur(maison)
    if not ue: sys.exit("Unreal introuvable. Lance : UE=/chemin/du/moteur python3 unreal/installe.py   (le dossier qui contient Engine)")
    editeur = f"{ue}/Engine/Binaries/Linux/UnrealEditor"; print("Projet :", projet, "\nUnreal :", ue)
    cibles = glob.glob(os.path.join(os.path.dirname(projet), "Source/*Editor.Target.cs"))
    if not cibles: sys.exit("Ce projet n'a pas de code C++ : dans Unreal, Tools > New C++ Class, puis relance.")
    if subprocess.run(["pgrep", "-x", "UnrealEditor"], capture_output=True).returncode == 0: sys.exit("Unreal est ouvert : enregistre, ferme-le, puis relance.")

    avant = open(projet, encoding="utf-8-sig").read(); apres = inscrit(avant, ICI)
    if json.loads(avant) != json.loads(apres): shutil.copy2(projet, projet + ".avant-nuages"); open(projet, "w", encoding="utf-8").write(apres); print("Plugin inscrit dans", projet)
    import exporte; [exporte.exporte(nom) for nom in ("orage", "nuage", "tornade", "cyclone")]
    lance("Compilation du plugin (quelques minutes la premiere fois)", f"{ue}/Engine/Build/BatchFiles/Linux/Build.sh", os.path.basename(cibles[0])[:-len(".Target.cs")], "Linux", "Development", f"-project={projet}", "-waitmutex")
    carte = os.path.join(os.path.dirname(projet), "Content/Nuages/Ciel.umap")
    if "--scene" in sys.argv or not os.path.isfile(carte):
        lance("Creation de la scene (Unreal s'ouvre puis se referme ; long la premiere fois)", editeur, projet, f"-ExecutePythonScript={ICI}/scene.py", "-stdout", "-FullStdOutLogOutput", "-nosplash")
        if not os.path.isfile(carte): sys.exit("La scene n'a pas ete creee. Envoie-moi les lignes contenant « Python » ou « Nuages » ci-dessus.")
    print("\n== Ouverture d'Unreal : appuie sur Play (Alt+P). Fleches et souris pour voler, E et Q pour monter et descendre, Echap pour quitter.", flush=True)
    subprocess.Popen([editeur, projet, "/Game/Nuages/Ciel"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)


if __name__ == "__main__":
    if "--test" in sys.argv:
        a = inscrit('{"FileVersion": 3, "Modules": [{"Name": "Nuage"}], "Plugins": [{"Name": "ModelingToolsEditorMode", "Enabled": true}]}', "/x"); assert inscrit(a, "/x") == a and '"Name": "Nuage"' in a and a.count("Enabled") == 4
        print("Tout est bon.")
    else: main()
