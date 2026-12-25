#!/usr/bin/env python3
"""Installe le plugin dans ton projet Unreal, le compile, prepare la scene et ouvre l'editeur. Ferme Unreal avant.

  python3 unreal/installe.py                              projet et moteur aux endroits habituels
  python3 unreal/installe.py chemin/Nuage.uproject        autre projet (moteur ailleurs : UE=chemin python3 ...)
  python3 unreal/installe.py --jeu                        compile un vrai jeu, sans l'editeur, et le lance (10 a 30 minutes la premiere fois)
  python3 unreal/installe.py --scene                      recree la carte Ciel (fait d'office si scene.py a change ; l'ancienne va dans Saved)

A relancer apres chaque git pull. Le plugin reste dans ce depot : rien n'est copie dans ton projet."""
import glob, hashlib, json, os, shutil, subprocess, sys, time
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


def sm5(texte):
    """DefaultEngine.ini, en niveau graphique SM5 sous Linux : SM6 exige les « mesh shaders », absents des cartes RX 5000. Exposition en EV100, l'unite dans laquelle Nuages.cpp fixe son minimum."""
    cle = "r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"; texte = ini(texte, "[/Script/Engine.RendererSettings]", cle + "=", [cle + "=True"])
    return ini(texte, "[/Script/LinuxTargetPlatform.LinuxTargetSettings]", "TargetedRHIs=", ["-TargetedRHIs=SF_VULKAN_SM6", "+TargetedRHIs=SF_VULKAN_SM5"])


def accueil(texte):
    """DefaultEngine.ini : le jeu compile s'ouvre sur notre carte."""
    # Unreal 5.8 prepare d'avance un shader que le pilote AMD de Linux ne sait pas compiler, et le jeu s'arrete (ACO ERROR store_deref) : forums.unrealengine.com/t/2771073
    texte = ini(texte, "[ConsoleVariables]", "r.PSOPrecaching", ["r.PSOPrecaching=0"])
    return ini(texte, "[/Script/EngineSettings.GameMapsSettings]", "GameDefaultMap=", ["GameDefaultMap=/Game/Nuages/Ciel.Ciel"])


def ini(texte, section, cle, regle):
    """Remplace une cle d'une section, ou l'ajoute. Ne touche a rien d'autre."""
    dedans, lignes = False, []
    for l in texte.splitlines():
        if l.strip().startswith("["): dedans = l.strip() == section
        if not (dedans and l.strip().lstrip("+-!.").startswith(cle)): lignes.append(l)
    if section not in map(str.strip, lignes): lignes += ["", section]
    i = [l.strip() for l in lignes].index(section) + 1
    return "\n".join(lignes[:i] + regle + lignes[i:]) + "\n"


def change(chemin, fonction, quoi):
    """Modifie un fichier du projet, en gardant l'original a cote la premiere fois."""
    avant = open(chemin, encoding="utf-8-sig").read(); apres = fonction(avant)
    if avant == apres: return
    if not os.path.exists(chemin + ".avant-nuages"): shutil.copy2(chemin, chemin + ".avant-nuages")
    open(chemin, "w", encoding="utf-8").write(apres); print(quoi, ":", chemin)


def moteur(maison):
    """Le dossier qui contient Engine : celui de UE s'il est donne, sinon le plus recent des endroits habituels."""
    choix = os.environ.get("UE"); lieux = [os.path.expanduser(choix), os.path.dirname(os.path.expanduser(choix).rstrip("/"))] if choix else [d for r in (maison, "") for m in ("UnrealEngine", "UnrealEngine/*") for d in sorted(glob.glob(f"{r}/{m}"), reverse=True)]
    return next((d.rstrip("/") for d in lieux if os.path.isfile(f"{d}/Engine/Binaries/Linux/UnrealEditor")), None)


def lance(quoi, *commande):
    print(f"\n== {quoi}", flush=True); r = subprocess.run(commande)
    if r.returncode: sys.exit(f"\nEchec : {quoi}. Envoie-moi les 40 dernieres lignes ci-dessus.")


def jeu(projet, ue):
    """Compile le jeu dans le dossier Jeu du projet, y pose les scenes, puis le lance."""
    d = os.path.dirname(projet); change(os.path.join(d, "Config/DefaultEngine.ini"), accueil, "Reglages du jeu"); sortie = os.path.join(d, "Jeu")
    lance("Compilation du jeu (10 a 30 minutes la premiere fois)", f"{ue}/Engine/Build/BatchFiles/RunUAT.sh", "BuildCookRun", f"-project={projet}", "-noP4", "-utf8output", "-platform=Linux", "-clientconfig=Development", "-build", "-cook", "-map=/Game/Nuages/Ciel", "-stage", "-pak", "-archive", f"-archivedirectory={sortie}")
    lanceur = sorted(glob.glob(f"{sortie}/Linux*/*.sh")); contenu = glob.glob(f"{sortie}/Linux*/*/Content")
    if not lanceur or not contenu: sys.exit(f"Le jeu compile est introuvable dans {sortie}. Envoie-moi les 40 dernieres lignes ci-dessus.")
    shutil.copytree(f"{ICI}/Nuages/Donnees", os.path.join(contenu[0], "NuagesDonnees"), dirs_exist_ok=True, ignore=shutil.ignore_patterns("*.wav"))
    print(f"\n== Jeu pret. Pour le relancer sans rien recompiler :\n\"{lanceur[0]}\"", flush=True)
    subprocess.Popen([lanceur[0]], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)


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

    change(projet, lambda a: inscrit(a, ICI), "Plugin inscrit"); change(os.path.join(os.path.dirname(projet), "Config/DefaultEngine.ini"), sm5, "Niveau graphique SM5")
    print("\n== Scenes (la carte graphique forme les nuages d'avance : quelques minutes, une seule fois)", flush=True); import exporte; exporte.exporte_tout()
    lance("Compilation du plugin (quelques minutes la premiere fois)", f"{ue}/Engine/Build/BatchFiles/Linux/Build.sh", os.path.basename(cibles[0])[:-len(".Target.cs")], "Linux", "Development", f"-project={projet}", "-waitmutex")
    carte = os.path.join(os.path.dirname(projet), "Content/Nuages/Ciel.umap")
    # La carte est refaite quand scene.py a change ; l'ancienne est gardee dans Saved
    marque, version = os.path.join(os.path.dirname(projet), "Saved/nuages_scene.txt"), hashlib.sha1(open(f"{ICI}/scene.py", "rb").read()).hexdigest()
    if "--scene" in sys.argv or not os.path.isfile(carte) or not os.path.isfile(marque) or open(marque).read() != version:
        os.makedirs(os.path.dirname(marque), exist_ok=True); os.environ["NUAGES_ICI"] = ICI
        if os.path.isfile(carte): shutil.move(carte, os.path.join(os.path.dirname(marque), time.strftime("Ciel_%Y%m%d_%H%M%S.umap")))
        lance("Creation de la scene (Unreal s'ouvre puis se referme ; long la premiere fois)", editeur, projet, f"-ExecutePythonScript={ICI}/scene.py", "-stdout", "-FullStdOutLogOutput", "-nosplash")
        if not os.path.isfile(carte): sys.exit("La scene n'a pas ete creee. Envoie-moi les lignes contenant « Python » ou « Nuages » ci-dessus.")
        open(marque, "w").write(version)
    if "--jeu" in sys.argv: return jeu(projet, ue)
    print("\n== Ouverture d'Unreal : appuie sur Play (Alt+P). ZQSD et souris pour voler, Maj pour aller vite, E et A pour monter et descendre, Tab pour le menu, Echap pour quitter.", flush=True)
    subprocess.Popen([editeur, projet, "/Game/Nuages/Ciel"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)


if __name__ == "__main__":
    if "--test" in sys.argv:
        a = inscrit('{"FileVersion": 3, "Modules": [{"Name": "Nuage"}], "Plugins": [{"Name": "ModelingToolsEditorMode", "Enabled": true}]}', "/x"); assert inscrit(a, "/x") == a and '"Name": "Nuage"' in a and a.count("Enabled") == 4
        for x in ("", "[A]\nb=1\n", "[/Script/LinuxTargetPlatform.LinuxTargetSettings]\n+TargetedRHIs=SF_VULKAN_SM6\nc=2\n[/Script/WindowsTargetPlatform.WindowsTargetSettings]\n+TargetedRHIs=PCD3D_SM6\n"):
            b = sm5(x); assert sm5(b) == b and b.count("+TargetedRHIs=SF_VULKAN_SM5") == b.count("ExtendDefaultLuminanceRange=True") == 1 and "+TargetedRHIs=SF_VULKAN_SM6" not in b and all(l in b for l in x.splitlines() if "VULKAN" not in l)
        for x in ("", "[/Script/EngineSettings.GameMapsSettings]\nGameDefaultMap=/Engine/Maps/X\nEditorStartupMap=/Game/Y\n"): b = accueil(x); assert accueil(b) == b and b.count("GameDefaultMap=") == b.count("r.PSOPrecaching=0") == 1 and ("EditorStartupMap=/Game/Y" in b) == ("Editor" in x)
        print("Tout est bon.")
    else: main()
