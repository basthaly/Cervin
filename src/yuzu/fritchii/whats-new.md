## Cervin v1.0.8 — Mario Kart World stable sur les cartes de 8 Go, fenêtres réseau intégrées

### Mario Kart World : la mémoire vidéo ne s'emballe plus

- **Les grandes textures de lumière du décor sont gardées à demi-résolution.** MKW en charge
  toujours plus au fil d'une course, et la mémoire vidéo montait jusqu'à saturer la carte
  (10,7 Go sur 11 après 10 minutes de Survie). Après 10 minutes, il faut maintenant environ
  2 Go de moins (7,5 Go au lieu de 9,7 sur une RTX 4070), et il y a deux fois moins de grosses
  saccades. L'éclairage, déjà doux, reste le même à l'œil.
- **Cartes de 8 Go : MKW reste stable.** Sur ces cartes, les grandes textures du terrain passent
  aussi à demi-résolution. Testé sur une carte de 8 Go simulée : 30 FPS stables pendant
  11 minutes de Survie, sans dépasser la mémoire de la carte. Les cartes de 12 Go et plus gardent
  le terrain en pleine résolution.

### Multijoueur

- **Les fenêtres réseau ne passent plus au premier plan.** Salons, création de salon et connexion
  directe s'ouvrent dans la fenêtre de Cervin, et pendant une partie, par-dessus le jeu sans le
  cacher derrière une autre fenêtre. Rejoindre un salon pendant une partie n'ouvre plus la
  fenêtre du salon par-dessus le jeu.
- **Un bouton Multijoueur** dans la barre de gauche et dans la barre en jeu.

### Un problème ?

**Aide > Exporter le journal**, puis ouvre une [issue](https://github.com/basthaly/Cervin/issues/new/choose) avec le zip.

Logiciel libre sous licence GPL-3.0. Shader precompile system by Frizti (Fritchii).
