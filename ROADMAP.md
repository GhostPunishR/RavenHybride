# Feuille de route RavenHybride

## Objectif

Construire un moteur d'émulation original, hybride et multilangage dans un dépôt neuf. Réutiliser sélectivement les implémentations originales de RavenCore qui font gagner du temps, en les intégrant à la nouvelle architecture selon les règles de [AGENTS.md](AGENTS.md). Ne jamais importer un autre émulateur. La précision matérielle prime sur les gains de vitesse non vérifiés.

L'architecture cible combine C++26, Rust aux frontières justifiées, exécution interprétée ou recompilée, rendu logiciel SIMD ou GPU Vulkan Compute et outils Python. Il ne faut pas implémenter chaque option dès le départ.

État initial : dépôt contenant seulement son README avant l'ajout de cette feuille de route et des règles du projet. Aucune fonctionnalité d'émulation, compilation ou compatibilité n'est encore validée.

## Phase 0 - Toolchain et preuves minimales

- [ ] Choisir et épingler les versions de CMake, Ninja, des compilateurs C++ et de Rust après vérification. Vérifier C++26 et les fonctionnalités utiles sur les chaînes cibles.
- [ ] Construire une petite preuve C++26 et un échange C++/Rust via ABI C. Pas de framework d'émulation à ce stade.
- [x] Adopter la licence GNU AGPL v3 et ajouter le texte intégral au dépôt.
- [ ] Vérifier les droits et attributions des composants avant leur première reprise de RavenCore. Repérer uniquement les composants utiles à la phase suivante, sans migration massive.
- [ ] Valider les premiers builds Windows, Linux, macOS et Android ARM64. Prioriser ARM64 et x86-64 là où ils correspondent aux plateformes.
- [ ] Définir les règles de portabilité, les builds de test et la vérification des tirets longs dans les nouveaux textes.
- [ ] Laisser les fonctionnalités C++26 non prises en charge désactivées ou isolées, et documenter les alternatives strictement nécessaires.

Sortie : preuve compilée et testée sur les cibles déclarées, matrice des fonctionnalités réellement disponibles, commandes de build reproductibles. Ne pas présenter une cible non testée comme validée.

## Phase 1 - Première tranche verticale GBA

- [ ] Établir uniquement le runtime nécessaire à une petite machine de test GBA : état CPU, bus mémoire et horloge en cycles.
- [ ] Implémenter le minimum ARMv4T / Thumb d'un interpréteur de référence et les contrats d'accès mémoire nécessaires à un premier programme synthétique. Examiner les opérations déjà validées dans RavenCore et reprendre celles qui conviennent au nouveau modèle.
- [ ] Ajouter un point de contrôle déterministe et un premier test de réexécution.
- [ ] Introduire une interface C minimale si elle est réellement utilisée par le test d'intégration.

Sortie : un programme synthétique écrit pour RavenHybride s'exécute avec les registres, la mémoire et le nombre de cycles attendus. Aucun moteur générique spéculatif.

## Phase 2 - RavenGBA de référence

- [ ] Étendre l'ARM7TDMI, le pipeline, les exceptions, les wait states et la prélecture, selon les preuves matérielles.
- [ ] Ajouter progressivement les interruptions, timers, DMA, PPU, APU, entrées et cartouches.
- [ ] Introduire le chargement validé, les sauvegardes et les états instantanés versionnés au moment où ils deviennent nécessaires.
- [ ] Créer les tests des composants et les tests d'intégration, recueillir les premières mesures de temps de trame et de précision.
- [ ] Valider un premier adaptateur Libretro ou SDK minimal.

Sortie : programmes de test couvrant l'état matériel, le rendu et le son utiles, états instantanés reproductibles, premières limites de compatibilité documentées. Pas de déclaration de compatibilité générale sans résultats.

## Phase 3 - Interpréteur par blocs

- [ ] Profiler la référence GBA et identifier les coûts réels de décodage et d'accès mémoire.
- [ ] Ajouter le cache de blocs pré-décodés et ses invalidations, uniquement si les mesures justifient ce chemin.
- [ ] Contrôler le pipeline, les interruptions, les échéances, les accès aux périphériques et le code automodifiant.
- [ ] Comparer les états et les cycles aux mêmes points de contrôle dans les deux modes.

Sortie : exécution équivalente sur les scénarios définis, cache borné, résultats de performance documentés. Si le bénéfice est absent, conserver la référence et revoir l'approche.

## Phase 4 - Recompilation dynamique originale

- [ ] Concevoir une représentation intermédiaire minimale pour les instructions réellement prises en charge. Garder la référence indépendante.
- [ ] Prototyper un émetteur ARM64, puis x86-64, par petits groupes d'instructions.
- [ ] Gérer la mémoire exécutable, les changements de carte mémoire, la durée de vie des blocs, les exceptions et le budget de cycles.
- [ ] Prévoir le retour à l'interpréteur pour les instructions ou plateformes non prises en charge.
- [ ] Vérifier chaque bloc sur des tests différentiels et mesurer coût de traduction, mémoire, vitesse et latence.

Sortie : backend expérimental utilisable de manière facultative, sans écart inexpliqué sur les tests retenus. Pas de JIT obligatoire pour toutes les consoles.

## Phase 5 - GBC puis NDS

- [ ] Développer un cœur GB/GBC original avec un interpréteur adapté au SM83 et un timing PPU validé. Réutiliser uniquement les composants communs réellement compatibles.
- [ ] Développer les CPU ARM de la DS, le bus, l'IPC, les DMA et un ordonnanceur déterministe à deux processeurs.
- [ ] Ajouter la vidéo 2D et 3D de référence, l'audio, les entrées et les cartouches.
- [ ] Utiliser les preuves de timing inter-CPU avant d'envisager la parallélisation. Étendre l'exécution par blocs ou le JIT seulement après validation du modèle propre à la DS.

Sortie : cœurs de référence testables séparément et résultats de précision et de vitesse documentés. GBC peut rester interprété si cela est suffisant.

## Phase 6 - Nintendo 64

- [ ] Implémenter le VR4300, le TLB, les exceptions et le bus de référence.
- [ ] Ajouter le RSP scalaire et vectoriel, le RDP logiciel, les interfaces vidéo et audio, ainsi que les DMA.
- [ ] Tester les calculs, le timing et les interactions entre composants, avec des programmes originaux.
- [ ] Mesurer les points coûteux et étendre le backend JIT au MIPS uniquement lorsque le modèle de référence le permet.

Sortie : tests matériels et graphiques reproductibles, limites explicites, référence utilisable pour comparer une exécution recompilée. Aucun objectif artificiel de FPS avant les mesures.

## Phase 7 - Accélération graphique hybride

- [ ] Profiler les moteurs logiciels de GBA, NDS et N64. Prioriser les charges 3D où le bénéfice est tangible.
- [ ] Ajouter du SIMD portable ou spécialisé, puis un rendu parallèle respectant les dépendances.
- [ ] Choisir GLSL ou Slang selon la toolchain et prototyper Vulkan Compute sur une opération graphique bien délimitée.
- [ ] Étendre le backend GPU aux étapes dont les règles sont comprises. Vérifier couleurs, couverture, profondeur, mémoire, synchronisation et lecture de résultats par le CPU.
- [ ] Prévoir un retour au logiciel selon la capacité du GPU, les permissions ou les résultats de validation.

Sortie : comparaison logiciel/GPU sur des captures et états de référence, mesures sur appareils réels, politique de sélection et de repli documentée. Pas de rendu matériel obligatoire pour GBC ou GBA.

## Phase 8 - Intégration et stabilisation

- [ ] Stabiliser le SDK C++, l'ABI C et les adaptateurs Libretro pour les cœurs effectivement prêts.
- [ ] Valider les formats de sauvegarde et d'état, les reprises, l'audio, les entrées, la vidéo et les erreurs sur chaque plateforme déclarée.
- [ ] Introduire les profils Précision, Équilibré et Performance seulement si les backends correspondants existent et ont passé les tests appropriés.
- [ ] Automatiser les builds de livraison et documenter les limites, la matrice de compatibilité, les benchmarks et les changements de format.
- [ ] Vérifier la conformité à la licence GNU AGPL v3, les mentions d'attribution et les obligations des dépendances et outils avant distribution.

Sortie : version publiable avec les fonctionnalités réellement testées. Ne pas annoncer une console ou un profil qui n'est pas prêt.

## Règles de progression

- L'ordre est une proposition initiale. Il peut être ajusté après mesure ou décision du mainteneur.
- Prioriser un petit incrément fonctionnel. Créer les composants et dossiers uniquement lorsqu'un besoin existe.
- Avant chaque implémentation matérielle, examiner les composants correspondants de RavenCore lorsque cela peut éviter du travail inutile. Reprendre uniquement le nécessaire, adapter et valider à nouveau. Le nouveau runtime, le JIT et les interfaces hybrides restent conçus pour RavenHybride.
- Une phase peut être divisée en plusieurs commits vérifiables. Pas de génération massive, ni de remplacement du modèle de référence par un backend non validé.
- Aucun gain de FPS, de compatibilité ou de prise en charge C++26 n'est promis sans tests.
- La phase 0 est la prochaine étape. Chaque case reste non cochée tant que sa preuve n'est pas disponible.
