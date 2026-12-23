# nuage-simulation

Simulation d'un cumulus (air humide, condensation, chaleur latente) et visite en temps réel,
avec une lumière calculée d'après la densité d'eau du nuage.

## Installer

```bash
sudo apt install gcc ffmpeg
pip install -r requirements.txt
```

## Utiliser

```bash
python3 nuage.py             # calcule le nuage -> nuage.npz et nuage.png
python3 visite.py            # se promener dedans
python3 visite.py --image    # rendu/image.png
python3 visite.py --video    # rendu/video.mp4
```

Les réglages sont en haut de `nuage.py` (humidité, chaleur, vent, stabilité, résolution)
et de `visite.py` (soleil, gouttes, caméra, vidéo).

| Touche | Action |
|---|---|
| ZQSD + souris | se déplacer (Maj : plus vite) |
| Espace / Ctrl gauche | monter / descendre |
| Flèches | déplacer le soleil |
| `+` / `-` | nuage plus ou moins opaque |
| P / F / Échap | lecture / photo / quitter |

## Vérifier

```bash
python3 nuage.py --test      # base du nuage, conservation de l'eau, air au repos
python3 visite.py --test     # lumière renvoyée par une couche nuageuse
```

## Fichiers

- `nuage.py`, `nuage.c` : simulation de l'air et de l'eau
- `lumiere.c` : ombre et diffusion de la lumière dans le nuage
- `visite.py`, `visite.glsl` : rendu sur la carte graphique
- `vdb.py` : export VDB facultatif pour Unreal, Blender ou Houdini
  (`sudo apt install python3-openvdb`, puis `/usr/bin/python3 vdb.py`)
