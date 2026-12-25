# Mesurer et signaler

Pour qui essaie une bêta, compare deux réglages ou signale un problème. Se servir de VitaMoon :
[GUIDE-FR.md](GUIDE-FR.md). Ce que chaque version demande d'essayer :
[design/tests-2.0.md](design/tests-2.0.md) (en anglais, comme ceux de la [1.7](design/tests-1.7.md) et de la
[1.1](design/tests-1.1.md)).

## Les fichiers

**Le plus simple** : *Sessions*, △ sur la partie, *Rapport sur un téléphone*. Le téléphone lit le QR code et télécharge
un seul fichier, avec les mesures et le journal, sans adresse ni nom de PC. C'est celui à joindre.

Sinon, tout est dans `ux0:data/vitamoon/`, à copier avec VitaShell.

| Fichier | Contenu |
|---|---|
| `stats/session-<date>.txt` | un stream : ses réglages, son résumé, puis son journal du lancement à la fin. **C'est le fichier à joindre** |
| `stats/session-<date>.csv` | le même, seconde par seconde ; la légende des colonnes est dans le `.txt` |
| `logs/vitamoon-<date>.log` | tout un lancement de VitaMoon, menus compris |
| `ux0:data/psp2core-*.psp2dmp` | ce que la Vita laisse après un plantage ; à lire avec `tools/dev/crash-dump.sh` et le fichier `.elf.xz` de la version |

Les 100 derniers streams et les 100 derniers lancements sont gardés. Depuis la 1.7.0-beta.2,
l'adresse Internet de votre box y est coupée (`203.0.x.x`) : ils peuvent être publiés. *Réglages > Avancé >
Journal détaillé* écrit tout, à n'activer que pour reproduire un problème.

## Comparer deux réglages

Le même jeu, au même endroit, 5 minutes au moins à chaque fois, et **une seule chose changée**. START + L + R,
le réglage, puis reprendre : VitaMoon propose de relancer le stream, qui a alors ses propres fichiers. Refaites le
premier réglage à la fin : si les deux passages ne donnent pas la même chose, c'est le Wi-Fi qui a changé.

À regarder en premier dans le résumé : les nouvelles images par seconde, `r2p` (du premier paquet reçu à l'image
visible, le délai sur la Vita), les images perdues, les coupures. Les centiles (p95, p99) disent les saccades que
les moyennes cachent.

## Les outils de mesure

Menu en jeu (L + R + SELECT) > *Outils de mesure* :

- **Marquer ce moment** : numérote la seconde de l'ouverture du menu dans la colonne `mark` et dans le journal. À
  faire juste après un à-coup ressenti.
- **Tracer chaque image pendant 5 min** : une ligne par image dans `stats/session-<date>-trace.csv`, de la
  capture sur le PC à l'écran.
- **Mesurer le délai (page de test)** : de l'appui à l'image, PC compris.

### La page de test

1. Copiez [tools/latency/latency.html](../tools/latency/latency.html) sur le PC, par exemple dans
   `C:\VitaMoon\latency.html`.
2. Dans Sunshine, *Applications > Add New* : nom `VitaMoon délai`, commande
   `"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe" --kiosk "file:///C:/VitaMoon/latency.html" --edge-kiosk-type=fullscreen --no-first-run --user-data-dir=C:\VitaMoon\edge-profile`
3. Lancez-la depuis la Vita : écran noir, une petite barre bouge en bas.
4. Menu en jeu > *Outils de mesure* > *Mesurer le délai*, puis ne touchez à rien pendant 25 secondes.

VitaMoon appuie lui-même sur A : 2 appuis d'échauffement, 20 mesurés. La page devient blanche tant que A est
enfoncé. La médiane s'affiche, et chaque appui part dans `stats/latency-<date>.txt`, découpé en trois : jusqu'au
premier paquet de l'image blanche, jusqu'à la sortie du décodeur, jusqu'à l'écran. Le chiffre sert à
**comparer** : un vrai appui attend en plus 8 ms en moyenne, le temps que la Vita lise ses boutons.

### Sans la page, dans un jeu

Dans un menu calme du jeu, à un ou deux appuis par seconde, VitaMoon repère la réponse du PC à chaque appui et en
tire le délai complet. Rien à lancer : les appuis mesurés sont dans `stats/session-<date>-presses.csv`, et la
fin du `.txt` donne la médiane. Hors d'un écran fixe, ces mesures ne sont pas fiables, et le fichier le dit.

## Les réglages de Sunshine

- **Manette** : installez ViGEmBus (1.17 ou plus récent), puis *Input* > pilote de manette = ViGEmBus. Sans lui,
  Sunshine 2026.914 ne crée pas de manette.
- *Input* > *Mapper Retour/Sélection au clic du pavé tactile* : décoché, sinon SELECT appuie aussi sur le pavé
  de la manette PlayStation.
- **Écran** : si *Réglages > Avancé > Adapter l'écran du PC* est activé, *Audio / Vidéo* > périphériques
  d'affichage doit l'autoriser.
- **Encodeur Intel QuickSync** : préréglage le plus rapide (première ligne).
- **`minimum_fps_target`** : 60. Sur un écran fixe, le PC envoie sinon moins d'images, et les commandes y
  paraissent plus lentes.

## Les essais passés

Chaque bêta avait son plan d'essai et ses résultats : [HISTORIQUE.md](HISTORIQUE.md) les raconte, les documents
[tests-1.1](design/tests-1.1.md) et [tests-1.7](design/tests-1.7.md) les détaillent. Le guide tel qu'il était
avant la 2.0, avec ses essais en français, est dans
[la 2.0.0-beta.1](https://github.com/LouisF37/VitaMoon/blob/v2.0.0-beta.1/docs/GUIDE-FR.md).
