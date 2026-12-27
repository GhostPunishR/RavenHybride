# CGB - Interpréteur de référence

Le CPU SM83 de RavenHybride est un interpréteur en cours de développement. La première tranche exécute un programme original en ROM synthétique de 32 Kio, sans boot ROM ni jeu commercial. Cette tranche ne constitue pas un émulateur CGB complet.

- CPU : les 245 opcodes principaux valides (préfixe CB inclus) et les 256 opcodes CB sont décodés. HALT et STOP ordinaire sont implémentés. Les variantes atypiques de STOP et les onze opcodes invalides sont refusés explicitement plutôt que de simuler un comportement non validé.
- Bus : ROM fixe, 32 Kio de WRAM (8 banques de 4 Kio) avec miroir, 16 Kio de VRAM (2 banques de 8 Kio), 160 octets OAM, HRAM, IE, IF, JOYP, KEY1, VBK, SVBK, DIV/TIMA/TMA/TAC, DMA OAM/VRAM et registres des palettes CGB. Les autres régions et écritures de cartouche sont explicitement refusées.
- Temps : un M-cycle par accès CPU et pour les opérations internes nécessaires. Le compteur de dots de base avance de quatre ou deux dots par M-cycle selon la vitesse.
- Interruptions : priorités, EI différé, DI et entrée à une frontière d'instruction avec pile et acquittement. HALT avec IME actif/inactif, réveil et HALT bug (dont EI suivi de HALT) sont couverts. Les changements de requêtes pendant un accès restent à modéliser.
- État : registres CPU et mémoire contrôlables. Deux instances indépendantes reproduisent le même état, la même mémoire observée et le même compte de M-cycles. Aucun format d'état instantané n'est encore créé.

## Provenance

RavenCore, commit [473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3 : [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/bus.hpp). Le découpage par M-cycle, les opérations et les invariants de l'interpréteur ont servi de référence. La tranche est réécrite en types de taille fixe, sans importer le moteur ni ses tables. Le [NOTICE de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/NOTICE.md) identifie les cœurs GB/GBC/GBA comme issus du code maison de RavenEmu de GhostPunishR, sous AGPL v3. Aucune palette externe, ROM ou donnée de tiers n'est reprise.

Documentation matérielle : [Pan Docs](https://gbdev.io/pandocs/), carte mémoire et interruptions ; [RGBDS gbz80](https://rgbds.gbdev.io/docs/), instructions et cycles. Les tests sont écrits pour RavenHybride, sans reprise de ROM de test externe.

## Vérification

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build -R '^cgb_' --output-on-failure
```

Le test synthétique contrôle les registres, les drapeaux, la WRAM, le miroir et 33 M-cycles. Les tests séparés couvrent la priorité des interruptions, la pile, RETI, la désactivation après EI, les limites des opérations arithmétiques, un saut négatif et le refus explicite d'opérations hors périmètre.

Contrôle local : GCC 14.2.0 en mode C++26, avec -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, test réussi. ASan et UBSan passent également avec detect_leaks=0, car LeakSanitizer est incompatible avec l'environnement d'exécution sous ptrace. La [CI 52035499732](https://github.com/GhostPunishR/RavenHybride/actions/runs/52035499732), sur le commit [1054c5c](https://github.com/GhostPunishR/RavenHybride/commit/1054c5c451f34ef6c3569adb0cf62ec898c34518), confirme la validation multiplateforme :

| Cible | Compilateur | Résultat |
| --- | --- | --- |
| Linux x86-64 | GCC 14.2.0 | 2/2 tests CTest réussis |
| Windows x86-64 | Clang 19.1.5 | 2/2 tests CTest réussis |
| macOS ARM64 | Clang 18.1.8 | 2/2 tests CTest réussis |
| Android ARM64 | Clang 21.0.0, NDK r30 | Bibliothèque statique raven_cgb compilée ; exécution non vérifiée |

Les deux tests natifs sont la preuve ABI C/Rust et le test cgb_cpu. Les trois exécutions natives confirment les 33 M-cycles attendus. La phase 1 est validée pour ce périmètre, pas pour l'ensemble du CPU ou du matériel CGB.

## Extension du décodage SM83 (phase 2)

Les champs d'opcode sélectionnent les registres et [HL] sans tables générées. Les opérations ALU et CB partagent les mêmes accès cadencés. BIT [HL] effectue uniquement une lecture ; les rotations et RES/SET sur [HL] réalisent une lecture puis une écriture. Les rotations de A sans préfixe CB effacent Z. Les mécanismes de lecture/écriture r8, les opérations avec retenues et les rotations ont été examinés dans le fichier CPU de RavenCore identifié plus haut, puis adaptés aux types et au bus de RavenHybride. Aucun fichier externe importé.

Tests synthétiques ajoutés : 1024 scénarios CB (256 opcodes sur quatre vecteurs), 72 formes ALU (registres, [HL], immédiat), 9 cas de limites ALU, les 63 transferts de la matrice LD, les 16 formes INC/DEC, et les rotations de A ainsi que CPL, SCF et CCF. Les attentes vérifient les résultats, les drapeaux et les M-cycles. La régression originale de 33 M-cycles reste inchangée.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs ; les tests passent également avec ASan et UBSan (detect_leaks=0 pour la même restriction que précédemment). La [CI 52098697072](https://github.com/GhostPunishR/RavenHybride/actions/runs/52098697072) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Aucune validation sur ROM externe ni sur matériel CGB réel à ce stade.

## Extension des instructions ordinaires (phase 2)

Le décodage des deux blocs restants utilise les champs d'opcode pour LD/INC/DEC r16, ADD HL, transferts indirects via BC/DE/HL et conditions NZ/Z/NC/C. Les accès de pile PUSH/POP, CALL/RET, RST et les interruptions partagent les mêmes primitives de lecture et écriture cadencées. Les transferts LDH utilisent le bus existant : seules les adresses déjà gérées par le bus sont accessibles. DAA, ADD SP,e8 et LD HL,SP+e8 calculent leurs drapeaux à partir des opérandes d'origine. Les méthodes correspondantes de RavenCore (même commit que ci-dessus) ont été examinées et adaptées sans importer son moteur.

La couverture synthétique parcourt les 256 opcodes principaux, dont 243 acceptés, deux différés (HALT et STOP) et onze invalides. Elle ne constitue pas un test exhaustif de chaque état et chaque cycle. Les tests ciblés couvrent les paires 16 bits, les débordements SP signés, les transferts indirects, la pile (ordre des octets et masque POP AF), 32 formes conditionnelles prises/non prises, les huit RST, CALL/RET et JP, ainsi que 40000 scénarios DAA sur des opérandes BCD valides avec et sans retenue. Les états DAA arbitraires hors BCD valide et les interactions fines des interruptions avec les accès restent à vérifier.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs, tests réussis ; ASan et UBSan réussis avec detect_leaks=0. La revue indépendante n'a relevé aucun défaut majeur. La [CI 52099406402](https://github.com/GhostPunishR/RavenHybride/actions/runs/52099406402) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

## Veille, entrées et changement de vitesse (phase 2)

HALT attend une requête activée par IE et IF ; le réveil ne déclenche un handler que si IME est actif. Le HALT bug supprime uniquement l'incrément du prochain fetch opcode, avec traitement spécifique du retour d'interruption pour EI suivi de HALT. STOP ordinaire ignore l'octet suivant et suspend l'horloge CPU jusqu'à une transition descendante d'une ligne de la matrice JOYP. Une requête déjà en attente ou une ligne JOYP déjà basse à l'entrée de STOP est explicitement refusée à ce stade. Le contrôleur d'entrée dans input/joypad.hpp modélise les deux rangées, la lecture active à zéro et la demande d'interruption sur front descendant.

KEY1 (FF4D) expose la vitesse courante en lecture seule et l'armement via bit 0. STOP armé déclenche une pause de 2050 périodes de M-cycle à la vitesse de départ, soit 8200 dots depuis la vitesse normale ou 4100 depuis la double vitesse. La transition efface l'armement et inverse la vitesse à la fin de la pause. Cpu::step() retourne le nombre de M-cycles CPU réellement écoulés : zéro pendant chaque étape de transition, alors que Bus::dots() avance ; zéro sans avance de dots pendant STOP en veille normale. Une future boucle de machine doit utiliser les dots pour observer la progression périphérique et injecter les entrées pendant STOP, sans attendre uniquement un retour CPU non nul.

Provenance : les mécanismes de HALT/STOP et de transition ont été examinés dans [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [speed_controller.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/speed/speed_controller.hpp) et [joypad.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/input/joypad.hpp), puis adaptés à l'architecture actuelle. Références publiques : [HALT](https://gbdev.io/pandocs/halt.html), [KEY1/SPD](https://gbdev.io/pandocs/CGB_Registers.html), [JOYP](https://gbdev.io/pandocs/Joypad_Input.html) et [STOP](https://gbdev.io/pandocs/Reducing_Power_Consumption.html).

Tests locaux : 245 opcodes principaux acceptés dans les scénarios retenus, onze invalides refusés, HALT avec et sans IME, IRQ masquée, HALT bug sur immédiat et RST, EI/HALT/RETI, sélection des rangées JOYP, réveil STOP, refus des variantes non modélisées et deux transitions KEY1 de 2050 périodes. Les tests précédents, avertissements stricts GCC 14.2.0 et ASan/UBSan (detect_leaks=0) passent. La [CI 52100164961](https://github.com/GhostPunishR/RavenHybride/actions/runs/52100164961) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Limites : le reset DIV lié à STOP est intégré dans la tranche mémoire et timers ci-dessous. Les interactions précises de DIV, PPU, APU, DMA et IRQ pendant une transition restent à intégrer. Le comportement des interruptions pendant la pause est limité à la prochaine frontière d'instruction et demande validation matérielle. Aucun test sur ROM externe ni matériel réel à ce stade.

## Banques mémoire et timers (phase 2)

Le bus CGB mappe C000-CFFF sur WRAM banque 0, D000-DFFF sur la banque sélectionnée 1-7, et E000-FDFF sur le miroir du même espace. SVBK conserve les trois bits écrits, avec la valeur 0 mappant la banque 1. VBK sélectionne une des deux banques VRAM à 8000-9FFF. La VRAM reste accessible sans restrictions du PPU tant qu'il n'est pas implémenté. Le DMA et la mémoire OAM sont ajoutés dans la tranche suivante ; la RAM de cartouche reste hors périmètre. Les valeurs initiales et la ROM fixe sont synthétiques, pas un état de boot matériel.

Le timer dans timers/timer.hpp possède un diviseur interne 16 bits, incrémenté de quatre à chaque M-cycle CPU. Les quatre sources de TAC correspondent aux périodes de 256, 4, 16 et 64 M-cycles. TIMA augmente sur front descendant, y compris lors de certains changements de DIV et TAC. Le modèle CGB ne produit pas de tick de désactivation TAC ; il retient la variante d'activation sur entrée haute examinée dans RavenCore, qui peut différer selon la console physique. Le débordement TIMA déclenche une recharge depuis TMA et l'IRQ timer un M-cycle plus tard. Une écriture TIMA au cycle du débordement annule la recharge ; au cycle de recharge elle est ignorée. Une écriture TMA au cycle de recharge met aussi TIMA à jour, conformément à la description détaillée de Pan Docs. Les accès restent alignés sur les frontières de M-cycle ; les courses à l'intérieur d'un M-cycle ne sont pas modélisées, notamment la priorité entre une écriture IF et une demande d'IRQ lors de la recharge TIMA.

STOP remet le diviseur à zéro et gèle DIV/TIMA pendant la veille ou le changement de vitesse. HALT laisse le timer avancer. En double vitesse, quatre T-cycles CPU correspondent à deux dots ; le timer avance donc deux fois plus vite en temps périphérique. Les IRQ sont traitées aux frontières d'instruction comme auparavant.

Provenance : [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/timers/timer.hpp) et [memory_bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/memory_bus.hpp) ont servi de référence. Les comportements sont adaptés au bus et au modèle temporel RavenHybride, sans reprise de l'ancien runtime. Références publiques : [Memory Map](https://gbdev.io/pandocs/Memory_Map.html), [CGB Registers](https://gbdev.io/pandocs/CGB_Registers.html), [Timer and Divider](https://gbdev.io/pandocs/Timer_and_Divider_Registers.html), [Timer obscure behaviour](https://gbdev.io/pandocs/Timer_Obscure_Behaviour.html).

Tests dédiés : cgb_memory couvre les huit banques WRAM, les deux banques VRAM, les miroirs et les bits de sélection ; cgb_timer couvre les quatre fréquences, le débordement DIV, les fronts, les collisions d'écriture autour du rechargement, l'IRQ timer avec réveil de HALT, le reset et le gel DIV au STOP ainsi que la double vitesse. Le test CPU conserve tous les scénarios précédents ; son accès volontairement non implémenté cible désormais A000 au lieu de 8000. Vérification locale GCC 14.2.0 C++26 et avertissements stricts : trois tests réussis, également avec ASan et UBSan (detect_leaks=0). Aucun défaut majeur identifié en revue indépendante. La [CI 52100992301](https://github.com/GhostPunishR/RavenHybride/actions/runs/52100992301) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Les restrictions vidéo, les événements DIV-APU et la précision matérielle des interactions temporelles restent à développer et tester.

## OAM, DMA et palettes couleur (phase 2)

OAM (FE00-FE9F) contient 160 octets. FF46 lance un OAM DMA avec un M-cycle de préparation puis 160 M-cycles de copie, un octet par M-cycle CPU (640 dots à vitesse normale, 320 à double vitesse, hors préparation). Un redémarrage garde l'ancien transfert actif pendant la préparation. Les conflits de bus CGB sont approximés selon la source (ROM, VRAM, WRAM) : lectures bloquées renvoyant FF, écritures ignorées ; HRAM et E/S restent libres et OAM inaccessible durant le DMA. Le résultat électrique exact des conflits sur les différentes révisions reste à mesurer. Les sources SRAM et pages E0-FF sont explicitement refusées à ce stade.

VDMA (FF51-FF55) comporte deux modes : GDMA suspend l'exécution CPU pendant la copie complète, HDMA copie un bloc de 16 octets sur un événement HBlank explicite. Les adresses de départ sont alignées sur 16 octets, les quatre registres d'adresse sont en écriture seule. Chaque octet prend deux dots, soit 8 M-cycles par bloc à vitesse normale et 16 à double vitesse. Les adresses avancent après la copie et les banques actives sont consultées lors de chaque accès. Le transfert s'arrête à la limite de la banque VRAM sans reboucler ; le statut des dépassements reste à confirmer sur matériel. Le compteur FF55 indique le nombre de blocs restants moins un ; l'annulation HDMA conserve la longueur restante selon Pan Docs. Les modifications d'adresse pendant un transfert actif, les sources SRAM/VRAM ou les transferts qui sortent des plages ROM/WRAM prises en charge sont refusés explicitement.

L'événement Bus::notify_hblank() est actuellement injecté par les tests. Le PPU devra le produire sur les lignes visibles ; le démarrage immédiat lors d'un HBlank déjà en cours ou dans certains états LCD éteint n'est pas encore implémenté. Les blocs HDMA n'avancent pas pendant HALT ; un bloc armé reprend au réveil dans le modèle actuel. Le calendrier de reprise exact et l'arbitrage avec OAM DMA restent à vérifier. Le DMA OAM avance avec l'horloge CPU, VDMA avec les dots, y compris pendant une transition KEY1 dans ce modèle ; l'arbitrage matériel pendant cette pause reste à confirmer.

BGPI/BGPD et OBPI/OBPD (FF68-FF6B) disposent de deux banques indépendantes de 64 octets chacune, soit 8 palettes BG et 8 palettes OBJ, en RGB555 little-endian. Les écritures avec auto-incrément bouclent de 63 à 0, les lectures n'incrémentent pas. Les valeurs initiales sont synthétiques. Le blocage par mode 3 et les particularités d'auto-incrément lors d'une écriture bloquée seront associés au PPU. Aucun tableau de couleurs de boot ROM ni de jeu n'est repris.

Provenance : [oam_dma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/oam_dma.hpp), [hdma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/hdma.hpp) et le bus de RavenCore identifié plus haut ont été examinés ; les contrôleurs sont adaptés à RavenHybride sans importer son PPU. Sources publiques : [OAM DMA](https://gbdev.io/pandocs/OAM_DMA_Transfer.html), [VDMA](https://gbdev.io/pandocs/VDMA.html), [Palettes](https://gbdev.io/pandocs/Palettes.html).

Tests dédiés : cgb_dma (copie complète OAM, latence, conflits et restart, GDMA normal/double vitesse, suspension CPU, continuation, blocs HDMA, changement de banque, annulation et HALT, bornes) et cgb_palette (64 octets par banque, index, auto-incrément, lecture sans incrément, séparation BG/OBJ et ordre little-endian). Les trois suites historiques CPU, mémoire et timer restent réussies ; vérification locale GCC 14.2.0 C++26 et avertissements stricts : cinq suites réussies, également avec ASan et UBSan (detect_leaks=0). Aucun défaut bloquant en revue indépendante. CI multiplateforme à confirmer. Prochaine tranche : horloge de balayage LCD et modes PPU, accès mémoire, HBlank réel, puis rendu de référence.
