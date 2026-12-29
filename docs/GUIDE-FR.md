# Le guide de VitaMoon

VitaMoon affiche sur la PS Vita les jeux d'un PC équipé de [Sunshine](https://app.lizardbyte.dev/Sunshine),
à la maison ou par Internet. Ce guide décrit la version **2.1.0-beta.1** (29 décembre 2026). La version
installée s'affiche dans *Aide > À propos*, et en bas à gauche quand le menu est sélectionné.

In English: [GUIDE.md](GUIDE.md) · Le parcours, version par version : [HISTORIQUE.md](HISTORIQUE.md) ·
Mesurer et signaler un problème : [MESURER.md](MESURER.md)

- [Installer](#installer) · [Premier lancement](#premier-lancement) · [Ajouter ses jeux](#ajouter-ses-jeux-à-sunshine)
- [Les boutons](#les-boutons) · [Les cinq sections](#les-cinq-sections) · [Pendant le jeu](#pendant-le-jeu)
- [Réglages](#réglages) · [Jouer à distance](#jouer-à-distance) · [Quand ça ne va pas](#quand-ça-ne-va-pas)

## Installer

1. Téléchargez `vitamoon-v<version>.vpk` sur la page de la version choisie, dans
   [Releases](https://github.com/LouisF37/VitaMoon/releases). Le [README](../README.md#which-version) dit laquelle.
2. Copiez-le sur la Vita et installez-le avec VitaShell.

VitaMoon a sa propre bulle et son propre dossier (`ux0:data/vitamoon`) : il s'installe à côté de Moonlight sans
y toucher. Une mise à jour s'installe par-dessus : PC, réglages, favoris et sessions restent.

**Les mises à jour suivantes** se font depuis VitaMoon : *Aide > À propos > Rechercher une mise à jour*. Il dit ce
que la nouvelle version apporte et la place qui reste sur la carte, la télécharge, la vérifie, l'installe et se rouvre.
S'il est interrompu, il termine au prochain lancement. Si la nouvelle version n'arrive pas à son premier écran, l'ancienne
revient toute seule ; au pire, le fichier attend dans `ux0:data/vitamoon/update` pour VitaShell. **La 2.0.0-rc.4 et les
précédentes ne savent pas encore le faire** : installez cette version-ci avec VitaShell, les suivantes viendront seules. *Réglages > Avancé >
Nouvelles versions* choisit entre les versions finales, les bêtas aussi, ou aucune.

**Revenir à une version plus ancienne.** Installez-la par-dessus avec VitaShell : les PC restent appairés, et les
réglages qui existent dans les deux versions restent. Gardez pour cela le fichier `.vpk` de la version avec laquelle
vous jouez. Seule exception : les versions 2.0.0-beta.1 à rc.1 chiffraient la clé d'appairage, que les versions
d'avant ne savent pas lire. Installez alors la 2.0.0-rc.2 ou une suivante et ouvrez-y chaque PC une fois ; elle remet
la clé comme avant.

**Ne donnez à personne le dossier `ux0:data/vitamoon` en entier** : il contient la clé avec laquelle la Vita se
connecte à vos PC. Le rapport d'une session (*Sessions*, △) ne la contient pas.

## Premier lancement

Installez [Sunshine](https://app.lizardbyte.dev/Sunshine) sur le PC (gratuit) et laissez-le tourner. Sur la
Vita, VitaMoon vous guide en trois étapes :

1. **Trouver.** VitaMoon cherche les PC du réseau. Choisissez le vôtre, ou saisissez son adresse (avec un
   port si Sunshine n'utilise pas le sien : `192.168.1.20:48989`).
2. **Appairer.** La Vita affiche un code à quatre chiffres. Sur le PC, ouvrez l'adresse indiquée
   (`https://<adresse du PC>:47990`), onglet *PIN*, saisissez le code. C'est à faire une seule fois. Si vous
   annulez, Sunshine garde la demande 5 minutes : supprimez-la sur sa page PIN avant de recommencer.
3. **Tester.** En deux secondes, VitaMoon mesure le trajet jusqu'au PC, sa régularité et le signal Wi-Fi,
   puis dit si vous pouvez jouer, et propose un débit plus bas si la connexion est juste.

![Le test de la connexion](screenshots/fr/connection-test.png)

## Ajouter ses jeux à Sunshine

VitaMoon montre les applications que Sunshine publie. Au départ il n'y en a que deux, *Desktop* et *Steam Big
Picture*. Pour chaque jeu, une fois, sur le PC :

1. page de Sunshine (`https://localhost:47990`) > *Applications* > *Add New* ;
2. le nom du jeu ; dans *Detached Commands*, `steam://rungameid/` suivi du numéro du jeu (celui de
   l'adresse de sa page Steam) ;
3. *Find Cover* pour la jaquette, puis *Save*.

Le jeu apparaît tout seul dans la section Jeux. Le script
[tools/sunshine-import.ps1](../tools/sunshine-import.ps1) fait tout cela d'un coup pour les jeux Steam
installés. Dans un PowerShell administrateur, depuis le dossier du script :

```
powershell -ExecutionPolicy Bypass -File .\sunshine-import.ps1 -DryRun
powershell -ExecutionPolicy Bypass -File .\sunshine-import.ps1
```

`-DryRun` montre ce qui serait ajouté sans rien écrire. Pour des jeux PS1 avec DuckStation, ajoutez
`-DuckStationExe "C:\chemin\duckstation.exe" -Ps1Folder "D:\PS1"`.

## Les boutons

Les mêmes sur tous les écrans, et rappelés en bas :

| Bouton | Effet |
|---|---|
| Flèches | se déplacer, rien d'autre |
| ✕ | ouvrir, choisir |
| ○ | revenir ; depuis une section, aller au menu |
| △ | les options de ce qui est sélectionné |
| □ | dans Sessions, baisser le débit du jeu quand la session le conseille |
| L, R | changer d'onglet (Réglages) ; en disposition Épurée, changer de section, et ◄ ► changent l'onglet des Réglages |

Tout se fait aussi au doigt : un premier appui sélectionne, un second ouvre ; le menu, les onglets et les
boutons agissent tout de suite ; les indications du bas se touchent aussi.

## Les deux dispositions

*Réglages > Apparence > Disposition* change l'arrangement des menus, tout de suite ; vos réglages et vos jeux ne bougent pas.

- **Classique** : le menu à gauche, la carte du jeu à reprendre en grand. C'est elle que montre ce guide.
- **Épurée** : les sections en onglets, en haut, changés par L et R depuis partout ; 12 jaquettes d'un coup, celle du jeu à
  reprendre en premier ; un seul cadre, celui de ce qui est sélectionné. ○ propose de quitter.

![La disposition Épurée](screenshots/fr/plain-games.png)

## Les cinq sections

**Jeux.** La grande carte reprend le dernier jeu, ou celui qui est ouvert sur le PC. Dessous, tous les jeux :
les favoris d'abord, puis les derniers joués. La pastille en haut à droite dit quel PC est utilisé et s'il
répond. Les jeux restent affichés quand le PC est éteint : en lancer un réveille le PC. △ sur un jeu : favori,
affichage, débit et touches **pour ce jeu seulement**, ses sessions, le masquer, ou le quitter s'il est ouvert. Un jeu masqué
reste sur le PC et garde ses sessions ; il se remet dans la liste depuis *PC*, △, *Jeux masqués*.

![Les jeux](screenshots/fr/games.png)

**PC.** Vos PC et leur état, avec à droite l'adresse, la connexion, le réveil et le dernier test. △ : réveiller
le PC, tester la connexion, passer en *Maison* ou *À distance*, changer l'adresse, renommer, oublier.

**Sessions.** Chaque partie avec une note simple, *Bonne*, *Moyenne* ou *Mauvaise*, la frise de ses coupures
(à mi-hauteur : le son seulement), la batterie utilisée, le temps de connexion, les chiffres, et ce qu'il faut essayer. Deux parties du même jeu à moins de trois minutes d'écart n'en font
qu'une.

![Une session](screenshots/fr/sessions.png)

La note vient de ce que l'on voit : les arrêts de l'image de 0,3 seconde ou plus, leur durée totale, et la
part des images attendues qui ont été affichées.

Quand le réseau a gâché la dernière partie d'un jeu, **□ baisse son débit** d'un quart environ ; les autres jeux gardent
le leur. △ > *Rapport sur un téléphone* affiche un QR code : le téléphone, sur le même Wi-Fi, télécharge les mesures et le
journal de la session en un seul fichier, d'où les adresses et les noms des PC ont été retirés. C'est le fichier à
joindre à un signalement.

**Réglages** et **Aide** : voir plus bas pour les premiers ; l'aide tient en six sujets, avec l'état des
réglages de la Vita qui gênent le Wi-Fi.

## Pendant le jeu

| Geste | Effet |
|---|---|
| **L + R + SELECT**, ou **trois doigts** posés sur l'écran | le menu en jeu |
| **START + L + R** | pause : retour aux menus, le jeu reste ouvert sur le PC |
| **START + gauche** | le clavier |
| **PS** | envoyé au PC (le menu de Steam, par exemple) ; deux appuis rapides : l'accueil de la Vita |

**Le menu en jeu** : reprendre, changer l'affichage, les statistiques, le clavier, relancer la connexion si
l'image va mal, la pause, quitter le jeu (deux appuis). Le jeu continue derrière mais ne reçoit rien tant que
le menu est ouvert.

**Si la connexion tombe**, VitaMoon attend une minute que le Wi-Fi revienne et retourne tout seul dans le jeu,
qui a continué sur le PC. ○ annule. **Si l'image s'arrête** alors que la connexion tient, il la redemande après 4 secondes,
puis relance la connexion après 10, une seule fois.

**La batterie** s'annonce par-dessus le jeu à 15 % et à 5 %. Au premier jeu après l'installation, VitaMoon rappelle aussi
comment ouvrir le menu en jeu ; il ne le redit plus.

**Un doigt garde sa zone.** Sur le pavé arrière et dans les coins de l'écran, un doigt qui glisse garde le
bouton sur lequel il s'est posé jusqu'à ce qu'il se lève.

## Réglages

Chaque réglage dit ce qu'il fait. *Recommandé* marque la valeur que les essais ont retenue : à l'arrivée, il
n'y a rien à changer.

![Les réglages](screenshots/fr/settings.png)

| Onglet | Ce qu'on y trouve |
|---|---|
| **Général** | connexion (Maison ou À distance), langue, statistiques à l'écran (Non, Légères, Complètes), alerte de connexion, reconnexion automatique, son plus fort |
| **Image** | affichage, résolution, images par seconde, débit, continuer après une perte, remplir l'écran |
| **Commandes** | manette annoncée au PC, touches, zone morte des sticks, écran tactile, pavé arrière, raccourcis dans les coins, capteurs de mouvement, clavier |
| **Apparence** | thème, disposition, taille du texte, étoiles, ciel, transitions, sons des menus, valider avec rond |
| **Avancé** | ce qu'il ne faut toucher que pour une raison précise : son, paquets, écran du PC, tâches au repos, options à l'essai, bouton PS, bords du pavé arrière, journal détaillé, nouvelles versions |

**L'affichage** est le seul choix qui change vraiment le jeu :

| | Ce qu'il fait | Délai sur la Vita |
|---|---|---|
| **Fluide** (recommandé) | garde une image en réserve, qui cache les hésitations du Wi-Fi | 41 ms |
| **Latence minimale** | affiche la dernière image reçue tout de suite ; un peu moins régulier | 5 à 13 ms de moins |

**Le débit** se règle tout seul : 8 Mb/s en 960 x 544. À distance, chaque Wi-Fi garde celui que vous y avez choisi. **La résolution**
960 x 544 est celle de l'écran de la Vita : plus grand n'est pas plus net, et coûte du délai.

**La taille du texte** change tous les textes, dans les menus et par-dessus le jeu. *Normale* en montre plus à la
fois, *Grande* se lit de plus loin.

**Continuer après une perte** est nouveau et n'a pas encore été essayé sur une Vita : quand une image se perd,
le jeu continue, abîmé un instant, au lieu de s'arrêter.

**Les touches** : *Réglages > Commandes > Touches* choisit ce que chaque touche de la Vita envoie aux jeux, pavé arrière
compris ; deux lignes en bas échangent L et R avec l'arrière, ou reviennent aux touches habituelles. Un jeu peut avoir les
siennes : △ sur sa jaquette. Le menu en jeu reste sur L + R + SELECT. La **zone morte des sticks** sert quand un stick fait
bouger le jeu tout seul.

**Un son plus fort**, 125 ou 150 %, dans *Général* : les moments les plus forts sont retenus pour ne pas grésiller.

**Les options à l'essai** (*Avancé*), coupées par défaut : *Signal du décodeur* (environ 0,6 ms de moins attendu) et
*Affichage direct* (environ 5 ms, en Fluide, sans rien d'écrit sur le jeu). Elles n'ont pas encore été mesurées sur une Vita.
**Tester une option** le fait pour vous : au prochain jeu, 3 minutes sans, 3 avec, 3 sans, puis un verdict quand vous
quittez le jeu. Si une image apparaît coupée en deux avec l'affichage direct, coupez-le. Un jeu qui se termine mal avec une
de ces options les coupe tout seul.

Certains réglages ne comptent qu'au démarrage d'un jeu. Si vous les changez pendant une pause, VitaMoon propose
de relancer le stream à la reprise ; le jeu, lui, ne s'arrête pas.

## Jouer à distance

**À la maison, avant de partir :**

1. ouvrez sur la box, vers le PC, les ports de Sunshine : TCP 47984, 47989, 48010 et UDP 47998 à 48000.
   Jamais 47990, qui est sa page de réglages ;
2. jouez une fois : VitaMoon retient l'adresse Internet de la box ;
3. réglez le PC pour qu'il ne se mette pas en veille : il ne peut pas être réveillé depuis Internet.

**Dehors :** quand le PC ne répond que par Internet, VitaMoon propose de passer *À distance* (et de revenir en
*Maison* au retour). C'est aussi dans *Réglages > Général > Connexion*. Chaque connexion a son adresse et son
débit. Comptez environ 450 Mo par heure et par Mb/s.

Un nom (DynDNS) ou un port se saisissent dans les options du PC, en connexion À distance. L'adresse à la maison et
l'adresse Internet sont gardées à part : changer l'une ne touche pas l'autre.

## Quand ça ne va pas

| Ce que vous voyez | À essayer |
|---|---|
| Des saccades ou des arrêts | regardez la session : elle dit si c'est le signal, le trajet ou le PC. Sur la Vita, *Paramètres > Économie d'énergie* : coupez l'économie d'énergie Wi-Fi. Coupez le Bluetooth s'il ne sert pas. La Vita ne connaît que le 2,4 GHz : jouez près de la box, sur un canal calme |
| Du délai | affichage *Latence minimale* ; PC relié à la box par un câble |
| « Sunshine ne répond pas » | le PC est allumé, mais Sunshine est arrêté : relancez-le. À distance, ce peut être aussi un port fermé sur la box |
| « La Vita n'est pas connectée » | son Wi-Fi est coupé, ou ne mène pas à Internet |
| Un jeu resté ouvert empêche d'en lancer un | *Quitter le jeu sur le PC*, dans le message |
| Un jeu se fige | *Réglages > Avancé > Tâches au repos* : Non, et envoyez le rapport de la session |
| Le son craque | *Réglages > Avancé > Son à faible latence* : Non |
| Le PC n'apparaît pas | Sunshine tourne-t-il ? même réseau ? sinon, saisissez son adresse |
| « Le PC n'a pas pu lancer le jeu » | regardez le PC : une fenêtre attend souvent une réponse |
| « Le stream n'a pas pu démarrer » | le pare-feu du PC, ou les ports de la box à distance |
| Pas de manette sur le PC | installez ViGEmBus, et choisissez-le dans Sunshine, *Input* |

Le reste, avec les fichiers à joindre à un signalement : [MESURER.md](MESURER.md).
