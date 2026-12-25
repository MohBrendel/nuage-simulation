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

## Une scène prête par phénomène

```bash
python3 scenes.py            # la liste : tornade, cyclone, grêle, averse, orage de nuit, farfadet...
python3 scenes.py tornade    # calcule, place la caméra, le soleil et le bon moment
python3 visite.py
```

La même liste est dans le panneau, sous « À observer ». Les tempêtes sont simulées, les phénomènes électriques se montrent sur un orage de l'atlas.

## Tornades et cyclones

Ils ne sont pas dessinés d'avance : change les conditions et ils n'apparaissent plus.

- **Cyclone** : mer chaude, rotation de la Terre, léger tourbillon de départ. Avec une mer à 22 °C ou un vent cisaillé, il ne prend pas ; à l'équateur, il s'affaiblit au bout de quelques heures.
  Il est **réduit dix fois** (`ECHELLE`) : distances et durées divisées par 10, rotation de la Terre et échanges avec la mer multipliés d'autant, comme
  dans la méthode DARE (Kuang 2005). Un vrai cyclone demanderait un domaine de 800 km.
- **Tornade** : on regarde de près sous un orage qui tourne. L'air instable et cette rotation large (12 m/s à 1,5 km) sont donnés, le resserrement ne l'est pas.
  Hors d'Unreal, l'entonnoir est plus fin que la grille : sa place et sa largeur sont tirées du tourbillon simulé, là où la pression baisse assez pour que l'air se condense.
- **Supercellule** : l'orage entier, avec le vent qui change en montant. Il tourne, mais une tornade y reste rare, comme en vrai.

## Un monde entier

```bash
python3 monde.py             # deux heures au-dessus d'une terre chaude, puis : python3 visite.py
python3 monde.py 12 45       # ailleurs : latitude, longitude
python3 planete.py           # la météo de toute la planète, dans rendu/planete.png
```

- **La planète** est une vraie sphère, sans pôle ni couture. L'air et l'eau y passent d'une maille à l'autre sans perte : pluie, évaporation, sol, rivières, mer.
- **Autour de toi**, un domaine fin fait naître les nuages d'après cette météo. Il te suit et rend sa pluie à la planète, qui tient les comptes.
- Elle est dix fois plus petite que la Terre (4 000 km de tour) et tourne dix fois plus vite sur elle-même, pour garder les mêmes tempêtes. Le jour dure 24 h.
  `RAYON`, `ROTATION`, `JOUR`, `SAISON` et `MERS` se règlent en tête de `planete.py`.
- Le relief est provisoire. Pour mettre le tien, il suffit d'une fonction `altitude` qui rend toujours la même hauteur au même endroit.

## En ligne de commande

```bash
python3 nuage.py             # calcule un cumulus -> nuage.npz et nuage.png
python3 nuage.py orage       # ou un orage, avec enclume de glace, pluie et éclairs
python3 nuage.py foehn       # ou un vent humide qui franchit une chaîne
python3 nuage.py journee     # ou 24 heures : soleil qui tourne, brises de pente, nuages d'après-midi, nuit
python3 nuage.py tornade     # ou supercellule, ou cyclone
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

Le son est calculé, rien n'est enregistré : vent, pluie, grêle et grondement de la tornade d'après ce qui se passe autour de la caméra, tonnerre d'après
la forme de l'éclair et ta distance. Il passe par `pacat`, `pw-play`, `paplay` ou `aplay`, présents sur la plupart des Linux, et par la bande-son des vidéos. `SON = 0` le coupe, `BRUME` règle les rayons de soleil.

## L'atlas

`atlas.py` ne simule rien : il **dessine** un nuage d'après son nom officiel (OMM), avec ses espèces, variétés, particularités,
nuages annexes et origines. Les codes marchent aussi (`Ac str tr un`), comme les noms courants (`mammatus`, `mer de nuages`).
Un nom que l'OMM n'admet pas est refusé. Un nuage né d'un autre (`Stratocumulus cumulogenitus`) se transforme au fil du temps.

## Les phénomènes électriques

`PHENOMENE` dans `visite.py`, la touche N ou le panneau : éclairs dans le nuage, de nuage à nuage, vers l'air, vers le sol (négatif, positif,
par ciel bleu), ascendant, araignée, en chapelet, en nappe, de chaleur, de panache, en boule, feu de Saint-Elme, et au-dessus des orages :
farfadets, halo, elfe, jet bleu, jet géant. Un elfe dure 1 ms et un farfadet 10 ms : ils sont étirés pour être visibles.

## Dans Unreal Engine 5.8

```bash
python3 unreal/installe.py                         # Unreal fermé ; à relancer après chaque git pull
python3 unreal/installe.py --jeu                   # compile un vrai jeu, sans l'éditeur, dans le dossier Jeu du projet
python3 unreal/installe.py "chemin/Nuage.uproject" # si le projet n'est pas trouvé tout seul
```

Le script inscrit le plugin dans ton projet C++, le compile, prépare les scènes, crée la carte `Nuages/Ciel` et ouvre l'éditeur. Appuie sur Play.
ZQSD et souris pour voler, Maj pour aller 6 fois plus vite, E ou Espace pour monter, A ou Ctrl pour descendre, molette pour régler la vitesse. Menu ouvert, garde un bouton de la souris appuyé sur le ciel pour regarder autour. **Tab** (ou M) ouvre le menu. À gauche : la scène, la vitesse du temps, le son, la netteté (la baisser si l'image rame) et la finesse du calcul. À droite, quatre onglets : ciel, vue scientifique, atelier, bac à sable.

**Le ciel.** Règle le soleil à la main (sous l'horizon : étoiles, Voie lactée, lune), ou coche « Heure et saisons ». L'heure, la date et la latitude placent alors le soleil, et la lune en face. Un jour dure d'une minute à une heure, ou suit l'heure du nuage ; une saison dure de 1 à 30 jours, ou la date ne bouge pas.
La saison change l'air du calcul lui-même : chaque scène est prise au plus chaud de l'année, et l'hiver lui ôte jusqu'à 22 °C à 45° de latitude, à humidité relative égale (`SAISON` dans `nuage.comp`). S'il gèle près du sol, il neige. Les bois roussissent en automne, la neige tient au-dessus d'une altitude qui descend avec le froid.

**La finesse du calcul** passe le même nuage sur des mailles 1,25, 1,5 ou 2 fois plus petites, sans le recommencer (`RAFFINE` dans `Montre.ush`). Deux fois plus fin, c'est huit fois plus de mailles et deux fois plus de pas de temps : si la carte ne suit pas, le nuage ralentit plutôt que l'image, et le menu dit à quelle vitesse. Seules les tailles qui tiennent dans 8 Go sont proposées.

**La pluie** est faite de vraies gouttes en trois dimensions (`Pluie.usf`), là où le calcul en a. Leur nombre et leur taille suivent l'intensité (Marshall et Palmer), leur vitesse de chute suit leur taille, et le vent calculé les emporte. Elles éclaboussent, la grêle rebondit, la terre fonce et garde des flaques.

Il y a une scène par type de nuage, décrite dans `unreal/catalogue.py` :
- cumulus, congestus, cumulonimbus, supercellule, tornade, cyclone naissent de bulles d'air chaud, du cisaillement du vent ou d'une mer chaude ;
- stratocumulus, mer de nuages, stratus, nimbostratus, altocumulus, lenticulaire, altostratus, cirrus, cirrocumulus, cirrostratus et mamma partent d'un sondage (`SONDAGE` : température, eau et vent à chaque altitude). S'y ajoutent le froid que le sommet du nuage perd en rayonnant (`RAYONNEMENT`, d'après Stevens et al. 2005), le lent soulèvement d'un front (`SOULEVEMENT`), une montagne pour le lenticulaire, et l'air des environs qui renouvelle la couche (`RAPPEL`).

Aucun nuage n'est dessiné : tous sont calculés, formés d'avance par ta carte graphique, puis continuent d'évoluer pendant la visite. `FINESSE=1.5 python3 unreal/installe.py` resserre toutes les mailles 1,5 fois ; `FINESSE=0.75` allège si l'image rame.

**L'atelier**, dans le menu, crée tes propres scènes. Pars d'une scène, change son air (température, humidité, stabilité, vent, rotation…) et la finesse du calcul, donne un nom, puis « Générer ». Le jeu lance `unreal/atelier.py`, qui calcule le nuage sur ta carte pendant que la scène ouverte continue ; la nouvelle s'ouvre ensuite toute seule, avec ton point de vue et ton soleil du moment. Les réglages d'aspect (relief, bords, opacité) agissent tout de suite, sans rien recalculer.
Chaque recette est gardée dans `unreal/mes_scenes` et survit aux mises à jour ; le même nom remplace la scène, effacer le fichier la retire à la prochaine installation. « Ébauche rapide » fait naître le nuage sur des mailles 1,5 fois plus larges avant de les resserrer : c'est ainsi que la tornade garde sa trompe avec des mailles fines.

**Le bac à sable** a son onglet. Choisis un outil, clique sur le sol pour poser l'objet, garde appuyé pour le déplacer, règle-le à droite (force, longueur, largeur, orientation, épaisseur d'air), Suppr pour l'enlever, « Remettre » pour le retrouver. Clic droit : regarder. Tout agit pendant que l'air tourne :
- chaleur, froid, air humide, air sec : l'air de la zone est mené vers cette température ou cette humidité en 5 minutes de scène ;
- dépression, anticyclone : une poussée horizontale près du sol, qui s'éteint avec l'altitude ; l'air converge et monte, ou descend et s'écarte ;
- montagne : l'air la contourne et la franchit, et ses versants au soleil chauffent plus que les autres ;
- eau : elle évapore et reste plus fraîche que la terre, d'où des brises ;
- vent : force et direction, pour tout le domaine.

Le bac fait 20 km de côté, avec des mailles de 128 m : pour l'air, une montagne est un escalier de marches de 128 m. Il est gardé dans `Saved/nuages_bac.txt` du projet ; une scène de l'atelier qui en vient a son propre fichier. Les textures du sol et de l'eau sont provisoires, et la vue scientifique coupe à travers le relief sans le montrer.

**V** ouvre la vue scientifique. Elle montre tout le volume calculé, pas seulement une tranche, et ses couches se superposent :
- la couleur de l'air : température (avec une surface tous les quelques degrés), écart de température, vent, pression, humidité, montée de l'air ou eau ;
- les lignes de vent, partout, qui avancent dans le sens du vent ; leur couleur donne la vitesse, et elles sont plus vives là où l'air monte ou descend ;
- des surfaces de même pression, violettes où elle est basse, blanches où elle est haute. C'est l'écart avec l'air au repos : la pression totale ne montrerait que l'altitude ;
- le bord du nuage. Le nuage lui-même, avec son ombre, se garde ou se cache (« Garder le nuage ») ; il revient quand on ferme la vue.

Elle se pose dans le ciel, ou à part sur la moitié droite de l'écran, où tout le domaine tient dans une boîte. « Des coupes » rend les deux tranches, plus précises pour lire une valeur (`Nuages/Shaders/Science.usf`).

Les éclairs suivent la charge calculée dans le nuage. Leur forme vient du modèle de claquage diélectrique (`Foudre.h`) : la décharge avance là où le champ est le plus fort, avec une part de hasard. Les branches ne brillent qu'au premier coup, les suivants repassent par le tronc.
Leur couleur va du blanc doré (courant faible) au bleu violet (courant fort), rougit quand le canal refroidit, et vire à l'orange au loin, quand l'air a mangé le bleu.
Le tonnerre (`Son.h`) est fait à partir de cette forme : chaque bout de canal envoie son onde, qui arrive à 340 m/s. De près, c'est un claquement qui écrase tout ; de loin, un roulement sourd. De vrais enregistrements lui donnent sa matière.
Le projet passe en niveau graphique SM5 sous Linux, car SM6 exige une carte plus récente que les RX 5000 (sans SM6, pas de Nanite).

Le rendu est le nôtre (`Nuages/Shaders/Rendu.ush`), d'après *Nubis Cubed* (Schneider, SIGGRAPH 2023) : grands pas dans le vide, petits pas près de la surface, lumière calculée d'avance dans la grille.
À chaque image, un pixel de nuage sur quatre est recalculé et les autres suivent la caméra (`Vue.usf`). Les orages ont des mailles fines au centre et quatre fois plus larges aux bords (`ETIRE` dans `catalogue.py`) ; le domaine les suit.

La surface des nuages simulés est calculée deux fois plus finement que leur cœur : dans une mince peau, et autour des poches, chaleur et eau suivent le vent sur des mailles deux fois plus petites, puis sont recalées sur la grille (`FIN`, `RECOLLE` et `PEAU` dans `Montre.ush`). Le vent, lui, reste celui de la grille. Le cyclone n'a pas de peau. `python3 unreal/apercu.py --test` vérifie que l'eau s'y conserve.

Dans Unreal, la trompe de la tornade n'est pas dessinée : c'est le nuage calculé. Les mailles font 20 m au cœur, en largeur comme en hauteur (`ETIRE`, `ETIRE_Z`), et la condensation tient compte de la baisse de pression du tourbillon (`CREUX`). Elle naît, se tord et disparaît selon le vent et l'humidité, donc sa forme n'est jamais garantie. `python3 unreal/exporte.py --test` vérifie que l'eau se conserve et que la baisse de pression fait descendre le nuage.
La lumière qui rebondit dans le nuage suit une formule rapide, calée sur un lancer de photons dans nos propres congestus et orages ; les gouttes diffusent d'après la théorie de Mie (Jendersie et d'Eon, SIGGRAPH 2023). L'exposition se règle sur les hautes lumières, sans brûler un nuage en plein soleil.
Le son du vent est calculé en direct à partir du vent du nuage, jamais de tes déplacements. Huit sources entourent la tête : les rafales passent de l'une à l'autre, le souffle monte, puis les obstacles hurlent et sifflent de plus en plus haut. Une tornade gronde du côté où elle se trouve, jusqu'à quelques kilomètres. Au casque, on entend bien d'où ça vient.
`python3 unreal/ecoute.py` écrit ces sons et des formes d'éclairs dans `unreal/apercu`, sans Unreal et avec le même code.

Lumière : rayons entre les nuages, bases plus rouges que les sommets au couchant, liserés à contre-jour, arc-en-ciel à 42° dans la pluie, halo à 22° dans la glace, éclairs vus à travers le nuage.
`python3 unreal/apercu.py orage 30 144` (scène, minutes, mailles) montre une scène sans Unreal, avec exactement ces shaders, et mesure le grain.
Tonnerres et pluie sont de vrais enregistrements CC0 (`unreal/sons/SOURCES.md`). Pour en mettre d'autres, pose un `.wav` du même nom dans `unreal/sons/` (`tonnerre_proche`, `tonnerre_roulement`, `tonnerre_sec`, `pluie`, `grele`) et lance `python3 unreal/bruitages.py`.

Le soleil du menu chauffe aussi le sol des scènes qui en vivent (cumulus, congestus, cumulonimbus, tornade) : la nuit, les cumulus ne sont plus nourris. Au-delà de 20 m/s au ras du sol, le vent calculé soulève la poussière, et les ascendances la portent plus haut.

Pour l'instant : sol plat (champs, bois ou mer dessinés par `Nuages/Shaders/Sol.ush`), et la montagne du lenticulaire agit sur l'air mais ne se voit pas (celles du bac à sable, si).

## Vérifier

```bash
python3 unreal/essaie.py     # tout le plugin, sans Unreal : C++ compilé avec un faux moteur, shaders, sons (« rapide » saute les simulations)
python3 nuage.py --test      # base du nuage, eau et énergie conservées, air au repos
python3 nuage.py --equilibre # à la longue, pluie = évaporation (quelques minutes)
python3 visite.py --test     # lumière renvoyée par une couche nuageuse
python3 atlas.py --test      # noms admis et refusés
python3 scenes.py --test ; python3 son.py
python3 planete.py --test ; python3 monde.py --test   # conservation, tour du monde
python3 unreal/installe.py --test   # la vraie installation, essayée à blanc
python3 unreal/reprise.py    # dessin partiel des nuages compare au dessin complet, apres apercu.py orage et stratocumulus
python3 carte.py             # la carte graphique trouve-t-elle le meme resultat que le processeur, et combien de fois plus vite
```

## Fichiers

- `nuage.py`, `nuage.c` : simulation de l'air, de l'eau, de la pluie et de la glace
- `simd.h` : calcul vectoriel AVX2 ou AVX-512 (processeur de 2015 ou plus récent)
- `lumiere.c` : ombre et diffusion de la lumière (soleil, ciel, éclairs) dans le nuage
- `atlas.py` : dessin des nuages de l'atlas ; `electrique.py` : phénomènes électriques
- `scenes.py` : scènes prêtes à observer ; `son.py` : vent, pluie, grêle
- `carte.py`, `nuage.comp` : la même simulation sur la carte graphique (OpenGL 4.3), utilisée d'office si elle est là ; `CARTE = 0` garde le processeur
- `planete.py`, `planete.c` : la planète ; `monde.py` : le domaine fin qui suit le joueur
- `unreal/` : plugin Unreal ; `traduit.py` tire ses shaders de `nuage.comp`, `exporte.py` prépare les départs, `bruitages.py` les sons, `scene.py` crée la carte
- `visite.py`, `visite.glsl` : rendu sur la carte graphique

