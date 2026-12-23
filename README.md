# nuage-simulation

Simulation de nuages (air humide, condensation, chaleur latente, pluie, orage) et visite en temps réel,
avec une lumière calculée d'après la densité d'eau du nuage et des éclairs qui l'illuminent de l'intérieur.

## Installer

```bash
sudo apt install gcc ffmpeg
pip install -r requirements.txt
```

## Utiliser

```bash
python3 nuage.py             # calcule un cumulus -> nuage.npz et nuage.png
python3 nuage.py orage       # ou un orage, avec forte pluie et éclairs
python3 visite.py            # se promener dedans
python3 visite.py --image    # rendu/image.png
python3 visite.py --video    # rendu/video.mp4
```

Les réglages sont en haut de `nuage.py` (humidité, chaleur, stabilité, pluie, résolution)
et de `visite.py` (soleil, gouttes, éclairs, caméra, vidéo). Aucun vent n'est imposé par défaut :
il naît des écarts de température et d'humidité.

| Touche | Action |
|---|---|
| ZQSD + souris | se déplacer (Maj : plus vite) |
| Espace / Ctrl gauche | monter / descendre |
| Flèches | déplacer le soleil |
| `+` / `-` | nuage plus ou moins opaque |
| E | déclencher un éclair |
| P / F / Échap | lecture / photo / quitter |

## Vérifier

```bash
python3 nuage.py --test      # base du nuage, conservation de l'eau, air au repos
python3 nuage.py --equilibre # à la longue, pluie = évaporation (quelques minutes)
python3 visite.py --test     # lumière renvoyée par une couche nuageuse
```

## Fichiers

- `nuage.py`, `nuage.c` : simulation de l'air, de l'eau et de la pluie
- `lumiere.c` : ombre et diffusion de la lumière (soleil, ciel, éclairs) dans le nuage
- `visite.py`, `visite.glsl` : rendu sur la carte graphique
- `vdb.py` : export VDB facultatif pour Unreal, Blender ou Houdini
  (`sudo apt install python3-openvdb`, puis `/usr/bin/python3 vdb.py`)
