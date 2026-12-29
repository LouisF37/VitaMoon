# Le parcours de VitaMoon

Toutes les versions depuis le début du projet, bêtas comprises : ce que chacune a apporté, ce que ses
tests ont montré, et ce qui en a découlé. *In English: [HISTORY.md](HISTORY.md).*

VitaMoon est fait par Louis, qui décide, joue et mesure sur sa PS Vita, et par Claude, qui écrit le code.
Chaque version répond à ce que la précédente a montré : c'est le fil à suivre ici.

- **En détail** : [CHANGELOG.md](../CHANGELOG.md) contient les notes complètes de chaque version (en
  anglais).
- **Pour télécharger** : la [page Releases](https://github.com/LouisF37/VitaMoon/releases) a une page par
  version, bêtas comprises.
- **Pour se servir de l'appli** : le [guide en français](GUIDE-FR.md).

## En un coup d'œil

<!-- table -->
| Version | Date | En un mot |
|---|---|---|
| [2.1.0-beta.2](#210-beta2--celle-à-installer) | 29 décembre 2026 | Celle à installer |
| [2.1.0-beta.1](#210-beta1--tout-ce-qui-restait-sur-la-liste) | 29 décembre 2026 | Tout ce qui restait sur la liste |
| [2.0.0-rc.4](#200-rc4--le-son-et-des-écrans-enfin-à-leur-place) | 27 décembre 2026 | Le son, et des écrans enfin à leur place |
| [2.0.0-rc.3](#200-rc3--le-code-relu) | 26 décembre 2026 | Le code relu |
| [2.0.0-rc.2](#200-rc2--lappairage-laissé-tranquille) | 25 décembre 2026 | L'appairage laissé tranquille |
| [2.0.0-rc.1](#200-rc1--la-version-candidate-de-la-20) | 25 décembre 2026 | La version candidate de la 2.0 |
| [2.0.0-beta.2](#200-beta2--une-appli-dun-seul-tenant) | 25 décembre 2026 | Une appli d'un seul tenant |
| [2.0.0-beta.1](#200-beta1--le-moteur-de-la-20) | 25 décembre 2026 | Le moteur de la 2.0 |
| [1.7.0-rc.1](#170-rc1--la-version-candidate-de-la-17) | 22 décembre 2026 | La version candidate de la 1.7 |
| [1.7.0-beta.4](#170-beta4--le-décodeur-en-deux-temps-activé-doffice) | 13 décembre 2026 | Le décodeur en deux temps, activé d'office |
| [1.7.0-beta.3](#170-beta3--les-images-perdues-retrouvées) | 13 décembre 2026 | Les images perdues, retrouvées |
| [1.7.0-beta.2](#170-beta2--le-décodeur-en-deux-temps) | 12 décembre 2026 | Le décodeur en deux temps |
| [1.7.0-beta.1](#170-beta1--le-décodeur-premier-essai) | 11 décembre 2026 | Le décodeur, premier essai |
| [1.6.0-beta.4](#160-beta4--ce-que-la-semaine-a-tranché) | 6 décembre 2026 | Ce que la semaine a tranché |
| [1.6.0-beta.3](#160-beta3--des-mesures-pour-une-semaine-de-tests) | 28 novembre 2026 | Des mesures pour une semaine de tests |
| [1.6.0-beta.2](#160-beta2--où-se-trouve-la-vita) | 22 novembre 2026 | Où se trouve la Vita |
| [1.6.0-beta.1](#160-beta1--jouer-loin-de-chez-soi) | 22 novembre 2026 | Jouer loin de chez soi |
| [**1.5.0**](#150--le-nouvel-accueil-en-version-finale) | 22 novembre 2026 | Le nouvel accueil, en version finale |
| [1.1.0-beta.4](#110-beta4--des-jaquettes-plus-grandes) | 19 novembre 2026 | Des jaquettes plus grandes |
| [1.1.0-beta.3](#110-beta3--laccueil-retravaillé) | 18 novembre 2026 | L'accueil retravaillé |
| [1.1.0-beta.2](#110-beta2--un-nouvel-accueil) | 17 novembre 2026 | Un nouvel accueil |
| [1.1.0-beta.1](#110-beta1--cinq-options-à-mesurer) | 17 novembre 2026 | Cinq options à mesurer |
| [**1.0.0**](#100--la-première-version-finale) | 17 novembre 2026 | La première version finale |
| [1.0.0-beta.11](#100-beta11--derniers-joués-et-favoris) | 16 novembre 2026 | Derniers joués et favoris |
| [1.0.0-beta.10](#100-beta10--un-écran-de-démarrage) | 16 novembre 2026 | Un écran de démarrage |
| [1.0.0-beta.9](#100-beta9--chaque-parcours-rejoué-sur-pc) | 16 novembre 2026 | Chaque parcours rejoué sur PC |
| [1.0.0-beta.8](#100-beta8--jouer-lance-le-jeu) | 16 novembre 2026 | Jouer lance le jeu |
| [1.0.0-beta.7](#100-beta7--un-appairage-qui-sannule) | 16 novembre 2026 | Un appairage qui s'annule |
| [1.0.0-beta.6](#100-beta6--le-gel-au-changement-de-thème) | 16 novembre 2026 | Le gel au changement de thème |
| [1.0.0-beta.5](#100-beta5--les-noms-de-pc-vérifiés) | 16 novembre 2026 | Les noms de PC vérifiés |
| [1.0.0-beta.4](#100-beta4--rien-des-menus-pendant-un-jeu) | 16 novembre 2026 | Rien des menus pendant un jeu |
| [1.0.0-beta.3](#100-beta3--le-ciel-lunaire) | 16 novembre 2026 | Le ciel lunaire |
| [1.0.0-beta.2](#100-beta2--elle-devient-vitamoon) | 16 novembre 2026 | Elle devient VitaMoon |
| [1.0.0-beta.1](#100-beta1--la-première-version-nommée-lune) | 15 novembre 2026 | La première version, nommée Lune |
<!-- /table -->

*Bêta* : publiée pour être essayée, des choses peuvent encore changer. *rc* (version candidate) : ce que
devrait être la version finale. Les noms sont les phases de la lune.

## Le délai du côté de la Vita

Du premier paquet d'une image jusqu'à l'écran, en médiane, sur Final Fantasy IX à 60 images par seconde.
Le réseau, le PC et le jeu s'y ajoutent.

| Version | Fluide | Latence minimale | Ce qui a changé |
|---|---|---|---|
| 1.0.0 (1280 x 720) | 97 ms | pas mesurée | |
| 1.6.0-beta.3 (960 x 544 à partir d'ici) | 86 ms | 70 ms | une image plus petite |
| 1.7.0-beta.1 | 65 à 75 ms | 56 ms | les appels au décodeur espacés |
| 1.7.0-beta.3 | 41 ms | 28 ms | le décodeur en deux temps |
| 1.7.0-rc.1 | 41 ms | 28 ms | les deux toujours activés |

## Version par version

<!-- versions -->
### 2.1 "Pleine Lune" : finie, et à sa main

#### 2.1.0-beta.2 : Celle à installer

29 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.1.0-beta.2) · [notes complètes](../CHANGELOG.md#210-beta2-pleine-lune-2026-12-29) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.1.0-beta.1...v2.1.0-beta.2)

Tout ce qu'avait la 2.1.0-beta.1, sans son défaut : la partie n'est plus relancée pour rien. La mise à jour depuis l'appli s'installe pour de bon. Une image arrêtée revient toute seule. Les jeux démarrent plus vite. Vos propres touches, un son plus fort si vous voulez, des alertes de batterie, les menus en deux dispositions, et trois choses à essayer dans Avancé, coupées par défaut.

#### 2.1.0-beta.1 : Tout ce qui restait sur la liste

29 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.1.0-beta.1) · [notes complètes](../CHANGELOG.md#210-beta1-pleine-lune-2026-12-29) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.4...v2.1.0-beta.1)

La mise à jour depuis l'appli s'installe pour de bon, et rend l'ancienne version si la nouvelle ne démarre pas. Une image arrêtée revient toute seule. Les jeux démarrent plus vite. Vos propres touches, pour tous les jeux ou pour un seul. Un son plus fort si vous voulez. Des alertes de batterie en jeu. Les menus en deux dispositions, Classique ou Épurée. Et trois choses à essayer dans Avancé, coupées par défaut, avec un essai qui dit si elles aident.

**Ce qu'elle a montré :** À ne pas installer. Relue le jour même, avant qu'on y joue : la surveillance d'une image arrêtée pouvait prendre des images qui arrivent pour des images arrêtées, à une milliseconde près, et relancer la partie pour rien. Corrigé dans la 2.1.0-beta.2, qui a tout le reste.

### 2.0 "Pleine Lune" : une appli d'un seul tenant

#### 2.0.0-rc.4 : Le son, et des écrans enfin à leur place

27 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.4) · [notes complètes](../CHANGELOG.md#200-rc4-pleine-lune-2026-12-27) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.3...v2.0.0-rc.4)

Beaucoup moins de coupures de son : VitaMoon garde en réserve ce que le réseau a demandé au dernier quart d'heure, tout seul. Les écrans sont remis d'aplomb : des contours visibles, des listes qui s'arrêtent à une ligne entière, une carte à la hauteur de son texte qui laisse voir le ciel, des boutons du bas qui ne bougent plus. La grande taille agrandit tous les textes. Les Sessions comptent les coupures de son. L'affichage Cadencé disparaît.

**Ce qu'elle a montré :** Le son est réglé : 2 coupures en près de deux heures, contre 180 en 48 minutes avec la rc.3, et pas une image perdue. La mise à jour depuis l'appli, elle, ne marchait pas : elle disait la carte pleine avec 23 Go libres, et une étape manquait derrière. L'image montre parfois de petits carrés, faute de débit.

#### 2.0.0-rc.3 : Le code relu

26 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.3) · [notes complètes](../CHANGELOG.md#200-rc3-pleine-lune-2026-12-26) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.2...v2.0.0-rc.3)

La même que la rc.2, avec onze défauts corrigés : oublier un PC pouvait effacer l'appairage d'un autre, un fichier en cours d'écriture pouvait être perdu, une touche pouvait rester enfoncée sur le PC. VitaMoon attend plus longtemps un PC par Internet, et un jeu démarre sans attendre la liste des jeux.

**Ce qu'elle a montré :** La première 2.0 à tourner sur une Vita. Le PC reste appairé, un jeu démarre une seconde plus tôt qu'avec la 1.7, tout aussi fluide : 7 images perdues en 48 minutes. Mais le son a sauté 180 fois, presque toujours à quatre moments espacés de dix minutes, et les photos ont montré des contours qu'une Vita ne dessine pas, des listes trop basses et une taille de texte qui ne changeait rien.

#### 2.0.0-rc.2 : L'appairage laissé tranquille

25 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.2) · [notes complètes](../CHANGELOG.md#200-rc2-pleine-lune-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-rc.1...v2.0.0-rc.2)

La même que la rc.1, sauf pour l'appairage avec le PC. Sa clé n'est plus chiffrée et n'est jamais remplacée : un retour à la 1.7 garde le PC appairé, et une clé illisible est signalée au lieu d'être refaite.

**Ce qu'elle a montré :** Une relecture de tout le code, avant tout retour d'une Vita, a trouvé onze défauts, dont un qui pouvait effacer l'appairage d'un autre PC : ils sont corrigés dans la rc.3.

#### 2.0.0-rc.1 : La version candidate de la 2.0

25 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-rc.1) · [notes complètes](../CHANGELOG.md#200-rc1-pleine-lune-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-beta.2...v2.0.0-rc.1)

VitaMoon se met à jour tout seul depuis Aide, À propos. Un texte plus grand, une ouverture plus rapide, un jeu qui démarre un peu plus tôt. Un jeu peut être masqué, une mauvaise session baisse le débit de son jeu avec un bouton, et son rapport part sur un téléphone par un QR code. Les pages se fondent l'une dans l'autre, avec des sons doux.

**Ce qu'elle a montré :** Pas essayée sur une Vita. Relue en pensant au jeu par Internet, elle a montré deux façons de perdre l'appairage avec le PC : la rc.2 a suivi le jour même, et c'est elle qu'il faut installer.

#### 2.0.0-beta.2 : Une appli d'un seul tenant

25 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-beta.2) · [notes complètes](../CHANGELOG.md#200-beta2-pleine-lune-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v2.0.0-beta.1...v2.0.0-beta.2)

Toute l'interface refaite : un seul écran et cinq sections (Jeux, PC, Sessions, Réglages, Aide), les mêmes boutons partout, tout aussi au doigt, un premier lancement guidé avec un test de la connexion, un lancement en quatre étapes que l'on peut annuler, des réglages pour un seul jeu, une note pour chaque session, et la moitié des réglages retirés ou rangés dans Avancé.

**Ce qu'elle a montré :** Vérifiée sur PC seulement. La version candidate, qui la contient en entier, a suivi le jour même : c'est elle qu'il faut essayer sur la Vita.

#### 2.0.0-beta.1 : Le moteur de la 2.0

25 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v2.0.0-beta.1) · [notes complètes](../CHANGELOG.md#200-beta1-pleine-lune-2026-12-25) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-rc.1...v2.0.0-beta.1)

Des images plus légères, une image complète perdue redemandée plus tôt, une option pour continuer malgré les pertes, la connexion relancée depuis le menu rapide, la clé d'appairage chiffrée, et un grand ménage dans le code. Les menus suivent dans la beta.2.

**Ce qu'elle a montré :** Vérifiée sur PC seulement. Les menus ont suivi le jour même : les deux sont à essayer ensemble sur la Vita, en regardant d'abord en jeu ce que la beta.1 a changé.

### 1.7 "Premier Quartier" : le décodeur

#### 1.7.0-rc.1 : La version candidate de la 1.7

22 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-rc.1) · [notes complètes](../CHANGELOG.md#170-rc1-premier-quartier-2026-12-22) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.4...v1.7.0-rc.1)

Le clavier s'ouvre, il ne reste aucune option d'essai, un jeu démarre un peu plus vite depuis l'accueil, et chaque stream laisse un seul fichier à envoyer.

**Ce qu'elle a montré :** Il n'y a pas de 1.7 finale : la relecture de toute l'appli (des menus qui se répètent, des boutons qui changent de rôle d'une page à l'autre) a mené droit à la 2.0.

#### 1.7.0-beta.4 : Le décodeur en deux temps, activé d'office

13 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.4) · [notes complètes](../CHANGELOG.md#170-beta4-premier-quartier-2026-12-13) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.3...v1.7.0-beta.4)

Le décodeur en deux temps est activé d'office. Un seul essai reste, Fluide adaptatif, pour les Wi-Fi irréguliers.

**Ce qu'elle a montré :** Environ neuf heures de jeu : Fluide adaptatif n'a aucun effet. Le clavier à l'écran ne s'ouvrait pas.

#### 1.7.0-beta.3 : Les images perdues, retrouvées

13 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.3) · [notes complètes](../CHANGELOG.md#170-beta3-premier-quartier-2026-12-13) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.2...v1.7.0-beta.3)

Le décodeur en deux temps attend son image avant de prendre la suivante. Le résumé s'écrit aussi à la pause.

**Ce qu'elle a montré :** 41 ms au lieu de 68 en Fluide, 28 au lieu de 56 en Latence minimale, et 0,5 % des images perdues.

#### 1.7.0-beta.2 : Le décodeur en deux temps

12 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.2) · [notes complètes](../CHANGELOG.md#170-beta2-premier-quartier-2026-12-12) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.7.0-beta.1...v1.7.0-beta.2)

Les appels espacés deviennent la règle. Un nouvel essai : donner l'image au décodeur par un appel, la reprendre par un autre dès qu'elle est prête.

**Ce qu'elle a montré :** 37 ms au lieu de 71 à 76, mais une image sur dix était écrasée avant d'être vue.

#### 1.7.0-beta.1 : Le décodeur, premier essai

11 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.7.0-beta.1) · [notes complètes](../CHANGELOG.md#170-beta1-premier-quartier-2026-12-11) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.4...v1.7.0-beta.1)

Trois options visant les images que garde le décodeur. Les Réglages s'ouvrent tout de suite et disent ce que les tests ont mesuré ; l'affichage se change depuis le menu rapide ; une alerte de connexion lisible.

**Ce qu'elle a montré :** Espacer les appels marche : 2,1 images gardées au lieu de 3,2, soit 17 à 20 ms de moins. Les images sans horodatage et le 848 x 480 n'apportent rien.

### 1.6 "Premier Croissant" : loin de chez soi, et mesurer

#### 1.6.0-beta.4 : Ce que la semaine a tranché

6 décembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.4) · [notes complètes](../CHANGELOG.md#160-beta4-premier-croissant-2026-12-06) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.3...v1.6.0-beta.4)

Les options sans effet sont parties, avec l'affichage d'origine. Une trace de chaque image pendant cinq minutes, et deux options contre les gels du Wi-Fi.

**Ce qu'elle a montré :** Les traces ont donné la cause du délai : deux appels trop rapprochés au décodeur y laissent une image de plus.

#### 1.6.0-beta.3 : Des mesures pour une semaine de tests

28 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.3) · [notes complètes](../CHANGELOG.md#160-beta3-premier-croissant-2026-11-28) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.2...v1.6.0-beta.3)

Rien ne change dans le stream. Les fichiers de chaque session disent où passe le temps : réseau, PC, décodeur, écran, commandes ; le délai en jeu se mesure sur les appuis.

**Ce qu'elle a montré :** 960 x 544 coûte une image de moins que 1280 x 720. Les vitesses maximales, les paquets de son de 5 ms et les modes de délai du décodeur n'apportent rien.

#### 1.6.0-beta.2 : Où se trouve la Vita

22 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.2) · [notes complètes](../CHANGELOG.md#160-beta2-premier-croissant-2026-11-22) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.6.0-beta.1...v1.6.0-beta.2)

Il est redemandé au PC à chaque passage s'il est sur le même réseau : l'état affiché est le bon, dans les deux sens.

**Ce qu'elle a montré :** Avant de toucher au délai, il fallait mieux le mesurer.

#### 1.6.0-beta.1 : Jouer loin de chez soi

22 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.6.0-beta.1) · [notes complètes](../CHANGELOG.md#160-beta1-premier-croissant-2026-11-22) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.5.0...v1.6.0-beta.1)

Une connexion À la maison ou À distance, chacune avec son adresse et son débit. L'adresse Internet du PC se remplit seule.

**Ce qu'elle a montré :** À la maison, l'appli se croyait à distance.

### 1.5 "Premier Croissant" : le nouvel accueil

#### 1.5.0 : Le nouvel accueil, en version finale

22 novembre 2026 · **finale** · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.5.0) · [notes complètes](../CHANGELOG.md#150-premier-croissant-2026-11-22) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.4...v1.5.0)

Les quatre bêtas de la 1.1, des jaquettes arrondies et un cadre de sélection visible sur n'importe laquelle.

**Ce qu'elle a montré :** Les menus étaient en place. Restaient deux sujets : jouer loin de chez soi, et le délai.

### 1.1 "Premier Croissant" : vers le nouvel accueil

#### 1.1.0-beta.4 : Des jaquettes plus grandes

19 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.4) · [notes complètes](../CHANGELOG.md#110-beta4-premier-croissant-2026-11-19) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.3...v1.1.0-beta.4)

Des jaquettes plus grandes sur l'accueil et dans la bibliothèque.

**Ce qu'elle a montré :** Le cadre de sélection se perdait sur les jaquettes claires.

#### 1.1.0-beta.3 : L'accueil retravaillé

18 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.3) · [notes complètes](../CHANGELOG.md#110-beta3-premier-croissant-2026-11-18) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.2...v1.1.0-beta.3)

Une seule chose sélectionnée à la fois, bien visible ; la flèche droite entre dans chaque aperçu ; une page d'aide. Éclipse devient le thème de départ.

**Ce qu'elle a montré :** Les jaquettes étaient trop petites pour être lisibles sur l'écran de la Vita.

#### 1.1.0-beta.2 : Un nouvel accueil

17 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.2) · [notes complètes](../CHANGELOG.md#110-beta2-premier-croissant-2026-11-17) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.1.0-beta.1...v1.1.0-beta.2)

Un menu latéral avec l'aperçu de chaque page, le dernier jeu à un appui. Les statistiques en jeu tiennent sur une ligne.

**Ce qu'elle a montré :** Sur la Vita, on ne voyait pas ce qui était sélectionné.

#### 1.1.0-beta.1 : Cinq options à mesurer

17 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.1.0-beta.1) · [notes complètes](../CHANGELOG.md#110-beta1-premier-croissant-2026-11-17) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0...v1.1.0-beta.1)

Cinq options pour le décodeur, l'affichage et le son, toutes sur Non, et un test qui mesure le temps entre un appui et l'image.

**Ce qu'elle a montré :** Les options sont restées pour les semaines de tests qui ont suivi. Entre-temps, l'accueil n'était plus à la hauteur.

### 1.0 "Nouvelle Lune" : une appli à part entière

#### 1.0.0 : La première version finale

17 novembre 2026 · **finale** · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0) · [notes complètes](../CHANGELOG.md#100-nouvelle-lune-2026-11-17) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.11...v1.0.0)

Tout ce qui précède, avec un journal par lancement.

**Ce qu'elle a montré :** 97 ms du côté de la Vita, dont environ 60 à attendre dans son décodeur vidéo ; de courts trous dans le son. Comprendre pourquoi est devenu le sujet des versions suivantes.

#### 1.0.0-beta.11 : Derniers joués et favoris

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.11) · [notes complètes](../CHANGELOG.md#100-beta11-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.10...v1.0.0-beta.11)

Les favoris, puis les derniers jeux joués, avec la date. Un appui sur l'écran tactile clique. Des étoiles qui scintillent et tournent autour de la lune.

**Ce qu'elle a montré :** Une session de 34 minutes sans plantage : prêt pour une première version finale.

#### 1.0.0-beta.10 : Un écran de démarrage

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.10) · [notes complètes](../CHANGELOG.md#100-beta10-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.9...v1.0.0-beta.10)

Le ciel et une lune qui grandit dès le premier instant ; les Réglages s'ouvrent tout de suite.

**Ce qu'elle a montré :** Il manquait à la bibliothèque un ordre qui suive ce qu'on joue vraiment.

#### 1.0.0-beta.9 : Chaque parcours rejoué sur PC

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.9) · [notes complètes](../CHANGELOG.md#100-beta9-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.8...v1.0.0-beta.9)

29 parcours à travers les vrais menus et le vrai code de connexion, face à une imitation de Sunshine, et les défauts qu'ils ont montrés : un jeu refusé qui restait « en cours », une recherche qui pouvait se figer, des fuites de mémoire.

**Ce qu'elle a montré :** Premiers chiffres sur une Vita : 94 à 98 % des images affichées. Le démarrage de l'appli et la première ouverture des Réglages paraissaient lents.

#### 1.0.0-beta.8 : Jouer lance le jeu

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.8) · [notes complètes](../CHANGELOG.md#100-beta8-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.7...v1.0.0-beta.8)

Jouer dans la bibliothèque relance le stream ; un appui qui ne peut rien lancer dit pourquoi.

**Ce qu'elle a montré :** Un tel défaut devait être vu avant la Vita : il fallait un test pour chaque parcours.

#### 1.0.0-beta.7 : Un appairage qui s'annule

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.7) · [notes complètes](../CHANGELOG.md#100-beta7-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.6...v1.0.0-beta.7)

L'appairage s'annule, et donne la raison du PC quand il échoue. Plus aucun caractère n'est dessiné pour la première fois en plein jeu.

**Ce qu'elle a montré :** Sur la Vita, Jouer dans la bibliothèque ne faisait rien.

#### 1.0.0-beta.6 : Le gel au changement de thème

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.6) · [notes complètes](../CHANGELOG.md#100-beta6-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.5...v1.0.0-beta.6)

L'ancien fond est libéré une fois finie l'image qui s'en sert. L'aperçu sur PC fait désormais respecter cette règle de la Vita.

**Ce qu'elle a montré :** Que ne voyait pas encore l'aperçu sur PC ? Les limites de la Vita et du réseau ont été passées en revue.

#### 1.0.0-beta.5 : Les noms de PC vérifiés

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.5) · [notes complètes](../CHANGELOG.md#100-beta5-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.4...v1.0.0-beta.5)

Le nom d'un PC est vérifié avant que son dossier soit utilisé ou vidé, et la liste des PC trouvés sur le réseau est bornée.

**Ce qu'elle a montré :** Premier essai sur une vraie Vita : changer de thème la figeait.

#### 1.0.0-beta.4 : Rien des menus pendant un jeu

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.4) · [notes complètes](../CHANGELOG.md#100-beta4-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.3...v1.0.0-beta.4)

Tout ce que dessine le menu rapide est préparé avant le stream, et l'image de la lune est libérée avant la vidéo.

**Ce qu'elle a montré :** La relecture du code a montré que le nom d'un PC servait de nom de dossier sans être vérifié.

#### 1.0.0-beta.3 : Le ciel lunaire

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.3) · [notes complètes](../CHANGELOG.md#100-beta3-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.2...v1.0.0-beta.3)

Un ciel à elle derrière les menus, Poppins et Inter pour les textes, une lune qui se remplit pendant qu'un stream démarre.

**Ce qu'elle a montré :** La nouvelle allure ne doit rien coûter pendant un jeu.

#### 1.0.0-beta.2 : Elle devient VitaMoon

16 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.2) · [notes complètes](../CHANGELOG.md#100-beta2-nouvelle-lune-2026-11-16) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/v1.0.0-beta.1...v1.0.0-beta.2)

Le nom et le logo, la reconnexion automatique après une coupure Wi-Fi ou une mise en veille, le menu rapide en jeu (L + R + SELECT), cinq thèmes de couleurs, un journal à chaque lancement.

**Ce qu'elle a montré :** Les menus ressemblaient encore trop à ceux de VitaRPS5.

#### 1.0.0-beta.1 : La première version, nommée Lune

15 novembre 2026 · [télécharger](https://github.com/LouisF37/VitaMoon/releases/tag/v1.0.0-beta.1) · [notes complètes](../CHANGELOG.md#100-beta1-nouvelle-lune-2026-11-15) · [changements du code](https://github.com/LouisF37/VitaMoon/compare/legacy/vita-moonlight-0.13.2...v1.0.0-beta.1)

Une appli à part, à côté de Moonlight. Images décodées à l'écart du réseau, trois affichages (Fluide, Cadencé, Latence minimale), un tampon de son qui s'adapte, de nouveaux menus, des statistiques par session, 129 tests sur PC.

**Ce qu'elle a montré :** Rien n'avait encore tourné sur une Vita. Il fallait à l'appli un nom et une allure à elle.
<!-- /versions -->

### Le point de départ : vita-moonlight 0.13.2

VitaMoon est parti le 14 novembre 2026 du portage de Moonlight Embedded sur PS Vita, dans la version
publiée ce mois-là par AorsiniYT. Ce code est gardé tel quel dans la branche
[`legacy/vita-moonlight-0.13.2`](https://github.com/LouisF37/VitaMoon/tree/legacy/vita-moonlight-0.13.2).
Ce qui vient d'autres projets est listé dans [design/forks.md](design/forks.md) (en anglais).

## Les choix qui tiennent

| Choix | Depuis | Sur quoi il repose |
|---|---|---|
| Affichage *Fluide* par défaut | 1.0.0 | 57 nouvelles images par seconde contre 46 à 51 en *Latence minimale* ; les 10 à 16 ms d'écart ne se sentent pas |
| 960 x 544, débit automatique (8 Mbit/s) | 1.6.0-beta.4 | une image de délai de moins qu'en 1280 x 720, trois fois moins de pertes ; 10 Mbit/s ne montre rien de mieux |
| Appels espacés et décodeur en deux temps, toujours activés | 1.7.0-rc.1 | 41 ms au lieu de 86 en tout |
| 60 images peuvent attendre le décodeur | 1.7.0-beta.1 | les images d'un gel du Wi-Fi arrivent ensemble : aucune n'est jetée |
| Vitesses habituelles du processeur | 1.6.0-beta.4 | les plus hautes n'apportent rien de visible et usent plus la batterie |
| À distance, droit vers le PC | 1.6.0-beta.1 | aucun programme à installer sur le PC ; la box ouvre les ports |
| Thème Éclipse | 1.1.0-beta.3 | l'allure qui convient le mieux à VitaMoon |
| Une appli à part, mais toujours indiquée comme fork sur GitHub | 1.0.0-beta.2 | elle s'installe à côté de Moonlight et montre d'où elle vient |

## Essayé, puis écarté

| Quoi | Quand | Pourquoi |
|---|---|---|
| Les modes de délai du décodeur, moins d'images de référence | 1.1.0-beta.1 à 1.6.0-beta.3 | refusés par la Vita, ou sans effet |
| Les paquets de son de 5 ms | 1.1.0-beta.1 à 1.6.0-beta.3 | le son se coupe à chaque gel du Wi-Fi |
| L'affichage d'origine | 1.0.0 à 1.6.0-beta.3 | un peu moins bien que *Latence minimale* |
| Sauter les images en retard, rattrapage renforcé | 1.1.0-beta.1 à 1.7.0-beta.3 | rendus inutiles par la file plus longue et le décodeur en deux temps |
| Images sans horodatage, 848 x 480 | 1.7.0-beta.1 | aucun gain, et une image moins nette pour le second |
| Fluide adaptatif | 1.7.0-beta.4 | aucun effet sur 4 heures de jeu |
| Afficher les images sans attendre l'écran | 1.1.0-beta.1, toujours dans *Avancé* | 9 ms de moins, mais des images coupées en deux |
| Un affichage Fluide plus serré | proposé pour la 2.0 | environ 5 ms de moins, pour 4 images par seconde en moins |

## Comment cette page est tenue à jour

Le tableau et les fiches ci-dessus sont faits par `python3 tools/dev/history.py` à partir de
[history/versions.json](history/versions.json), une fiche par version, en anglais et en français. Les pages
Releases viennent des mêmes fiches et du journal des changements. Les tests échouent quand une version n'a
pas de fiche, pas de notes, ou quand cette page n'est pas à jour : aucune version ne peut être publiée sans
son histoire ([RELEASING.md](RELEASING.md)).
