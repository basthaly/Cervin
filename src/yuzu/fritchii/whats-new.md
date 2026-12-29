## Cervin v1.3.1 — Les shaders préparés restent

### Shaders (cartes NVIDIA)

- **La longue préparation d'Ocarina of Time ne revient plus à chaque lancement.** Le pilote NVIDIA
  range les shaders de tous les programmes Vulkan au même endroit, et il efface tout si un autre
  programme (un jeu, Steam) démarre alors qu'il y a plus de 1 Go environ. Cervin garde maintenant
  les siens et les remet en place à son démarrage.
- **Une dernière préparation complète est à prévoir** si les tiens ont déjà été effacés : environ
  15 minutes pour Ocarina of Time avec une RTX 4070 et un processeur à 16 threads, plus sur un PC
  moins puissant. Laisse-la finir. Une mise à jour du pilote NVIDIA en demande aussi une nouvelle.

### Accueil

- **Un bouton *Paramètres du jeu* à côté de *Jouer*** : les réglages de chaque jeu étaient trop
  cachés dans le nouvel accueil. Ils sont aussi dans le menu du clic droit.
