# nuage-simulation

Simulation de nuages (air humide, condensation, chaleur latente, pluie, glace, orage), à visiter en temps réel dans Unreal Engine,
avec une lumière calculée d'après la densité d'eau du nuage et des éclairs qui l'illuminent de l'intérieur.

## Installer

```bash
sudo apt install gcc
pip install -r requirements.txt
```

## Tornades et cyclones

Ils ne sont pas dessinés d'avance : change les conditions et ils n'apparaissent plus.

- **Cyclone** : au départ, une large tempête sans œil, sur une mer à 30 °C. Le reste vient du calcul : l'air monte en anneau, le cœur se réchauffe de 10 °C, la pression chute, l'air redescend au centre et ouvre l'œil, les bandes de pluie s'enroulent. Sur une mer à 22 °C, il reste presque deux fois plus faible.
  Trois effets le nourrissent ou le limitent : la mer s'évapore davantage sous la basse pression ; le frottement réchauffe l'air (Bister et Emanuel 1998) ; la turbulence horizontale empêche le mur de se refermer sur l'œil (`BRASSE` dans `nuage.comp`, d'après Bryan et Rotunno 2009).
  Il est **réduit deux fois** (`ECHELLE`) : distances et durées divisées par 2, rotation de la Terre et échanges avec la mer multipliés d'autant (méthode DARE, Kuang 2005). Son mur tourne à 16 km du centre, ce qui en vaut 32 dans la réalité. 
  L'œil dérive : le domaine le suit, pour que les mailles fines restent dessus. Au-dessus de 10 à 13 km, les bourgeons laissent place à un voile de glace que le vent étire. `python3 nuage.py cyclone` garde l'ancienne version, réduite dix fois et sans œil.
- **Tornade** : on regarde de près sous un orage qui tourne. L'air instable et cette rotation large (12 m/s à 1,5 km) sont donnés, le resserrement ne l'est pas.
  Hors d'Unreal, l'entonnoir est plus fin que la grille : sa place et sa largeur sont tirées du tourbillon simulé, là où la pression baisse assez pour que l'air se condense.
- **Supercellule** : l'orage entier, avec le vent qui change en montant. Il tourne, mais une tornade y reste rare, comme en vrai.

## Un monde entier

```bash
python3 monde.py             # deux heures au-dessus d'une terre chaude
python3 monde.py 12 45       # ailleurs : latitude, longitude
python3 planete.py           # la météo de toute la planète, dans rendu/planete.png
```

Sur une planète née de ses plaques (dossier `terre/`), en taille réelle :

```bash
bash terre/compile.sh                       # une seule fois
cd terre && ./planete 8 && ./terre ; cd ..  # 300 millions d'années de plaques, puis côtes, chaînes et fleuves à 10 km (3 à 5 minutes). Un autre nombre donne une autre planète
python3 planete.py 5 terre/out/terre.bin    # cinq jours de météo dessus, dans rendu/planete.png
```

- **La planète** est une vraie sphère, sans pôle ni couture. L'air et l'eau y passent d'une maille à l'autre sans perte : pluie, évaporation, sol, rivières, mer.
- **Autour de toi**, un domaine fin fait naître les nuages d'après cette météo. Il te suit et rend sa pluie à la planète, qui tient les comptes.
- Elle est dix fois plus petite que la Terre (4 000 km de tour) et tourne dix fois plus vite sur elle-même, pour garder les mêmes tempêtes. Le jour dure 24 h.
  `RAYON`, `ROTATION`, `JOUR`, `SAISON`, `DEPART`, `INCLINE`, `COURANTS` et `MERS` se règlent en tête de `planete.py`.
- **Les saisons** tournent avec la date : l'axe est incliné de 23,44°, et le premier jour est le 21 juin. `SAISON` peut figer une date.
- **Les courants marins** naissent des vents calculés (`Mer`). Les grands tourbillons des océans suivent Stommel (1948), la dérive de surface et l'eau froide qui remonte suivent Codron (2012). Ils déplacent la chaleur sans en créer ni en perdre. Limites : fond plat, pas de sel, pas de courant profond.
- **Les nuages** de la planète ont trois étages (`etages`, bas, moyens, hauts) et leur eau (`eaux`). Ils renvoient le soleil et retiennent la chaleur ; `espace` compte ce que la planète prend au soleil et rend à l'espace.
- Sans fichier `terre.bin`, le relief est provisoire. Pour mettre le tien, il suffit d'une fonction `altitude` qui rend toujours la même hauteur au même endroit.

## En ligne de commande

```bash
python3 nuage.py             # calcule un cumulus -> nuage.npz et nuage.png
python3 nuage.py orage       # ou un orage, avec enclume de glace, pluie et éclairs
python3 nuage.py foehn       # ou un vent humide qui franchit une chaîne
python3 nuage.py journee     # ou 24 heures : soleil qui tourne, brises de pente, nuages d'après-midi, nuit
python3 nuage.py tornade     # ou supercellule, ou cyclone
```

Les réglages sont en haut de `nuage.py` (humidité, chaleur, stabilité, pluie, relief, résolution). Aucun vent n'est imposé par défaut :
il naît des écarts de température et d'humidité. `RESOLUTION` doit être un multiple de 16.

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

**Variantes.** Sous le cumulus, le cumulus congestus, le cumulonimbus et le nimbostratus ouverts, le menu en propose d'autres : cumulus petits ou bourgeonnants ; averse tropicale, de neige ou de grésil ; orage violent, sec ou de grêle ; neige continue ou blizzard. Même physique, un autre air au départ (`VARIANTES` dans `unreal/catalogue.py`).

**Neige, grésil, grêle.** Une seule glace tombe dans le calcul ; sa vitesse suit ce qu'elle est : des flocons à 1 m/s là où elle est rare et l'air sous zéro, du grésil à 4 ou 5 m/s, des grêlons à 12 m/s au cœur des orages (Lin et al. 1983, `tombe` dans `nuage.comp`). Autour de toi, les flocons se balancent et grossissent près de 0 °C, les grêlons rebondissent. Le sol blanchit puis fond, et au-delà de 7 m/s le vent relève la neige.
La neige ne fait pas de bruit : elle étouffe les aigus du vent et du tonnerre. Le blizzard, lui, crisse. La grêle est un vrai enregistrement.

**Points de vue, lumières, vol.** L'onglet « Ciel » t'emmène près du nuage, dessous, dedans, au-dessus, loin ou très loin, et pose six lumières toutes prêtes. La vitesse de vol se règle au menu ou à la molette, jusqu'à 20 km/s ; Maj la multiplie par 6.

**Emporté par le vent** : la case « Emporté et secoué par le vent » du menu lâche la caméra dans le vent calculé là où elle est. Une brise la pousse doucement, une ascendance la soulève, une tornade l'arrache et la fait tourner autour d'elle. Près du sol, elle tient jusqu'à 90 km/h de vent. On peut toujours voler contre lui. La case est décochée au départ.

**Remonter le temps** : garde R appuyé, ou coche « Revenir en arrière ». Le jeu garde les images déjà calculées, dans 1,2 Go de mémoire vidéo : quelques minutes de météo, moins si les mailles sont fines. La vue scientifique, elle, reste au présent.

**La finesse du calcul** passe le même nuage sur des mailles 1,25, 1,5 ou 2 fois plus petites, sans le recommencer (`RAFFINE` dans `Montre.ush`). Deux fois plus fin, c'est huit fois plus de mailles et deux fois plus de pas de temps : si la carte ne suit pas, le nuage ralentit plutôt que l'image, et le menu dit à quelle vitesse. Seules les tailles qui tiennent dans 8 Go sont proposées.

**La pluie** est faite de vraies gouttes en trois dimensions (`Pluie.usf`), là où le calcul en a. Leur nombre et leur taille suivent l'intensité (Marshall et Palmer), leur vitesse de chute suit leur taille, et le vent calculé les emporte. Une goutte vibre en tombant, donc son trait est fait de perles ; trop près de l'objectif, elle devient une tache floue. Un grêlon est éclairé d'en haut, un flocon est un paquet de cristaux irrégulier. Les gouttes éclaboussent, la grêle rebondit, la terre fonce et garde des flaques.

Il y a une scène par type de nuage, décrite dans `unreal/catalogue.py` :
- **ciel à trois étages** : cumulus, altocumulus et cirrus dans un seul calcul, qui partagent l'air, le vent et la lumière ;
- **une journée d'été** : elle part à 7 h d'un ciel vide ; le soleil chauffe le sol, et les cumulus puis les orages viennent seuls. Une heure de ciel passe en une minute et demie ;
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
Ce modèle donne aussi les formes rares : vers un autre nuage, vers l'air, positif, par ciel bleu, ascendant, araignée, en chapelet, en boule. Au-dessus de l'orage, la nuit : farfadets, halo, elfe, jet bleu, jet géant. Un gros éclair positif déclenche parfois les trois premiers, comme en vrai. L'onglet « Ciel » les lance à la demande.
Leur couleur est celle de l'azote, donc de la pression de l'air : violette près du sol, bleue au-dessus des nuages, rouge seulement au-delà de 50 km, où l'air est trop rare pour éteindre son rouge. Un farfadet ou un jet géant change donc de couleur sur sa hauteur (`Azote` dans `Foudre.h`). Un coup au sol reste presque blanc au cœur, et tire vers ce violet quand son courant est fort.
Un farfadet dure 10 ms et un elfe 1 ms : ils sont étirés pour être visibles.
Leur couleur va du blanc doré (courant faible) au bleu violet (courant fort), rougit quand le canal refroidit, et vire à l'orange au loin, quand l'air a mangé le bleu.
Le tonnerre (`Son.h`) est fait à partir de cette forme : chaque bout de canal envoie son onde, qui arrive à 340 m/s. Sa pression part de 10 Pa à 1 km (114 dB) et baisse de 20 log10 de la distance ; l'air en prend 1 dB par km. Le volume suit cette pression et se ferme en douceur à 20 km (`Entendu`, `PORTEE`). Chaque tonnerre garde son niveau : plusieurs s'ajoutent, aucun n'en coupe un autre. De loin, les claquements se fondent dans le roulement. La pluie et le vent s'effacent un moment derrière un coup. De vrais enregistrements lui donnent sa matière.
Le projet passe en niveau graphique SM5 sous Linux, car SM6 exige une carte plus récente que les RX 5000 (sans SM6, pas de Nanite).

Le rendu est le nôtre (`Nuages/Shaders/Rendu.ush`), d'après *Nubis Cubed* (Schneider, SIGGRAPH 2023) : grands pas dans le vide, petits pas près de la surface, lumière calculée d'avance dans la grille.
À chaque image, un pixel de nuage sur quatre est recalculé et les autres suivent la caméra (`Vue.usf`). Les orages ont des mailles fines au centre et quatre fois plus larges aux bords (`ETIRE` dans `catalogue.py`) ; le domaine les suit.

Pour aller plus vite, le pas de temps est le plus long qui reste stable (1,2 maille parcourue ; il diverge à 1,53), et les rayons traversent l'air clair d'un bond grâce à une carte de distances rangée dans l'image du nuage (`NuageVide`).

La surface des nuages simulés est calculée deux fois plus finement que leur cœur : dans une mince peau, et autour des poches, chaleur et eau suivent le vent sur des mailles deux fois plus petites, puis sont recalées sur la grille (`FIN`, `RECOLLE` et `PEAU` dans `Montre.ush`). Le vent, lui, reste celui de la grille. Le cyclone n'a pas de peau. `python3 unreal/apercu.py --test` vérifie que l'eau s'y conserve.

La texture du nuage dépend de l'air, jamais de la scène (`humeur` dans `Montre.ush`). À chaque endroit, le calcul donne quatre valeurs :
- la taille des plus gros bourgeons : elle grandit avec les remous et avec la hauteur que l'air a déjà gravie. La base reste donc lisse et le sommet bourgeonne ;
- la force des stries : des couches d'air soulevées sans être brassées s'empilent en assiettes. Leur dessin suit l'altitude d'où vient l'air, retrouvée grâce à son eau ;
- la part de glace, qui adoucit les bords ;
- cette altitude d'origine.

L'arcus et le nuage-mur ne sont pas dessinés. La pluie refroidit l'air et le charge d'eau. Cet air s'étale au sol et soulève devant lui l'air chaud : c'est l'étagère. Quand l'orage le ravale, il condense plus bas que le reste : c'est le nuage-mur. Il faut pour cela un air humide à 2 km (réglage `ASSECHE`, profil de Weisman et Klemp, 1982).

La scène « Passage du front » laisse la caméra posée au sol (`pose=1` dans `catalogue.py`) : l'étagère arrive, la rafale souffle, la température chute, puis la pluie tombe.

La scène « Supercellule à tornade » ne pose aucun tourbillon. Son vent tourne sur les 800 premiers mètres (`TOURNANT`), comme sous les supercellules à tornade mesurées par la campagne VORTEX2 (Coffer et Parker, 2017). À l'installation, l'orage entier vit d'abord sur des mailles larges. Le calcul relève chaque tourbillon qui descend près du sol, sous une ascendance et hors de la pluie (`guette` dans `exporte.py`). Il resserre ensuite ses mailles à 41 m sur les cinq meilleurs, trois minutes chacun, et ouvre la scène sur le plus fort (`chasse`). La tornade touche terre ou avorte : rien ne la force.

La supercellule existe en trois airs de départ : classique, sèche (peu de pluie, base haute) et noyée (pluie partout, dessous bleu-vert). Seuls l'humidité, la stabilité et le vent changent.

Avec les mêmes réglages, un lenticulaire sort lisse et feuilleté, une tour d'orage en chou-fleur. Il reste des réglages d'aspect par scène pour les couches minces (`vapeur`, `relief`, `bourgeons` dans `catalogue.py`).

Sous un orage épais, l'eau retient le rouge et laisse passer le bleu-vert (`NuageEau`, absorption mesurée par Pope et Fry en 1997) : la teinte vient seule, là où le nuage est assez épais. L'air et le sol à l'ombre s'assombrissent aussi (`NuageOmbre`, `NuageVoute`).

Dans Unreal, la trompe de la tornade n'est pas dessinée : c'est le nuage calculé. Les mailles font 20 m au cœur, en largeur comme en hauteur (`ETIRE`, `ETIRE_Z`), et la condensation tient compte de la baisse de pression du tourbillon (`CREUX`). Elle naît, se tord et disparaît selon le vent et l'humidité, donc sa forme n'est jamais garantie. `python3 unreal/exporte.py --test` vérifie que l'eau se conserve et que la baisse de pression fait descendre le nuage.
La lumière qui rebondit dans le nuage suit une formule rapide, calée sur un lancer de photons dans nos propres congestus et orages ; les gouttes diffusent d'après la théorie de Mie (Jendersie et d'Eon, SIGGRAPH 2023). L'exposition se règle sur les hautes lumières, sans brûler un nuage en plein soleil.
Le son du vent est calculé en direct à partir du vent du nuage, jamais de tes déplacements. Huit sources entourent la tête : les rafales passent de l'une à l'autre, le souffle monte, puis les obstacles hurlent et sifflent de plus en plus haut. Une tornade gronde du côté où elle se trouve, jusqu'à quelques kilomètres. Au casque, on entend bien d'où ça vient.
`python3 unreal/ecoute.py` écrit ces sons et des formes d'éclairs dans `unreal/apercu`, sans Unreal et avec le même code.

**L'eau.** La mer, les lacs et les flaques renvoient les vrais nuages : un rayon sur seize pixels rebondit sur la surface dans le même nuage calculé (`Vue.usf`, passe 3), puis les vagues déforment ce reflet. Le vent donne leur pente (Cox et Munk 1954), leur vitesse et la part d'écume (Monahan et Muircheartaigh 1980). C'est une nappe : on ne plonge pas. Les montagnes du bac à sable et l'horizon lointain ne s'y reflètent pas encore, et le cap des vagues ne suit pas celui du vent.

**L'horizon lointain.** Un orage est calculé en détail sur une cinquantaine de kilomètres. Autour, un second calcul prend le même air sur 120 km, avec des mailles de 625 m, et avance en même temps (`lointain` dans `exporte.py`, un fichier `.loin.bin` par scène). Ses orages naissent d'où l'air le permet, sous des taches de sol chaud posées au hasard. Le jeu répète ce domaine trois fois dans chaque sens, soit 180 km de vue. Les cumulus et les couches, eux, se répètent jusqu'à l'horizon. La Terre est ronde : à 200 km, les 3 premiers kilomètres d'un orage sont cachés. Limites : les nuages lointains ne font ni éclair ni ombre au sol, et ce qui passe d'un domaine à l'autre ne s'y retrouve pas.

Lumière : rayons entre les nuages, bases plus rouges que les sommets au couchant, liserés à contre-jour, arc-en-ciel à 42° dans la pluie (dans le ciel seulement, pas sous l'horizon), halo à 22° dans la glace, éclairs vus à travers le nuage.
`python3 unreal/apercu.py orage 30 144` (scène, minutes, mailles) montre une scène sans Unreal, avec exactement ces shaders, et mesure le grain.
Tonnerres, pluie et grêle sont de vrais enregistrements, libres de droits (`unreal/sons/SOURCES.md` dit d'où ils viennent et comment en ajouter). Chaque éclair en joue un entier, choisi selon sa distance. Rien n'est écrêté : un limiteur baisse le volume quand tout s'additionne. Le menu règle à part « Son », « Tonnerre » et « Vent ».

Le soleil du menu chauffe aussi le sol des scènes qui en vivent (cumulus, congestus, cumulonimbus, tornade) : la nuit, les cumulus ne sont plus nourris. Au-delà de 20 m/s au ras du sol, le vent calculé soulève la poussière, et les ascendances la portent plus haut.

Pour l'instant : sol plat (champs, bois ou mer dessinés par `Nuages/Shaders/Sol.ush`, avec cimes, touffes et mottes de près ; la pente des vagues suit la loi de Cox et Munk, pour un vent de 7 m/s), et la montagne du lenticulaire agit sur l'air mais ne se voit pas (celles du bac à sable, si).

## Vérifier

```bash
python3 unreal/essaie.py     # tout le plugin, sans Unreal : C++ compilé avec un faux moteur, shaders, sons (« rapide » saute les simulations)
python3 nuage.py --test      # base du nuage, eau et énergie conservées, air au repos
python3 nuage.py --equilibre # à la longue, pluie = évaporation (quelques minutes)
python3 planete.py --test ; python3 monde.py --test   # conservation, tour du monde
python3 unreal/installe.py --test   # la vraie installation, essayée à blanc
python3 unreal/reprise.py    # dessin partiel des nuages compare au dessin complet, apres apercu.py orage et stratocumulus
python3 carte.py             # la carte graphique trouve-t-elle le meme resultat que le processeur, et combien de fois plus vite
```

## Fichiers

- `nuage.py`, `nuage.c` : simulation de l'air, de l'eau, de la pluie et de la glace
- `simd.h` : calcul vectoriel AVX2 ou AVX-512 (processeur de 2015 ou plus récent)
- `carte.py`, `nuage.comp` : la même simulation sur la carte graphique (OpenGL 4.3), utilisée d'office si elle est là ; `CARTE = 0` garde le processeur
- `planete.py`, `planete.c` : la planète ; `monde.py` : le domaine fin qui suit le joueur
- `terre/` : le générateur de planète. `planete.cpp` (plaques), `terre.cpp` (relief, climat, fleuves), `poles.cpp` (calottes et banquise, facultatif, long) ; `carte_terre.py` et `carte.py` (après `poles`) dessinent les cartes, `mesure.py` compare à la vraie Terre (paquets opencv-python-headless, et pour la comparaison pvlib, h5py, global-land-mask).
  C'est la version du 26 décembre, 1 h 57. Il y manque encore les sédiments, les points chauds, les vieilles chaînes et les anciennes calottes. Les étages plus fins (une plaque, un massif) restent dans le dépôt `simulateur-planete`. Ne pas compiler avec `-ffast-math` : l'érosion déplace alors les montagnes.
- `unreal/` : plugin Unreal ; `traduit.py` tire ses shaders de `nuage.comp`, `exporte.py` prépare les départs, `bruitages.py` les sons, `scene.py` crée la carte

