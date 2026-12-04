# MuseScore personnel

`personal` suit la version stable officielle `v4.7.8` et contient les ajouts du fork. Les branches MIDI historiques servent de référence pour les changements d'origine.

## Utiliser les ajouts

- La saisie pas à pas au clavier MIDI tient compte de l'armure, de la mélodie voisine et des autres notes de l'accord. Les instruments transpositeurs reçoivent une graphie pour chaque mode d'affichage. Maintenir Maj permet d'ajouter des notes à un accord déjà écrit en conservant sa graphie.
- Le raccourci principal de changement enharmonique suit l'affichage. En sons réels il modifie les deux graphies, en sons écrits il modifie la graphie écrite. Le menu **Outils → Graphie enharmonique** permet de choisir explicitement l'un des deux comportements. Dans les préférences de saisie, une option rétablit le changement des deux graphies avec le raccourci principal.
- Dans **Format → Style → Altérations**, règle les poids de la graphie MIDI, la portée des altérations de précaution et leur mise entre parenthèses. Le bouton d’affichage automatique permet de les désactiver sans perdre le nombre de mesures configuré. Si ce nombre est à zéro, l’activation le règle à une mesure.
- Sélectionne une altération de précaution automatique et appuie sur **Suppr** pour la masquer sur cette note. Pour la rétablir, sélectionne la note et choisis **Automatique** sous **Propriétés → Tête → Altération de précaution**. La partition mémorise le masquage, qui s’applique aux rappels facultatifs.

## Faire évoluer la branche

Travaille sur une branche courte créée depuis `personal` et garde un commit par changement cohérent. Après validation, avance `personal` par fast-forward. Cette méthode permet de tester une mise à jour et de retrouver le dernier build utilisable.

Pour passer à une prochaine version stable, remplace `vX.Y.Z` par le tag publié par le dépôt officiel. Le remote `upstream` se configure une fois par clone.

```sh
git remote add upstream https://github.com/musescore/MuseScore.git
git fetch upstream --tags
git switch personal
git pull --ff-only origin personal
git switch -c update/vX.Y.Z
git merge --no-ff vX.Y.Z
```

Après résolution des éventuels conflits et validation du build, applique la mise à jour.

```sh
git switch personal
git merge --ff-only update/vX.Y.Z
git push origin personal
```

## Tester et récupérer un build

Pousse la branche que tu veux tester, puis utilise les workflows GitHub Actions existants. `Check: Unit Tests (utest)` exécute les tests, dont ceux de gravure. `Build: Windows` peut produire uniquement le paquet portable. La 4.7.8 enregistre déjà le cache de compilation de ce paquet pour accélérer les builds suivants.

```sh
git push -u origin HEAD
branch=$(git branch --show-current)
gh workflow run check_unit_tests.yml --ref "$branch"
gh workflow run build_windows.yml --ref "$branch" \
  -f platforms=windows_portable -f build_mode=devel -f publish=off
```

Récupère le ZIP depuis les artefacts du build Windows. Avec une copie de partition, vérifie un accord saisi au clavier MIDI, l'ajout à un accord avec Maj, le changement de graphie sur une clarinette en si bémol dans les deux modes d'affichage et les altérations de précaution avec et sans parenthèses.
