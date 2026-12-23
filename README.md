# nuage-simulation

Simulation de nuages (air humide, condensation, chaleur latente, pluie, glace, orage) et visite en temps réel,
avec une lumière calculée d'après la densité d'eau du nuage et des éclairs qui l'illuminent de l'intérieur.
Le tout au-dessus d'un paysage de montagnes et de lacs qui agit sur l'air : les nuages naissent sur les crêtes.

## Installer

```bash
sudo apt install gcc ffmpeg
pip install -r requirements.txt
```

## Le plus simple : le panneau

```bash
python3 panneau.py           # ouvre les réglages dans le navigateur
```

Choisis une scène, règle, calcule, visite. La page n'est visible que de ta machine.

## En ligne de commande

```bash
python3 nuage.py             # calcule un cumulus -> nuage.npz et nuage.png
python3 nuage.py orage       # ou un orage, avec enclume de glace, pluie et éclairs
python3 nuage.py foehn       # ou un vent humide qui franchit une chaîne
python3 nuage.py journee     # ou 24 heures : soleil qui tourne, brises de pente, nuages d'après-midi, nuit
python3 atlas.py Altocumulus lenticularis   # ou n'importe quel nuage, dessiné d'après son nom
python3 atlas.py --liste     # tous les noms possibles
python3 visite.py            # se promener dedans
python3 visite.py --image    # rendu/image.png
python3 visite.py --video    # rendu/video.mp4
```

Les réglages sont en haut de `nuage.py` (humidité, chaleur, stabilité, pluie, relief, résolution)
et de `visite.py` (soleil, gouttes, éclairs, caméra, vidéo). Aucun vent n'est imposé par défaut :
il naît des écarts de température et d'humidité. `RESOLUTION` doit être un multiple de 16.

| Touche | Action |
|---|---|
| ZQSD + souris | se déplacer (Maj : plus vite) |
| Espace / Ctrl gauche | monter / descendre |
| Flèches | déplacer le soleil |
| `+` / `-` | nuage plus ou moins opaque |
| E / N | déclencher un éclair / changer de phénomène électrique |
| P / R | lecture ou pause / marche arrière |
| Page haut / Page bas | accélérer / ralentir le temps (de 1/16 à 16 fois) |
| X / C | image précédente / suivante |
| Début / Fin | aller au début / à la fin |
| Clic maintenu | glisser dans la barre du temps |
| J | remettre le soleil à l'heure simulée (journée) |
| F / Échap | photo / quitter |

Le tonnerre est calculé d'après la forme de l'éclair et ta distance. Il est joué par `pw-play`, `paplay` ou `aplay`,
présents sur la plupart des Linux. `SON = 0` le coupe, `BRUME` règle les rayons de soleil.

## L'atlas

`atlas.py` ne simule rien : il **dessine** un nuage d'après son nom officiel (OMM), avec ses espèces, variétés, particularités,
nuages annexes et origines. Les codes marchent aussi (`Ac str tr un`), comme les noms courants (`mammatus`, `mer de nuages`).
Un nom que l'OMM n'admet pas est refusé. Un nuage né d'un autre (`Stratocumulus cumulogenitus`) se transforme au fil du temps.

## Les phénomènes électriques

`PHENOMENE` dans `visite.py`, la touche N ou le panneau : éclairs dans le nuage, de nuage à nuage, vers l'air, vers le sol (négatif, positif,
par ciel bleu), ascendant, araignée, en chapelet, en nappe, de chaleur, de panache, en boule, feu de Saint-Elme, et au-dessus des orages :
farfadets, halo, elfe, jet bleu, jet géant. Un elfe dure 1 ms et un farfadet 10 ms : ils sont étirés pour être visibles.

## Vérifier

```bash
python3 nuage.py --test      # base du nuage, eau et énergie conservées, air au repos
python3 nuage.py --equilibre # à la longue, pluie = évaporation (quelques minutes)
python3 visite.py --test     # lumière renvoyée par une couche nuageuse
python3 atlas.py --test      # noms admis et refusés
```

## Fichiers

- `nuage.py`, `nuage.c` : simulation de l'air, de l'eau, de la pluie et de la glace
- `simd.h` : calcul vectoriel AVX2 ou AVX-512 (processeur de 2015 ou plus récent)
- `lumiere.c` : ombre et diffusion de la lumière (soleil, ciel, éclairs) dans le nuage
- `atlas.py` : dessin des nuages de l'atlas ; `electrique.py` : phénomènes électriques
- `visite.py`, `visite.glsl` : rendu sur la carte graphique
- `vdb.py` : export VDB facultatif pour Unreal, Blender ou Houdini
  (`sudo apt install python3-openvdb`, puis `/usr/bin/python3 vdb.py`)
