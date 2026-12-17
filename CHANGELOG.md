# Journal des versions de ZEBU Slicer

ZEBU Slicer, par Luigi Laplace : fork d'OrcaSlicer 2.5.2, sous licence AGPL-3.0.

## [0.4.0-beta] - 2026-12-17

### Creality K1 et CFS
- Profils de la gamme Creality K1 livrés comme modèles : K1, K1C, K1 Max et K1 SE (les versions 2025
  utilisent les mêmes), chacun aussi en variante **CFS-C** pour l'impression multicouleur avec le CFS.
  « Créer une imprimante » → *Creality* → le modèle, puis ses traitements et filaments : ce sont alors
  vos profils, rattachés à cette imprimante, comme les autres.
- Firmware d'origine : type d'hôte *CrealityPrint* (déjà réglé dans les profils CFS-C), qui synchronise
  les bobines du CFS. Firmware rooté (Moonraker / Fluidd) : type d'hôte *Octo/Klipper*.
- Corrigé dans ces profils : le traitement par défaut des K1C (buses 0,4, 0,6 et 0,8 mm) et de la K1 SE
  (0,4 mm), qui désignait un traitement inexistant.
- README : WebKitGTK nécessaire à l'AppImage Linux (`webkit2gtk4.1` sous Fedora).
- Modèle de tête d'origine pour les dessus courbes (`creality-k1`), réglé dans les profils K1 et
  K1 Max (avec ou sans CFS). La K1C et la K1 SE n'en ont pas : leur tête n'a pas été vérifiée.

### Dessus courbes : gravures et transition en gradins
- Transition avec les couches planes : seule la couche courbe du dessus va jusqu'au bord de la
  surface ; chaque couche en dessous s'arrête un gradin plus à l'intérieur (1,4 à 2 mm selon le cône
  de la buse). À côté d'elle, les couches planes montent jusqu'à sa hauteur : la buse ne longe jamais
  une couche plane plus haute qu'elle. C'est ce qui bloquait le bas des surfaces dont le bord est en
  pleine pente (sommet d'une boule).
- Dessus gravés : les morceaux d'une surface coupée par des gravures sont imprimés ensemble, la
  couche courbe la plus basse de tous, puis la suivante, etc., et l'analyse les vérifie ensemble. Un
  morceau qui ne passe pas (fond de gravure entre deux murs) reste plan, et les autres sont vérifiés
  sans lui.
- Les facettes qui ne se touchent que par un coin, au bord d'une surface facettée proche de la pente
  maximale, font partie de la même surface ; les morceaux de moins de 1 mm² restent plans.
- Près de la buse, l'analyse accepte une demi-couche de matière au-dessus de la pointe (les couches
  planes voisines forment de toute façon des marches de cette taille), et la surface de l'objet qui
  monte moins vite que la pente maximale, comme la surface imprimée elle-même. Un mur reste refusé.
- Test de référence : pommeau de levier de vitesse gravé (sphère de 48 mm). Tout le sommet passe en
  courbe sur les quatre têtes, les fonds de gravure restent plans. Avant : 78 morceaux, aucun
  imprimable.

## [0.3.5-beta] - 2026-11-28

### Corrections
- Un traitement ou un filament enregistré à partir d'un de ses propres profils (par exemple « Gyroïde
  adaptatif » à partir de « Profil coutures alignées ») disparaissait au redémarrage : son parent,
  importé d'OrcaSlicer, est rangé avec lui et n'était pas encore chargé. Les profils qui dépendent
  d'un autre profil du même dossier sont maintenant chargés après lui. Les fichiers n'étaient pas
  perdus : ils réapparaissent avec cette version.
- Dessus courbes : une surface proche du plateau (disque fin, tête de soupape) restait plane alors que
  l'analyse la montrait en vert. Elle reçoit maintenant moins de couches courbes, de façon que la
  première couche reste entière, et l'analyse l'indique (« Imprimable en courbe (2 couches) », « Trop
  près du plateau »).
- README : comparaison d'une tête de soupape imprimée en PETG HS avec et sans dessus courbes.

## [0.3.0-beta] - 2026-11-27

### Dessus courbes (non planaire), expérimental
- Les dessus en pente douce peuvent être imprimés en suivant leur forme, sans marches d'escalier :
  option « Dessus courbes (ZEBU) » de l'onglet Qualité du traitement, décochée par défaut. Décochée, le
  G-code est celui de la 0.2.0-beta.
- La tête de l'imprimante est décrite par le dessous de son modèle CAO (G3D Pro 360, Raise K2Plus,
  Zortrax M200k fournis), choisi dans les paramètres de l'imprimante. Une surface n'est imprimée courbe
  que si la tête, avec sa marge, ne peut toucher ni la pièce ni les autres objets du plateau ; sinon elle
  reste plane.
- Les couches planes s'arrêtent sous la surface ; les dernières couches (4 par défaut) suivent sa forme,
  la plus basse épousant les marches des couches planes (son débit suit son épaisseur).
- Compatible avec « Hauteur précise du Z » et les hauteurs de couche variables.
- Menu ZEBU → « Analyse des dessus courbes » (et clic droit sur un objet) : montre en vert les surfaces
  imprimables en courbe, en orange les autres. Quand une surface reste plane au tranchage, un
  avertissement en donne la raison.
- Premier essai sur une G3D Pro 360 : dôme de 30 mm (1,5 mm de flèche), 4 couches courbes, sans défaut.
- Une surface n'est imprimée courbe que si elle l'est en entier : une surface qui ne l'est qu'en partie
  (dôme de 40 mm) reste plane pour l'instant.
- Pas encore disponible en mode vase, sur les imprimantes à tapis, avec le contournage Z, ni pour un
  objet imprimé avec plusieurs filaments.

## [0.2.0-beta] - 2026-11-25

### Vitesse
- Export du G-code accéléré : les contours de l'option « Éviter de traverser les parois » et l'index des
  contours de chaque couche sont construits à l'avance, en parallèle, au lieu de l'être dans le thread
  unique de la génération des couches.
- Mesures sur un Threadripper 2950X (32 threads), trois projets réels, médiane de 3 passes :

  | Projet | OrcaSlicer 2.5.2 | ZEBU 0.2.0-beta | Gain |
  |---|---|---|---|
  | Grosse pièce (1 144 couches, supports) | 38,3 s | 28,1 s | +36 % |
  | Plateau rempli (26 pièces) | 31,7 s | 23,8 s | +33 % |
  | Petite pièce | 2,9 s | 2,4 s | +19 % |

  Le G-code produit est identique à celui d'OrcaSlicer (même empreinte, commentaires exclus).
- Windows compilé avec clang-cl, comme OrcaSlicer : avec MSVC, le tranchage était environ 15 % plus lent.

### Mesure
- Chronométrage de chaque étape du tranchage et de l'export : lignes « ZEBU timing » dans le journal, et
  fichier choisi par la variable `ZEBU_TIMINGS`.
- `ZEBU_MAX_THREADS=<n>` limite le nombre de threads de l'intérieur, pour mesurer la montée en charge.
- Banc de comparaison Orca / ZEBU : `scripts/zebu/bench/zebu_bench.ps1`.

### Presets
- Une imprimante enregistrée sous un nouveau nom propose de **renommer** (ses filaments, process et
  connexion passent sur le nouveau nom, l'ancienne est supprimée), de **partager** ces presets entre les
  deux, ou de ne rien faire.

### Divers
- La fenêtre de dépannage affiche la version de ZEBU.
- Développement : cache de compilation dans le CI (un build passe d'environ 1 h à 10 min).

## [0.1.0-beta] - 2026-11-24

Première version.
- Presets rattachés à leur machine : un filament ou un process n'apparaît que pour ses imprimantes.
- Pas de profils imposés : presets système masqués, imprimantes et filaments créés par l'utilisateur.
- Import des imprimantes, filaments et process depuis OrcaSlicer.
- Panneau ZEBU Live : caméra, températures, état et progression de l'imprimante (Moonraker), dans
  l'onglet Préparer.
- Installeur Windows (langue au choix, dossier modifiable, mise à jour intégrée) et AppImage Linux.
- Thème orange, logo et écran de démarrage ZEBU.
- Pas de code Orca Cloud ni Bambu actif (`ZEBU_NO_CLOUD`) : seule la vérification des mises à jour ZEBU
  sort sur Internet.
