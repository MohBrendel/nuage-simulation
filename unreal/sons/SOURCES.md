# Enregistrements

Tous libres de droits (CC0 1.0), sauf `tonnerre_pres1.wav`, sous [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) : son auteur doit être cité si le projet est diffusé. Merci à eux tous.

| Fichier | Titre | Auteur | Page | Licence |
|---|---|---|---|---|
| `sources/tonnerre_pres1.wav` | Thunder, Very Close, No Rain, C | InspectorJ (www.jshaw.co.uk) | https://freesound.org/s/321654/ | CC BY 4.0 |
| `sources/tonnerre_pres2.wav` | Very close lightning strike. | Simon Spiers | https://freesound.org/s/437243/ | CC0 |
| `sources/tonnerre_pres3.wav` | Closeup Thunder Strike 01 | loganzsound | https://freesound.org/s/840628/ | CC0 |
| `sources/tonnerre_pres4.wav` | OWB-KY-Thunder-Dec-10-21 | Dave Welsh | https://freesound.org/s/612285/ | CC0 |
| `sources/tonnerre_pres5.wav` | Thunder big crack explosive close | TRP | https://freesound.org/s/574412/ | CC0 |
| `sources/tonnerre_milieu1.wav` | 200817 Thunder, pretty close crack 4pm | TRP | https://freesound.org/s/567945/ | CC0 |
| `sources/tonnerre_milieu2.wav` | Thunder, med clap, rain, Stratford, 10 | TRP | https://freesound.org/s/576965/ | CC0 |
| `sources/tonnerre_milieu3.wav` | 230724 Thunder, close crack light rain | TRP | https://freesound.org/s/717909/ | CC0 |
| `sources/tonnerre_milieu4.wav` | thunder5.ogg | Josh74000MC | https://freesound.org/s/477839/ | CC0 |
| `sources/tonnerre_milieu5.wav` | extreme_thunder.wav | Hajisounds | https://freesound.org/s/615844/ | CC0 |
| `sources/tonnerre_loin1.wav` | Thunder, dry distant rolling, field | TRP | https://freesound.org/s/577317/ | CC0 |
| `sources/tonnerre_loin2.wav` | 200602 Thunder, distant rolling | TRP | https://freesound.org/s/567728/ | CC0 |
| `sources/tonnerre_loin3.wav` | THUNDER long rumbling - no Rain | BlueDelta | https://freesound.org/s/367702/ | CC0 |
| `sources/tonnerre_loin4.wav` | Dry storm thunders | fran_marenco | https://freesound.org/s/796529/ | CC0 |
| `sources/tonnerre_loin5.wav` | Dry storm thunders | fran_marenco | https://freesound.org/s/796529/ | CC0 |
| `sources/pluie.wav` | Summer rain | walkingwithmicrophones | https://freesound.org/people/walkingwithmicrophones/sounds/743679/ | CC0 |
| `sources/grele.wav` | Rain and hail fall on ground - Close Up | khenshom | https://freesound.org/s/503280/ | CC0 |

Tonnerres repris, déjà coupés, des dépôts [STORM-Framework](https://github.com/CVO-Org/STORM-Framework) (près 1 à 4, milieu 4 et 5, loin 3 à 5) et [OpenPoseidon](https://github.com/koosoli/OpenPoseidon) (les autres), dont les listes de crédits donnent ces licences. Coupés ici au premier coup, avec un fondu à la fin. Pluie : `onezoftserv/90miles` ; grêle : `frankhildebrandt/browsercraft`.

`bruitages.py` les met au même niveau. `Son.h` joue un tonnerre entier par éclair, choisi selon la distance, et n'en transforme que le volume, le côté et les aigus perdus dans l'air. Le vent et la neige soufflée sont calculés en direct.

Pour en ajouter, pose `tonnerre_pres6.wav`, `tonnerre_milieu6.wav` ou `tonnerre_loin6.wav` dans `sources`, mono ou stéréo, 16 bits, puis relance `python3 unreal/bruitages.py`.
