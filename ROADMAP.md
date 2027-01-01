# Feuille de route RavenHybride

## Objectif

Construire un moteur d'émulation original, hybride et multilangage dans un dépôt neuf. Réutiliser sélectivement les implémentations originales de RavenCore qui font gagner du temps, en les intégrant à la nouvelle architecture selon les règles de [AGENTS.md](AGENTS.md). Ne jamais importer un autre émulateur. La précision matérielle prime sur les gains de vitesse non vérifiés.

L'architecture cible combine C++26, Rust aux frontières justifiées, exécution interprétée ou recompilée, rendu logiciel SIMD ou GPU Vulkan Compute et outils Python. Il ne faut pas implémenter chaque option dès le départ.

La Game Boy Color (CGB) est le premier cœur à développer après la phase 0. Le mode CGB natif est prioritaire. Les particularités du mode de compatibilité DMG sont traitées après validation du CGB, sans créer un moteur séparé.

État actuel : preuve de toolchain et première tranche CGB validées en CI. Aucun jeu commercial ni compatibilité CGB complète n'est encore validé.

## Phase 0 - Toolchain et preuves minimales

Socle validé sur les quatre cibles par la [CI 52035499732](https://github.com/GhostPunishR/RavenHybride/actions/runs/52035499732), après le renommage Cargo et l'ajout du contrôle de version des compilateurs. Voir [phase0.md](docs/phase0.md) pour les commandes, les versions sélectionnées et la matrice des preuves. Linux, Windows et macOS ARM64 exécutent la preuve ABI C/Rust et le test CGB. Android ARM64 compile et lie la preuve ABI et compile la bibliothèque CGB. L'exécution sur appareil Android reste à vérifier.

- [x] Choisir les versions de CMake, Ninja, des compilateurs C++ et de Rust après vérification ; les versions CMake, Ninja, Rust et NDK sont épinglées. Les versions exactes des compilateurs CI observées sont consignées, et un contrôle de version a été ajouté pour détecter les écarts. Le contrôle est validé sur les quatre jobs de la CI 52035499732.
- [x] Construire une petite preuve C++26 et un échange C++/Rust via ABI C. Pas de framework d'émulation à ce stade.
- [x] Adopter la licence GNU AGPL v3 et ajouter le texte intégral au dépôt.
- [x] Vérifier la provenance et la licence AGPL v3 des composants CPU et bus CGB de RavenCore, ainsi que leur attribution d'origine. Voir [cgb.md](docs/cgb.md). Vérifier individuellement les futurs composants repris.
- [x] Valider les premiers builds Windows, Linux, macOS et Android ARM64. Prioriser ARM64 et x86-64 là où ils correspondent aux plateformes.
- [x] Définir les règles de portabilité, les builds de test et la vérification des tirets longs dans les nouveaux textes.
- [x] Laisser les fonctionnalités C++26 non prises en charge désactivées ou isolées, et documenter les alternatives strictement nécessaires.

Sortie : preuve compilée et testée sur les cibles déclarées, matrice des fonctionnalités réellement disponibles, commandes de build reproductibles. Ne pas présenter une cible non testée comme validée.

## Phase 1 - Première tranche verticale CGB

Validée. [Première tranche CGB](docs/cgb.md) : le programme synthétique et ses tests passent localement avec GCC 14.2.0, y compris ASan et UBSan sans LeakSanitizer (restriction de l'environnement). La [CI 52035499732](https://github.com/GhostPunishR/RavenHybride/actions/runs/52035499732) confirme les deux tests CTest sur Linux, Windows et macOS ARM64, ainsi que la compilation de la bibliothèque CGB sur Android ARM64. Le runtime commun n'est pas créé par anticipation ; le bus et l'horloge de cette tranche restent dans le cœur CGB.

- [x] Établir uniquement le runtime nécessaire à une petite machine de test CGB : état du SM83, bus mémoire et horloge en cycles.
- [x] Implémenter les instructions SM83 et CB nécessaires à un premier programme synthétique. Examiner les opérations déjà validées dans RavenCore, puis reprendre celles qui conviennent au nouveau modèle.
- [x] Mettre en place les accès mémoire, les interruptions et les premiers points de contrôle de timing nécessaires au programme.
- [x] Ajouter un point de contrôle déterministe et un premier test de réexécution.
- [x] Examiner le besoin d'une interface C minimale : le test d'intégration appelle directement le cœur C++, aucune nouvelle ABI C n'est nécessaire.

Sortie : un programme synthétique CGB écrit pour RavenHybride s'exécute avec les registres, la mémoire et le nombre de cycles attendus. Aucun moteur générique spéculatif.

## Phase 2 - Cœur CGB de référence

Étape active. Les 245 opcodes principaux valides (préfixe CB inclus) et les 256 opcodes CB sont décodés dans les scénarios synthétiques ; HALT, HALT bug, STOP ordinaire, JOYP et KEY1 sont présents. Les banques WRAM/VRAM, SVBK/VBK, DIV/TIMA/TMA/TAC et la mémoire OAM sont ajoutés. OAM DMA, GDMA, HDMA et palettes couleur sont présents. Le balayage LCD, les quatre modes PPU, LY/LYC/STAT, les IRQ VBlank/STAT, les restrictions d'accès vidéo et HBlank réel sont ajoutés (durée fixe minimale du mode 3). Les cas atypiques STOP/DMA, le timing de démarrage LCD et les interactions temporelles restent à vérifier. Le premier rendu logiciel CGB produit le fond et la fenêtre (tuiles, attributs, défilement, palettes RGB555, trames de 160 x 144 pixels). Les sprites CGB 8x8/8x16, la sélection OAM limitée à dix par ligne, la transparence et les priorités BG/OBJ sont intégrés au rendu de référence. La recherche OAM avance par paires de dots ; le mode 3 est calculé par ligne selon défilement, fenêtre et OBJ, et le HBlank/VDMA suit les frontières impaires. Le fetcher BG/fenêtre et sa FIFO de 16 pixels produisent progressivement le framebuffer ; HBlank est déclenché par le 160e pixel. Le fetcher OBJ et sa FIFO de huit slots remplacent la composition directe et la table de stalls ; l'arbitrage est déclenché par la position de sortie et reste une approximation des états matériels. L'intégration CPU/PPU/HDMA sur une trame complète, en vitesse normale et double, et la réinitialisation LCD sont couvertes par une douzième suite synthétique. La CI 52106349028 de la tranche OBJ est verte sur les quatre cibles (Android : compilation). Une sonde ROM locale permet de relever des états bornés sans intégrer de ROM externe ; la validation sur des suites publiques et sur matériel reste ouverte. Le socle APU CGB inclut NR52, NR50/NR51, le séquenceur DIV-APU et les deux canaux Pulse avec longueur, enveloppe, sweep réservé à CH1 et lecture numérique PCM12. Le générateur carré est mutualisé ; les états des deux canaux restent indépendants. Le canal Wave (CH3) ajoute ses registres NR30 à NR34, la RAM d'onde, les 32 échantillons, le tampon numérique et PCM34. Noise (CH4) ajoute les registres NR41 à NR44, le LFSR 7/15 bits, les diviseurs et son enveloppe ; les quatre générateurs numériques sont présents, avec compteurs de longueur et d'enveloppe mutualisés et sorties PCM12/PCM34. Le mixage stéréo de référence convertit les quatre DAC en niveaux signés, applique le routage NR51 et les volumes NR50, puis expose les deux niveaux bruts sans avancer le temps. Le filtre passe-haut stéréo conserve une charge Q24 indépendante par sortie à la fréquence de base CGB et déconnecte la sortie lorsque les quatre DAC sont coupés. L'échantillonneur stéréo intègre le signal Q24 à 48000 Hz sans dérive, avec une FIFO bornée et un compteur de pertes. Le composant cartouche ROM-only possède la ROM de 32 Kio, valide l'en-tête CGB et mappe les deux fenêtres ROM ainsi que la RAM externe absente. Le MBC1 standard ajoute les types 01/02/03, jusqu'à 2 Mio de ROM et 32 Kio de RAM selon le câblage, les deux modes de banque et les accès DMA depuis la cartouche. Le MBC2 ajoute les types 05/06, la sélection ROM par A8 et les 512 cellules internes de quatre bits avec leurs miroirs. Le MBC3 sans RTC ajoute les types 11/12/13, jusqu'à 2 Mio de ROM et 32 Kio de RAM, avec sélection indépendante des banques. Le RTC déterministe MBC3 ajoute les types 0F/10, le verrouillage des registres, Halt, le compteur de jours et Carry, cadencés en dots. Le MBC5 standard ajoute les types 19/1A/1B, jusqu'à 8 Mio de ROM (512 banques) et 128 Kio de RAM (16 banques), sans vibration. Les variantes MBC5 à vibration (1C/1D/1E) ajoutent une sortie moteur binaire observable et jusqu'à huit banques RAM (64 Kio), indépendamment de l'activation RAM. La RAM batterie des types 03/06/10/13/1B/1E est importable et exportable en mémoire, sans modifier les registres ni les cycles du cœur. Le RTC batterie des types 0F/10 exporte et restaure les cinq compteurs vivants et la phase en dots dans un bloc versionné indépendant de la RAM. Le profil post-boot CGB natif initialise CPU, registres matériels déjà implémentés, LCD et APU sans BIOS ni animation, et la sonde ROM l'utilise par défaut. Le bloc CPU SM83 v1 de 14 octets sauvegarde les registres et les cinq indicateurs internes, avec validation atomique et reprise à une frontière de step(). Les blocs IRQ v1 (3 octets) et mémoire du bus v1 (49442 octets) préservent IE/IF, toutes les banques WRAM/VRAM, OAM, HRAM et les sélecteurs sans cycles ni effet sur les autres périphériques. Le bloc cartouche v1 préserve les registres des MBC1/2/3/5, RAM volatile et batterie, latch RTC et phase, ainsi que la commande rumble, avec validation atomique et contrôle de géométrie. Le bloc horloges/timer v1 de 27 octets préserve les compteurs M-cycles/dots, la vitesse et la transition KEY1, le DIV complet et les états de recharge TIMA, avec reprise à la frontière de step(). Le bloc DMA v1 de 17 octets préserve les phases de lancement/restart OAM, les compteurs GDMA/HDMA, la phase de copie entre deux dots et les blocages du bus, avec validation atomique. Le bloc JOYP v1 de 4 octets préserve les sélections, les huit touches et le réveil STOP en attente, sans recréer de front ni d'IRQ. Le bloc LCD/STAT et palettes v1 de 141 octets préserve le balayage, la ligne STAT, les deux RAM de couleurs et leurs index, sans recréer de front ni modifier le moteur de rendu. Le bloc fetcher BG/fenêtre v1 de 45 octets préserve la phase, les données de tuile déjà lues et la FIFO logique de 16 pixels, avec reprise au dot près et validation atomique. Le bloc fetcher OBJ v1 de 84 octets préserve les dix lignes OAM sélectionnées, les priorités, l'arbitrage, les plans capturés et les huit slots de FIFO en ordre logique, avec validation atomique. Le bloc rendu v1 de 46228 octets préserve les registres de défilement et fenêtre, les compteurs de dessin et de trames, les blocs BG/OBJ et le framebuffer RGB555 complet, avec accès par le bus et validation atomique. Le bloc PPU v1 de 46370 octets compose atomiquement LCD/STAT, palettes et rendu (dont BG/OBJ et framebuffer) avec contrôle des frontières de mode, de la fenêtre, de la sélection OAM et de la progression du dessin. Le bloc Pulse v1 de 21 octets par canal préserve l'identité CH1/CH2, la phase du générateur carré, les registres et compteurs, l'enveloppe et le sweep CH1. Les compteurs de longueur et d'enveloppe disposent chacun d'un bloc de 4 octets réutilisable par Wave et Noise. Le bloc Wave v1 de 29 octets préserve les 16 octets physiques de RAM d'onde, le DAC, le timer et la position, le tampon numérique, le volume, la fréquence et la longueur 256, avec validation atomique. Le bloc Noise v1 de 17 octets préserve NR43, le LFSR complet à 15 bits (y compris les modes courts, gelés et verrouillés), le timer uint32, la longueur et l'enveloppe, avec validation atomique. Le bloc APU numérique v1 de 93 octets préserve NR50/NR51, l'alimentation NR52, la phase et le front ignoré DIV-APU ainsi que les quatre blocs de canaux. L'import atomique contrôle l'état d'extinction en préservant la RAM d'onde et n'altère ni filtre ni échantillonneur. Le bloc filtre passe-haut v1 de 17 octets préserve les deux charges signées Q24, même lorsque les DAC sont coupés, avec validation atomique et sans modifier l'APU numérique ou l'échantillonneur. Le bloc échantillonneur stéréo v1 de 16415 octets préserve la phase fractionnaire, les deux sommes, la FIFO logique bornée et le compteur de pertes, avec validation atomique et sans effet sur les autres blocs APU. Le bloc APU complet v1 de 16526 octets compose atomiquement le numérique, le filtre et l'échantillonneur, avec conservation du flux audio et validation des trois sous-blocs avant affectation. Le bloc bus CGB v1 compose les IRQ, RAM, horloges, DMA, JOYP, PPU, APU et cartouche (112399 octets fixes plus bloc cartouche). L'import atomique contrôle l'empreinte ROM, le profil, la cohérence PPU et les relations horloges/APU/KEY1 ; il ne recopie pas la ROM. Les cinquante suites C++ synthétiques, le test CLI Python et le consommateur SDK C17 passent localement. La CI 52128875476 de Pulse 1 est verte sur les quatre cibles (Android : compilation). La CI 52135728088 de l'échantillonnage est verte sur les quatre cibles (Android : compilation). La CI 52138255355 de MBC2 est verte sur les quatre cibles (Android : compilation). La CI 52139603059 du MBC3 sans RTC est verte sur les quatre cibles (Android : compilation). La CI 52174783099 du RTC a réussi sur Linux et Windows, ainsi qu'en compilation Android ; le job macOS a été annulé. La CI 52178213779 du MBC5 standard est verte sur les quatre cibles (Android : compilation). La CI 52179161956 du MBC5 à vibration a réussi sur Linux et Windows et en compilation Android ; le job macOS n'est pas encore confirmé. La CI 52180315163 de la RAM batterie a réussi sur Linux et Windows et en compilation Android ; le job macOS n'est pas encore confirmé. La CI 52180730701 du RTC batterie est verte sur les quatre cibles (Android : compilation). La CI 52181672136 du profil post-boot est verte sur les quatre cibles (Android : compilation). La CI 52182253579 de l'état CPU est verte sur les quatre cibles (Android : compilation). La CI 52184003912 des blocs mémoire/IRQ est verte sur les quatre cibles (Android : compilation). La CI 52185318931 du bloc cartouche a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer. La CI 52186123633 du bloc horloges/timer a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer. La CI 52187000873 du bloc DMA a réussi sur Linux et macOS et en compilation Android ; Windows reste à confirmer. La CI 52188922559 du bloc JOYP a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer. La CI 52189516277 du bloc LCD/palettes a réussi sur Linux et macOS et en compilation Android ; Windows reste à confirmer. La CI 52190515089 du bloc BG a réussi sur Linux et macOS et en compilation Android, mais échoué sous Windows ; la correction MSVC 4cb7786 a réussi sous Windows et Linux et en compilation Android (CI 52193364211, macOS annulé). La CI 52261265398 du bloc OBJ est verte sur les quatre cibles (Android : compilation). La CI 52262323170 du bloc rendu a réussi sous Windows et Linux et en compilation Android ; macOS reste à confirmer. La CI 52263436181 du bloc PPU a réussi sur Linux et en compilation Android, mais le test PPU a échoué sous Windows ; correction de la consommation de pile du test dans cbba1e0, reproduite et vérifiée localement avec une pile limitée à 1 Mio. Les CI 52264382106 (correction du test PPU) et 52264565220 (Pulse) sont vertes sur les quatre cibles (Android : compilation). La CI 52265624651 du bloc Wave a réussi sur Windows et Linux et en compilation Android ; macOS reste à confirmer. La CI 52266635378 du bloc Noise est verte sur les quatre cibles (Android : compilation). La CI 52267979138 du bloc APU numérique est verte sur les quatre cibles (Android : compilation). La CI 52371679146 du bloc filtre passe-haut est verte sur les quatre cibles (Android : compilation). La CI 52372810665 du bloc échantillonneur a réussi sur Linux et Windows et en compilation Android ; macOS est en attente. La CI 52374307029 du bloc APU complet est verte sur les quatre cibles (Android : compilation). La validation PPU de fin de ligne contrôle désormais la progression effective sur une copie du pipeline à registres constants, sans modifier le format ni le rendu réel ; le cas de FIFO BG vide en fin de ligne est corrigé. La CI 52376708345 du bus a réussi sous Linux, Windows et Android en compilation ; macOS a été annulé. La machine CGB possède le CPU, le bus et leur contrôleur IRQ commun ; son enveloppe v1 compose atomiquement les codecs CPU/bus et vérifie KEY1 avec les modes CPU (112414 octets fixes plus bloc cartouche). La sonde ROM reconnaît le protocole public Mooneye via l'opcode LD B,B réellement exécuté et les signatures de résultat, sans modifier l'état matériel. Le port série CGB ajoute SB/SC, les horloges internes normale et rapide, les fronts externes injectables, la réception sans câble, l'IRQ et un bloc série v1 de 4 octets. Les enveloppes bus et machine passent en v2 (112403/112418 octets fixes plus bloc cartouche), sans migration v1. La CI 53193244134 de la sonde Mooneye est verte sur les quatre cibles (Android : compilation). Le SDK C CGB v1 fournit une interface statique à handles opaques, une exécution bornée jusqu'à VBlank, les sorties RGB555 et PCM16, les entrées et les états/batteries. Le consommateur C17 est validé localement et la CI 53195850507 est verte sur les quatre cibles (Android : compilation). L'arbitrage IRQ SM83 échantillonne IE et IF après l'écriture haute du PC, acquitte le bit sélectionné au dernier M-cycle et gère le vecteur zéro en cas d'annulation. Les cinquante suites C++ synthétiques, le consommateur SDK C17 et le test CLI Python passent localement. Une requête IRQ apparue durant le fetch principal peut désormais annuler l'opcode CGB et rétablir son PC avant le dispatch, y compris DI. Les masques et EI différé restent respectés ; le modèle exact au T-cycle reste à vérifier. Prochaine tranche : cas atypiques STOP, interactions DMA, validation ROM publique autorisée puis compatibilité DMG, sans déclarer le PPU, l'APU ou la série matériellement validés. Voir [cgb.md](docs/cgb.md).

- [ ] Compléter le CPU SM83, les deux familles de décodage, les interruptions et les particularités de HALT, STOP et du changement de vitesse.
- [ ] Implémenter la mémoire CGB, les banques de VRAM et WRAM, les timers, les palettes, les DMA et les entrées, selon les preuves matérielles.
- [ ] Développer le PPU avec ses timings de lignes et accès mémoire, puis l'APU. Donner la priorité au mode CGB natif.
- [ ] Ajouter les contrôleurs de cartouche nécessaires, la sauvegarde batterie, un démarrage sans BIOS propriétaire et les états instantanés versionnés.
- [ ] Tester les composants avec les programmes synthétiques et les suites publiques pertinentes, sans versionner leurs ROM. Mesurer la précision et la performance avant toute optimisation.
- [x] Valider un premier adaptateur Libretro ou SDK minimal. SDK C statique validé localement par un consommateur C17 ; CI multiplateforme à confirmer.
- [ ] Après validation du mode CGB natif, compléter la compatibilité des jeux DMG sur CGB lorsque nécessaire, avec des tests dédiés.

Sortie : moteur CGB de référence testable, comprenant CPU, image, audio, entrées et mémoire de cartouche sur les scénarios retenus, états instantanés reproductibles et limites documentées. Le CGB peut rester interprété si ses performances sont suffisantes.

## Phase 3 - Cœur GBA de référence

- [ ] Réutiliser uniquement les fondations validées du CGB qui respectent les contraintes du GBA.
- [ ] Développer l'ARM7TDMI (ARMv4T / Thumb), son pipeline, les exceptions, les wait states et la prélecture, selon les preuves matérielles.
- [ ] Ajouter progressivement les interruptions, timers, DMA, PPU, APU, entrées et cartouches.
- [ ] Adapter le chargement, les sauvegardes, les états instantanés et les interfaces seulement aux besoins du GBA.
- [ ] Créer les tests des composants et les tests d'intégration, recueillir les premières mesures de temps de trame et de précision.

Sortie : second moteur de référence avec programmes de test couvrant l'état matériel, le rendu et le son utiles, états instantanés reproductibles et limites de compatibilité documentées.

## Phase 4 - Interpréteur par blocs

- [ ] Profiler la référence GBA et identifier les coûts réels de décodage et d'accès mémoire.
- [ ] Ajouter le cache de blocs pré-décodés et ses invalidations, uniquement si les mesures justifient ce chemin.
- [ ] Contrôler le pipeline, les interruptions, les échéances, les accès aux périphériques et le code automodifiant.
- [ ] Comparer les états et les cycles aux mêmes points de contrôle dans les deux modes.

Sortie : exécution équivalente sur les scénarios définis, cache borné, résultats de performance documentés. Si le bénéfice est absent, conserver la référence et revoir l'approche.

## Phase 5 - Recompilation dynamique originale

- [ ] Concevoir une représentation intermédiaire minimale pour les instructions réellement prises en charge. Garder la référence indépendante.
- [ ] Prototyper un émetteur ARM64, puis x86-64, par petits groupes d'instructions.
- [ ] Gérer la mémoire exécutable, les changements de carte mémoire, la durée de vie des blocs, les exceptions et le budget de cycles.
- [ ] Prévoir le retour à l'interpréteur pour les instructions ou plateformes non prises en charge.
- [ ] Vérifier chaque bloc sur des tests différentiels et mesurer coût de traduction, mémoire, vitesse et latence.

Sortie : backend expérimental utilisable de manière facultative, sans écart inexpliqué sur les tests retenus. Pas de JIT obligatoire pour toutes les consoles.

## Phase 6 - Nintendo DS

- [ ] Réutiliser uniquement les composants CGB ou GBA déjà validés et réellement compatibles avec le matériel DS.
- [ ] Développer les CPU ARM de la DS, le bus, l'IPC, les DMA et un ordonnanceur déterministe à deux processeurs.
- [ ] Ajouter la vidéo 2D et 3D de référence, l'audio, les entrées et les cartouches.
- [ ] Utiliser les preuves de timing inter-CPU avant d'envisager la parallélisation. Étendre l'exécution par blocs ou le JIT seulement après validation du modèle propre à la DS.

Sortie : cœur DS de référence testable séparément et résultats de précision et de vitesse documentés.

## Phase 7 - Nintendo 64

- [ ] Implémenter le VR4300, le TLB, les exceptions et le bus de référence.
- [ ] Ajouter le RSP scalaire et vectoriel, le RDP logiciel, les interfaces vidéo et audio, ainsi que les DMA.
- [ ] Tester les calculs, le timing et les interactions entre composants, avec des programmes originaux.
- [ ] Mesurer les points coûteux et étendre le backend JIT au MIPS uniquement lorsque le modèle de référence le permet.

Sortie : tests matériels et graphiques reproductibles, limites explicites, référence utilisable pour comparer une exécution recompilée. Aucun objectif artificiel de FPS avant les mesures.

## Phase 8 - Accélération graphique hybride

- [ ] Profiler les moteurs logiciels de GBA, NDS et N64. Prioriser les charges 3D où le bénéfice est tangible.
- [ ] Ajouter du SIMD portable ou spécialisé, puis un rendu parallèle respectant les dépendances.
- [ ] Choisir GLSL ou Slang selon la toolchain et prototyper Vulkan Compute sur une opération graphique bien délimitée.
- [ ] Étendre le backend GPU aux étapes dont les règles sont comprises. Vérifier couleurs, couverture, profondeur, mémoire, synchronisation et lecture de résultats par le CPU.
- [ ] Prévoir un retour au logiciel selon la capacité du GPU, les permissions ou les résultats de validation.

Sortie : comparaison logiciel/GPU sur des captures et états de référence, mesures sur appareils réels, politique de sélection et de repli documentée. Pas de rendu matériel obligatoire pour CGB ou GBA.

## Phase 9 - Intégration et stabilisation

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
- La phase 2 est l'étape active après validation des phases 0 et 1. Chaque case reste non cochée tant que sa preuve n'est pas disponible.
