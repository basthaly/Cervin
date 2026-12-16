## Cervin v1.2.2 — Moins de gros arrêts, multijoueur à côté du jeu

### Shaders (cartes NVIDIA)

- **Les gros arrêts ne reviennent plus quand le cache de shaders NVIDIA a été vidé** : le pilote
  peut perdre les shaders que Cervin avait préparés, et le jeu se figeait alors à chaque shader
  recompilé. Cervin le détecte maintenant et refait la préparation avant de lancer le jeu.
- L'écran *Préparation des shaders* peut donc revenir une fois. Pour Ocarina of Time, compte
  environ 15 minutes avec une RTX 4070 et un processeur à 16 threads, plus sur un PC moins
  puissant. Laisse-le finir : c'est ce qui évite les arrêts.

### Mario Kart World

- **Courses plus fluides** : une accélération coupée dans la v1.2.1, parce qu'elle faisait
  tourner Lakitu en boucle en Survie, est corrigée et de nouveau active.

### Multijoueur

- **Le salon s'ouvre à côté du menu Échap**, sans cacher le jeu : discuter, voir les joueurs,
  créer un salon ou en rejoindre un en pleine partie.
- Un salon ouvert avant de lancer le jeu ne devient plus impossible à retrouver.

### Génération d'images NVIDIA DLSS (expérimental)

- **Nouveau choix dans *Génération d'images*, pour les RTX 40 et 50** : NVIDIA DLSS Frame
  Generation. Il faut que *NVIDIA DLSS* soit activé, et il prend effet au lancement du jeu.
- **Seulement dans les jeux Switch 2 qui utilisent le DLSS** : essayé dans Ocarina of Time. Il n'a
  pas d'effet dans Mario Kart World.
- Dans Ocarina of Time avec le patch haute fréquence, le jeu est limité à la moitié de la
  fréquence de l'écran, pour que les images ajoutées tombent juste (60 + 60 sur un écran 120 Hz).
