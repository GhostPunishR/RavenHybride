# CGB - Interpréteur de référence

Le CPU SM83 de CorvusCore est un interpréteur en cours de développement. La première tranche exécute un programme original en ROM synthétique de 32 Kio, sans boot ROM ni jeu commercial. Cette tranche ne constitue pas un émulateur CGB complet.

- CPU : les 245 opcodes principaux valides (préfixe CB inclus) et les 256 opcodes CB sont décodés. HALT, STOP ordinaire et plusieurs cas atypiques déterministes, dont la transition KEY1 sans pause avec IME désactivé et IRQ en attente, sont modélisés. La course EI différé/STOP/KEY1/IRQ et les onze opcodes invalides sont refusés explicitement plutôt que de simuler un comportement non validé.
- Bus : ROM fixe, 32 Kio de WRAM (8 banques de 4 Kio) avec miroir, 16 Kio de VRAM (2 banques de 8 Kio), 160 octets OAM, HRAM, IE, IF, JOYP, KEY1, VBK, SVBK, DIV/TIMA/TMA/TAC, DMA OAM/VRAM et registres des palettes CGB. Les autres régions et écritures de cartouche sont explicitement refusées.
- Temps : un M-cycle par accès CPU et pour les opérations internes nécessaires. Le compteur de dots de base avance de quatre ou deux dots par M-cycle selon la vitesse.
- Interruptions : priorités, EI différé, DI et entrée à une frontière d'instruction avec pile et acquittement. HALT avec IME actif/inactif, réveil et HALT bug (dont EI suivi de HALT) sont couverts. Les changements de requêtes pendant un accès restent à modéliser.
- État : registres CPU et mémoire contrôlables. Deux instances indépendantes reproduisent le même état, la même mémoire observée et le même compte de M-cycles. Aucun format d'état instantané n'est encore créé.

## Provenance

RavenCore, commit [473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3 : [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/bus.hpp). Le découpage par M-cycle, les opérations et les invariants de l'interpréteur ont servi de référence. La tranche est réécrite en types de taille fixe, sans importer le moteur ni ses tables. Le [NOTICE de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/NOTICE.md) identifie les cœurs GB/GBC/GBA comme issus du code maison de RavenEmu de GhostPunishR, sous AGPL v3. Aucune palette externe, ROM ou donnée de tiers n'est reprise.

Documentation matérielle : [Pan Docs](https://gbdev.io/pandocs/), carte mémoire et interruptions ; [RGBDS gbz80](https://rgbds.gbdev.io/docs/), instructions et cycles. Les tests sont écrits pour CorvusCore, sans reprise de ROM de test externe.

## Vérification

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build -R '^cgb_' --output-on-failure
```

Le test synthétique contrôle les registres, les drapeaux, la WRAM, le miroir et 33 M-cycles. Les tests séparés couvrent la priorité des interruptions, la pile, RETI, la désactivation après EI, les limites des opérations arithmétiques, un saut négatif et le refus explicite d'opérations hors périmètre.

Contrôle local : GCC 14.2.0 en mode C++26, avec -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, test réussi. ASan et UBSan passent également avec detect_leaks=0, car LeakSanitizer est incompatible avec l'environnement d'exécution sous ptrace. La [CI 52035499732](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52035499732), sur le commit [1054c5c](https://github.com/CorvusSoftware/CorvusCore/commit/1054c5c451f34ef6c3569adb0cf62ec898c34518), confirme la validation multiplateforme :

| Cible | Compilateur | Résultat |
| --- | --- | --- |
| Linux x86-64 | GCC 14.2.0 | 2/2 tests CTest réussis |
| Windows x86-64 | Clang 19.1.5 | 2/2 tests CTest réussis |
| macOS ARM64 | Clang 18.1.8 | 2/2 tests CTest réussis |
| Android ARM64 | Clang 21.0.0, NDK r30 | Bibliothèque statique corvus_cgb compilée ; exécution non vérifiée |

Les deux tests natifs sont la preuve ABI C/Rust et le test cgb_cpu. Les trois exécutions natives confirment les 33 M-cycles attendus. La phase 1 est validée pour ce périmètre, pas pour l'ensemble du CPU ou du matériel CGB.

## Extension du décodage SM83 (phase 2)

Les champs d'opcode sélectionnent les registres et [HL] sans tables générées. Les opérations ALU et CB partagent les mêmes accès cadencés. BIT [HL] effectue uniquement une lecture ; les rotations et RES/SET sur [HL] réalisent une lecture puis une écriture. Les rotations de A sans préfixe CB effacent Z. Les mécanismes de lecture/écriture r8, les opérations avec retenues et les rotations ont été examinés dans le fichier CPU de RavenCore identifié plus haut, puis adaptés aux types et au bus de CorvusCore. Aucun fichier externe importé.

Tests synthétiques ajoutés : 1024 scénarios CB (256 opcodes sur quatre vecteurs), 72 formes ALU (registres, [HL], immédiat), 9 cas de limites ALU, les 63 transferts de la matrice LD, les 16 formes INC/DEC, et les rotations de A ainsi que CPL, SCF et CCF. Les attentes vérifient les résultats, les drapeaux et les M-cycles. La régression originale de 33 M-cycles reste inchangée.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs ; les tests passent également avec ASan et UBSan (detect_leaks=0 pour la même restriction que précédemment). La [CI 52098697072](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52098697072) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Aucune validation sur ROM externe ni sur matériel CGB réel à ce stade.

## Extension des instructions ordinaires (phase 2)

Le décodage des deux blocs restants utilise les champs d'opcode pour LD/INC/DEC r16, ADD HL, transferts indirects via BC/DE/HL et conditions NZ/Z/NC/C. Les accès de pile PUSH/POP, CALL/RET, RST et les interruptions partagent les mêmes primitives de lecture et écriture cadencées. Les transferts LDH utilisent le bus existant : seules les adresses déjà gérées par le bus sont accessibles. DAA, ADD SP,e8 et LD HL,SP+e8 calculent leurs drapeaux à partir des opérandes d'origine. Les méthodes correspondantes de RavenCore (même commit que ci-dessus) ont été examinées et adaptées sans importer son moteur.

La couverture synthétique parcourt les 256 opcodes principaux, dont 243 acceptés, deux différés (HALT et STOP) et onze invalides. Elle ne constitue pas un test exhaustif de chaque état et chaque cycle. Les tests ciblés couvrent les paires 16 bits, les débordements SP signés, les transferts indirects, la pile (ordre des octets et masque POP AF), 32 formes conditionnelles prises/non prises, les huit RST, CALL/RET et JP, ainsi que 40000 scénarios DAA sur des opérandes BCD valides avec et sans retenue. Les états DAA arbitraires hors BCD valide et les interactions fines des interruptions avec les accès restent à vérifier.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs, tests réussis ; ASan et UBSan réussis avec detect_leaks=0. La revue indépendante n'a relevé aucun défaut majeur. La [CI 52099406402](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52099406402) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

## Veille, entrées et changement de vitesse (phase 2)

HALT attend une requête activée par IE et IF ; le réveil ne déclenche un handler que si IME est actif. Le HALT bug supprime uniquement l'incrément du prochain fetch opcode, avec traitement spécifique du retour d'interruption pour EI suivi de HALT. STOP ordinaire ignore l'octet suivant et suspend l'horloge CPU jusqu'à une transition descendante d'une ligne de la matrice JOYP. Une requête déjà en attente ou une ligne JOYP déjà basse à l'entrée de STOP est explicitement refusée à ce stade. Le contrôleur d'entrée dans input/joypad.hpp modélise les deux rangées, la lecture active à zéro et la demande d'interruption sur front descendant.

KEY1 (FF4D) expose la vitesse courante en lecture seule et l'armement via bit 0. STOP armé déclenche une pause de 2050 périodes de M-cycle à la vitesse de départ, soit 8200 dots depuis la vitesse normale ou 4100 depuis la double vitesse. La transition efface l'armement et inverse la vitesse à la fin de la pause. Cpu::step() retourne le nombre de M-cycles CPU réellement écoulés : zéro pendant chaque étape de transition, alors que Bus::dots() avance ; zéro sans avance de dots pendant STOP en veille normale. Une future boucle de machine doit utiliser les dots pour observer la progression périphérique et injecter les entrées pendant STOP, sans attendre uniquement un retour CPU non nul.

Provenance : les mécanismes de HALT/STOP et de transition ont été examinés dans [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [speed_controller.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/speed/speed_controller.hpp) et [joypad.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/input/joypad.hpp), puis adaptés à l'architecture actuelle. Références publiques : [HALT](https://gbdev.io/pandocs/halt.html), [KEY1/SPD](https://gbdev.io/pandocs/CGB_Registers.html), [JOYP](https://gbdev.io/pandocs/Joypad_Input.html) et [STOP](https://gbdev.io/pandocs/Reducing_Power_Consumption.html).

Tests locaux : 245 opcodes principaux acceptés dans les scénarios retenus, onze invalides refusés, HALT avec et sans IME, IRQ masquée, HALT bug sur immédiat et RST, EI/HALT/RETI, sélection des rangées JOYP, réveil STOP, refus des variantes non modélisées et deux transitions KEY1 de 2050 périodes. Les tests précédents, avertissements stricts GCC 14.2.0 et ASan/UBSan (detect_leaks=0) passent. La [CI 52100164961](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52100164961) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Limites : le reset DIV lié à STOP est intégré dans la tranche mémoire et timers ci-dessous. Les interactions précises de DIV, PPU, APU, DMA et IRQ pendant une transition restent à intégrer. Le comportement des interruptions pendant la pause est limité à la prochaine frontière d'instruction et demande validation matérielle. Aucun test sur ROM externe ni matériel réel à ce stade.

## Banques mémoire et timers (phase 2)

Le bus CGB mappe C000-CFFF sur WRAM banque 0, D000-DFFF sur la banque sélectionnée 1-7, et E000-FDFF sur le miroir du même espace. SVBK conserve les trois bits écrits, avec la valeur 0 mappant la banque 1. VBK sélectionne une des deux banques VRAM à 8000-9FFF. La VRAM reste accessible sans restrictions du PPU tant qu'il n'est pas implémenté. Le DMA et la mémoire OAM sont ajoutés dans la tranche suivante ; la RAM de cartouche reste hors périmètre. Les valeurs initiales et la ROM fixe sont synthétiques, pas un état de boot matériel.

Le timer dans timers/timer.hpp possède un diviseur interne 16 bits, incrémenté de quatre à chaque M-cycle CPU. Les quatre sources de TAC correspondent aux périodes de 256, 4, 16 et 64 M-cycles. TIMA augmente sur front descendant, y compris lors de certains changements de DIV et TAC. Le modèle CGB ne produit pas de tick de désactivation TAC ; il retient la variante d'activation sur entrée haute examinée dans RavenCore, qui peut différer selon la console physique. Le débordement TIMA déclenche une recharge depuis TMA et l'IRQ timer un M-cycle plus tard. Une écriture TIMA au cycle du débordement annule la recharge ; au cycle de recharge elle est ignorée. Une écriture TMA au cycle de recharge met aussi TIMA à jour, conformément à la description détaillée de Pan Docs. Les accès restent alignés sur les frontières de M-cycle ; les courses à l'intérieur d'un M-cycle ne sont pas modélisées, notamment la priorité entre une écriture IF et une demande d'IRQ lors de la recharge TIMA.

STOP remet le diviseur à zéro et gèle DIV/TIMA pendant la veille ou le changement de vitesse. HALT laisse le timer avancer. En double vitesse, quatre T-cycles CPU correspondent à deux dots ; le timer avance donc deux fois plus vite en temps périphérique. Les IRQ sont traitées aux frontières d'instruction comme auparavant.

Provenance : [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/timers/timer.hpp) et [memory_bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/memory_bus.hpp) ont servi de référence. Les comportements sont adaptés au bus et au modèle temporel CorvusCore, sans reprise de l'ancien runtime. Références publiques : [Memory Map](https://gbdev.io/pandocs/Memory_Map.html), [CGB Registers](https://gbdev.io/pandocs/CGB_Registers.html), [Timer and Divider](https://gbdev.io/pandocs/Timer_and_Divider_Registers.html), [Timer obscure behaviour](https://gbdev.io/pandocs/Timer_Obscure_Behaviour.html).

Tests dédiés : cgb_memory couvre les huit banques WRAM, les deux banques VRAM, les miroirs et les bits de sélection ; cgb_timer couvre les quatre fréquences, le débordement DIV, les fronts, les collisions d'écriture autour du rechargement, l'IRQ timer avec réveil de HALT, le reset et le gel DIV au STOP ainsi que la double vitesse. Le test CPU conserve tous les scénarios précédents ; son accès volontairement non implémenté cible désormais A000 au lieu de 8000. Vérification locale GCC 14.2.0 C++26 et avertissements stricts : trois tests réussis, également avec ASan et UBSan (detect_leaks=0). Aucun défaut majeur identifié en revue indépendante. La [CI 52100992301](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52100992301) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Les restrictions vidéo, les événements DIV-APU et la précision matérielle des interactions temporelles restent à développer et tester.

## OAM, DMA et palettes couleur (phase 2)

OAM (FE00-FE9F) contient 160 octets. FF46 lance un OAM DMA avec un M-cycle de préparation puis 160 M-cycles de copie, un octet par M-cycle CPU (640 dots à vitesse normale, 320 à double vitesse, hors préparation). Un redémarrage garde l'ancien transfert actif pendant la préparation. Les conflits de bus CGB sont approximés selon la source (ROM, VRAM, WRAM) : lectures bloquées renvoyant FF, écritures ignorées ; HRAM et E/S restent libres et OAM inaccessible durant le DMA. Le résultat électrique exact des conflits sur les différentes révisions reste à mesurer. Les sources SRAM et pages E0-FF sont explicitement refusées à ce stade.

VDMA (FF51-FF55) comporte deux modes : GDMA suspend l'exécution CPU pendant la copie complète, HDMA copie un bloc de 16 octets sur un événement HBlank explicite. Les adresses de départ sont alignées sur 16 octets, les quatre registres d'adresse sont en écriture seule. Chaque octet prend deux dots, soit 8 M-cycles par bloc à vitesse normale et 16 à double vitesse. Les adresses avancent après la copie et les banques actives sont consultées lors de chaque accès. Le transfert s'arrête à la limite de la banque VRAM sans reboucler ; le statut des dépassements reste à confirmer sur matériel. Le compteur FF55 indique le nombre de blocs restants moins un ; l'annulation HDMA conserve la longueur restante selon Pan Docs. Les modifications d'adresse pendant un transfert actif, les sources SRAM/VRAM ou les transferts qui sortent des plages ROM/WRAM prises en charge sont refusés explicitement.

L'événement Bus::notify_hblank() est actuellement injecté par les tests. Le PPU devra le produire sur les lignes visibles ; le démarrage immédiat lors d'un HBlank déjà en cours ou dans certains états LCD éteint n'est pas encore implémenté. Les blocs HDMA n'avancent pas pendant HALT ; un bloc armé reprend au réveil dans le modèle actuel. Le calendrier de reprise exact et l'arbitrage avec OAM DMA restent à vérifier. Le DMA OAM avance avec l'horloge CPU, VDMA avec les dots, y compris pendant une transition KEY1 dans ce modèle ; l'arbitrage matériel pendant cette pause reste à confirmer.

BGPI/BGPD et OBPI/OBPD (FF68-FF6B) disposent de deux banques indépendantes de 64 octets chacune, soit 8 palettes BG et 8 palettes OBJ, en RGB555 little-endian. Les écritures avec auto-incrément bouclent de 63 à 0, les lectures n'incrémentent pas. Les valeurs initiales sont synthétiques. Le blocage par mode 3 et les particularités d'auto-incrément lors d'une écriture bloquée seront associés au PPU. Aucun tableau de couleurs de boot ROM ni de jeu n'est repris.

Provenance : [oam_dma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/oam_dma.hpp), [hdma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/hdma.hpp) et le bus de RavenCore identifié plus haut ont été examinés ; les contrôleurs sont adaptés à CorvusCore sans importer son PPU. Sources publiques : [OAM DMA](https://gbdev.io/pandocs/OAM_DMA_Transfer.html), [VDMA](https://gbdev.io/pandocs/VDMA.html), [Palettes](https://gbdev.io/pandocs/Palettes.html).

Tests dédiés : cgb_dma (copie complète OAM, latence, conflits et restart, GDMA normal/double vitesse, suspension CPU, continuation, blocs HDMA, changement de banque, annulation et HALT, bornes) et cgb_palette (64 octets par banque, index, auto-incrément, lecture sans incrément, séparation BG/OBJ et ordre little-endian). Les trois suites historiques CPU, mémoire et timer restent réussies ; vérification locale GCC 14.2.0 C++26 et avertissements stricts : cinq suites réussies, également avec ASan et UBSan (detect_leaks=0). Aucun défaut bloquant en revue indépendante. La [CI 52101969821](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52101969821) confirme Linux, Windows et macOS ARM64, ainsi que la compilation Android ARM64. Prochaine tranche : horloge de balayage LCD et modes PPU, accès mémoire, HBlank réel, puis rendu de référence.

## Balayage LCD et synchronisation PPU (phase 2)

Le contrôleur Lcd est propre au CGB. Il démarre éteint dans l'état synthétique ; FF40 conserve LCDC, FF41 expose STAT (bits 3-6 modifiables), FF44 expose LY en lecture seule et FF45 permet de modifier LYC. Une ligne dure 456 dots et une trame 154 lignes (70224 dots). Les lignes 0-143 suivent les modes 2 (80 dots), 3 (172 dots de référence) et 0 (204 dots) ; les dix dernières restent en mode 1. LY revient à zéro au dot 4 de la ligne 153 dans ce modèle, sans terminer VBlank prématurément. L'IRQ VBlank est demandée à l'entrée de la ligne 144 ; STAT combine ses quatre sources sur une ligne commune et ne demande une IRQ que sur front montant. L'état LCD éteint inhibe cette ligne.

Le bus avance le balayage par paires de dots, indépendamment de la vitesse CPU (4 dots par M-cycle normal, 2 en double vitesse). OAM est inaccessible au CPU en modes 2 et 3 ; VRAM et les données de palettes sont bloquées en mode 3. Les écritures palette bloquées ne changent pas les données mais appliquent l'auto-incrément ; les index restent accessibles. Les lectures d'observation peek contournent ces restrictions sans faire avancer le temps. Les accès CPU sont échantillonnés à la fin du M-cycle.

Chaque entrée en mode 0 visible arme un bloc HDMA, sans événement injecté par les tests. Un lancement HDMA en HBlank ou LCD éteint arme immédiatement un bloc ; LCD éteint, la suite attend le retour du balayage. Le bus avance VDMA avant de signaler la frontière HBlank, afin de ne pas copier avant celle-ci. Les cycles internes CPU attendent également la fin d'un bloc DMA, au même titre que les lectures et écritures. HALT conserve le modèle précédent de reprise d'un bloc armé.

Cette tranche ne produit pas encore d'image : le mode 3 utilise sa durée minimale fixe, sans FIFO, défilement, fenêtre ni pénalités OBJ. L'entrée immédiate en mode 2 à l'allumage, les valeurs LY/STAT LCD éteint, le dot exact de LY153 et les transitions STOP/KEY1 restent à vérifier sur matériel. Le GDMA et les lectures DMA OAM reposent encore sur l'accès brut au bus ; les conflits VRAM pendant le mode 3, l'arbitrage simultané des DMA et les frontières à l'intérieur d'un M-cycle ne sont pas modélisés électriquement. Aucun framebuffer ni registre de rendu non utilisé n'est ajouté par anticipation.

Sources publiques : [Rendering](https://gbdev.io/pandocs/Rendering.html), [STAT](https://gbdev.io/pandocs/STAT.html), [Interrupt Sources](https://gbdev.io/pandocs/Interrupt_Sources.html), [VDMA](https://gbdev.io/pandocs/VDMA.html), [Palettes](https://gbdev.io/pandocs/Palettes.html). Implémentation originale adaptée au bus de CorvusCore, sans import de code PPU tiers.

Tests : cgb_ppu vérifie la trame complète aux deux vitesses, LY153, VBlank, les fronts et le blocage STAT, les accès vidéo, l'auto-incrément bloqué des palettes, HDMA LCD éteint et en VBlank à double vitesse. cgb_dma conserve ses tests de transferts, annulations, banques et HALT, désormais sur les véritables frontières LCD ; un ADD SP,e8 traversant le HBlank vérifie 12 M-cycles (4 CPU + 8 HDMA). Les six suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake n'est pas installé dans l'environnement local ; les exécutables sont construits directement avec g++. La revue indépendante a identifié le chevauchement des cycles internes CPU avec HDMA ; corrigé et couvert par ce test de régression. La [CI 52102614564](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52102614564) confirme Linux, Windows et macOS ARM64, ainsi que la compilation Android ARM64.

Prochaine tranche : registres de défilement et fenêtre, lecture des tuiles et attributs CGB, rendu logiciel de référence avec palettes et pixels synthétiques, puis sprites et timings variables du mode 3.

## Rendu logiciel BG et fenêtre CGB (phase 2)

Le contrôleur ScanlineRenderer produit une surface de 160 x 144 pixels RGB555 (23040 valeurs uint16_t, bit 15 ignoré). Bus::framebuffer() expose une référence constante au tampon en cours de balayage, sans copie ni accès matériel supplémentaire. Bus::frames() compte les entrées en VBlank ; une image entière est disponible pendant VBlank, avant que les lignes de la suivante ne soient réécrites. Le tampon est blanc synthétique au démarrage et à l'extinction du LCD. Aucun frontend, conversion colorimétrique hôte, buffer GPU ou backend optimisé n'est ajouté.

Les registres SCY/SCX (FF42-FF43) et WY/WX (FF4A-FF4B) sont lus et écrits par le bus. Le rendu sélectionne indépendamment les cartes BG et fenêtre de 32 x 32 tuiles avec LCDC.3 et LCDC.6 ; LCDC.4 choisit l'adressage non signé depuis 8000 ou signé depuis 9000. Chaque pixel est décodé depuis deux plans de bits ; les index de tuiles proviennent de VRAM banque 0, les attributs de la banque 1. Les attributs sélectionnent banque des données, palette (0-7) et miroirs horizontal/vertical, indépendamment de VBK côté CPU. LCDC.0 ne masque pas BG en mode CGB natif ; la priorité des objets sera appliquée dans la tranche suivante. La lecture interne des couleurs n'affecte pas BGPI.

Le fond boucle sur les coordonnées 256 x 256. La fenêtre sélectionne sa propre carte aux coordonnées WX-7 et utilise un compteur de lignes interne. Le match WY est mémorisé au début de la ligne, réinitialisé en VBlank et lorsque LCDC.5 passe à zéro ; un WX supérieur à 166 masque la fenêtre sans avancer le compteur. Les modifications de WY après le match ne le déplacent pas. Le rendu tient compte du découpage à gauche et à droite de l'écran.

La ligne visible est rendue à la transition mode 3 vers mode 0, avant le déclenchement HDMA correspondant. Les deux vitesses CPU produisent les mêmes pixels et le même nombre de dots par trame. Cette référence par ligne n'est pas une simulation de FIFO : les écritures SCX/SCY/WX/LCDC en cours de mode 3 sont évaluées à sa fin, pas pixel par pixel ; la durée du mode 3 reste fixe. Le cas WX=0 avec défilement fin, les changements multiples de fenêtre sur une ligne et la première trame physiquement masquée à la réactivation LCD ne sont pas reproduits. Le tampon représente les pixels logiques et non la réponse colorimétrique ou temporelle de l'écran. Les sprites, leurs priorités, la sélection OAM par ligne et les pénalités variables restent hors de cette tranche.

Sources publiques : [Tile Data](https://gbdev.io/pandocs/Tile_Data.html), [Tile Maps](https://gbdev.io/pandocs/Tile_Maps.html), [Scrolling](https://gbdev.io/pandocs/Scrolling.html), [Window](https://gbdev.io/pandocs/Window.html), [LCDC](https://gbdev.io/pandocs/LCDC.html). Implémentation originale dans l'architecture CorvusCore, sans import de code ou données de jeu tiers.

Tests synthétiques cgb_render : plans de bits, quatre couleurs, bit 15, palette 7 et index CPU préservé, banques VRAM et miroirs, adressage signé aux extrêmes, cartes hautes et basses, bouclage X/Y, fenêtre masquée et reprise du compteur, clipping, reset par trame, LCDC.0, trames complètes aux deux vitesses, LCD éteint et ordre du HDMA. Les six suites précédentes sont conservées. Les sept suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake absent localement ; compilation directe des exécutables avec g++. Aucun défaut bloquant en revue indépendante. La [CI 52103243171](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52103243171) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Prochaine tranche : sprites CGB et priorités BG/OBJ, puis évolution vers les timings variables du mode 3.

## Objets CGB et priorités (phase 2)

Le rendu par ligne prend désormais en charge les 40 entrées OAM de quatre octets. Lors de la transition mode 2 vers mode 3, ScanlineRenderer sélectionne les dix premières entrées dont la hauteur recouvre LY, dans l'ordre OAM, sans filtre sur X. Les objets à X=0 ou X>=168 sont invisibles mais consomment une place lorsqu'ils recouvrent la ligne. Les coordonnées matérielles sont X-8 et Y-16. La sélection est renouvelée pour chaque ligne visible.

Les objets utilisent toujours l'adressage non signé 8000-8FFF ; LCDC.2 sélectionne une hauteur de 8 ou 16 pixels. En 8x16, le bit faible du numéro de tuile est ignoré et le miroir vertical s'applique à l'objet entier. Les données proviennent de la banque VRAM définie par l'attribut OBJ, et les couleurs de l'une des huit palettes OBJ, indépendamment de VBK et OBPI. Le même décodeur 2bpp sert au fond, à la fenêtre et aux objets. La couleur d'index zéro d'un objet est transparente indépendamment de sa valeur RGB555.

LCDC.1 active ou désactive les objets. Parmi les objets opaques couvrant un pixel, le premier dans OAM gagne en CGB natif, quelle que soit sa coordonnée X. Le gagnant est ensuite comparé au pixel BG/fenêtre : il passe devant si LCDC.0 est à zéro ou si l'index BG est zéro ; sinon le BG gagne si son attribut de priorité ou celui de l'objet est actif. Un objet gagnant caché par BG ne révèle jamais un objet de priorité inférieure. Le compositing se fait directement dans le framebuffer RGB555 existant, sans nouveau tampon d'image ni allocation dynamique.

Le rendu reste une approximation par ligne : la sélection des objets est instantanée à la fin du mode 2, pas progressive par entrée OAM ; les coordonnées, attributs et lignes de tuiles sont figés pour la ligne dans ce modèle. Les changements de taille en cours de ligne, l'arbitrage réel entre OAM DMA et recherche/fetch, la priorité DMG/OPRI et les timings variables du mode 3 ne sont pas modélisés. Le test DMA vérifie la cohérence du snapshot retenu, pas le comportement électrique de la console. L'architecture ne prétend pas encore reproduire les glitches matériels.

Sources publiques : [OAM](https://gbdev.io/pandocs/OAM.html), [Tile Maps](https://gbdev.io/pandocs/Tile_Maps.html), [LCDC](https://gbdev.io/pandocs/LCDC.html), [CGB Registers](https://gbdev.io/pandocs/CGB_Registers.html) et [Rendering](https://gbdev.io/pandocs/Rendering.html). Implémentation originale dans le rendu CorvusCore, sans import tiers.

Tests synthétiques cgb_sprite : clipping aux quatre bords, objets invisibles, sélection jusqu'à la quarantième entrée OAM, limite de dix par ligne, banque VRAM et palette OBJ, miroir X/Y, objets 8x16 aux deux vitesses avec index 255, index transparent, seize combinaisons de priorités BG/OBJ, ordre OAM même avec X inversé ou identique, superposition de fenêtre, activation LCDC.1 et snapshot DMA. Les sept suites précédentes sont conservées. Les huit suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake absent localement ; compilation directe des exécutables avec g++. Aucun défaut bloquant en revue indépendante. La [CI 52103808294](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52103808294) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Prochaine tranche : recherche OAM progressive, durée variable du mode 3 (défilement fin, fenêtre et objets), synchronisation HDMA/STAT aux nouvelles frontières, puis progression vers une FIFO de pixels. Ne pas annoncer une précision par dot avant ses preuves.

## Recherche OAM progressive et durée variable du mode 3 (phase 2)

Le balayage LCD avance désormais d'un dot à la fois, aux deux vitesses CPU. Le mode 2 dure toujours 80 dots ; une entrée OAM est examinée à la fin de chaque paire de dots, dans l'ordre des 40 entrées, avec la limite de dix objets sélectionnés par ligne. Le modèle capture Y, X, numéro, attribut et ligne de tuile à cet instant. Une modification OAM via DMA après l'examen d'une entrée n'altère donc pas sa sélection pour la ligne courante. L'arbitrage réel du bus OAM pendant DMA et le moment de lecture du numéro et des attributs lors du fetch OBJ restent approximatifs.

À l'entrée en mode 3, le rendu calcule une durée statique de départ de 172 dots. Elle augmente de SCX modulo 8, de six dots si la fenêtre est visible (moins un pour WX=0 et défilement fin non nul), et des pénalités de fetch OBJ. Les OBJ sont considérés par X croissant pour les timings, sans modifier l'ordre OAM utilisé pour les priorités graphiques. Pour chaque objet visible, le fetch ajoute six dots plus une attente de zéro à cinq dots pour la première rencontre d'une tuile BG ou fenêtre ; X=0 ajoute onze dots et X>=168 ne déclenche pas de fetch. En CGB les pénalités de fetch sont conservées même si LCDC.1 masque les objets. Cette formule se fonde sur les règles descriptives de Pan Docs ; les interactions complexes et les cas limites de superposition restent à valider par des mesures matérielles. Ce n'est pas une simulation de FIFO et aucune borne matérielle exacte n'est revendiquée (la combinaison extrême de dix OBJ à X=0, SCX=7 et fenêtre peut donner 295 dots avec la formule, au-delà de la plage de référence 172-289).

La longueur est figée au passage mode 2 vers mode 3. Le HBlank raccourcit en conséquence et commence sur le dot calculé, même impair ; les lignes gardent chacune 456 dots et la trame 70224 dots. Le signal STAT et les restrictions d'accès vidéo utilisent cette même frontière. Le passage par HBlank rend d'abord la ligne puis arme le HDMA ; le VDMA conserve un demi-cycle de progression par octet pour avancer d'un octet par deux dots, y compris si le lancement n'est pas aligné sur le M-cycle CPU. Les accès CPU restent échantillonnés à la fin du M-cycle et les attentes DMA à son début ; l'arbitrage précis d'un accès déjà en cours lorsque le bloc HDMA commence reste non modélisé. OAM DMA et les timers restent cadencés par M-cycle CPU.

La durée calculée utilise SCX, WX, la condition WY, LCDC et la sélection OAM au départ du mode 3, tandis que le rendu par ligne évalue toujours les registres de couleur et de position à son terme. Les changements de registres en cours de mode 3, les pénalités dynamiques, les particularités WX/SCX et les interactions STOP ne sont pas encore reproduits pixel par pixel ; la FIFO devra réunir décisions de timing et production des pixels. Les valeurs 172 et les pénalités ne constituent pas une preuve de compatibilité physique.

Sources publiques : [Rendering](https://gbdev.io/pandocs/Rendering.html), [Pixel FIFO](https://gbdev.io/pandocs/pixel_fifo.html), [OAM](https://gbdev.io/pandocs/OAM.html) et [VDMA](https://gbdev.io/pandocs/VDMA.html). Implémentation originale dans les composants existants.

Tests synthétiques cgb_ppu_timing : huit valeurs de SCX, fenêtre visible ou non, WX=0, OBJ visibles/cachés et limite de dix, colonnes partagées, interaction fenêtre/OBJ, fetch CGB malgré LCDC.1, durée de ligne et front STAT aux deux vitesses, HBlank impair avec copie VDMA à deux dots/octet, recherche OAM perturbée par DMA et durée figée jusqu'à la ligne suivante. Les tests de contenu BG/fenêtre/OBJ échantillonnent désormais après les nouvelles durées variables (dot 400) sauf les scénarios explicitement liés au timing. Les huit suites précédentes sont conservées. Les neuf suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake absent localement ; compilation directe des exécutables avec g++. Aucun défaut bloquant en revue indépendante. La [CI 52104454078](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52104454078) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Prochaine tranche : FIFO BG et OBJ, fetch des tuiles et émission progressive des pixels ; intégrer les pénalités dans le déroulement du fetcher plutôt que dans une formule statique. Les interactions de timing doivent rester testables pendant ce refactor.

## Fetcher BG et FIFO de pixels progressive (phase 2)

Le rendu BG/fenêtre n'est plus réalisé en bloc à l'entrée en HBlank. BgFetcher possède une FIFO circulaire bornée à 16 pixels (index couleur et attributs). Il récupère l'index de tuile et ses attributs, puis les plans bas et haut sur des étapes de deux dots. Une rangée de huit pixels est poussée après le plan haut si huit places sont disponibles ; sinon l'étape push attend la consommation. Une étape de repos de deux dots sépare les groupes. Les coordonnées de la tuile, le mode d'adressage et les attributs sont mémorisés à la lecture de la carte. Les lectures des deux plans restent distinctes. Les miroirs, banques et palettes CGB sont conservés sans lire les registres CPU de palette.

ScanlineRenderer initialise la FIFO au mode 3, avec un préchauffage de référence de 12 dots et l'élimination des pixels de défilement fin. Il écrit un pixel RGB555 à la fois dans le framebuffer existant, après composition avec l'objet sélectionné. Les écritures de SCY et de la partie haute de SCX peuvent affecter les futurs fetchs, pas les pixels déjà émis ; les bits bas de SCX sont retenus au départ. La sélection des cartes et du mode d'adressage est consultée à la lecture de chaque tuile. La FIFO est vidée au démarrage de la fenêtre ; les six dots de récupération du premier groupe remplacent la pénalité statique de fenêtre. La fenêtre déjà visible à gauche est préchauffée avec le découpage nécessaire et la correction temporelle WX=0 de la tranche précédente. La fenêtre active reste toutefois mémorisée jusqu'à la fin de la ligne dans ce modèle.

Le contrôleur LCD reçoit le signal de fin lorsque le 160e pixel est émis ; HBlank, STAT et HDMA ne dépendent plus d'une longueur de mode 3 calculée globalement. La ligne conserve 456 dots et le VBlank commence à LY=144. Les pénalités OBJ de référence sont encore préplanifiées par position X au début du mode 3, puis consommées en suspendant fetch et émission : les pixels OBJ sont toujours décodés directement lors de la composition. Une vraie FIFO OBJ avec lectures de ses deux plans, arbitrage du fetcher BG et priorité par entrée OAM viendra dans une tranche distincte. Le compteur de trames et la référence constante du framebuffer existants restent identiques.

Limites : le préchauffage et la condition de push sont simplifiés ; le timing exact du fetcher, le changement de WX après son déclenchement, l'égalité matérielle du déclencheur fenêtre, les changements de LCDC en cours de fenêtre, les lectures SCY distinctes pour certains modèles et l'arbitrage réel DMA/STOP ne sont pas reproduits. Ce premier pipeline produit des pixels progressifs mais ne revendique pas encore une précision PPU complète. Aucun backend, buffer de trame supplémentaire ni ROM commerciale n'est introduit.

Sources publiques : [Pixel FIFO](https://gbdev.io/pandocs/pixel_fifo.html), [Rendering](https://gbdev.io/pandocs/Rendering.html), [Scrolling](https://gbdev.io/pandocs/Scrolling.html), [Window](https://gbdev.io/pandocs/Window.html). Implémentation originale dans CorvusCore.

Tests synthétiques cgb_fifo : échantillonnage séparé de la carte et des deux plans avec mutation de VRAM entre les étapes, capacité et ordre FIFO, saturation et reprise après consommation, préchauffage, premiers pixels visibles en mode 3, modification SCY pour les fetchs futurs sans altération des pixels passés, extinction LCD. Les neuf suites précédentes sont conservées ; les assertions de rendu instantané avant HBlank sont remplacées par des vérifications de pixels partiellement émis. Les dix suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake absent localement ; compilation directe des exécutables avec g++. Aucun défaut bloquant en revue indépendante. La [CI 52105072188](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52105072188) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Prochaine tranche : fetcher et FIFO OBJ, merge des pixels selon la priorité OAM, remplacement des pénalités OBJ préplanifiées par les états de fetch, puis validation matérielle des timings.

## Fetcher OBJ, FIFO indépendante et arbitrage BG/OBJ (phase 2)

ObjFetcher reçoit les dix lignes d'objets au maximum retenues par la recherche OAM progressive. À l'entrée en mode 3, il ordonne les entrées par X puis index OAM ; l'index original demeure attaché à chaque pixel pour résoudre la priorité. Les OBJ hors écran à X>=168 ne déclenchent pas de fetch. Les OBJ à X=0 conservent leur attente de référence même s'ils ne produisent aucun pixel visible. Le fetch se déclenche lorsque la position X de sortie atteint l'objet, après le préchauffage et le discard BG. Les fetchs ont lieu même si LCDC.1 masque les OBJ en CGB.

La table statique des pénalités OBJ par colonne (160 entrées) et le décodage direct par pixel sont supprimés. Pour chaque objet atteint, le contrôleur calcule une attente d'alignement de zéro à cinq dots selon les coordonnées BG/fenêtre, la tuile précédemment traitée et SCX au moment du déclenchement (cinq pour X=0). Pendant cette attente, le fetcher BG continue d'avancer mais la sortie est suspendue ; pendant les six dots du fetch OBJ, le fetcher BG et la sortie sont suspendus. Les plans OBJ bas et haut sont échantillonnés séparément aux dots 4 et 6 de ce fetch de référence. Une nouvelle valeur de SCX avant le déclenchement peut donc modifier l'attente, sans préplanning global.

La ligne OBJ décodée est fusionnée dans une FIFO circulaire de huit slots alignés sur les prochains pixels visibles, indépendamment de la FIFO BG. Le clipping ignore les pixels déjà hors écran ou émis. Un pixel transparent ne remplace jamais un pixel opaque ; si deux pixels opaques se recouvrent, le plus petit index OAM gagne même si son fetch intervient plus tard. Chaque émission consomme les deux FIFO, y compris lorsque LCDC.1 masque les OBJ. La priorité BG/fenêtre est ensuite résolue avec LCDC.0 et les attributs, sans révéler un OBJ déjà masqué par un OBJ prioritaire. Le démarrage de la fenêtre réinitialise uniquement la FIFO BG, et chaque nouvelle ligne réinitialise la FIFO OBJ. Le framebuffer et le déclenchement HBlank au 160e pixel restent inchangés.

Cette tranche supprime la préplanification globale mais ne reproduit pas encore tous les états physiques du fetcher. L'attente d'alignement est calculée lors du déclenchement à partir des coordonnées, pas dérivée de chaque sous-état réel du fetcher BG ; les six dots de fetch et les instants de lecture des plans constituent un modèle de référence. Les annulations de fetch, interactions LCDC/WX/SCX complexes (dont la bascule fenêtre pendant un fetch OBJ en cours), et conflits VRAM/OAM/STOP/DMA restent à mesurer. La sélection OAM conserve le snapshot des attributs de la tranche précédente. La capacité de huit slots représente les pixels OBJ à fusionner dans ce modèle, sans prétendre reproduire la capacité physique. Les timings du pipeline doivent encore être comparés à des ROM de test publiques et au matériel.

Sources publiques : [Pixel FIFO](https://gbdev.io/pandocs/pixel_fifo.html), [Rendering](https://gbdev.io/pandocs/Rendering.html), [OAM](https://gbdev.io/pandocs/OAM.html) et [Tile Maps](https://gbdev.io/pandocs/Tile_Maps.html). Implémentation originale dans CorvusCore.

Tests synthétiques cgb_obj_fifo : captures séparées des deux plans, durée du fetch et reprise, alignement d'objets sur la même tuile, fusion avec transparence et priorité OAM en ordre X inversé, extension et vidage du ring, reset par ligne, changement de SCX en cours de ligne et HBlank dynamique. Les dix suites précédentes sont conservées, notamment la matrice des priorités, le clipping 8x8/8x16, le timing des OBJ masqués en CGB et les transferts HDMA. Les onze suites passent avec GCC 14.2.0 C++26 et avertissements stricts, également avec ASan et UBSan (detect_leaks=0). CMake absent localement ; compilation directe des exécutables avec g++. Aucun défaut bloquant en revue indépendante. CI multiplateforme à confirmer.

Prochaine tranche : consolider le PPU avec des cas de timing et d'arbitrage supplémentaires, utiliser des tests matériels ou ROM de validation autorisées sans les versionner, puis commencer l'APU de référence. Le PPU ne doit pas être présenté comme matériellement validé tant que ces preuves manquent.


## Consolidation CPU, PPU et DMA (phase 2)

La [CI 52106349028](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52106349028) de la tranche OBJ est verte sur Linux, Windows, macOS ARM64 et Android ARM64 (compilation uniquement sur Android).

Le test cgb_integration exécute un programme original SM83 qui arme un HDMA au mode 2, active les IRQ STAT mode 0 et VBlank, puis alterne HALT et JR. Avec SCX=1, le premier HBlank est observé par le CPU après 256 dots en vitesse normale et 254 en double vitesse. Dans le modèle courant, le bloc HDMA est armé avant le réveil HALT puis copié avant l'entrée dans l'ISR STAT (IME, SP et PC inchangés à la fin du transfert). Le test vérifie les 144 traitements STAT, un traitement VBlank, le retour de la pile, une trame achevée et les 23040 pixels RGB555 (première ligne avant HDMA, suivantes après). Un scénario indépendant éteint le LCD pendant le mode 3, vérifie la remise à blanc, l'absence de front STAT parasite à l'extinction et le redémarrage des FIFO et du rendu. Ces assertions verrouillent le comportement de référence actuel ; elles ne constituent pas une mesure du timing matériel.

### Sonde ROM locale

À cette tranche, l'outil `tools/cgb/rom_probe.cpp` charge uniquement des images de cartouche sans MBC de 32768 octets (type et taille déclarés 00/00). La validation a depuis été renforcée dans la section Cartouche ROM-only ci-dessous. Aucun fichier ROM n'est livré. La sonde réutilise le CPU et le bus de référence sans modifier les timings et exécute au maximum le nombre demandé d'appels à step (1 à 100000000). Le départ est synthétique : PC=0100, autres registres CPU à zéro, pas de BIOS ni d'état post-boot validé. Pas de serial, MBC, SRAM, APU complète ni mode DMG complet à cette étape.

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCORVUSCORE_BUILD_TOOLCHAIN_PROBE=OFF
cmake --build build --target cgb_rom_probe
build/tools/cgb/cgb_rom_probe /chemin/vers/test.gb 1000000
```

Pour un générateur multiconfiguration, sélectionner la configuration au build puis utiliser le chemin de l'exécutable correspondant. Le résultat affiche le statut, le nombre d'appels terminés, les dots, les trames, les registres SM83 et LY/STAT/IF/IE, ainsi qu'une empreinte FNV-1a 64 bits des pixels RGB555 (octet bas puis octet haut). Le statut budget_reached ou stopped est une observation, pas un verdict de réussite du test ; error ou une entrée refusée donne un code de sortie non nul. HALT continue de faire avancer le matériel ; STOP sans progression arrête la sonde.

Pour une validation externe reproductible, conserver hors dépôt la ROM autorisée, sa source et révision, son SHA-256, le commit CorvusCore, la révision CGB visée, le budget et la sortie. Comparer un résultat uniquement au protocole de la suite et aux conditions initiales qu'elle exige. Par exemple, [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite) utilise notamment une signature dans B/C/D/E/H/L et un point de contrôle LD B,B ; la sonde n'intercepte pas encore ce point de contrôle ni les transferts série. Les tests qui dépendent de ces fonctionnalités ou des états post-boot ne peuvent pas être déclarés réussis par cette sonde.

Preuves locales : douze suites CGB exécutées avec GCC 14.2.0, `-std=c++2c -O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror`, puis avec `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` et les mêmes avertissements (`ASAN_OPTIONS=detect_leaks=0`). Sonde vérifiée avec des ROM synthétiques temporaires : boucle JR (10 appels, 120 dots, sorties identiques sur deux exécutions), STOP sans réveil, opcode invalide, tailles incorrectes, en-têtes non pris en charge et budgets invalides. La boucle a aussi été vérifiée sous sanitizers. CMake absent localement : exécution directe avec g++, CI de cette tranche à confirmer. Revue indépendante sans défaut bloquant ; les assertions IME, SP et PC ont été renforcées à la suite de la revue. Aucune ROM publique externe ni machine physique testée. Aucun changement de comportement du moteur dans cette tranche.

Prochaine tranche : commencer l'APU de référence CGB avec des preuves synthétiques ciblées. Les mesures externes du PPU et les limitations du démarrage, de la cartouche et du port série restent ouvertes.


## Socle APU CGB et Pulse 1 (phase 2)

La [CI 52107881743](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52107881743) de la tranche d'intégration PPU a réussi sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS a été annulé. La validation multiplateforme complète de cette tranche n'est donc pas acquise.

L'APU réside dans `cores/cgb/src/apu/`. Apu possède l'alimentation NR52, les commandes maîtres NR50/NR51 et le séquenceur ; PulseChannel possède le générateur numérique CH1, ses registres NR10 à NR14, sa longueur, son enveloppe et son unité de sweep. Aucun nouveau runtime ni ABI n'est requis. NR50/NR51 sont mémorisés mais le mélange analogique n'est pas encore implémenté. Le registre PCM12 (FF76) permet de lire la sortie numérique CH1 sur quatre bits, avec le demi-octet CH2 à zéro tant que CH2 n'est pas implémenté. Les autres registres audio hors périmètre restent non implémentés. NR52 s'initialise éteint dans notre état de démarrage synthétique.

Le bus avance le générateur en dots de base, quatre par M-cycle CPU normal ou deux à double vitesse, et détecte le front descendant du bit 4 de DIV (bit 5 à double vitesse). À 512 Hz en régime normal, le séquenceur de huit pas cadence la longueur aux pas 0/2/4/6, le sweep aux pas 2/6 et l'enveloppe au pas 7. Le reset de DIV par écriture ou STOP peut déclencher le même front. Pendant le délai KEY1, le générateur avance avec les dots tandis que DIV est arrêté selon le modèle STOP déjà existant. Une mise sous tension alors que le bit DIV-APU est haut ignore le premier front suivant, selon la référence RavenCore.

Pulse 1 couvre les quatre rapports cycliques, le compteur de période `(2048 - fréquence) * 4` dots, les écritures de période et duty prises au prochain pas, le déclenchement avec recharge de longueur/volume, la position conservée au redéclenchement, l'arrêt DAC et le sweep par registre fantôme avec contrôle de dépassement immédiat et double contrôle lors d'une mise à jour. Les délais de déclenchement et redéclenchement (8 et 4 dots supplémentaires) et l'horloge de longueur supplémentaire représentent un modèle de référence CGB tardif. Les écrasements NR52 et les masques de lecture sont testés. Pas de reproduction de la phase analogique, de VIN, de sortie sonore hôte ou de filtre passe-haut ; pas de modèle exhaustif des effets zombie, des écritures de sweep/enveloppe en cours de lecture, ni des différences entre révisions CGB. Les timings fins entre sous-cycles, y compris STOP/KEY1, restent à confronter à des mesures.

Provenance : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3, [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) et [square_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/square_channel.hpp). Les invariants utiles sont adaptés en C++26 au bus et au modèle de dots de CorvusCore, sans reprendre le mixeur, le buffer audio ni la sérialisation de RavenCore. Sources publiques : [Pan Docs, Audio Registers](https://gbdev.io/pandocs/Audio_Registers.html) et [Audio Details](https://gbdev.io/pandocs/Audio_details.html).

Preuves : cgb_apu couvre les masques, la coupure NR52, le DAC, les quatre rapports cycliques et délais, les changements de période/duty, le retrigger, les enveloppes décroissantes/croissantes et pace zéro, la longueur supplémentaire et le sweep, ainsi que l'équivalence PCM12 à normal/double vitesse, le front DIV-APU en HALT et les resets DIV/STOP. L'exécution groupée et dot par dot est comparée. Les 13 suites passent avec GCC 14.2.0 en C++26, `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror` puis avec ASan/UBSan (`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`, mêmes avertissements, `ASAN_OPTIONS=detect_leaks=0`). La sonde ROM conserve sa sortie déterministe sur la boucle synthétique. Les tests ciblés renforcés après revue indépendante passent dans les deux configurations. Aucun défaut bloquant en revue. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : ajouter Pulse 2 en réutilisant uniquement la logique de canal carré réellement commune, sans sweep pour CH2. Les canaux Wave et Noise, le mixage et la sortie audio suivront.


## Pulse 2 et générateur carré commun (phase 2)

La [CI 52128875476](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52128875476) de la tranche APU et Pulse 1 est verte sur Linux, Windows, macOS ARM64 et Android ARM64 (compilation uniquement sur Android).

Apu instancie deux PulseChannel indépendants et décode les registres NR10 à NR14 pour CH1, NR21 à NR24 (FF16 à FF19) pour CH2. FF15 est inutilisé : lecture FF et écriture sans effet. Un identifiant de registre relatif permet de partager les masques de lecture, la période, le duty, le déclenchement, la longueur, l'enveloppe et le contrôle DAC sans dupliquer l'implémentation. Le sweep reste réservé à CH1 (contrôle au niveau du canal et du séquenceur). Le comportement de référence CGB tardif décrit dans la tranche précédente est conservé.

Les deux générateurs avancent avec les mêmes dots et les mêmes tops DIV-APU, mais leurs fréquences, positions, enveloppes, compteurs et états actifs ne sont pas partagés. NR52 expose indépendamment les bits d'état 0 (CH1) et 1 (CH2) et éteint les deux canaux à la coupure de l'APU. PCM12 combine CH1 dans le demi-octet bas et CH2 dans le demi-octet haut. Le reste du bus est inchangé ; ni nouveau dossier ni couche de production supplémentaire. Le mixage, le DAC analogique, les canaux Wave et Noise ne sont pas encore implémentés. Sources : [Pan Docs, Audio Registers](https://gbdev.io/pandocs/Audio_Registers.html) et [Audio Details](https://gbdev.io/pandocs/Audio_details.html), avec les mêmes invariants de RavenCore 473eeb0 documentés précédemment.

Preuves : cgb_apu conserve les tests Pulse 1 et ajoute les masques et l'état hors tension de CH2, le trigger DAC, l'indépendance des périodes, des enveloppes, du sweep et de la longueur, les coupures NR52/DAC et PCM12 avec les deux canaux actifs. Les scénarios bus DIV-APU en HALT et reset DIV, ainsi que l'évolution PCM12 à vitesse normale/double, sont exercés pour chaque canal. Revue indépendante sans défaut bloquant. Les 13 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en optimisation O2 et avec ASan/UBSan (detect_leaks=0), et la sonde ROM conserve sa sortie sur la boucle synthétique. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : Wave (CH3), ses registres NR30 à NR34, sa RAM de 16 octets, son tampon d'échantillon et sa sortie numérique PCM34. Éviter de généraliser les canaux Pulse aux spécificités Wave.


## Wave CH3, RAM d'onde et PCM34 (phase 2)

La [CI 52130266130](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52130266130) de la tranche Pulse 2 est verte sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS a été annulé.

WaveChannel est indépendant des générateurs Pulse. Il décode NR30 à NR34 (FF1A à FF1E) et possède 16 octets de RAM d'onde (FF30 à FF3F), un index de 32 échantillons, un tampon numérique et un compteur de longueur de 256 tops. La période vaut `(2048 - fréquence) * 2` dots. Au déclenchement suivant le modèle de référence, le compteur est rechargé avec six dots supplémentaires et l'index repart à zéro ; le premier échantillon lu est le pas 1, demi-octet bas du premier octet. Les lectures suivantes parcourent les 32 échantillons et bouclent. Un redéclenchement conserve le tampon jusqu'à la prochaine lecture ; les écritures RAM ne modifient pas le tampon immédiatement. Le changement de volume NR32 agit sur le tampon par décalage (muet, entier, moitié, quart), sans couper un canal actif. NR30 coupe le DAC et le générateur, et vide son tampon selon le modèle RavenCore.

Pendant que CH3 est actif, la RAM d'onde est redirigée vers l'octet courant, quelle que soit l'adresse demandée. Canal inactif, elle est directement adressable, même DAC allumé. NR52 efface les registres et états des générateurs, pas la RAM d'onde, qui est également accessible APU éteinte. La coupure globale conserve donc explicitement la RAM. NR52 expose CH3 au bit 2 et PCM34 (FF77) expose le tampon numérique après application du volume dans son demi-octet bas ; le demi-octet CH4 reste à zéro. Le séquenceur cadence la longueur de CH3 avec celles des deux canaux Pulse. Aucun changement de carte mémoire hors APU ni code de mixage ajouté.

Provenance : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3, [wave_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/wave_channel.hpp) et [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) : délai de lecture, alias RAM CGB, DAC et longueur adaptés au bus de CorvusCore. Sources publiques : [Pan Docs, Audio Registers](https://gbdev.io/pandocs/Audio_Registers.html) et [Audio Details](https://gbdev.io/pandocs/Audio_details.html).

Limites : le compteur et le tampon sont figés lorsque CH3 est inactif dans notre modèle, contrairement au compteur de RavenCore qui continue à avancer. Les effets du premier front DIV sauté après mise sous tension sur le top de longueur supplémentaire ne sont pas modélisés séparément, comme pour les Pulse existants. Ces différences doivent être mesurées avant d'établir une équivalence matérielle ; les accès sous-cycle, les variantes CGB et la corruption de RAM spécifique au mode DMG ne sont pas validés. Pas de mixage, DAC analogique ni son hôte.

Preuves : cgb_wave teste les masques de lecture, les 16 octets RAM avant/après NR52, le DAC, l'alias lecture/écriture CGB, les 32 pas et leur bouclage, PCM34, les niveaux NR32, le délai de trigger/retrigger, les changements de période, les bornes minimale et maximale, les recharges de longueur de 255/256 tops et l'indépendance des trois canaux. Les accès bus, la longueur et la progression PCM34 sont testés en vitesse normale et double. Les 14 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0), et la sonde ROM conserve sa sortie synthétique. Revue indépendante sans défaut bloquant, avec les deux limites de timing relevées ci-dessus. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : Noise (CH4), NR41 à NR44, générateur LFSR et enveloppe, pour compléter les quatre générateurs numériques avant le mixage.


## Noise CH4 et compteurs audio communs (phase 2)

La [CI 52132443553](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52132443553) de Wave a réussi sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

Les compteurs de longueur (64 pour Pulse/Noise, 256 pour Wave) et l'enveloppe de volume (Pulse/Noise uniquement) sont extraits dans `apu/channel_counters.hpp`. Chaque canal possède ses propres instances, sans partage d'état ni héritage de générateurs. Les tests Pulse et Wave passent avant et après cette refactorisation, sans changement de comportement. Une correction de timing distincte a ensuite été apportée : lorsque l'activation du compteur de longueur et un trigger coïncident avec l'expiration supplémentaire, ne pas couper artificiellement l'état actif avant le trigger. Cela conserve le délai de redéclenchement (plutôt que celui d'un premier départ) pour Pulse et Noise, selon RavenCore. Les deux scénarios ont une régression ciblée.

NoiseChannel décode NR41 à NR44 (FF20 à FF23). FF1F est inutilisé (lecture FF, écriture ignorée). Le LFSR de quinze bits est initialisé à zéro ; le retour XNOR des deux bits bas est inséré au bit 14, et également au bit 6 lorsque le mode court est actif. Le bit 0 sélectionne le volume numérique de sortie. Cette représentation est le complément de la représentation XOR de RavenCore, qui démarre à 7FFF. Le changement de largeur ne réinitialise pas le registre, et un état verrouillé en mode court est possible ; le redéclenchement réinitialise le LFSR. Il ne s'agit pas de bruit aléatoire hôte.

La période du compteur en dots vaut 8 si le diviseur vaut zéro, sinon 16 fois le diviseur, le tout décalé à gauche de NR43[7:4]. Les shifts 14 et 15 ne produisent pas de pas LFSR mais laissent avancer le compteur du modèle. NR43 affecte la recharge suivante du compteur en cours. Les déclenchements ajoutent quatre dots au premier départ et huit lors du redéclenchement d'un canal actif, selon la référence RavenCore. NR52 expose CH4 au bit 3 et PCM34 combine CH3 dans le demi-octet bas avec CH4 dans le demi-octet haut. Le DAC CH4, le compteur de longueur et l'enveloppe sont indépendants des autres canaux. NR52 réinitialise les quatre générateurs, sans effacer la RAM d'onde.

Provenance : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3, [noise_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/noise_channel.hpp) et [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) : règles de période, largeur, déclenchement et compteur adaptées au modèle de dots CorvusCore. Sources publiques : [Pan Docs, Audio Registers](https://gbdev.io/pandocs/Audio_Registers.html) et [Audio Details](https://gbdev.io/pandocs/Audio_details.html).

Limites : le LFSR et son compteur sont figés lorsque CH4 est inactif dans notre modèle, contrairement au compteur de RavenCore. L'alignement matériel des changements de NR43, les effets de phase sous-cycle, les écritures zombie de l'enveloppe, le premier front DIV sauté après allumage et les variantes CGB restent à mesurer. Aucun mixage, DAC analogique, filtre, échantillonnage ni sortie sonore hôte à ce stade.

Preuves : cgb_noise teste les masques, la coupure NR52/DAC, les séquences longues (32767 pas) et courtes (254 pas) contre un oracle XOR complémentaire, les huit diviseurs sur trois shifts, l'arrêt des pas aux shifts 14/15, le changement de largeur et verrouillage, les délais de déclenchement, l'enveloppe, les recharges de longueur de 63/64 tops, le cas trigger/expiration simultanés, l'indépendance des quatre canaux et PCM34 via le bus en vitesse normale et double. Les 15 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0), et la sonde ROM conserve sa sortie synthétique. Revue indépendante : l'écart de redéclenchement identifié a été corrigé et testé. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : mixage de référence stéréo à partir des quatre DAC, routage NR51 et volumes NR50, puis filtrage et échantillonnage déterministes. Ne pas ajouter de backend sonore hôte ni de nouvelle ABI par anticipation.


## Mixage stéréo de référence (phase 2)

La [CI 52133298228](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52133298228) de la tranche Noise a réussi sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

Le mixeur sans état `apu/stereo_mixer.hpp` sépare les niveaux numériques des générateurs de la conversion DAC et de la sommation stéréo. Les quatre entrées comportent un niveau numérique sur quatre bits (0 à 15) et un indicateur distinct d'alimentation DAC. Avec un DAC alimenté, la conversion utilise `15 - 2 * niveau`, en unités de référence signées de -15 à +15. La polarité est négative. Un générateur inactif sort un zéro numérique ; son DAC alimenté produit donc +15, pas un niveau analogique nul. Un DAC coupé contribue zéro dans ce modèle instantané simplifié.

NR51 route les canaux 1 à 4 vers la droite par les bits 0 à 3 et vers la gauche par les bits 4 à 7. NR50 applique un gain par côté : le champ 0 à 7 correspond à un facteur 1 à 8, et ne coupe donc pas le son. Les bits VIN restent lisibles et modifiables mais aucune source externe n'est branchée. Les sommes signées sont bornées à -480/+480 (quatre DAC de 15 et un gain maximal de 8). Aucun gain arbitraire, écrêtage ou conversion vers des échantillons hôte n'est introduit.

`Apu::audio_level()` et `Bus::audio_level()` retournent un StereoLevel (left/right, entiers 16 bits) représentant le niveau instantané brut avant filtre, sans avancer le temps, modifier les registres ou ajouter d'adresse mémoire. PCM12 et PCM34 continuent à exposer les générateurs numériques, indépendamment de NR50/NR51. NR52 éteint le mixage et réinitialise ses registres ; la RAM d'onde demeure conservée. Le bus ne calcule pas le mixage à chaque instruction ou dot tant qu'aucune observation n'est demandée.

Provenance : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/commit/473eeb0ef51946d11748a98ff34d12a4b456575f), sous AGPL v3, [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) (fonction route et conversion DAC des canaux). Les règles de routage et de niveau sont adaptées à CorvusCore sans reprendre le gain de sortie, les accumulateurs, les buffers ni le filtre de RavenCore. Sources publiques : [Pan Docs, Audio Registers](https://gbdev.io/pandocs/Audio_Registers.html) et [Audio Details](https://gbdev.io/pandocs/Audio_details.html).

Limites : le niveau brut inclut la composante continue du signal ; il ne constitue pas un échantillon audio destiné à être joué. La décroissance analogique des DAC lors d'une coupure, la déconnexion physique du filtre, le passe-haut, la réponse des amplificateurs, VIN et l'échantillonnage temporel restent à traiter. Les limites matérielles des générateurs décrites dans les tranches précédentes demeurent.

Preuves : cgb_mixer teste les 16 valeurs numériques du DAC, les bornes -480/+480, les gains minimum/maximum, les 16384 combinaisons NR51 et NR50 (répétées avec les bits VIN), l'indépendance des sorties et des registres PCM, le cas générateur inactif avec DAC actif (dont expiration de longueur), le mute Wave et les coupures NR52/DAC. Les niveaux sont comparés aux deux vitesses CPU à points de temps identiques et l'observation ne consomme aucun dot. Les 16 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0) ; la sonde ROM conserve sa sortie synthétique. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : filtre passe-haut stéréo de référence, en traitant la composante continue et les transitions d'alimentation DAC. L'intégration temporelle et l'échantillonnage déterministes suivront, sans backend hôte anticipé.

## Filtre passe-haut stéréo (phase 2)

La [CI 52133885304](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52133885304) de la tranche mixage a réussi sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`apu/high_pass_filter.hpp` modélise deux condensateurs indépendants, initialement déchargés. Chaque dot de base CGB (4194304 Hz) intègre le niveau brut valable pendant cet intervalle, avant de faire avancer les générateurs. La sortie est le niveau brut moins la charge ; la charge avance de cette différence multipliée par (1 - 0,998943), coefficient de décroissance CGB donné par [Pan Docs, Audio Details](https://gbdev.io/pandocs/Audio_details.html). Le calcul est réalisé en entier signé Q24 (échelle 2^24, coefficient de charge arrondi à 17734/2^24). La troncature laisse un résidu inférieur à 0,00006 unité DAC pour une entrée constante ; la sortie filtrée peut dépasser les bornes du mixage brut lors d'une transition, sans écrêtage. Les charges sont bornées à +/-480 unités et les sorties à +/-960 unités, sans débordement en int64.

Si aucun DAC n'est alimenté, la sortie est nulle et la charge est conservée pendant la déconnexion, y compris si NR52 éteint l'APU. Si un DAC reste alimenté même sans générateur actif ou routage NR51, le filtre reste connecté. Lorsque le routage est nul et la charge nulle, aucun calcul de filtre n'est nécessaire et les générateurs avancent par lot.

`Apu::filtered_audio_level()` et `Bus::filtered_audio_level()` exposent un FilteredStereoLevel (left/right en int64 Q24) sans modifier le temps ni la charge. L'ancien audio_level() reste le niveau brut ; PCM12/PCM34 restent numériques. Les modifications de routage, gain ou DAC sont immédiatement observables. Le filtre suit les dots plutôt que les M-cycles CPU, y compris en double vitesse.

Décision : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) utilise un coefficient plus lent de type DMG et une initialisation de charge différente. CorvusCore choisit ici le modèle CGB documenté par Pan Docs, avec état initial synthétique déchargé et implémentation originale entière. La réponse analogique exacte des différentes révisions CGB, les transitoires individuels des DAC et l'état physique au démarrage restent à mesurer. Le calcul à chaque dot est une référence de précision, sans revendication de performance ; il ne produit pas encore d'échantillons audio hôte.

Preuves : cgb_hpf vérifie la réponse exponentielle à une composante continue, le coefficient et les signes, le résidu de quantification, les transitions sans écrêtage, les condensateurs indépendants, les quatre DAC, la conservation de charge lors des coupures DAC/NR52, le routage nul, l'ordre de la transition Pulse, le découpage des dots et les deux vitesses CPU. Les 17 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0) ; la sonde ROM conserve sa sortie synthétique. Revue indépendante sans défaut bloquant, test de transition ajouté sur sa recommandation. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : intégration temporelle du signal filtré et production d'échantillons stéréo déterministes, indépendamment de la vitesse CPU, sans backend hôte anticipé.

## Échantillonnage stéréo déterministe (phase 2)

La [CI 52135166432](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52135166432) de la tranche passe-haut a réussi sur Linux et Windows, ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`apu/stereo_sampler.hpp` intègre le signal filtré de référence à une cadence fixe de 48000 échantillons stéréo par seconde émulée. Un dot CGB (4194304 Hz) représente 48000 unités de phase ; chaque échantillon dure exactement 4194304 unités. Le dot qui traverse une frontière d'échantillonnage est fractionné entre les deux intervalles, sans arrondir leur durée à 87 ou 88 dots. Chaque niveau Q24 est pondéré par le nombre d'unités écoulées, accumulé en int64 puis divisé par 4194304 avec troncature vers zéro. La somme par côté est bornée à 960 * 2^24 * 4194304, soit environ 6,76e16, en deçà de la capacité int64. Aucun flottant, horloge hôte ou écrêtage n'intervient.

Le filtre fournit le niveau avant la mise à jour des condensateurs et les échéances des générateurs. Lorsque la sortie est silencieuse (NR52 éteint, tous DAC déconnectés, ou aucun routage et charge nulle), l'échantillonneur continue d'avancer sur chaque intervalle de silence. NR52 ne réinitialise ni la phase, ni la moyenne partielle, ni la file. Le flux suit les dots effectivement émulés, y compris pendant KEY1 et en double vitesse. STOP ordinaire n'avance pas ces dots dans le modèle actuel.

`Apu::audio_sample_rate` et `Bus::audio_sample_rate` indiquent la cadence. `read_audio_samples(span<FilteredStereoLevel>)` retire au plus la taille de la span, exclusivement des échantillons complets et dans l'ordre chronologique. Les niveaux restent des int64 Q24 gauche/droite. Une lecture vide ne consomme rien, aucune lecture ne fait avancer le temps. La file circulaire de 1024 échantillons (~21,33 ms, plus d'une trame CGB) n'alloue pas à l'exécution ; en cas de saturation elle conserve les échantillons les plus récents et `dropped_audio_samples()` indique le nombre cumulé d'échantillons perdus. Le consommateur doit lire régulièrement. Aucun accès concurrent, format d'état persistant, ABI publique ou sortie sonore hôte n'est introduit.

Décision : [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) fixe sa cadence à 32768 Hz. CorvusCore choisit 48000 Hz avec intégration rationnelle originale pour conserver le temps exact même lorsque la période n'est pas un nombre entier de dots. La moyenne rectangulaire constitue une référence simple, pas un filtre anti-repliement de haute qualité. La conversion PCM de sortie, un filtre de rééchantillonnage plus élaboré, les performances et la fidélité analogique restent à valider selon les besoins réels de l'intégration.

Preuves : cgb_sampler vérifie la première frontière fractionnaire et le reste du dot, les 48000 échantillons en une seconde complète, les amplitudes maximales signées, les lectures partielles, la saturation et l'ordre de la FIFO, l'intégration du signal filtré comparée à une moyenne pondérée des observations par dot, les transitions NR52, le silence et KEY1, ainsi que l'égalité du flux stéréo non nul aux deux vitesses CPU à temps égal. Les 18 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0) ; la sonde ROM conserve sa sortie synthétique. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : socle cartouche ROM-only et validation de l'en-tête, avant les contrôleurs MBC. Le modèle audio de référence pourra ensuite être confronté à des tests matériels ciblés.

## Cartouche ROM-only (phase 2)

La [CI 52135728088](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52135728088) de la tranche échantillonnage a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`cartridge/cartridge.hpp` et `cartridge/cartridge.cpp` sont responsables des données de cartouche et de leur mappage. Le bus ne possède plus directement le tableau ROM. La cartouche conserve une copie indépendante de 32768 octets ; les adresses 0000-3FFF et 4000-7FFF correspondent aux deux banques fixes de 16 Kio. Les écritures dans la ROM sont ignorées et la région A000-BFFF sans RAM externe retourne FF, les écritures y étant également ignorées. FF est la valeur de référence choisie pour la RAM absente, sans prétendre modéliser les effets électriques du bus flottant. L'arbitrage DMA et les M-cycles restent dans le bus ; les sources DMA en RAM externe restent hors périmètre.

La construction de Cartridge et de Bus valide les images par défaut. La taille exacte de 32 Kio est contrôlée avant tout accès à l'en-tête. Les critères de cette tranche sont :

- 0147 = 00 (ROM-only, sans MBC) ;
- 0148 = 00 (32 Kio), 0149 = 00 (sans RAM) ;
- 0143 = 80 ou C0 (indicateurs CGB usuels ; les autres valeurs ne sont pas prises en charge) ;
- 014D = checksum d'en-tête, calculé par soustraction modulo 256 des octets 0134 à 014C et de 1 par octet.

Toute image ne respectant pas ces contrats est refusée avant copie ou exécution. Le logo constructeur, le checksum global et les séquences de boot ne sont pas vérifiés ; cette validation de format n'est pas une authentification de la ROM. Le mode explicite Cartridge::ImageKind::synthetic permet uniquement de conserver les programmes de tests internes sans en-tête ; même dans ce mode la taille reste contrôlée. Les fixtures existantes ne changent pas d'octets. L'ancien test de région non implémentée du CPU cible désormais FF01 (série), car A000 est réellement mappé.

La sonde ROM utilise exactement la même validation (pas de règles d'en-tête dupliquées), rejette les fichiers de taille différente et affiche l'erreur de construction sans exécuter de programme. Les anciennes ROM synthétiques sans en-tête ne sont plus acceptées par la sonde ; pour l'exécuter, créer une image originale avec les champs ci-dessus et un checksum valide. Pour cette tranche, le tableau de taille fixe et la span contrôlée suffisent en C++26 : aucune frontière FFI ou dépendance Rust n'est ajoutée par anticipation. La persistance et le chargement généralisé pourront justifier une frontière Rust.

Sources : [Pan Docs, The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html) et [Memory Map](https://gbdev.io/pandocs/Memory_Map.html). [RavenCore 473eeb0](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) a été consulté pour les règles des champs et la séparation cartouche/bus. CorvusCore implémente uniquement ROM-only sans importer la hiérarchie virtuelle, les autres MBC, les formats persistants ni le catalogue de tailles de RavenCore.

Preuves : cgb_cartridge couvre les deux indicateurs CGB, les tailles invalides/tronquées, les champs non supportés avec checksum correct, le checksum invalide, le refus par défaut du bus, le mode synthétique explicite, l'indépendance de la copie ROM, les extrémités des deux banques, les écritures ignorées, la RAM absente, les cycles aux deux vitesses et un programme CPU original avec saut dans la seconde banque ROM. Les 19 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur boucle JP originale à en-tête valide (10 appels, 160 dots), checksum incorrect, ROM trop courte et trop longue. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM commerciale ni suite externe intégrée ou exécutée.

Prochaine tranche : contrôleur MBC1, validation des tailles et commutation des banques ROM/RAM ; la sauvegarde batterie suivra lorsque la RAM de cartouche sera disponible.

## Contrôleur MBC1 standard (phase 2)

La [CI 52136924005](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52136924005) de ROM-only a réussi sur Linux et Windows ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`cartridge/mbc1.hpp` contient uniquement les registres et la sélection des banques du MBC1 standard. Cartridge possède la ROM et la RAM et sélectionne ce contrôleur pour les types 01 (MBC1), 02 (MBC1+RAM) et 03 (MBC1+RAM+BATTERY). Le type 00 conserve son comportement ROM-only. Aucune allocation n'intervient lors des accès cartouche ; les vecteurs sont dimensionnés au chargement, après vérification de la taille réelle, de la taille déclarée et du checksum. La ROM est copiée et la RAM est initialement à zéro dans le modèle de référence.

Les codes ROM 00 à 06 désignent 2 à 128 banques de 16 Kio (32 Kio à 2 Mio). Le type 00 exige toujours 32 Kio. Les types 00/01 exigent le code RAM 00 ; les types 02/03 acceptent 02 (8 Kio) ou 03 (32 Kio) lorsque la ROM ne dépasse pas 512 Kio. Les cartouches MBC1 de 1 ou 2 Mio ne peuvent adresser qu'une banque RAM au maximum. Les tailles supérieures, incohérentes, non standard et les autres types sont refusés avant copie. Le mode synthétique reste limité à 32 Kio et sans contrôleur.

Registres :
- 0000-1FFF : autorisation RAM lorsque le nibble bas vaut A ; sinon lecture FF et écriture ignorée.
- 2000-3FFF : cinq bits bas de banque ROM ; la valeur zéro est interprétée comme un avant le masquage des lignes non câblées. Une petite ROM peut ainsi exposer la banque 0 dans la fenêtre haute si le registre brut est non nul.
- 4000-5FFF : deux bits hauts ; ils étendent la banque ROM au-delà de 512 Kio ou sélectionnent une banque RAM.
- 6000-7FFF : bit de mode ; en mode simple, fenêtre ROM basse et RAM fixées en banque 0. En mode avancé, elles suivent les bits hauts sur les cartouches qui possèdent les lignes d'adresse nécessaires. La fenêtre ROM haute conserve les bits hauts dans les deux modes.

Le bus applique toujours ses M-cycles et le même ordre de lecture/écriture. OAM DMA peut maintenant lire A000-BFFF, avec les conflits CPU du bus cartouche comme pour une source ROM ; GDMA/HDMA acceptent aussi A000-DFFF sans franchir E000. Les mêmes lectures de Cartridge alimentent CPU et DMA ; une commutation MBC1 entre deux blocs HDMA est donc immédiatement observable. Les autres restrictions et approximations DMA demeurent.

La sonde ROM utilise un tampon de taille variable borné entre 32 Kio et 2 Mio avant allocation et lecture. Elle délègue le format au constructeur Cartridge et refuse les données supplémentaires ou tronquées, les tailles incompatibles et les checksums invalides.

Sources : [Pan Docs, MBC1](https://gbdev.io/pandocs/MBC1.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc1.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc1.hpp) a été consulté pour les règles des registres ; la logique a été réécrite avec un contrôleur de taille fixe et des vecteurs bornés, sans hiérarchie virtuelle ni état persistant repris.

Limites : les images MBC1M de compilation multijeux partagent les mêmes types d'en-tête mais ont un câblage différent. Elles ne sont pas détectées, peuvent être acceptées et ne sont alors pas correctement mappées. La pile du type 03 n'est pas encore persistée ; les données RAM sont volatiles à la fermeture. Pas de reproduction du bus flottant, de démarrage matériel, ni de prise en charge DMG. La validation des fichiers reste en C++26 avec des spans et des bornes vérifiées ; aucun FFI n'est ajouté pour ce chemin simple.

Preuves : cgb_mbc1 couvre les sept tailles ROM, tous les modes et valeurs des registres de banques avec un oracle modulo, les tailles et combinaisons incohérentes, RAM absente/désactivée et conservation de ses quatre banques, RAM fixe y compris sur grandes ROM, le mappage cadencé aux deux vitesses CPU, OAM DMA et GDMA depuis ROM/SRAM, les conflits cartouche, HDMA avec changement de banque entre blocs, et un programme original de commutation ROM. La suite ROM-only conserve ses tests de rejet, en remplaçant les types désormais valides par des valeurs réellement non prises en charge. Les 20 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only et MBC1 synthétiques, checksum erroné, taille réelle incompatible, image tronquée et dépassement de la limite. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC2, sélection du registre par le bit A8 de l'adresse et RAM interne de 512 nibbles. La persistance des sauvegardes batterie reste un travail séparé.

## Contrôleur MBC2 (phase 2)

La [CI 52137631755](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52137631755) de MBC1 a réussi sur Linux et Windows ainsi qu'en compilation Android ; son job macOS était encore en attente au moment de ce relevé.

`cartridge/mbc2.hpp` modélise les registres et la RAM interne du MBC2. Cartridge sélectionne exclusivement ROM-only, MBC1 ou MBC2 via une std::variant, sans allocation supplémentaire pour le contrôleur ni hiérarchie virtuelle. Les types 05 (MBC2) et 06 (MBC2+BATTERY) acceptent les codes ROM 00 à 03 : 2 à 16 banques de 16 Kio (32 à 256 Kio). Le code RAM doit être 00 car la RAM est intégrée au contrôleur. Toute taille supérieure ou incohérente, tout type non pris en charge et tout checksum d'en-tête invalide sont refusés avant copie. Les contrats ROM-only et MBC1, ainsi que l'exigence CGB natif, restent inchangés.

La fenêtre 0000-3FFF expose toujours la banque 0. La fenêtre 4000-7FFF expose initialement la banque 1. Les écritures dans 0000-3FFF sont décodées par le bit A8 de l'adresse : s'il est nul, la RAM est activée uniquement lorsque les quatre bits bas de la valeur forment A ; s'il est à un, les quatre bits bas sélectionnent la banque ROM. Le zéro est interprété comme un avant le masquage des lignes de ROM non câblées. Les écritures dans 4000-7FFF ne modifient aucun registre.

Le MBC2 possède 512 cellules de quatre bits, représentées chacune par un octet avec seulement le nibble bas significatif. Les neuf bits bas de l'adresse sélectionnent la cellule dans A000-BFFF ; A200-BFFF contient quinze miroirs de A000-A1FF. Les écritures ignorent les quatre bits hauts. Le modèle fixe à F le nibble haut des lectures actives (indéfini selon Pan Docs), et retourne FF lorsque la RAM est désactivée. Les écritures désactivées sont ignorées et la désactivation ne détruit pas les cellules. La RAM de référence est initialisée à zéro, sans prétendre reproduire l'état électrique au démarrage.

CPU, OAM DMA, GDMA et HDMA partagent le même accès cartouche existant ; les lectures DMA de RAM MBC2 respectent les miroirs et les nibbles sans modifier la logique de timing du bus. La sonde ROM utilise la même validation bornée que pour ROM-only/MBC1 ; son aide indique maintenant MBC2. La RAM du type 06 reste volatile à la fermeture tant que la persistance batterie n'est pas implémentée.

Sources : [Pan Docs, MBC2](https://gbdev.io/pandocs/MBC2.html) et [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc2.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc2.hpp) a été consulté pour confirmer le décodage de A8 et la représentation des quatre bits hauts. Implémentation originale adaptée à Cartridge et au modèle de bus CorvusCore ; aucun état persistant repris.

Preuves : cgb_mbc2 vérifie les deux types et quatre tailles ROM, toutes les valeurs écrites et toutes les pages de sélection A8, la substitution de zéro et le masquage, les adresses hors registre, l'indépendance de l'activation RAM, les 512 cellules avec trois motifs distincts dans les 16 fenêtres miroir, les écritures et lectures quatre bits, la conservation après désactivation, les accès CPU et DMA aux deux vitesses, et l'exécution d'un programme original qui commute de banque et écrit puis lit la RAM via un miroir. Le constructeur de ROM synthétique à banques numérotées est partagé par cgb_mbc1 et cgb_mbc2 sans changer les scénarios MBC1. Le test ROM-only conserve ses rejets en remplaçant le type 05 devenu valide par 04. Les 21 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only, MBC1 et MBC2 synthétiques et sur rejet des tailles et codes RAM invalides. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC3 avec commutation ROM/RAM, puis horloge RTC déterministe alimentée par le temps émulé. Les sauvegardes batterie resteront une responsabilité séparée.

## Contrôleur MBC3 sans RTC (phase 2)

La [CI 52138255355](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52138255355) de MBC2 a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`cartridge/mbc3.hpp` modélise le MBC3 standard sans horloge. Cartridge sélectionne ce contrôleur via la std::variant existante pour les types 11 (MBC3), 12 (MBC3+RAM) et 13 (MBC3+RAM+BATTERY). Les codes ROM 00 à 06 désignent 2 à 128 banques de 16 Kio (32 Kio à 2 Mio). Le type 11 exige le code RAM 00 ; les types 12/13 acceptent 02 (8 Kio) ou 03 (32 Kio), même avec 2 Mio de ROM. Les types 0F/10 avec RTC sont explicitement refusés avant copie tant que l'horloge n'est pas implémentée. MBC30 (4 Mio ROM ou 64 Kio RAM) n'est pas pris en charge. La validation CGB native et les règles de checksum restent inchangées.

Registres :
- 0000-1FFF : accès RAM activé lorsque le nibble bas vaut A ; sinon retourne FF et ignore les écritures.
- 2000-3FFF : sept bits de banque ROM ; la valeur zéro est interprétée comme un avant le masquage de taille. Les banques 20, 40 et 60 hexadécimales sont accessibles dans la fenêtre haute, contrairement au MBC1. La fenêtre basse reste en banque 0.
- 4000-5FFF : sélection RAM maintenue sur quatre bits (convention reprise du modèle RavenCore). Les banques physiquement présentes parmi 00-03 sont accessibles si la RAM est activée. Une banque absente (y compris les sélections 04-07) ou une sélection RTC (08-0C) retourne FF et ignore les écritures, sans miroir entre banques dans cette référence. Les autres sélections restent non mappées.
- 6000-7FFF : aucun effet pour les cartouches sans RTC ; aucune horloge factice n'est introduite.

Cartridge conserve la propriété des vecteurs ROM/RAM. La même vérification d'adresse RAM et de borne d'index sert aux lectures et écritures MBC1/MBC3, en préservant les règles de miroir existantes du MBC1. Le MBC2 garde sa RAM interne. CPU et DMA utilisent les mêmes lectures, sans changement du timing du bus ni allocation lors des accès. La sonde ROM conserve ses limites et sa validation unique et annonce le MBC3 sans RTC.

Sources : [Pan Docs, MBC3](https://gbdev.io/pandocs/MBC3.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html). [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) a été consulté pour les registres et les sélections RAM hors limites. Implémentation originale adaptée à Cartridge ; ni horloge hôte, ni RTC, ni persistance repris. Les sélections non mappées et la réponse FF sont des conventions de référence à confronter à la machine physique. La RAM du type 13 reste volatile à la fermeture.

Preuves : cgb_mbc3 vérifie les sept tailles ROM, toutes les valeurs de banque, les banques 20/40/60, la fenêtre basse fixe, les trois types sans RTC et les combinaisons ROM/RAM incohérentes, le refus des types RTC et des tailles MBC30, les quatre banques RAM indépendantes même avec 2 Mio de ROM, la RAM 8 Kio et les sélections absentes, l'activation/désactivation, les accès CPU et DMA aux deux vitesses, et l'exécution d'un programme original qui commute vers la banque ROM 20 et écrit/lit la banque RAM 3. Les 22 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM-only, MBC1, MBC2 et MBC3 sans RTC synthétiques, ainsi que le rejet des types RTC et des tailles MBC30. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : RTC MBC3 déterministe alimenté par l'horloge émulée, registres de secondes/minutes/heures/jours, latch, halt et report de jours ; accepter les types 0F/10 uniquement après cette validation. Les sauvegardes batterie resteront une responsabilité séparée.


## Horloge RTC du MBC3 (phase 2)

La [CI 52139603059](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52139603059) du MBC3 sans RTC a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

Les types 0F (MBC3+TIMER+BATTERY, sans RAM externe) et 10 (MBC3+TIMER+RAM+BATTERY, RAM 8 ou 32 Kio) sont maintenant acceptés. Les types 11 à 13 restent dépourvus de RTC. Les contraintes ROM du MBC3 standard et la validation CGB native restent inchangées.

`cartridge/rtc.hpp` contient les cinq registres vivants et leur copie verrouillée. La sélection 08/09/0A/0B/0C mappe respectivement secondes, minutes, heures, jour bas et jour haut sur A000-BFFF lorsque l'accès RAM/RTC est activé. Le registre jour haut contient les bits jour 8, Halt et Carry uniquement. Une séquence 00 puis 01 dans 6000-7FFF actualise la copie, indépendamment de l'activation RAM/RTC ; une autre valeur rompt la séquence. Les lectures observent la copie, les écritures modifient les compteurs vivants. Les secondes, minutes et heures évoluent avec leurs retenues ; après le jour 511, le jour revient à 0 et Carry reste positionné jusqu'à une écriture qui l'efface.

Le RTC utilise exactement 4 194 304 dots émulés par seconde, avec un accumulateur de fraction entière. Bus transmet ses dots à Cartridge à chaque M-cycle et pendant la transition KEY1, sans doubler la vitesse de l'horloge en double vitesse. Halt gèle le compteur et la phase. Les accès DMA observent la même copie RTC que le CPU. Aucune horloge système, synchronisation en arrière-plan ni persistance batterie n'est introduite. Le temps ne progresse pas lorsque l'émulation ne produit pas de dots (notamment STOP ordinaire dans le modèle actuel), ni lorsque le programme est fermé. Cette convention est volontairement déterministe et ne reproduit pas l'oscillateur autonome d'une cartouche physique.

L'état initial est nul. L'écriture des secondes remet la phase fractionnaire à zéro ; les autres écritures et Halt la conservent. Les écritures sont masquées aux bits des registres. Les valeurs hors plage avancent jusqu'au débordement de leur champ, sans retenue supplémentaire ; la retenue calendaire ne se produit que depuis 59 secondes/minutes ou 23 heures. Les délais électriques d'accès RTC et l'état initial réel restent à confronter au matériel.

Sources : [Pan Docs, MBC3](https://gbdev.io/pandocs/MBC3.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) pour les masques de registres et la copie verrouillée. La [description publique des scénarios rtc3test](https://github.com/aaaaaa123456789/rtc3test/blob/master/tests.md) a servi à préciser le comportement des écritures des secondes et débordements hors plage ; aucun code ni ROM de cette suite n'est repris. Réécriture adaptée au bus en dots de CorvusCore, sans reprendre la synchronisation avec l'heure hôte.

Preuves : cgb_rtc couvre les types avec et sans RTC, la séparation RAM/RTC, les sélections ouvertes, le verrouillage stable et les séquences interrompues, les limites de seconde, les retenues, les jours 255 et 511, Halt, Carry, les masques, le débordement hors plage, la remise à zéro et la conservation de fraction, et les accès bus/DMA aux deux vitesses. La régression des types sans RTC est conservée. Les 23 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques et rejet des en-têtes invalides. Revue indépendante finale sans défaut identifié. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : MBC5 standard, avec banques ROM/RAM étendues, sans moteur de vibration. La sauvegarde batterie et le temps hors émulation restent séparés.


## Contrôleur MBC5 standard (phase 2)

La [CI 52174783099](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52174783099) du RTC MBC3 a réussi sur Linux, Windows et Android (compilation uniquement) ; le job macOS a été annulé.

`cartridge/mbc5.hpp` modélise les types 19 (MBC5), 1A (MBC5+RAM) et 1B (MBC5+RAM+BATTERY). Les codes ROM 00 à 08 désignent 2 à 512 banques de 16 Kio (32 Kio à 8 Mio). Le type 19 exige le code RAM 00 ; les types 1A/1B acceptent 02 (8 Kio), 03 (32 Kio), 04 (128 Kio) et 05 (64 Kio). Le code RAM 05 correspond à une capacité adressable par le registre quatre bits, selon la table des tailles d'en-tête. Les variantes avec vibration 1C/1D/1E restent refusées : leur bit 3 sélectionne le moteur et non une banque RAM. Les limites des autres contrôleurs, le format CGB natif, la correspondance exacte de taille et le checksum restent vérifiés avant copie.

Registres :
- 0000-1FFF : accès RAM activé lorsque le nibble bas vaut A ; sinon retourne FF et ignore les écritures.
- 2000-2FFF : huit bits bas de banque ROM.
- 3000-3FFF : bit haut de banque ROM ; seuls les bits câblés par la taille ROM sont utilisés. Les deux écritures sont indépendantes et la fenêtre 4000-7FFF peut sélectionner la banque zéro. La fenêtre basse reste en banque 0 ; la banque haute initiale vaut 1.
- 4000-5FFF : quatre bits de sélection RAM, indépendants du registre ROM. Les banques absentes retournent FF et ignorent les écritures, sans miroir entre banques dans cette référence.
- 6000-7FFF : écritures sans effet.

Cartridge conserve les vecteurs ROM/RAM et la validation d'indices commune. CPU, OAM DMA, GDMA et HDMA utilisent les mêmes lectures, sans modification de l'horloge ou de la logique du bus. La sonde ROM utilise la nouvelle borne globale de 8 Mio ; chaque contrôleur conserve sa limite propre. La RAM du type 1B reste volatile à la fermeture.

Sources : [Pan Docs, MBC5](https://gbdev.io/pandocs/MBC5.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc5.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc5.hpp) ainsi que son [cartridge_header.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) pour les masques de banque, tailles et accès RAM. Implémentation adaptée à Cartridge et à la std::variant existante, sans reprise de la vibration ou de la persistance. Le retour FF pour une banque RAM absente reste une convention à confronter à la machine physique.

Preuves : cgb_mbc5 vérifie les neuf tailles ROM, toutes les sélections de banque (y compris 000/100/1FF), le masquage, les fenêtres, les types sans et avec RAM, les quatre tailles RAM et l'activation par nibble bas, les en-têtes invalides et le refus de la vibration. Les accès CPU, OAM DMA et GDMA sont testés aux deux vitesses, avec un programme original qui commute vers la banque ROM 1FF et écrit/lit la banque RAM F. Les 24 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques, y compris 8 Mio et rejet des en-têtes incohérents. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : variante MBC5 avec vibration, en séparant la sélection RAM de l'état du moteur, avant la persistance batterie.


## MBC5 avec vibration (phase 2)

La [CI 52178213779](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52178213779) du MBC5 standard a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

Les types 1C (MBC5+RUMBLE), 1D (MBC5+RUMBLE+RAM) et 1E (MBC5+RUMBLE+RAM+BATTERY) sont acceptés par le même contrôleur, sans nouveau mapper. Ils conservent les neuf bits de sélection ROM et la limite de 8 Mio. Le type 1C exige le code RAM 00 ; les types 1D/1E autorisent 02 (8 Kio), 03 (32 Kio) et 05 (64 Kio). Le code RAM 04 (128 Kio) est refusé pour ces variantes car seuls trois bits restent disponibles pour la banque RAM.

Le registre écrit dans 4000-5FFF conserve quatre bits. Pour les cartouches à vibration, les bits 0 à 2 sélectionnent la RAM et le bit 3 contrôle l'état du moteur, même si aucune RAM n'est présente ou si son accès est désactivé. L'état initial du moteur est arrêté ; il reste inchangé pendant les cycles et écritures hors de son registre. Pour les types 19/1A/1B sans vibration, les quatre bits continuent de sélectionner la RAM et aucun moteur fictif n'est activé. Les autres contrôleurs exposent un état de vibration faux.

`Cartridge::rumble_active()` et `Bus::rumble_active()` permettent d'observer ce signal binaire sans faire avancer le temps. Aucun appel à un périphérique haptique, calcul d'intensité ou événement système n'est introduit. Un futur adaptateur pourra observer le signal ; la restitution de sa modulation et les éventuelles files d'événements restent hors périmètre. Le bus de référence, les accès CPU et DMA, la validation ROM et le comportement de la RAM absente restent inchangés. La sonde ROM accepte désormais les variantes à vibration. La RAM du type 1E n'est pas encore persistante.

Sources : [Pan Docs, MBC5](https://gbdev.io/pandocs/MBC5.html), [The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), et [RavenCore 473eeb0, mbc5.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc5.hpp) pour la distinction entre le bit du moteur et la banque RAM. Le signal est dérivé du registre existant sans dupliquer l'état.

Preuves : cgb_rumble couvre les trois types à vibration, les en-têtes incohérents, les trois tailles RAM, les 256 valeurs écrites au registre, l'adresse de début et de fin de la fenêtre, l'activation indépendante de la RAM, l'absence de RAM, les instances indépendantes, le maintien de la sélection ROM haute, la distinction des banques 0 et 8 sur MBC5 standard, les transferts OAM DMA/GDMA en vitesse normale et double, et un programme original qui active puis arrête le moteur avec les cycles attendus. Les 25 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques et rejet de tailles RAM invalides. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : interface d'export et d'import de la RAM des cartouches à batterie, sans accès disque dans le cœur. Le format persistant du RTC et le temps hors émulation seront traités séparément.


## RAM batterie de cartouche (phase 2)

La [CI 52179161956](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52179161956) du MBC5 à vibration a réussi sur Linux et Windows, ainsi qu'en compilation Android ; le job macOS reste à confirmer.

Cartridge conserve le bit de présence batterie issu de l'en-tête validé. Les cartouches 03 (MBC1), 06 (MBC2), 10 et 13 (MBC3), 1B et 1E (MBC5) exposent leur RAM persistante. Le type 0F, doté d'une batterie mais sans RAM externe, ne propose aucun transfert RAM ; son RTC sera traité séparément. Les cartouches sans batterie et les images synthétiques sans validation ne proposent pas cette interface.

L'interface interne est disponible sur Cartridge et Bus :
- `battery_ram_size()` retourne le nombre d'octets requis, ou zéro en l'absence de RAM batterie.
- `export_battery_ram(std::span<std::uint8_t>)` copie la RAM physique dans le tampon fourni.
- `import_battery_ram(std::span<const std::uint8_t>)` restaure la RAM depuis le tampon fourni.

Les deux transferts retournent false sans modifier le tampon de sortie ni la RAM lorsque la taille est incorrecte ou lorsque la taille attendue vaut zéro. Une taille exacte et non nulle est requise. L'ordre est celui des banques physiques, du premier au dernier octet, sans en-tête ni registre. Le MBC2 utilise 512 octets, un nibble bas par cellule ; le nibble haut est ignoré à l'import et nul à l'export. Le format brut est un contrat interne de transfert, pas un format d'état instantané ni une promesse de compatibilité avec tous les fichiers .sav.

Les limites d'activation RAM, sélections de banques, registres RTC et vibration restent inchangés pendant un transfert. Aucun cycle émulé, allocation de tampon ou accès disque n'est ajouté par ces fonctions. Les appels doivent être effectués à une frontière d'exécution par le propriétaire du cœur, sans accès CPU concurrent ; le futur adaptateur identifiera la ROM associée aux données, choisira le fichier et gérera la persistance. Il n'y a pas de détection d'identité ROM, checksum de sauvegarde, suivi de modifications ni écriture automatique sur disque. Le RTC et le temps hors émulation ne sont pas inclus dans la RAM exportée.

Sources : [Pan Docs, The Cartridge Header](https://gbdev.io/pandocs/The_Cartridge_Header.html), [RavenCore 473eeb0, cartridge.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge.hpp), [cartridge_header.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/cartridge_header.hpp) et [mbc2.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc2.hpp). La représentation brute des cellules est adaptée à la RAM interne de MBC2 et au stockage de CorvusCore. Contrairement à l'import partiel de RavenCore, CorvusCore exige la taille exacte et refuse les données tronquées ou trop longues.

Preuves : cgb_battery vérifie toutes les variantes batterie et leurs tailles RAM, l'absence de transfert sur les cartouches non persistantes et le RTC seul, la restauration dans une nouvelle instance, chaque octet de chaque banque, l'indépendance des registres, les tampons tronqués, trop longs et vides, l'absence de modification après refus, les nibbles et miroirs MBC2, ainsi que l'observation CPU et OAM DMA des données restaurées aux deux vitesses. Les 26 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions de la sonde ROM sont conservées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : persistance du RTC MBC3 déterministe, distincte de la RAM brute, avec validation des compteurs et de la fraction de seconde avant restauration. Aucun rattrapage de l'heure hôte sans décision explicite.


## Persistance du RTC MBC3 (phase 2)

La [CI 52180315163](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52180315163) de la RAM batterie a réussi sur Linux et Windows, ainsi qu'en compilation Android ; le job macOS reste à confirmer.

Cartridge et Bus exposent `battery_rtc_size()`, `export_battery_rtc(std::span<std::uint8_t>)` et `import_battery_rtc(std::span<const std::uint8_t>)` sur le même principe que les transferts RAM, sans allocation ni cycle émulé. Seuls les types 0F et 10 possèdent un RTC batterie. Le type 0F est utilisable avec cette interface même en l'absence de RAM externe.

Bloc RTC indépendant, version 1 (10 octets) :
- Octet 0 : version 1.
- Octets 1 à 5 : registres vivants secondes, minutes, heures, jour bas, jour haut (bit jour 8, Halt et Carry).
- Octets 6 à 9 : phase fractionnaire en dots, entier non signé de 32 bits little-endian.

Le bloc est encodé explicitement sans sérialiser la disposition mémoire d'une structure C++. L'import exige la taille et la version exactes, le respect des masques 3F/3F/1F/FF/C1 et une phase strictement inférieure à 4 194 304 dots. Les valeurs hors plage calendaire mais représentables par les bits du matériel restent acceptées, conformément au comportement existant du RTC. Une erreur laisse l'intégralité de l'état inchangée. Un export refusé ne modifie pas le tampon. Le bloc ne contient ni date hôte ni format de fichier global ; il n'est pas compatible avec le pied RTC de RavenCore et ne prétend pas être un fichier .sav standard.

L'export n'effectue pas de latch. L'import restaure les registres vivants et la phase sans modifier la copie verrouillée, son armement, la sélection ROM/RAM/RTC ou l'activation RAM. Une nouvelle instance conserve sa copie verrouillée initiale jusqu'à la commande 00/01 ; la sauvegarde batterie n'est pas un état instantané. Le signal Halt suspend également la fraction restaurée. Carry reste sticky et la reprise après le jour 511 suit les règles existantes. La RAM et le RTC sont transférés séparément. Comme les transferts RAM, ces opérations sont réservées au propriétaire du cœur à une frontière d'exécution. Aucun accès disque, rattrapage du temps hors émulation, contrôle d'identité ROM ou checksum global n'est introduit.

Source : [RavenCore 473eeb0, mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) consulté pour la distinction entre horloge vivante et latch ainsi que l'encodage little-endian. CorvusCore utilise un bloc distinct sans époque hôte, adapté à son horloge en dots. Les masques et les comportements matériels restent ceux de la tranche RTC précédente.

Preuves : cgb_rtc_battery vérifie les types avec et sans RTC, le format octet par octet, les tailles et versions invalides, les bits réservés, la phase hors limite, l'atomicité du refus, la reprise exacte dans une nouvelle instance, Halt et Carry lors du passage jour 511 vers 0, les valeurs hors plage représentables, l'indépendance RAM/latch/armement et sélection ROM et la reprise d'une seconde aux deux vitesses sans cycle de transfert. Les 27 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions de la sonde ROM sont conservées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : démarrage CGB sans BIOS propriétaire, avec état post-boot de référence ; les états instantanés versionnés et l'adaptateur de sauvegarde sur disque restent à développer.


## Démarrage sans BIOS propriétaire (phase 2)

La [CI 52180730701](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52180730701) du RTC batterie a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`Bus::BootProfile::cgb_post_boot` sélectionne un profil de référence CGB natif pour les images validées (en-têtes CGB 80 ou C0). L'interpréteur initialise son état d'après le profil du bus, sans chemin de démarrage indépendant. Le profil `test_entry` reste le défaut des constructeurs internes afin de conserver les preuves synthétiques existantes. La sonde ROM sélectionne explicitement le profil post-boot et accepte l'option `--test-entry` après le budget pour reproduire son ancien comportement. Les images synthétiques sans en-tête ne peuvent pas sélectionner le profil post-boot.

Registres CPU au point d'entrée : AF=1180, BC=0000, DE=FF56, HL=000D, PC=0100 et SP=FFFE. IME, EI différé, HALT et STOP restent désactivés. Le compteur de dots, les M-cycles, la FIFO audio et le compteur de trames commencent à zéro. Aucun code de démarrage, BIOS, logo ni son de démarrage n'est incorporé ou exécuté.

Valeurs matérielles du profil :
- IF=E1, IE=00, JOYP=CF sans touche ; DIV commence à 2674 (phase choisie selon le profil RavenCore), TIMA/TMA=00, TAC=F8.
- LCDC=91, LY=00, STAT=86 (ligne 0 en mode 2, coïncidence LYC=0), SCX/SCY/WX/WY=00. Ce point de départ PPU est une approximation déterministe, pas le timing exact de la fin de chaque révision de BIOS.
- KEY1=7E, VBK=FE, SVBK=F8 (valeur 0 sélectionne effectivement WRAM 1) ; registre OAM DMA=00 sans transfert actif, VDMA inactif.
- Les palettes BG sont blanches (FF dans chaque octet) ; la palette OBJ, WRAM, VRAM, HRAM, RAM d'onde et OAM sont initialisées à zéro par convention. Les indices de palette restent à zéro. Aucune donnée graphique de démarrage n'est reconstruite.
- APU alimenté, NR52=F1, NR11=BF, NR12=F3, NR50=77, NR51=F3 ; CH1 reste actif mais volume numérique nul (enveloppe épuisée). Le filtre est initialisé à sa charge DC d'équilibre afin de ne pas produire de transitoire artificiel. Les autres canaux sont inactifs et les phases internes sont des valeurs de référence, non une reconstruction du carillon.

Les initialisations opèrent directement sur les composants lors de la construction, sans écritures CPU cadencées ni déclenchement de DMA. Les registres non implémentés (notamment série, infrarouge, registres DMG et contrôle d'un BIOS) ne sont pas ajoutés par cette tranche. Le DIV dépend du modèle et du programme de démarrage ; la phase choisie n'est pas une garantie pour une cartouche quelconque. Les valeurs RAM non initialisées et les états internes PPU/APU réels restent à confronter à la machine physique.

Sources : [Pan Docs, Power-Up Sequence](https://gbdev.io/pandocs/Power_Up_Sequence.html), [Palettes](https://gbdev.io/pandocs/Palettes.html) ; [RavenCore 473eeb0, machine.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/machine/machine.hpp), [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/timers/timer.hpp) et [apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) pour les registres CPU, la phase DIV choisie et l'état du canal 1 sans relancer son enveloppe. Implémentation adaptée aux composants CorvusCore, sans reprise de données de logo ni de séquence sonore.

Preuves : cgb_boot contrôle les deux indicateurs CGB, les registres CPU et matériels, la conservation du profil historique, le refus du profil post-boot sur une image synthétique non validée, la phase DIV, le démarrage sans DMA ni cycle fantôme, l'exécution d'un programme original qui observe A et la pile, deux instances qui produisent la même première trame blanche et l'absence de signal audio de démarrage. Les 28 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Sonde vérifiée en configurations stricte et instrumentée sur ROM synthétiques avec le nouveau profil, le profil historique et le rejet d'option invalide. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : états instantanés versionnés par sous-ensembles vérifiables, puis restauration complète de la machine ; le format de sauvegarde sur disque et la validation matérielle restent séparés.

## État instantané CPU SM83 v1 (phase 2)

La [CI 52181672136](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52181672136) du profil post-boot a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`Cpu::export_state` et `Cpu::import_state` échangent un bloc fixe de `Cpu::snapshot_size` (14 octets) à une frontière de `step()`, sans allocation, sans avancer le temps, ni modifier la mémoire ou les interruptions. Format indépendant de l'alignement, des pointeurs, de la taille des booléens et de l'endianité de l'hôte :

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-8 | A, F, B, C, D, E, H, L |
| 9-10 | SP little-endian |
| 11-12 | PC little-endian |
| 13 | Bits 0-4 : IME, EI différé, HALT, HALT bug, STOP ; bits 5-7 réservés à zéro |

Les deux opérations refusent toute taille différente de 14, sans écriture partielle. L'import refuse une version inconnue, les quatre bits bas de F non nuls, les bits réservés et l'activation simultanée de plusieurs modes HALT, HALT bug et STOP. Les combinaisons IME/EI et IME/HALT bug ne sont pas exclues : elles peuvent apparaître dans des séquences d'instructions. Cette validation structurelle n'impose pas toutes les contraintes d'accessibilité matérielle ni la cohérence interblocs. Aucun champ de profil de démarrage n'est nécessaire au CPU après son initialisation. Les registres IE/IF, le temps, la mémoire, les entrées, la vitesse, les DMA et les périphériques restent dans leurs composants respectifs ; ce bloc ne permet pas à lui seul de restaurer la machine.

[RavenCore 473eeb0, cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp) consulté pour l'inventaire des registres et indicateurs persistés. Nouveau format compact spécifique à l'état CorvusCore, sans reprise du BinaryWriter/BinaryReader ni du champ locked absent de son interpréteur.

Preuves : cgb_cpu_state teste les octets du format, les registres 8/16 bits, les refus de taille, de version, de bits et de modes incompatibles sans altération du CPU ni du bus. Deux instances avec des bus équivalents rejouent les instructions, l'activation différée de IME, l'interruption avec pile, les accès WRAM, HALT, HALT bug et STOP avec réveil JOYP après restauration du seul CPU. Les 29 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions de la sonde ROM sont conservées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état des interruptions et de la mémoire du bus, puis cartouche, timers, DMA, entrées, PPU et APU avant un format machine complet et atomique. La persistance sur disque pourra utiliser Rust à cette frontière, sans le faire intervenir dans la boucle matérielle.

## États instantanés des interruptions et de la mémoire du bus v1 (phase 2)

La [CI 52182253579](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52182253579) du bloc CPU a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`InterruptController::export_state` et `import_state` échangent 3 octets : version 1, IE (8 bits), IF interne (5 bits). Les bits 5-7 de IF sont réservés à zéro dans le bloc, et restent lus à 1 par le CPU. L'import vérifie la taille, la version et les bits réservés avant de modifier IE et IF. Il n'acquitte et ne déclenche aucune interruption.

`Bus::export_memory_state` et `import_memory_state` transfèrent la mémoire physique et ses sélecteurs, sans allocation interne ni cycle ajouté. Le bloc de 49442 octets (`Bus::memory_snapshot_size`) est ordonné ainsi :

| Octets (offset décimal inclusif) | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-2 | SVBK brut (0 à 7), VBK (0 à 1) |
| 3-32770 | WRAM, banques 0 à 7, 4096 octets chacune |
| 32771-49154 | VRAM, banques 0 et 1, 8192 octets chacune |
| 49155-49314 | OAM, 160 octets |
| 49315-49441 | HRAM, 127 octets |

SVBK=0 est conservé distinct de SVBK=1 même si les deux sélectionnent la banque 1. Les miroirs WRAM ne sont pas dupliqués. Toute taille, version ou valeur de sélecteur invalide est refusée avant la première mutation. Les octets de RAM sont tous autorisés, y compris les bits non utilisés de certains attributs OAM. L'export refuse les tailles incorrectes sans écriture partielle.

Ces deux blocs et le bloc CPU s'échangent à une frontière de step(), et ne constituent pas encore un état instantané machine. L'import de mémoire ne passe pas par les accès CPU cadencés et ne déclenche ni DMA ni effet de bord de registre. Les palettes et leurs indices appartiennent au futur bloc PPU ; l'état des fetchers, du LCD, de la cartouche, des horloges (dots, M-cycles, KEY1), des timers, DMA, entrées et APU reste inchangé. Pour une restauration complète, ces composants devront être restaurés ensemble avec validation de cohérence avant reprise, notamment lorsque le LCD ou un DMA est actif.

[RavenCore 473eeb0, memory_bus.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/memory/memory_bus.hpp) et [interrupt_controller.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/interrupts/interrupt_controller.hpp) consultés pour les données persistées et la distinction entre IF interne et IF lu. Format et périmètre adaptés aux responsabilités de CorvusCore, où VRAM et OAM résident dans le bus.

Preuves : cgb_memory_state contrôle les formats exacts, toutes les banques et les miroirs, les extrémités, la conservation de chaque octet du bloc, les rejets atomiques, l'indépendance du temps, des IRQ, du timer, de KEY1 et des palettes. La reprise conjointe CPU/mémoire/IRQ sur deux bus équivalents vérifie le déclenchement de l'IRQ, la pile, une lecture de WRAM bancarisée et l'identité des états et cycles après reprise. Les 30 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales MBC5 des tranches récentes ne sont pas présentes dans cet environnement, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : bloc cartouche versionné, incluant la RAM volatile et batterie, les registres de banques et le RTC vivant/verrouillé ; l'identité de la cartouche et la validation complète seront nécessaires à la restauration machine.

## État instantané de la cartouche v1 (phase 2)

La [CI 52184003912](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52184003912) des blocs mémoire et IRQ a réussi sur Linux, Windows et macOS, ainsi qu'en compilation Android.

`Cartridge::snapshot_size`, `export_state` et `import_state` échangent un bloc de taille exacte selon le contrôleur et la RAM physique. Le bus expose les opérations `cartridge_snapshot_size`, `export_cartridge_state` et `import_cartridge_state` sans avancer les cycles ni modifier les autres composants. Le bloc contient, dans l'ordre :

- En-tête de 4 octets : version 1, type de cartouche, code taille ROM, code taille RAM. Pour une image synthétique sans validation d'en-tête : 1, FF, 0, 0.
- Registres propres au contrôleur selon la table ci-dessous.
- RAM externe physique intégrale, dans l'ordre des banques, indépendamment du verrou d'accès et de la présence d'une batterie. Pour MBC2, les cellules internes sont déjà comprises dans son bloc.

| Contrôleur | Octets du contrôleur | Champs dans l'ordre |
| --- | --- | --- |
| ROM-only | 0 | Aucun |
| MBC1 | 4 | LOW (5 bits), HIGH (2 bits), mode avancé, activation RAM |
| MBC2 | 514 | Banque ROM brute (4 bits), activation RAM, 512 cellules (4 bits chacune) |
| MBC3 sans RTC | 3 | Banque ROM brute (7 bits), sélection RAM/RTC (4 bits), activation RAM |
| MBC3 avec RTC | 19 | Les 3 précédents, puis le bloc RTC de 16 octets |
| MBC5 | 4 | Banque ROM 9 bits little-endian, registre RAM/rumble brut (4 bits), activation RAM |

Le RTC inclut le bloc batterie v1 existant de 10 octets (version, 5 registres vivants et phase en dots little-endian), puis les 5 registres verrouillés et l'armement du latch (0 ou 1). Les valeurs calendaires hors plage mais représentables restent autorisées, conformément au modèle existant. Les formats batterie restent inchangés.

Le bloc refuse tailles, versions, géométries, indicateurs, registres ou cellules incompatibles avant toute mutation. Le bit de vibration est restauré avec le registre RAM du MBC5 à vibration ; sur MBC5 standard il est un bit de sélection RAM. Les sélecteurs bruts non câblés et le choix zéro restent distincts des banques effectivement mappées. La ROM n'est ni copiée ni modifiée. Le contrôle de géométrie ne garantit pas l'identité des octets de la ROM : cette vérification reste un prérequis du futur format machine. Le bloc est destiné à une restauration sur la même image de cartouche, à une frontière de step().

Sources : RavenCore 473eeb0, [mbc1.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc1.hpp), [mbc2.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc2.hpp), [mbc3.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc3.hpp) et [mbc5.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cartridge/mbc5.hpp) consultés pour l'inventaire des registres persistés. Nouveau format adapté à la variante de contrôleur CorvusCore et à l'horloge en dots, sans reprendre les interfaces BinaryReader/BinaryWriter.

Preuves : cgb_cartridge_state vérifie la taille et la géométrie, le format des registres, les refus atomiques, la RAM volatile MBC1 et MBC2, les miroirs MBC2, le RTC vivant/verrouillé MBC3 et sa reprise au passage jour 511 vers 0 avec Carry, le MBC5 banque 256 avec vibration et son mode standard à 16 banques RAM, ainsi que l'indépendance du temps et de la mémoire du bus. Les 31 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané des horloges du bus (M-cycles, dots, KEY1, transition de vitesse) et timer, puis DMA, entrées, PPU et APU avant la restauration complète de la machine.

## État instantané des horloges et du timer v1 (phase 2)

La [CI 52185318931](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52185318931) du bloc cartouche a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer.

`Bus::export_clock_state` et `import_clock_state` échangent ensemble les compteurs du bus, KEY1 et le timer à une frontière de step(), dans un bloc fixe de `Bus::clock_snapshot_size` (27 octets). Aucun tick, reset DIV, déclenchement d'IRQ ou appel de séquenceur APU n'est exécuté lors de l'import.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 du bloc horloges |
| 1-8 | Compteur M-cycles, uint64 little-endian |
| 9-16 | Compteur dots, uint64 little-endian |
| 17-18 | Périodes restantes de la transition KEY1, uint16 little-endian (0 à 2050) |
| 19 | Bit 0 : double vitesse ; bit 1 : armement KEY1 ; autres bits réservés à zéro |
| 20-26 | Bloc timer v1 (7 octets) |

Le sous-bloc `Timer::export_state` / `import_state` de 7 octets contient dans l'ordre : version 1, DIV 16 bits little-endian (y compris les bits non lus), TIMA, TMA, TAC brut (3 bits), phase de recharge (0 : normale, 1 : débordement en attente, 2 : cycle de recharge). Les états A et B sont exclusifs ; A exige TIMA=0, B exige TIMA=TMA. La phase de DIV complète est nécessaire pour reprendre les fronts du timer et ceux du séquenceur DIV-APU.

Les tailles, versions, bits réservés, dots impairs, compteurs de transition au-delà de 2050 et armement simultané à une transition active sont refusés avant mutation. Le timer est validé avant les autres affectations ; aucun refus ne peut survenir après sa restauration. La durée de transition partage la même constante que le chemin normal STOP/KEY1. Les compteurs de temps de la machine sont restaurés, pas avancés ; leurs relations historiques et leurs dépendances avec le CPU, l'APU, les DMA et le PPU ne sont pas exhaustivement vérifiées par ce bloc. IF/IE, JOYP, mémoire, cartouche, APU et PPU restent indépendants et devront être cohérents au moment de la restauration complète.

[RavenCore 473eeb0, timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/timers/timer.hpp) et [machine.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/machine/machine.hpp) consultés pour les registres et les états de recharge et de transition. Format adapté aux frontières de M-cycle de CorvusCore et à ses compteurs de dots.

Preuves : cgb_clock_state vérifie les formats exacts, le DIV post-boot, les compteurs 64 bits, les refus atomiques de tailles, versions, flags et phases, la restauration sans IRQ immédiate, la reprise des cycles A/B du timer et les écritures TIMA/TMA pendant le cycle de recharge. Les transitions normale/double vitesse puis double/normale sont restaurées avec 1927 périodes restantes ; deux CPU comparent leurs états et leurs horloges à chaque step(), jusqu'à la reprise des instructions. Les 32 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : états instantanés des DMA, incluant la progression des transferts OAM et GDMA/HDMA, puis entrées, PPU et APU avant la restauration complète de la machine.

## État instantané des DMA v1 (phase 2)

La [CI 52186123633](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52186123633) du bloc horloges/timer a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer.

`Bus::export_dma_state` et `import_dma_state` échangent ensemble les deux contrôleurs DMA à une frontière de step(), dans un bloc fixe de `Bus::dma_snapshot_size` (17 octets) : version 1 du bloc bus, puis bloc OAM DMA v1 (6 octets), puis bloc VDMA v1 (10 octets). Les contrôleurs sont de petits objets valeur ; l'import valide deux copies avant d'affecter l'état réel. Aucun tick, copie d'octet vers OAM/VRAM, notification HBlank ou avance de temps n'est effectué à l'import.

| Octets du bloc bus | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-6 | OAM : version, FF46 brut, source uint16 LE, index (0 à 160), flags (bit 0 demande, bit 1 préparation, bit 2 actif) |
| 7-16 | VDMA : version, source, destination (offset VRAM), octets restants, octets restants du bloc courant (4 uint16 LE), flags (bit 0 actif, bit 1 HDMA, bit 2 premier dot de copie effectué) |

Pour OAM, la page demandée et la source du transfert actuel restent distinctes lors d'un redémarrage. L'import vérifie l'alignement et la plage de source, l'index, la cohérence de l'activité et de la demande, les bits réservés et l'égalité page/source lorsque le transfert est actif sans nouvelle demande. FF46 au repos peut conserver la valeur initiale FF.

Pour VDMA, GDMA actif exige un compteur de bloc égal au nombre total d'octets restants. HDMA actif exige un bloc de 0 à 16 octets, cohérent avec le reste du transfert ; zéro représente l'attente de HBlank. La phase intermédiaire de copie est conservée. Le contrôle de la plage de source autorisée est partagé avec le lancement normal ; un transfert actif ne peut pas avoir une destination hors de la banque VRAM. Les états inactifs incluent l'annulation HDMA et la fin de banque avec longueur résiduelle. Les écritures partielles des registres VDMA au repos sont préservées, même lorsqu'elles ne permettent pas de lancer immédiatement un transfert, notamment FF54 après la fin de banque (destination jusqu'à 20F0). Les tailles, versions, flags, compteurs et combinaisons incohérents sont refusés sans modifier aucun contrôleur.

Le bloc contient les registres et la progression, pas les octets déjà copiés : ils appartiennent au bloc mémoire. La cohérence avec les banques, le CPU, les horloges et les phases PPU/HBlank doit être assurée par la future restauration machine. Aucun changement de comportement DMA normal n'est introduit par ce format.

Sources : RavenCore 473eeb0, [oam_dma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/oam_dma.hpp) et [hdma.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/dma/hdma.hpp), consultés pour les registres persistés et les contraintes de cohérence. Format adapté au modèle CorvusCore (OAM par M-cycle, VDMA par dot, mémoire vidéo dans le bus).

Preuves : cgb_dma_state contrôle le format, la taille et la validation atomique conjointe, le redémarrage OAM sur une autre source et les conflits de bus, le GDMA partiel avec CPU bloqué aux deux vitesses, la reprise HDMA en attente et entre les deux dots de copie, l'annulation y compris entre ces deux dots, le HBlank réel sur deux bus à phase PPU équivalente, la fin de banque et les registres partiellement écrits. Les 33 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané JOYP, incluant la sélection des lignes, les touches pressées et le réveil STOP en attente, puis PPU et APU avant la restauration complète de la machine.

## État instantané JOYP v1 (phase 2)

La [CI 52187000873](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52187000873) du bloc DMA a réussi sur Linux et macOS et en compilation Android ; Windows reste à confirmer.

`Joypad::export_state` et `import_state` échangent un bloc fixe de `Joypad::snapshot_size` (4 octets), exposé par le bus via `joypad_snapshot_size`, `export_joypad_state` et `import_joypad_state`.

| Octet | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1 | Sélection brute JOYP, bits 4 et 5 uniquement |
| 2 | Touches pressées, bits 0 à 3 droite/gauche/haut/bas, bits 4 à 7 A/B/Select/Start |
| 3 | Réveil STOP en attente (0 ou 1) |

La taille exacte, la version, les bits réservés de sélection et la valeur booléenne du réveil sont validés avant toute mutation. Les huit bits des touches sont tous utilisables, y compris les touches de la rangée non sélectionnée. Les lignes JOYP lues sont dérivées des sélections et des touches, non dupliquées dans le bloc. L'import restaure les champs directement, sans appeler write/set_buttons, donc sans créer de front descendant, demander une IRQ ou avancer le temps. Le réveil mémorisé peut rester actif après relâchement des touches ou acquittement de IF ; ces états sont donc autorisés. IF/IE, l'horloge et l'état STOP du CPU appartiennent à leurs propres blocs.

[RavenCore 473eeb0, joypad.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/input/joypad.hpp) consulté pour l'inventaire des champs persistés, le masque de sélection et le latch de réveil STOP. Format compact spécifique à CorvusCore, qui stocke les huit boutons dans un octet.

Preuves : cgb_joypad_state vérifie le format exact, le profil post-boot, les rejets atomiques, les 2048 combinaisons de sélection, de touches et de réveil, les fronts après restauration, la consommation unique du réveil et la reprise conjointe CPU/IRQ/horloges/JOYP pendant STOP avec appui masqué et appui fugitif relâché après acquittement de IF. L'import n'altère ni la mémoire ni les cycles du bus. Les 34 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : états instantanés PPU par sous-ensembles, en commençant par LCD/STAT et les palettes, puis les fetchers et FIFO BG/OBJ, le rendu et l'APU avant la restauration complète de la machine.

## État instantané LCD/STAT et palettes CGB v1 (phase 2)

La [CI 52188922559](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52188922559) du bloc JOYP a réussi sur Linux et en compilation Android ; Windows et macOS restent à confirmer.

`Bus::export_lcd_palette_state` et `import_lcd_palette_state` échangent ensemble les registres de balayage LCD et les deux RAM de palettes, dans un bloc fixe de `Bus::lcd_palette_snapshot_size` (141 octets) : version bus 1, bloc LCD v1 (8 octets), puis les blocs BG et OBJ v1 (66 octets chacun).

| Octets du bloc bus | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-8 | LCD : version, LCDC, sélections STAT (bits 3-6), LYC, ligne interne (0 à 153), dot uint16 LE (0 à 455), flags (bit 0 dessin terminé, bit 1 ligne STAT mémorisée) |
| 9-74 | Palette BG : version, index brut BCPS (bit 6 réservé à zéro), 64 octets de RAM |
| 75-140 | Palette OBJ : version, index brut OCPS (bit 6 réservé à zéro), 64 octets de RAM |

Le mode LCD et LY visible sont dérivés de l'état de balayage, notamment LY=0 à partir du dot 4 de la ligne interne 153. Le marqueur de fin de dessin ne peut être présent que sur une ligne visible, LCD actif, après le début du mode 3. Le signal STAT restauré doit correspondre à la combinaison de sources du modèle : le calcul est commun avec le chemin normal de mise à jour. L'import vérifie les contraintes sur un état LCD temporaire, sans appeler write_control, update_stat ni déclencher d'IRQ ou de notification HBlank. La restauration du niveau STAT haut après acquittement de IF ne génère donc pas de nouvelle requête.

Les palettes conservent leur auto-incrément et tous les octets bruts, même le bit haut non utilisé par le RGB555. L'import ne passe pas par les registres d'accès palette. Le bus valide d'abord les deux petits états temporaires de palette, puis l'import atomique du LCD, avant de remplacer les palettes. Toute taille, version, valeur réservée ou incohérence est refusée sans mutation des trois composants.

Ces blocs ne contiennent ni VRAM/OAM (bloc mémoire), ni registres de défilement/fenêtre, compteurs de trames, framebuffer ou états des fetchers et FIFO (futurs blocs de rendu). Le moteur graphique n'est pas réinitialisé par l'import LCD/palettes. Une reprise à une frontière de step() exige donc un pipeline déjà équivalent ou sa future restauration conjointe ; les dépendances temporelles avec les DMA et les IRQ restent également à traiter au niveau machine.

[RavenCore 473eeb0, ppu_state.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/ppu/ppu_state.hpp) consulté pour l'inventaire des registres, lignes, dot, signal STAT et RAM couleur persistés. Nouveau format adapté au découpage LCD/palettes/rendu de CorvusCore, sans reprise de ses états matériels non implémentés.

Preuves : cgb_lcd_palette_state contrôle les formats, le profil post-boot, les rejets atomiques des trois sous-blocs, les modes LCD 2/3/0/1, le maintien STAT haut sans requête supplémentaire, le HBlank au dot impair et la dernière ligne VBlank à LY=0, ainsi que l'auto-incrément et l'intégralité des palettes. Deux LCD rejouent leur balayage au dot près et deux bus dont les pipelines sont équivalents poursuivent le rendu de manière identique après restauration LCD/palettes. Les 35 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : sauvegarde du fetcher BG/fenêtre et de sa FIFO, puis fetcher OBJ, état du rendu et framebuffer avant l'APU et la restauration complète de la machine.

## État instantané fetcher BG/fenêtre et FIFO v1 (phase 2)

La [CI 52189516277](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52189516277) du bloc LCD/palettes a réussi sur Linux et macOS et en compilation Android ; Windows reste à confirmer.

`BgFetcher::export_state` et `import_state` échangent un bloc fixe de `BgFetcher::snapshot_size` (45 octets). Ce fetcher est utilisé à la fois pour le fond et pour les tuiles de la fenêtre. Format :

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-3 | Étape (0 tile, 1 low, 2 high, 3 push, 4 sleep), phase (0 ou 1), nombre de pixels utiles (0 à 16) |
| 4-7 | Compteur de tuiles uint32 little-endian |
| 8-9 | Offset VRAM de la ligne de tuile uint16 little-endian |
| 10-12 | Attributs bruts, plan bas, plan haut déjà capturés |
| 13-44 | 16 couples indice couleur (0 à 3), attributs bruts, dans l'ordre de consommation FIFO |

Le compteur utilise explicitement uint32_t ; sur les compilateurs ciblés, le type unsigned précédent était déjà sur 32 bits. Le calcul du défilement et l'incrément du compteur restent inchangés. La représentation ne persiste pas la disposition physique de l'anneau FIFO : les pixels utiles sont exportés dans l'ordre de lecture avec les slots inutilisés à zéro. L'import place les pixels dans le même ordre à partir de la tête 0, sans pousser ni consommer de pixel. Deux états équivalents de la FIFO ont donc le même encodage, indépendamment de la position de la tête de l'anneau.

L'import refuse les tailles ou versions inconnues, une étape ou phase invalide (push impose phase 0), un compte au-delà de 16, un offset impair ou supérieur à 17FE hexadécimal (le plan haut doit rester dans la zone des tuiles), un indice couleur supérieur à 3 et les slots inutilisés non nuls. Les attributs sont préservés intégralement, y compris les bits non utilisés par le rendu. Un bloc push avec moins de pixels qu'au moment du blocage est autorisé : des pixels peuvent avoir été consommés entre deux ticks. La validation précède toute mutation du fetcher.

Le bloc contient seulement le fetcher partagé et sa FIFO, pas la VRAM ni la configuration externe des appels (carte de tuiles, coordonnées et mode d'adressage). La position de sortie, les registres de défilement/fenêtre, l'activation de fenêtre, ses compteurs et le framebuffer restent dans le moteur de rendu. Ils seront intégrés à sa restauration conjointe ; le snapshot du fetcher seul ne constitue pas un état PPU complet.

[RavenCore 473eeb0, ppu_state.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/ppu/ppu_state.hpp) consulté pour les phases de fetch, les données échantillonnées et la FIFO. Nouveau format adapté à la FIFO et aux phases de deux dots de CorvusCore, sans reprise de l'ancienne architecture ni des champs non implémentés.

Preuves : cgb_bg_fetcher_state contrôle les octets du format, le compteur LE, les refus atomiques de tailles, phases, offsets, indices et slots, la reprise entre la capture du plan bas et du plan haut malgré des écritures VRAM intermédiaires, le push bloqué/débloqué et l'ordre logique après bouclage de l'anneau. Le scénario BG/fenêtre restaure le fetcher à chaque dot pendant 420 dots, avec changement de carte, restart, scy simulé et consommation des pixels. Les 36 suites passent avec GCC 14.2.0 C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM jusqu'au MBC3 RTC passent également ; les fixtures locales CLI MBC5 ne sont pas présentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané du fetcher OBJ, des objets sélectionnés en mode 2, de l'arbitrage et de sa FIFO, puis état complet du moteur de rendu et framebuffer.

## État instantané fetcher OBJ et FIFO v1 (phase 2)

La [CI 52190515089](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52190515089) du bloc BG a réussi sur Linux et macOS et en compilation Android, mais échoué sous Windows. La correction MSVC [4cb7786](https://github.com/CorvusSoftware/CorvusCore/commit/4cb778601be2161a566aaf5e4f87abae5afdd1b2) a réussi sous Windows et Linux et en compilation Android ([CI 52193364211](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52193364211), macOS annulé).

`ObjFetcher::export_state` et `import_state` échangent un bloc fixe de `ObjFetcher::snapshot_size` (84 octets).

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-4 | Nombre de lignes sélectionnées, index du prochain objet, alignement restant, phase de fetch |
| 5-6 | Plans bas et haut capturés |
| 7-8 | Tuile précédente uint16 little-endian (FFFF si aucune) |
| 9 | Bit 0 : fenêtre précédente ; bit 1 : fetch actif |
| 10-59 | Dix entrées de 5 octets : X, offset VRAM uint16 little-endian, attributs bruts, priorité OAM |
| 60-83 | Huit entrées FIFO de 3 octets : indice couleur, attributs bruts, priorité OAM, dans l'ordre de consommation |

Le tableau des lignes sélectionnées conserve son ordre exact, y compris la recherche OAM avant le tri de début de dessin. La FIFO est persistée dans l'ordre logique, sans position physique de l'anneau ; l'import normalise sa tête à zéro. Une restauration ne relit pas la VRAM et ne consomme aucun dot.

L'import valide la taille, la version, les bornes des index (0 à 10), les phases (0 à 6), l'alignement restant (0 à 4), les drapeaux et la tuile précédente. Un fetch actif doit désigner un slot existant, mais l'index peut dépasser le nombre sélectionné : reset_line réinitialise la sélection avant start sans effacer le pipeline précédent. Les offsets de tuiles OBJ sont pairs et au plus FFE hexadécimal ; les priorités sélectionnées et non transparentes restent dans 0 à 39. Les lignes inutilisées et slots transparents conservent leurs sentinelles canoniques. Les validations précèdent toute mutation. La cohérence du pipeline avec le mode LCD sera traitée dans la composition du moteur de rendu.

La position X de sortie, SCX, WX, la visibilité de fenêtre, la VRAM et le framebuffer restent externes à ce bloc. Ce n'est pas encore un état PPU complet.

[RavenCore 473eeb0, ppu_state.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/ppu/ppu_state.hpp) consulté pour les champs de sélection, de fetch et de FIFO OBJ. Nouveau format adapté à CorvusCore, sans reprise de l'ancienne architecture.

Preuves : cgb_obj_fetcher_state vérifie le format et les refus atomiques, les plans capturés avec mutation de la VRAM entre les lectures, la priorité OAM et la transparence en superposition, le bouclage de la FIFO, les dix sélections avant tri, le reset en cours de fetch et la reprise à chaque dot avec variation de SCX et de fenêtre. Les 37 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané du moteur de rendu, y compris fenêtre, framebuffer et composition des blocs BG/OBJ, puis APU.

## État instantané du moteur de rendu v1 (phase 2)

La [CI 52261265398](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52261265398) du bloc OBJ est verte sur les quatre cibles (Android : compilation).

`ScanlineRenderer::export_state` et `import_state` composent un bloc fixe de `snapshot_size` (46228 octets). Le bus expose les mêmes octets via `export_renderer_state` et `import_renderer_state`, sans avancer le temps ni déclencher de front LCD ou IRQ.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-4 | SCY, SCX, WY, WX |
| 5-9 | X de sortie (0 à 160), warmup (0 à 25), discard SCX (0 à 7), clip fenêtre (0 à 7), ligne fenêtre (0 à 144) |
| 10 | Bit 0 : fenêtre active ; bit 1 : condition Y de fenêtre |
| 11-18 | Compteur de trames uint64 little-endian |
| 19-63 | Bloc BG/fenêtre v1 de 45 octets |
| 64-147 | Bloc OBJ v1 de 84 octets |
| 148-46227 | 160 x 144 pixels RGB555 uint16 little-endian, dans l'ordre des lignes de l'image |

Le framebuffer inclut les pixels déjà produits, ceux de la trame précédente non encore remplacés et l'image blanche résultant d'une extinction LCD. Les compteurs et les deux pipelines sont conservés sans redémarrage du dessin, tri OAM, capture de tuile ni réévaluation de la fenêtre. La condition Y peut être effacée alors que la fenêtre active est encore mémorisée (écriture LCDC, changement de trame). L'import ne lie donc pas arbitrairement ces deux indicateurs.

La validation porte sur la taille et la version, les bornes des compteurs, les drapeaux et leurs contraintes (pas de discard SCX si fenêtre active, pas de clip si inactive, pas de discard SCX après le premier pixel, aucun warmup/clip après le dernier pixel, compteur de fenêtre égal à 144 uniquement après un dernier pixel), les deux sous-blocs et le bit 15 de chacun des 23040 pixels. Les deux fetchers sont restaurés dans des temporaires et l'image est entièrement contrôlée avant toute mutation. Le bloc ne dépend pas de la représentation mémoire des structures C++ ni de l'endianness de l'hôte.

La VRAM et l'OAM appartiennent au bloc mémoire ; le LCD, STAT et les palettes appartiennent au bloc LCD/palettes. Le rendu peut être restauré seul pour les tests, mais la reprise de machine nécessite ces états pris à la même frontière. La validation croisée des modes LCD et du pipeline ainsi que la composition atomique de l'état PPU restent à traiter.

[RavenCore 473eeb0, ppu_state.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/ppu/ppu_state.hpp) consulté pour la position de transfert, les compteurs de fenêtre, les phases et l'image. Le format CorvusCore utilise son framebuffer RGB555 de référence sans reproduire les deux buffers ni le codec de RavenCore.

Preuves : cgb_renderer_state vérifie la taille, les refus atomiques des champs, des deux sous-blocs et des pixels invalides, le compteur de trames sur 64 bits, les couleurs RGB555, la sélection OAM, la reprise au dot près sur trois lignes avec sprites superposés et fenêtre, la fin de trame, l'extinction LCD et les accès via le bus sans cycle ni IRQ. Les 38 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Après le durcissement du refus du compteur fenêtre, le test ciblé a été recompilé et rejoué dans les deux configurations ; les autres suites ne font pas appel au nouveau bloc. Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : composition et contrôle de cohérence des blocs PPU (LCD, palettes, rendu), puis APU.

## Composition atomique de l'état PPU v1 (phase 2)

La [CI 52262323170](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52262323170) du bloc rendu a réussi sous Windows et Linux et en compilation Android ; macOS reste à confirmer.

`Bus::export_ppu_state` et `import_ppu_state` échangent un bloc fixe de `Bus::ppu_snapshot_size` (46370 octets). Les sous-blocs v1 existants restent inchangés.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-141 | Bloc LCD/STAT et palettes de 141 octets |
| 142-46369 | Bloc rendu de 46228 octets, comprenant BG/OBJ et framebuffer |

L'import valide le LCD et le moteur de rendu dans des temporaires, puis vérifie leurs invariants croisés. L'import existant de LCD/palettes valide les deux banques de couleurs avant toute mutation. Le rendu validé est finalement affecté, sans appel de tick, de changement LCDC ni de notification HBlank. La ligne STAT est restaurée sans provoquer de front supplémentaire et le bus ne modifie aucun registre IRQ. À l'export, une paire LCD/rendu incohérente est refusée avant d'écrire le bloc.

Contrôles structurels entre les composants :

- LCD éteint : framebuffer blanc, compteur de fenêtre et condition Y réinitialisés ; ancien pipeline conservé.
- Mode 2 : sélection OAM dans l'ordre des indices déjà parcourus (dot / 2), sans imposer que X ou le fetch de la ligne précédente soient réinitialisés avant start_drawing.
- Mode 3 : X inférieur à 160, bornes temporelles nécessaires (12 dots de warmup avant le premier pixel et au plus un pixel par dot restant), compteur de fenêtre compatible avec LY, sélection triée par X puis priorité OAM, aucun index de fetch hors des lignes sélectionnées.
- HBlank : dernier pixel produit, dot au moins 252, compteur de fenêtre compatible avec la ligne achevée, aucun fetch OBJ actif ou sprite visible restant à traiter.
- VBlank : dernier pixel produit, compteur fenêtre et condition Y réinitialisés, pipeline OBJ achevé ; LY peut lire zéro sur la dernière ligne VBlank.

La sélection ne peut pas contenir deux fois le même index OAM. Un index de fetch avancé au-delà d'un sprite hors écran à droite est également refusé. Ces invariants ne constituent pas une simulation exhaustive de toutes les suites de stalls possibles ou une validation matérielle. Les sous-blocs isolés peuvent toujours être utilisés indépendamment pour les tests : seul le nouveau bloc PPU garantit leur validation croisée.

La mémoire vidéo et OAM résident toujours dans le bloc mémoire, les contrôleurs DMA dans leur bloc, les horloges et IRQ dans leurs blocs respectifs. Aucun état de cartouche, CPU, APU ou hôte ne fait partie du PPU. Le futur état de machine doit restaurer tous les blocs à la même frontière et contrôler les dépendances avec le DMA.

[RavenCore 473eeb0, ppu_state.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/ppu/ppu_state.hpp) consulté pour les contrôles de modes, de progression et du pipeline OBJ. Composition des états CorvusCore sans reprise des champs propres à l'ancien modèle.

Preuves : cgb_ppu_state contrôle les dimensions et versions, les refus atomiques de sous-blocs et de pixels invalides, l'ordre et la priorité OAM, les incompatibilités LCD/rendu, le temps de dessin insuffisant et le HBlank avec OBJ restant, l'export incohérent sans écriture et l'absence de cycle ou IRQ supplémentaire. Le scénario reprend sur un bus distinct dans les quatre modes LCD pendant une trame en vitesse normale et double, avec transfert séparé de la mémoire, des horloges, du DMA et des IRQ, comparaison des frontières et de l'image, puis extinction et redémarrage en cours de dessin. Les 39 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Après les durcissements des contraintes de temps et de fin de fetch OBJ proposés en revue indépendante, le test ciblé a été recompilé et rejoué dans les deux configurations ; les autres suites ne font pas appel au bloc PPU agrégé. Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : états instantanés de l'APU, en commençant par les canaux Pulse, puis Wave, Noise, mixage, filtre et échantillonnage.

## États instantanés Pulse 1 et 2 v1 (phase 2)

La [CI 52263436181](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52263436181) du bloc PPU a réussi sur Linux et en compilation Android, mais le test cgb_ppu_state a subi un SegFault sous Windows. Le crash est reproduit sous Linux avec une pile limitée à 1 Mio et une compilation de test O0 : la fonction format_and_rejections consomme 1074864 octets de pile selon GCC. La [correction dédiée cbba1e0](https://github.com/CorvusSoftware/CorvusCore/commit/cbba1e0a3ea53d0d210600eb5bde17a5d8756344) place les copies du framebuffer du test dans des vecteurs, sans modifier le cœur ou les assertions. La pile de la fonction passe à 147872 octets et le même test réussit avec la limite de 1 Mio, puis avec ASan/UBSan ; confirmation Windows encore attendue ([CI 52264382106](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52264382106)).

`PulseChannel::export_state` et `import_state` échangent un bloc fixe de `snapshot_size` (21 octets) pour chaque canal, avec identité CH1/CH2. Les deux canaux utilisent le même code ; chacun conserve son état indépendamment.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1 | Bit 0 : CH1 avec sweep, bit 1 : actif, bit 2 : sweep actif, bit 3 : soustraction utilisée, bit 4 : premier échantillon forcé à zéro |
| 2-3 | Registre sweep brut sur 7 bits, duty écrit (0 à 3) |
| 4-5 | Fréquence uint16 little-endian (0 à 2047) |
| 6-7 | Timer résiduel uint16 little-endian (1 à 8203 dots) |
| 8-10 | Position du signal (0 à 7), duty capturé (0 à 3), timer de sweep (0 à 8) |
| 11-12 | Fréquence shadow uint16 little-endian (0 à 2047) |
| 13-16 | Bloc longueur v1 : version, restant uint16 little-endian, activation |
| 17-20 | Bloc enveloppe v1 : version, registre, volume courant, timer |

Les compteurs partagés LengthCounter et VolumeEnvelope encapsulent leur propre format v1 de quatre octets. La longueur accepte 0 à 64 pour Pulse/Noise et 0 à 256 pour Wave selon la borne du canal appelant ; le volume est dans 0 à 15 et son timer dans 0 à 9 (pace zéro et retard d'un top au déclenchement précédant l'étape 7). Les registres peuvent changer sans recharger immédiatement le timer ou le volume courant.

Le timer de période peut dépasser la période courante après une écriture de fréquence ou un redéclenchement. Sa borne de 8203 couvre 8192 dots de période, huit dots de démarrage et jusqu'à trois dots de phase résiduelle. Un timer nul est interdit, même lorsque le canal est inactif. Le duty capturé est indépendant du duty écrit ; le premier échantillon forcé à zéro n'a pas encore avancé la position ni capturé le duty.

L'import refuse une taille, version, identité ou drapeau inconnus, les valeurs hors bornes, un timer de sweep nul si le sweep est actif, un latch de soustraction sans sweep actif, une fréquence shadow non nulle avant le premier trigger de sweep, et tout registre/compteur de sweep sur CH2. Un canal actif doit disposer d'un DAC activé, d'une enveloppe démarrée et d'une longueur non nulle. Les sous-blocs sont validés dans des temporaires avant toute mutation. La restauration n'appelle ni trigger ni top de longueur, d'enveloppe ou de sweep, et ne produit aucun échantillon.

Les blocs ne contiennent pas le séquenceur DIV-APU, NR50/NR51/NR52, Wave, Noise, le filtre ni l'échantillonneur. Leur composition et leur cohérence avec la phase du bus seront traitées lors de l'état APU complet. Aucun format persistant de machine n'est encore exposé.

[RavenCore 473eeb0, square_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/square_channel.hpp) consulté pour les champs de longueur, enveloppe, timer, duty, sweep et fréquence shadow. Nouveau format adapté à CorvusCore, sans reprise des accumulateurs ou du codec de RavenCore.

Preuves : cgb_pulse_state contrôle les sous-blocs partagés (y compris la longueur 256 de Wave), les octets du format, l'identité CH1/CH2, les refus atomiques, le latch negate, le premier échantillon, le timer maximal, le duty capturé, l'extra top de longueur, la reprise de l'enveloppe, le profil post-boot et le débordement du sweep. Un scénario déterministe restaure chaque canal avant 5000 opérations de registres, ticks et tops, puis compare ses états et sorties numériques. Les 40 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané du canal Wave (CH3), puis Noise, mixage, filtre et échantillonnage.

## État instantané Wave v1 (phase 2)

Les [CI 52264382106](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52264382106) (correction de la pile du test PPU) et [52264565220](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52264565220) (Pulse) sont vertes sur les quatre cibles (Android : compilation), Windows compris.

`WaveChannel::export_state` et `import_state` échangent un bloc fixe de `snapshot_size` (29 octets).

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1 | Bit 0 : canal actif ; bit 1 : DAC activé |
| 2-3 | Fréquence uint16 little-endian (0 à 2047) |
| 4-5 | Timer résiduel uint16 little-endian (1 à 4102 dots) |
| 6-8 | Code volume (0 à 3), position (0 à 31), tampon numérique non atténué (0 à 15) |
| 9-12 | Bloc longueur v1 de 4 octets, avec borne de 256 |
| 13-28 | 16 octets de RAM d'onde physique, par adresse croissante |

Le tampon numérique est indépendant de la RAM physique et du code volume : une écriture aliasée de la RAM active ne modifie pas l'échantillon déjà lu, et un trigger remet la position à zéro sans effacer le tampon. Le timer garde sa valeur résiduelle après une écriture de fréquence ; sa borne de 4102 inclut les 4096 dots de période maximale et les six dots du délai de trigger. L'export lit les seize octets physiques sans passer par l'alias CPU. L'import restitue tous ces octets, même si le canal est inactif ou le DAC éteint.

L'import refuse les tailles, versions et drapeaux inconnus, les valeurs hors des bornes, un timer nul, un canal actif sans DAC ou sans longueur restante, et un tampon non nul alors que le DAC est désactivé. L'expiration de longueur laisse le tampon mémorisé lorsque le DAC reste actif ; cet état est autorisé. Le sous-bloc longueur est validé dans un temporaire avant toute mutation. La restauration n'appelle ni trigger ni tick, ne relit pas la RAM et ne réinitialise pas le volume. Elle n'inclut ni DIV-APU, ni NR52, ni mixage ou échantillonnage ; ces composants seront composés à une étape ultérieure.

[RavenCore 473eeb0, wave_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/wave_channel.hpp) consulté pour les champs RAM, longueur, fréquence, timer, position et tampon. Nouveau bloc adapté au modèle natif CGB de CorvusCore, sans reprise de l'accumulateur ni du codec de RavenCore.

Preuves : cgb_wave_state vérifie les octets du format, la longueur 256, les refus atomiques de tailles et de champs, la différence entre RAM physique, alias et tampon, le trigger et son délai résiduel, le bouclage des 32 échantillons, le mute, le délai maximal malgré une écriture de fréquence, l'expiration et la recharge courte à 255, la coupure du DAC et le reset conservant la RAM. Un scénario déterministe restaure avant 5000 opérations et compare l'état, les registres et la sortie numérique. Les 41 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané du canal Noise (CH4), puis mixage, filtre et échantillonnage.

## État instantané Noise v1 (phase 2)

La [CI 52265624651](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52265624651) du bloc Wave a réussi sur Windows et Linux et en compilation Android ; macOS reste à confirmer.

`NoiseChannel::export_state` et `import_state` échangent un bloc fixe de `snapshot_size` (17 octets).

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1 | Canal actif (0 ou 1) |
| 2 | NR43 brut (diviseur, largeur et décalage) |
| 3-4 | LFSR uint16 little-endian (0 à 7FFF hexadécimal) |
| 5-8 | Timer résiduel uint32 little-endian (1 à 3670024 dots) |
| 9-12 | Bloc longueur v1 de 4 octets (borne 64) |
| 13-16 | Bloc enveloppe v1 de 4 octets |

Le DAC est déduit du registre d'enveloppe, sans bit d'état dupliqué. Le LFSR est sauvegardé intégralement sur quinze bits, même en mode court : les bits hauts sont toujours mémorisés dans le modèle actuel. La représentation directe XNOR admet zéro après trigger et 7FFF lors d'un verrouillage du mode court. Les décalages 14 et 15 rechargent le timer mais ne cadencent pas le LFSR ; ils ne sont pas normalisés vers un autre réglage.

Le timer maximal vaut 112 x 2^15 + 8 = 3670024 dots, en incluant le délai de redéclenchement. Une écriture NR43 peut changer la période sans recharger le timer courant ni réinitialiser le LFSR. L'import conserve donc le timer résiduel indépendamment de la période déduite des bits de NR43.

L'import refuse les tailles, versions et drapeaux inconnus, un LFSR dépassant quinze bits, les timers nuls ou hors borne, les sous-blocs de compteurs invalides et un canal actif sans DAC, sans longueur restante ou sans enveloppe démarrée. La coupure du DAC ou l'expiration de longueur laisse le LFSR et le volume interne mémorisés ; ces états sont autorisés. Les deux compteurs sont restaurés dans des temporaires avant toute mutation. La restauration n'appelle ni trigger ni top de séquenceur et ne produit aucun échantillon.

Les quatre générateurs numériques disposent désormais de leurs blocs individuels. NR50/NR51, NR52, la phase DIV-APU, le filtre et l'échantillonneur restent à sauvegarder avant la composition atomique de l'état APU complet.

[RavenCore 473eeb0, noise_channel.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/noise_channel.hpp) consulté pour les champs de longueur, enveloppe, diviseur, largeur, décalage, LFSR et timer. Format adapté au générateur XNOR de CorvusCore, sans reprise de l'accumulateur ni du codec de RavenCore.

Preuves : cgb_noise_state contrôle le format et les refus atomiques, le timer maximal de démarrage et de retrigger, les écritures NR43 en cours de période, les décalages gelés 14/15, le verrouillage et son déblocage par trigger. Un oracle XOR complémentaire vérifie les quinze bits à chaque reprise avant un top sur 32767 pas en mode long et 254 en mode court. Les tests contrôlent aussi les tops de longueur/enveloppe, le volume nul, la coupure du DAC et 5000 opérations déterministes avec restauration. Les 42 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané des commandes de mixage NR50/NR51 et de l'alimentation/séquenceur DIV-APU, puis filtre et échantillonnage.

## État instantané APU numérique v1 (phase 2)

La [CI 52266635378](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52266635378) du bloc Noise est verte sur les quatre cibles (Android : compilation).

`Apu::export_digital_state` et `import_digital_state` échangent un bloc fixe de `digital_snapshot_size` (93 octets). Le bus expose les mêmes octets via `export_apu_digital_state` et `import_apu_digital_state`. Les commandes et les quatre générateurs sont réunis afin d'éviter de restaurer un NR52 incompatible avec l'état des canaux.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-2 | NR50 et NR51 bruts, incluant les bits VIN sans source externe |
| 3 | Prochaine étape DIV-APU (0 à 7) |
| 4 | Bit 0 : APU alimenté ; bit 1 : prochain front DIV ignoré |
| 5-25 | Bloc Pulse 1 v1 de 21 octets |
| 26-46 | Bloc Pulse 2 v1 de 21 octets |
| 47-75 | Bloc Wave v1 de 29 octets |
| 76-92 | Bloc Noise v1 de 17 octets |

Les bits d'activité de NR52 et les niveaux bruts du mixage sont déduits des canaux, sans sérialiser de valeurs dérivées. Le front ignoré peut être armé seulement lorsque l'APU est alimenté et à l'étape zéro : c'est le cas d'un allumage pendant la partie haute du signal DIV-APU. Il est consommé par l'horloge suivante sans avancer la phase.

L'import valide les bornes, drapeaux et sous-blocs dans des temporaires. Hors tension, NR50, NR51 et la phase doivent être nuls, le front ignoré désarmé et les quatre générateurs dans leur état de reset canonique, sauf la RAM d'onde qui reste libre. Cette vérification utilise les encodages des canaux réinitialisés, sans supposer que le simple bit actif à zéro suffit. Les écritures Wave hors tension restent autorisées. Tous les contrôles précèdent l'affectation des champs. La restauration n'appelle ni power_down, ni trigger, ni clock_divider_falling_edge, ni prime du filtre.

La phase réelle du DIV et la vitesse CPU appartiennent au bloc horloges du bus, à restaurer à la même frontière pour une reprise de machine. Les charges du filtre passe-haut et l'intégration/fifo de sortie restent dans leurs composants respectifs : ce bloc numérique ne les modifie pas. Il ne garantit donc pas à lui seul la reprise exacte de la sortie audio filtrée, ni la cohérence globale avec DIV ; la composition complète reste ouverte.

[RavenCore 473eeb0, apu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/apu/apu.hpp) consulté pour les champs d'alimentation, NR50/NR51, séquenceur, front ignoré et quatre canaux. Format original composé des sous-blocs CorvusCore, sans reprise du codec ou des accumulateurs de RavenCore.

Preuves : cgb_apu_digital_state contrôle les octets du format, les quatre sous-blocs, les refus atomiques de champs et d'états hors tension incohérents, la RAM Wave conservée et le post-boot. Il restaure le front ignoré et compare le mixage brut, les registres et PCM12/34 après les huit phases répétées du séquenceur. Un test préserve la charge, les pertes, les échantillons déjà produits et l'intégration partielle lors d'un aller-retour numérique. Le test bus restaure les horloges séparément en vitesse normale et double, puis vérifie la consommation du front ignoré au reset DIV, le top naturel, les sorties et l'absence de cycle ou IRQ supplémentaire à l'import. Les 43 suites passent avec GCC 14.2.0 en mode C++26 et avertissements stricts, en O2 et avec ASan/UBSan (detect_leaks=0). Le nouveau test en O0 passe aussi avec une pile limitée à 1 Mio (fonction bus_boundary : 260816 octets selon GCC). Les régressions disponibles de la sonde ROM locale jusqu'au MBC3 RTC passent en configurations stricte et instrumentée ; les fixtures locales CLI MBC5 sont absentes, mais les suites MBC5 et rumble sont exécutées. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané du filtre passe-haut stéréo, puis échantillonneur et composition complète de l'APU.

## État instantané du filtre passe-haut stéréo v1 (phase 2)

La [CI 52267979138](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52267979138) du bloc APU numérique est verte sur Linux, Windows, macOS et Android (compilation).

`HighPassFilter::export_state` et `import_state` échangent un bloc de `snapshot_size` (17 octets), exposé sans effet temporel par `Apu::export_filter_state` / `import_filter_state` et `Bus::export_apu_filter_state` / `import_apu_filter_state`.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-8 | Charge gauche signée Q24, complément à deux, little-endian |
| 9-16 | Charge droite signée Q24, complément à deux, little-endian |

Les deux charges sont indépendantes et limitées à [-480 * 2^24, +480 * 2^24] : le niveau brut du mixeur est borné à +/-480 et le filtre converge vers ce niveau sans dépasser ses bornes. La sortie filtrée peut atteindre +/-960 * 2^24 lors d'un changement de polarité. Le produit par le coefficient de charge 17734 reste très inférieur à la limite du type int64. La version, la taille et les deux bornes sont vérifiées avant d'affecter la charge ; les bits fractionnaires sont conservés sans arrondi.

La connexion du filtre dépend des DAC, non du bloc de charge. Il est donc valide de restaurer une charge non nulle hors tension ; elle est conservée jusqu'à la reconnexion. L'import n'appelle ni prime, ni tick, ni écriture de registre. Le bloc numérique et la FIFO, la phase et la somme partielles de l'échantillonneur ne sont pas modifiés. Le filtre ne sérialise ni le coefficient fixe ni la sortie filtrée dérivée. Aucun codec externe ou code RavenCore importé.

Preuves : cgb_hpf_state vérifie le format signé aux bornes, les fractions, les tailles et versions invalides, les deux charges hors limites (y compris INT64_MIN/MAX) et l'atomicité des refus. La reprise sur 4096 dots d'entrée variable compare chaque sortie et chaque charge. Le test APU restaure une charge hors tension, vérifie sa conservation et la reconnexion, puis contrôle une FIFO pleine, les pertes et l'intégration partielle lors d'un aller-retour du filtre. Les accès via bus ne modifient ni les cycles ni les IRQ en vitesse normale et double.

Les 44 suites passent avec GCC 14.2.0 en C++26, avec -Wall -Wextra -Wpedantic -Werror, en O2 et avec ASan/UBSan (detect_leaks=0). Les sources du cœur et le nouveau test passent aussi la vérification syntaxique avec -Wconversion -Wsign-conversion -Werror. Le nouveau test en O0 passe avec une pile limitée à 1 Mio (bus_boundary : 146720 octets, apu_boundary : 100224 octets selon GCC). La sonde ROM locale produit des sorties identiques en configurations stricte et instrumentée sur 14 scénarios synthétiques (ROM-only, MBC1, MBC2, MBC3, MBC3 RTC, MBC5 et rumble, avec les deux profils de démarrage, 4000 steps chacun). Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : état instantané de l'échantillonneur stéréo, puis composition complète de l'APU.

## État instantané de l'échantillonneur stéréo v1 (phase 2)

La [CI 52371679146](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52371679146) du bloc filtre passe-haut est verte sur les quatre cibles (Android : compilation).

`StereoSampler::export_state` et `import_state` échangent un bloc fixe de `snapshot_size` (16415 octets), exposé par `Apu::export_sampler_state` / `import_sampler_state` et `Bus::export_apu_sampler_state` / `import_apu_sampler_state`.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-4 | Phase fractionnaire uint32 |
| 5-12 | Somme gauche signée int64 |
| 13-20 | Somme droite signée int64 |
| 21-22 | Nombre d'échantillons en attente uint16 |
| 23-30 | Compteur de pertes uint64 |
| 31-16414 | 1024 slots stéréo : int64 gauche puis int64 droite |

Les entiers sont encodés en little-endian, complément à deux pour les valeurs signées. La FIFO est sérialisée du plus ancien au plus récent, complétée par des slots nuls ; ni l'index circulaire physique, ni les valeurs périmées ne sont persistés. Le compteur de pertes conserve son comportement uint64 modulo 2^64.

La phase doit être inférieure à 4194304 et multiple de 128, PGCD de la fréquence des dots et de 48000. Chaque poids d'intégration est aussi multiple de 128, donc les deux sommes doivent respecter cette granularité. Leur amplitude est limitée à 960 * 2^24 * phase, ce qui impose une somme nulle à phase zéro. Les échantillons complets sont bornés à +/-960 * 2^24, sans écrêtage. Le produit maximal par dot_rate reste inférieur à INT64_MAX. Les deux sommes, le nombre de slots, les amplitudes et les zéros de remplissage sont vérifiés avant de modifier l'état ; l'import ne recrée aucun échantillon et ne consomme aucun dot.

Le bloc préserve l'état de production audio et les échantillons non lus du cœur, pas les tampons d'un périphérique audio hôte. Il est indépendant des commandes numériques et de la charge du filtre. La composition de l'APU et la cohérence avec les horloges globales restent à réaliser. Aucun code RavenCore importé.

Preuves : cgb_sampler_state vérifie le format exact, la phase fractionnaire, les deux sommes signées, les tailles et versions invalides, les bornes y compris INT64_MIN/MAX, le refus atomique des slots inutilisés non nuls. Il restaure une FIFO saturée dont la tête a tourné, compare la consommation partielle, la reprise sur 500 avancées variables, les pertes et leur retour modulo uint64. Les tests APU vérifient l'indépendance du filtre et des canaux, la continuité du flux à travers NR52 et les accès bus sans cycle ni IRQ en vitesse normale et double.

Les 45 suites passent avec GCC 14.2.0 en C++26 et -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, en O2 et avec ASan/UBSan (detect_leaks=0). Le nouveau test en O0 passe avec une pile limitée à 1 Mio (format_and_rejections : 296208 octets, ring_and_continuation : 197392 octets, apu_boundary : 116864 octets, bus_boundary : 212208 octets selon GCC). Les 14 scénarios de sonde ROM locale de la tranche précédente produisent des sorties identiques à la référence et entre configurations stricte et instrumentée. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : composition atomique complète de l'APU (numérique, filtre et échantillonneur).

## État instantané de l'APU complète v1 (phase 2)

`Apu::export_state` et `import_state` composent un bloc fixe de `snapshot_size` (16526 octets), exposé sans effet temporel par `Bus::export_apu_state` et `import_apu_state`.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1-93 | Bloc APU numérique v1 (93 octets) |
| 94-110 | Bloc filtre passe-haut v1 (17 octets) |
| 111-16525 | Bloc échantillonneur stéréo v1 (16415 octets) |

Les codecs existants sont réutilisés sans modifier leur format. L'import vérifie la taille et la version de l'enveloppe, puis restaure les trois sous-blocs dans une APU temporaire indépendante. L'affectation de l'APU n'a lieu qu'après la dernière validation, de sorte qu'un octet invalide même en fin de FIFO ne peut modifier les commandes, les canaux, les charges ou les échantillons de la cible. Aucun top DIV, trigger, prime, tick ou accès au périphérique hôte n'est émis.

Aucune relation supplémentaire ne lie une charge ou un échantillon passé aux registres actuels : l'APU peut être éteinte tout en conservant ses condensateurs et sa FIFO, et l'intégration partielle peut couvrir plusieurs niveaux successifs. Les horloges (DIV, vitesse, dots) restent la responsabilité du bus et doivent être restaurées à la même frontière pour une reprise de machine. La composition de l'APU ne prétend pas valider la cohérence temporelle entre des blocs de machine importés indépendamment. Aucun code RavenCore importé.

La [CI 52372810665](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52372810665) du bloc échantillonneur a réussi sur Linux et Windows et en compilation Android ; macOS est en attente.

Preuves : cgb_apu_state vérifie la composition octet par octet des trois codecs, les tailles et les versions invalides, les refus atomiques de drapeaux numériques, d'une charge hors limite et du dernier slot FIFO non canonique. Le test restaure les quatre canaux avec un front DIV ignoré et une FIFO ayant débordé, compare chaque état sur 32 étapes de séquenceur et les échantillons lus, puis restaure l'APU éteinte avec sa charge et sa RAM d'onde et vérifie la reconnexion. Le test bus restaure les horloges séparément en vitesse normale et double, vérifie le reset DIV sans double top, deux fronts naturels, le flux et l'absence de cycle ou IRQ supplémentaire à l'import.

Les 46 suites passent avec GCC 14.2.0 en C++26 et -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, en O2 et avec ASan/UBSan (detect_leaks=0). Le nouveau test en O0 passe avec une pile limitée à 1 Mio (format_and_rejections : 315040 octets, continuation : 231920 octets, bus_boundary : 477232 octets selon GCC). Les 14 scénarios de sonde ROM locale produisent les mêmes résultats que la tranche précédente et entre configurations stricte et instrumentée. Revue indépendante sans défaut bloquant. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : composition des blocs d'état du bus, puis état complet CPU/bus.

## État instantané du bus CGB v1 (phase 2)

La [CI 52374307029](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52374307029) du bloc APU complet est verte sur les quatre cibles (Android : compilation).

`Bus::export_state` et `import_state` composent une enveloppe de `snapshot_size()` octets : partie fixe de 112399 octets et bloc cartouche de taille variable. Le CPU reste indépendant.

| Octets | Contenu |
| --- | --- |
| 0 | Version 1 |
| 1 | Profil de démarrage (0 test, 1 post-boot) |
| 2-9 | Empreinte de ROM FNV-1a 64 bits, little-endian |
| 10-12 | Bloc IRQ v1 |
| 13-49454 | Bloc RAM et sélecteurs v1 |
| 49455-49481 | Bloc horloges/timer v1 |
| 49482-49498 | Bloc DMA v1 |
| 49499-49502 | Bloc JOYP v1 |
| 49503-95872 | Bloc PPU complet v1 |
| 95873-112398 | Bloc APU complet v1 |
| 112399-fin | Bloc cartouche v1, selon la géométrie |

La ROM n'est ni persistée ni recopée pendant l'import. L'empreinte FNV-1a est calculée une fois au chargement ; elle détecte les incompatibilités accidentelles entre images, sans constituer une authentification cryptographique. Le profil de démarrage et le type/géométrie de cartouche doivent également correspondre.

Les codecs existants sont réutilisés. Les contrôleurs et périphériques sont décodés dans des temporaires reliés à un contrôleur IRQ local. Les en-têtes mémoire et horloges sont vérifiés par les mêmes fonctions que les imports unitaires. Après ces validations, le codec atomique de cartouche est la dernière opération pouvant refuser les données. Les affectations et les imports déjà validés conservent les références IRQ du bus réel, sans allocation, front d'interruption ou avance du temps. IE/IF sont restaurés en dernier.

L'enveloppe contrôle la cohérence LCD/rendu et la phase audio (dots * 48000 modulo 4194304). Un front DIV-APU ignoré exige le bit DIV haut, et une transition KEY1 en cours exige DIV entièrement nul puisque la pause du CPU commence par son reset. La réduction modulo 4194304 avant multiplication évite le débordement, même si le compteur de dots revient à zéro modulo 2^64. L'export refuse une composition incohérente avant d'écrire. Les imports unitaires restent indépendants pour les tests locaux.

Limite : les prédicats du PPU contrôlent les frontières et la structure, pas toute l'atteignabilité d'un pipeline fabriqué. Par exemple, une ligne 143 en dessin à dot 454 avec X=158 et une FIFO BG vide au début de la lecture de tuile peut encore satisfaire le contrôle de progression, mais ne peut finir ses deux pixels avant VBlank. Ce cas préexistant a été identifié en revue et reproduit avec une sonde synthétique locale : l'import réussit, puis l'export suivant échoue après un M-cycle ; renforcer les contrôles du pipeline avant la composition CPU/bus reste nécessaire. La validation de cette tranche porte sur les états produits par l'exécution et les incohérences contrôlées, pas sur une preuve exhaustive de tous les octets possibles.

Preuves : cgb_bus_state contrôle les tailles, versions, ordre et empreinte de l'enveloppe, le rejet d'une ROM différente à géométrie égale, le profil post-boot, les refus atomiques de chacun des blocs et du contrôleur cartouche final. Il couvre les tailles variables MBC1/MBC2/MBC3 RTC/MBC5 rumble, la phase audio incompatible, le front DIV ignoré incohérent, le DIV non nul pendant KEY1 et la reprise pendant le changement de vitesse. Deux relectures d'une trame avec dessin, OAM DMA et HDMA simultanément en cours comparent la RAM, le RTC, les IRQ, les états intermédiaires, le framebuffer et les échantillons, en vitesse normale et double.

Les 47 suites passent avec GCC 14.2.0 en C++26 et -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, en O2 et avec ASan/UBSan (detect_leaks=0). Le nouveau test en O0 passe avec une pile limitée à 1 Mio (identity : 341024 octets, continuation : 260384 octets, format_and_rejections : 228016 octets selon GCC). Les 14 scénarios de sonde ROM locale sont identiques à la référence et entre configurations stricte et instrumentée. Revue indépendante : incohérence KEY1 corrigée puis relue, limite PPU préexistante documentée. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : validation matérielle partielle.

Prochaine tranche : renforcer la validation du pipeline PPU en fin de ligne, puis composition atomique CPU/bus.

## Validation de la fin de ligne PPU (phase 2)

La [CI 52376708345](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52376708345) du bloc bus a réussi sous Linux, Windows et Android (compilation) ; le job macOS a été annulé.

Le cas identifié lors de la composition du bus est corrigé : le contrôle ancien comparait uniquement le nombre de pixels restants et les dots disponibles, sans prendre en compte le pipeline. Une FIFO BG vide au début de la lecture de tuile pouvait ainsi être acceptée à X=158 et dot 454, puis empêcher la fin de ligne avant VBlank.

`ScanlineRenderer::matches_lcd` conserve ses contrôles structurels et, en mode 3, vérifie que le rendu peut effectivement terminer ses 160 pixels avant dot 456. Il applique `tick_pixel` à une copie du rendu, avec les registres courants figés, sur au plus 376 dots. La VRAM et les palettes neutres suffisent : les phases, compteurs, disponibilités FIFO et arbitrages du modèle ne dépendent pas des valeurs de couleur ni des bits de motifs. Les latences BG, la préparation, les rejets, le démarrage de fenêtre et les fetchs OBJ sont donc contrôlés par la logique existante, sans dupliquer sa sémantique. L'état réel, les horloges, la mémoire et les IRQ restent inchangés.

Le contrôle s'applique à l'export et à l'import du PPU et du bus complet, sans changement du format v1. Il ne prouve pas l'atteignabilité de chaque combinaison d'octets depuis le reset, ni la réussite de tout scénario avec des écritures CPU futures modifiant les registres d'un état synthétique déjà proche de sa limite ; il prouve la possibilité de terminer la ligne avec les registres restaurés. Le rendu matériel de référence n'est pas modifié.

Preuves : cgb_ppu_state échoue sur le code précédent, puis passe avec le refus atomique PPU et bus de quatre pipelines impossibles (BG, préparation, OBJ, fenêtre). La frontière exacte avec deux pixels et deux dots disponibles est acceptée et la reprise atteint VBlank avec un état exportable. Une ligne réelle avec dix OBJ, fenêtre et écritures SCX/WX vérifie la validité des états intermédiaires.

Les 47 suites passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les tests PPU et bus passent avec une pile limitée à 1 Mio. Les 14 scénarios de sonde ROM locale restent identiques à la référence et entre builds strict et instrumenté. La revue indépendante ne signale pas de blocage. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée.

Prochaine tranche : composition atomique CPU/bus, puis validation du cœur complet.

## État de la machine CGB (phase 2)

La classe `Machine` dans `cores/cgb/src/machine/` possède le contrôleur d'interruptions, le bus et le CPU dans cet ordre. Les références restent stables : la machine n'est ni copiable ni déplaçable. Les périphériques sont toujours ceux du bus CGB ; aucune couche de runtime commune n'est introduite. Le profil de démarrage par défaut est CGB post-boot, le profil de tests reste sélectionnable.

L'enveloppe v1 contient un octet de version, le bloc CPU v1 de 14 octets, puis le bloc bus v1 inchangé. Sa taille fixe est de 112414 octets plus le bloc cartouche. La ROM doit déjà être chargée avec le même profil et la même empreinte. La machine n'alloue pas de mémoire pour importer un état et ne recopie pas la ROM.

À une frontière de step(), l'import valide le CPU dans une copie légère, puis appelle le codec atomique du bus. Le bus contrôle la cohérence de KEY1 avec les indicateurs CPU : la transition est incompatible avec HALT, HALT bug, STOP et EI différé. Cette vérification a lieu avant la première mutation. Le CPU validé est restauré en dernier, sans cycle supplémentaire. Les formats unitaires restent indépendants et inchangés.

Le bus accessible à la machine sert aux entrées, sorties et observations du cœur, ainsi qu'aux tests. Les accès matériels directs doivent respecter les frontières d'exécution. La validation est structurelle et compositionnelle, pas une preuve d'atteignabilité de chaque état depuis le reset.

La sonde ROM utilise désormais la machine, avec les mêmes arguments, sorties et profils. Le test cgb_machine_state couvre les versions, les tailles, les refus atomiques CPU/bus/cartouche, la ROM et le profil, STOP et le réveil JOYP, les 2050 périodes de KEY1, les incohérences CPU/KEY1 à l'import et à l'export, EI différé, HALT, la prise d'IRQ et RETI. Deux trames en vitesse normale et double sont rejouées avec CPU actif en HRAM, dessin, OAM DMA et HDMA, en comparant les cycles CPU, les états intermédiaires, le framebuffer et les échantillons audio.

Les 48 suites passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Le test machine final passe aussi avec une pile limitée à 1 Mio. Les 14 scénarios locaux de sonde ROM sont identiques à la référence et entre builds strict et instrumenté. La revue indépendante de la composition ne signale pas de blocage. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : précision et compatibilité matérielles restent ouvertes.

Prochaine tranche : validation du cœur complet à l'aide de scénarios ROM et suites publiques pertinentes, puis adaptation minimale.

## Protocole de validation ROM Mooneye (phase 2)

La sonde locale accepte désormais `--mooneye` avec le budget existant et, si nécessaire, `--test-entry`. Le profil par défaut reste CGB post-boot. L'observation facultative de `Cpu::step` (relayée par Machine) reçoit l'opcode principal uniquement après exécution réussie d'une instruction, sans lecture, cycle ni état persistant supplémentaire. Une interruption, un blocage DMA, HALT/STOP en attente, une pause KEY1 ou une exception ne fournit aucun opcode ; le préfixe CB reste distinct de son sous-opcode.

Le protocole public décrit par [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite/blob/main/README.markdown#passfail-reporting) utilise LD B,B (40) et les registres B/C/D/E/H/L. La sonde reconnaît la signature de succès (3, 5, 8, 13, 21, 34) et celle d'échec (six 42 hexadécimaux), uniquement à l'instruction réellement exécutée. Les autres marqueurs sont ignorés. Aucun raccourci de timing, aucun code de la suite externe, aucune modification de LY ou du port série.

```sh
cgb_rom_probe /chemin/externe/test.gb 10000000 --mooneye
```

En mode Mooneye, `status=test_pass` renvoie un code de sortie nul, `test_fail`, `budget_reached`, `stopped` et les erreurs renvoient un code non nul. Un budget épuisé ou un STOP sans réveil constitue une absence de verdict, pas une preuve d'échec matériel. Le mode historique conserve ses sorties et codes de retour. Réserver ce protocole aux tests connus : une signature seule n'authentifie pas une ROM.

La suite externe fournit des binaires préconstruits depuis son README. Conserver les ROM autorisées hors dépôt et enregistrer leur SHA-256, leur révision, le modèle CGB visé, le profil, le budget, le commit CorvusCore et la sortie. À ce stade, le chargeur exige encore un en-tête CGB natif 80/C0 ; les tests exigeant un autre modèle, un boot ROM réel ou le port série avant le marqueur restent hors validation. Le port série ne fait pas l'objet d'une simulation fictive pour faire passer les tests.

Le contrat CLI est exercé par un test Python utilisant uniquement des ROM synthétiques temporaires (CTest si Python3 est disponible). Il contrôle les deux signatures, les budgets, STOP, les erreurs, les marqueurs non signés, les opérandes et sous-opcodes CB 40, le PC bloqué en HALT et les options invalides. Le test CPU vérifie l'observation exacte et l'absence de changement d'état, ainsi que les frontières IRQ, DMA, STOP et KEY1.

Preuves locales : 48 suites C++ et le test CLI Python passent avec GCC 14.2.0 en C++26 strict (O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les 14 scénarios de sonde historiques restent identiques à la référence et entre builds strict et instrumenté. Le test CPU en O0 passe avec une pile de 1 Mio (opcode_observation : 666768 octets selon GCC). Revue indépendante sans blocage. CMake indisponible localement : compilation directe, CI à confirmer. Les binaires Mooneye externes n'ont pas pu être récupérés dans cet environnement ; aucun test externe ni matériel physique n'est déclaré validé.

Prochaine tranche : exécuter des ROM autorisées compatibles CGB dès qu'elles sont accessibles ; compléter les registres et le comportement série manquants si nécessaire, sans contourner les tests.

## Port série CGB (phase 2)

La [CI 53193244134](https://github.com/CorvusSoftware/CorvusCore/actions/runs/53193244134) de la tranche de sonde Mooneye a réussi sous Linux, Windows, macOS ARM64 et Android (compilation uniquement sur Android).

Le port série CGB natif implémente SB (FF01) et SC (FF02). SB contient le registre à décalage ; SC mémorise les bits 7/1/0 et lit les bits 6 à 2 à 1. Les huit décalages se font MSB en premier. Sans câble, l'entrée est haute ; un transfert interne complet reçoit FF, efface le bit 7 de SC et demande IF.3. Les écritures SB restent possibles ; une écriture SC avec le bit 7 à 1 recommence un transfert à huit bits, avec le bit 7 à 0 l'annule. Les fronts externes sont injectables explicitement dans le bus avec lecture du bit sortant, sans avance CPU ; le maître ignore ces fronts et l'esclave attend tant qu'aucun front n'arrive. Pas de connexion directe à un pair ni d'adaptateur réseau à ce stade.

L'horloge interne libre utilise les M-cycles du bus : période de 128 M-cycles (512 T-cycles) ou 4 M-cycles (16 T-cycles). À double vitesse, les M-cycles ont deux dots au lieu de quatre, donc les fréquences physiques doublent. Au profil post-boot, la phase est décalée de 29 M-cycles (phase basse issue de 2674 hexadécimal), sans facturer de cycles. DIV n'affecte pas cette phase. HALT et les attentes DMA la font avancer ; STOP sans réveil et la pause KEY1 la figent avec les M-cycles. L'IRQ série peut réveiller HALT et être servie au vecteur 0058. Les détails sub-M-cycle, les réécritures SC pendant un transfert et les particularités du réveil STOP externe restent à confronter à des mesures matérielles.

Sources : [Pan Docs, Serial Data Transfer](https://gbdev.io/pandocs/Serial_Data_Transfer_(Link_Cable).html) pour SB, SC, le décalage et les fréquences ; logique originale de [RavenCore, serial_port.hpp](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/serial/serial_port.hpp) et [timer.hpp](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/timers/timer.hpp), commit 48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2 sous AGPL v3. Adaptation au pas M-cycle de CorvusCore, sans compteur série redondant, pointeur d'endpoint ni infrastructure de lien. Aucun code d'un émulateur tiers repris.

Le codec série v1 (4 octets : version, SB, SC brut, bits restants) valide les bits réservés, le nombre de bits et la cohérence du démarrage avec un transfert actif. La phase est déjà stockée dans les M-cycles et le profil du bus. Le bloc série est inséré après l'APU et avant la cartouche. Les enveloppes bus et machine passent en v2 (112403 et 112418 octets fixes respectivement, plus cartouche) ; les autres blocs unitaires ne changent pas. Les imports v1 sont explicitement refusés, sans migration automatique durant cette phase de développement. Le bus valide le bloc série avant toute mutation et réutilise le codec validé, sans générer de front ni IRQ.

Les tests couvrent les quatre fréquences, les profils synthétique/post-boot, les huit décalages et l'IRQ unique, l'annulation et le redémarrage, la réception externe, DIV, HALT/IRQ/RETI, STOP et KEY1, les refus atomiques et la reprise interne et externe. La sonde ROM utilise un programme synthétique original qui effectue une écriture SB/SC, attend la fin et vérifie SB avant d'émettre la signature Mooneye.

Preuves locales : 49 suites C++ et le test CLI Python passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les versions finales du test série passent dans les deux configurations. Les tests série, bus et machine en O0 passent avec une pile limitée à 1 Mio. Les 14 scénarios historiques de sonde sont identiques à la référence et entre builds strict et instrumenté. Revue indépendante sans blocage. CMake indisponible localement : compilation directe, CI à confirmer. Aucune ROM publique externe ni machine physique testée : la validation matérielle série reste ouverte.

Prochaine tranche : validation ROM publique compatible CGB lorsque disponible, puis intégration minimale du cœur et corrections ciblées des différences matérielles.

## Premier SDK C minimal (phase 2)

Le [SDK C CGB](cgb-sdk.md) expose une ABI C version 1 depuis `sdk/`, avec la cible statique `corvus_cgb_sdk`. Il possède un handle opaque sur Machine, charge la ROM validée, avance jusqu'à VBlank avec budget borné, copie le framebuffer RGB555, adapte les échantillons stéréo à PCM16, transmet JOYP et réutilise les codecs d'état et de batterie. Les exceptions sont confinées à la frontière ; un step en défaut impose une restauration complète valide ou la destruction. La machine et les formats d'état matériels restent inchangés.

Le nouveau test C17 est lié aux bibliothèques statiques compilées en C++26 ; il couvre le chargement, la propriété de la ROM, les handles indépendants, les trames, RGB555, PCM16 groupé, les entrées, les tailles, les budgets, STOP, LCD éteint, les erreurs, les blocs RAM/RTC et le rejeu de l'état. Les dix symboles C publics sont non manglés. Le SDK ne crée aucun runtime, aucun thread hôte, aucun code Libretro ni dépendance externe.

Preuves locales : GCC/G++ 14.2.0, C17/C++26 strict (-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror, O2), archives statiques et liaison avec le runtime C++, puis ASan/UBSan (detect_leaks=0). Le test SDK final passe dans les deux configurations ; il passe également en O0 avec une pile de 1 Mio. Les 50 vérifications synthétiques de la tranche série (49 C++ et CLI Python) ont été réexécutées sur le cœur inchangé dans les deux configurations : 51 vérifications au total avec le SDK. Revue indépendante sans blocage. CMake indisponible localement, compilation et liaison directes ; CI plateforme à confirmer. Aucune ROM publique externe ni machine physique testée.

Prochaine tranche : validation ROM publique compatible CGB lorsqu'accessible et correction des divergences ; préparer la compatibilité DMG sans remplacer le cœur CGB.

## Arbitrage des interruptions SM83 (phase 2)

La [CI du SDK 53195850507](https://github.com/CorvusSoftware/CorvusCore/actions/runs/53195850507) est verte sur Linux, Windows, macOS et Android (compilation). La CI série 53194508059 avait réussi sur Linux, Windows et Android (compilation), avec macOS annulé ; la CI du SDK couvre également le port série.

L'entrée IRQ conserve cinq M-cycles CPU hors blocages DMA. Après deux attentes et l'écriture de l'octet haut du PC sur la pile, le CPU échantillonne IE & IF. L'octet bas est écrit puis le dernier cycle est consommé ; le bit sélectionné est alors acquitté et le PC reçoit son vecteur. Si aucun bit n'est sélectionné, le PC reçoit zéro sans acquittement. Les nouvelles requêtes non sélectionnées sont conservées. Aucun format d'état ne change.

Cette adaptation reprend l'ordre des opérations du [CPU RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/cpu/cpu.hpp), sous AGPL v3, sans importer son architecture ni les opérations spécifiques DMG. Le test autonome couvre les écritures de pile sur IE et IF, l'arrivée d'une IRQ timer pendant l'entrée, la réassertion du bit sélectionné, l'annulation, la redirection, les deux vitesses CGB et un programme synthétique exécuté depuis la ROM.

La nouvelle régression échoue sur l'ancien moteur et passe après correction. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python sont vérifiés en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0). Les 14 sorties de la sonde ROM synthétique sont identiques à celles de la tranche précédente dans les deux configurations. Le test IRQ passe aussi en O0 avec une pile de 1 Mio. Revue indépendante sans blocage. CMake indisponible localement, compilation directe ; CI de cette tranche à confirmer.

Le modèle déclenche toujours l'entrée à la frontière d'instruction ; le comportement des requêtes apparaissant pendant le fetch et les courses au T-cycle reste à vérifier. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : étudier le fetch IRQ et les cas atypiques STOP, puis poursuivre la validation externe dès que possible.

## Requête IRQ durant le fetch SM83 (phase 2)

Le modèle CGB vérifie à nouveau IME et IE & IF après le fetch principal, avant d'exécuter l'opcode. Si une requête apparaît pendant ce M-cycle, le PC retrouve l'adresse du fetch et l'entrée IRQ de cinq M-cycles suit le cycle déjà consommé. L'opcode annulé n'est pas signalé comme exécuté ; RETI revient sur son adresse. Les requêtes déjà présentes à la frontière restent traitées en cinq M-cycles. Les blocages DMA peuvent allonger ces durées.

Le [manuel de programmation Game Boy](https://files.nekoblog.org/uploads/pdf/39999184-GameBoy-Programming-Manual.pdf#page=27) situe l'acceptation d'IRQ pendant le fetch. La fenêtre exacte choisie ici, y compris l'annulation de DI sur matériel CGB, provient du [CPU RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/cpu/cpu.hpp), sous AGPL v3 ; elle est adaptée au bus M-cycle de CorvusCore. Les variantes DMG et la précision au T-cycle ne sont pas établies. Aucun changement de format d'état ni d'ABI.

Une régression synthétique fait déborder TIMA avant le fetch, puis monter IF pendant celui-ci. Elle couvre NOP, INC A, DI, CB, HALT et STOP, l'adresse de retour et RETI, les deux vitesses, IE masqué, IME désactivé, EI différé et une requête pendant l'opérande qui n'annule pas l'instruction. La régression échoue sur le moteur précédent et passe après correction ; revue indépendante sans blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du CPU et liaison avec les objets inchangés. Les 14 sorties de la sonde ROM synthétique sont identiques à la base dans les deux configurations. Le test IRQ passe en O0 avec une pile de 1 Mio. CMake indisponible localement ; CI de cette tranche à confirmer.

La CI de l'arbitrage précédent (53197042537) est verte sur Linux, Windows et Android (compilation) ; macOS reste à confirmer. Prochaine tranche : cas atypiques STOP, interactions DMA et vérification ROM externe autorisée. Aucune validation sur machine physique ni ROM publique externe à ce stade.

## STOP atypique, JOYP et IRQ (phase 2)

Le [diagramme STOP de Lior Halphon dans Pan Docs](https://github.com/gbdev/pandocs/blob/master/src/imgs/stop_diagram.svg) distingue les états selon les lignes JOYP, KEY1 et IE & IF. L'interpréteur applique les branches déterministes suivantes, après le fetch principal, en un M-cycle hors blocages DMA :

- JOYP sélectionné bas, aucune IRQ activée : deux octets, entrée en HALT, pas de reset DIV.
- JOYP sélectionné bas, IRQ activée en attente : un octet, CPU actif, pas de reset DIV.
- Dans les deux cas JOYP bas, KEY1 reste armé s'il l'était, aucune transition de vitesse.
- JOYP haut, KEY1 non armé : STOP réel et reset DIV ; deux octets si aucune IRQ activée, un octet sinon. Le réveil reste contrôlé par JOYP.

Une IRQ masquée ne change pas la longueur de STOP. L'arbitrage IME du fetch précédent reste prioritaire ; le padding ignoré ne consomme aucun M-cycle supplémentaire. KEY1 armé sans IRQ et sans JOYP actif conserve la transition ordinaire. Dans cette tranche, KEY1 armé avec IRQ et JOYP haut était encore explicitement refusé ; la transition sans attente est traitée dans la tranche suivante. Aucun nouveau format d'état ni interface publique.

Les douze combinaisons testées dans les deux vitesses vérifient le mode, PC, DIV, KEY1, IF, le traceur d'opcode et la reprise sur l'octet correct. L'ancien CPU refuse ces cas ; le nouveau passe. La revue indépendante ne relève aucun blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du CPU et liaison avec les objets inchangés. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. La suite CPU passe aussi en O0 avec une pile de 1 Mio. CMake indisponible localement, CI de cette tranche à confirmer. La CI du fetch IRQ (53197689588) est verte sur Linux, Windows, macOS et Android (compilation).

Les timings précis au T-cycle, la transition atypique KEY1, le délai de réveil physique et les effets LCD pendant STOP ne sont pas validés. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : évaluer la transition KEY1 avec IRQ à partir de mesures, puis interactions CPU/DMA et validation ROM externe.

## Transition KEY1 avec IRQ et IME désactivé (phase 2)

Le [diagramme STOP de Lior Halphon](https://github.com/gbdev/pandocs/blob/master/src/imgs/stop_diagram.svg) (blob d1a7ccaf52c7046914fcbdebbbc5a16226d2e628) indique qu'avec JOYP haut, KEY1 armé, IE & IF non nul et IME désactivé, STOP est un opcode d'un octet et change la vitesse sans entrer en mode d'attente. Le modèle applique cette bascule à la fin du M-cycle de fetch à la vitesse initiale. DIV est réinitialisé avec la sélection timer/APU initiale, KEY1 désarmé et la vitesse inversée. Les accès suivants utilisent la nouvelle vitesse, sans pause de 2050 périodes et sans acquitter IF.

La transition ordinaire, les cas JOYP bas et STOP réel restent inchangés. Le paramètre interne de Bus::begin_stop distingue la présence d'une IRQ ; les appels existants conservent leur comportement par défaut. Aucun changement de format d'état ni d'ABI SDK. L'IRQ avec IME déjà actif est arbitrée avant l'exécution de STOP par le mécanisme de fetch existant. EI différé suivi de STOP avec KEY1 armé et IRQ en attente reste refusé explicitement : le diagramme mentionne un glitch non déterministe lié à IME et ne fixe pas le moment de sa prise d'effet dans cette course.

Les tests synthétiques vérifient les deux sens de bascule, PC et trace d'opcode, absence de pause, vitesse des accès, reset DIV et front TIMA, conservation de IF puis dispatch après EI, ainsi que le refus EI/STOP. La régression échoue sur le moteur précédent et passe après correction ; revue indépendante sans blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation CPU et bus et liaison aux objets inchangés. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. La suite CPU passe en O0 avec une pile de 1 Mio. CMake indisponible localement ; CI de cette tranche à confirmer. La CI STOP/JOYP 53234501408 est verte sur Linux, Windows, macOS et Android (compilation).

La granularité M-cycle est un choix de modèle, pas une mesure du timing sous-cycle ; le glitch, les effets physiques LCD/APU et le délai précis de reprise restent à vérifier. Aucune machine physique ni ROM publique externe testée. Prochaine tranche : interactions temporelles CPU/DMA, puis validation ROM externe autorisée.

## GDMA et restrictions VRAM du PPU (phase 2)

[Pan Docs VDMA](https://gbdev.io/pandocs/VDMA.html) indique que le GDMA subit les restrictions d'accès VRAM du CPU. La section 9.6.1 des [Cycle-Accurate Game Boy Docs](https://hacktheplanet.be/philez/game-boy-emulator/The%20Cycle-Accurate%20Game%20Boy%20Docs.pdf#page=48) précise que les écritures échouent lorsque le PPU utilise la VRAM. Le bus de CorvusCore filtre désormais chaque écriture GDMA au dot de transfert : en mode 3, la destination reste inchangée. Le moteur consomme cependant l'octet et avance source, destination, longueur et horloge, même pour la dernière écriture refusée. La copie reprend ses écritures dès le mode 0, sans recommencer les octets perdus.

Le test de mode est effectué avant l'avancement LCD du dot, selon l'ordre existant du bus. Le GDMA conserve sa suspension CPU et sa cadence de 2 dots par octet ; aucun changement du codec DMA, du modèle HDMA, de l'ABI ou de la logique PPU. Les conflits complexes (HDMA retardé par HALT, bus VRAM sous-dot, accès simultanés OAM DMA/VDMA) ne sont pas modélisés par cette correction.

Les huit scénarios originaux (dots de départ 8, 72, 96 et 240, aux deux vitesses) couvrent le mode 2, l'entrée en mode 3, le mode 3 complet et la sortie en HBlank. Ils vérifient les octets conservés ou copiés, le dernier octet, FF55, la trace CPU, la durée de 32 dots par bloc, le report des adresses au transfert suivant et la banque VRAM. Deux scénarios supplémentaires font déborder TIMA durant GDMA : IF monte pendant la suspension, le CPU ne commence le dispatch qu'après le transfert, puis RETI reprend l'instruction. La régression des écritures échoue sur le moteur précédent et passe après correction. La revue indépendante du correctif ne relève aucun blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du bus et liaison aux objets inchangés. La suite DMA finale (avec IRQ) est réexécutée dans les deux configurations. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations ; le test DMA passe aussi en O0 avec une pile de 1 Mio. CMake indisponible localement, CI de cette tranche à confirmer.

La CI KEY1/IRQ 53234965163 est verte sur Linux, Windows, macOS et Android (compilation). Cette correction suit les restrictions documentées mais n'est pas une mesure de la corruption physique du bus. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : arbitrage HDMA lors des transitions HALT et LCD puis vérification des interactions avec les autres DMA, validation ROM externe autorisée.

## HDMA et validation des cycles CPU (phase 2)

[Pan Docs VDMA](https://gbdev.io/pandocs/VDMA.html) indique que le CPU est suspendu durant chaque bloc HDMA. Le [bus de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/memory/memory_bus.hpp), sous AGPL v3, attend la libération du DMA avant et après le M-cycle CPU actif. L'ordre est adapté à CorvusCore : si HBlank arme un bloc pendant ce cycle, le bus laisse le transfert finir avant de valider la lecture, l'écriture ou le cycle interne. Auparavant le CPU pouvait observer une VRAM partiellement transférée ou entrer en HALT avant la fin du bloc.

Les cycles unitaires d'attente DMA et de HALT restent inchangés : un HALT déjà en cours suspend toujours HDMA et GDMA conserve sa priorité. Une écriture FF55 qui lance elle-même un transfert garde son ordre de validation existant. Les restrictions OAM et PPU s'appuient toujours sur les frontières du bus M-cycle ; aucun nouveau format d'état ni interface publique. La reprise des IRQ pendant la suspension utilise les contrôles d'interruption existants.

Les huit scénarios originaux (quatre opérations dans chaque vitesse CGB) alignent le cycle CPU sur le HBlank impair au dot 253 avec SCX=1. Ils vérifient la lecture du dernier octet copié, l'écriture qui ne doit pas être écrasée par le bloc, l'entrée HALT et le dernier cycle interne d'INC BC, les dots, les M-cycles, PC, le traceur et FF55. La régression échoue sur le moteur précédent et passe après correction. La revue indépendante ne relève aucun blocage ; l'intégration HALT/IRQ STAT/HDMA sur trame complète reste couverte. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du bus et liaison aux objets inchangés. La suite DMA finale est relancée dans les deux configurations ; elle passe aussi en O0 avec une pile de 1 Mio. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. CMake indisponible localement, CI de cette tranche à confirmer. La CI GDMA/VRAM 53235529030 est verte sur Linux, Windows et Android (compilation), macOS reste à confirmer.

Ce choix d'ordre à la frontière M-cycle reprend RavenCore, sans prétendre reproduire la course physique sous-cycle. Les courses HDMA/IRQ/OAM DMA simultanées et l'extinction du LCD pendant un HDMA restent ouvertes. Sur cette dernière, les Cycle-Accurate Game Boy Docs §9.6.2 décrivent un bloc puis une attente, tandis que RavenCore termine le transfert comme GDMA ; aucune décision non vérifiée n'est introduite ici. Aucune machine physique ni ROM publique externe testée.

## Port OAM pendant DMA et recherche des sprites (phase 2)

[Pan Docs OAM DMA](https://gbdev.io/pandocs/OAM_DMA_Transfer.html#oam-dma-bus-conflicts) indique que, sur la plupart des révisions PPU, les objets examinés en mode 2 durant un DMA OAM sont vus hors écran. Le [port OAM de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/ppu/oam_port.hpp), sous AGPL v3, masque également les coordonnées pendant le DMA. CorvusCore adapte ce comportement : les entrées dont le dot de scan tombe sur un M-cycle de copie OAM ne sont pas ajoutées à la sélection. Le scan conserve 80 dots ; les objets sélectionnés avant la prise du port restent sélectionnés et le scan reprend aux entrées suivantes lorsque le DMA libère le port.

Le bus compare l'activité OAM avant et après le M-cycle, ce qui inclut la dernière copie et conserve l'ancien blocage pendant une préparation de redémarrage active. La préparation initiale sans DMA actif n'est pas masquée. Lors de la pause KEY1, l'activité du DMA OAM déjà figé est transmise au scan. Aucune nouvelle donnée persistante : le signal est dérivé de l'état OAM existant. Les codecs et l'ABI SDK restent inchangés.

Le test de sélection antérieure au DMA conserve le sprite de la ligne déjà examinée, masque la ligne suivante et vérifie sa réapparition. Quatre nouveaux scénarios (recouvrement complet ou partiel du mode 2, aux deux vitesses) vérifient les entrées déjà copiées, le dernier M-cycle occupé, la reprise sur les dernières entrées, la ligne suivante, les pénalités OBJ et le front STAT de HBlank. La régression échoue sur le moteur précédent et passe après correction ; revue indépendante sans blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du bus et liaison aux objets inchangés. La suite sprite finale est réexécutée dans les deux configurations et en O0 avec une pile de 1 Mio. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. CMake indisponible localement, CI de cette tranche à confirmer. La CI HDMA/frontière 53235996670 est verte sur Linux, Windows, macOS et Android (compilation).

Les coordonnées masquées sont un comportement documenté pour la plupart des révisions, pas une mesure au dot de chaque révision CGB. Les conflits du mot OAM lu par le fetcher en mode 3 restent à modéliser : les attributs des objets déjà sélectionnés sont encore figés dans ce modèle. Les conflits simultanés DMA/IRQ et la transition LCD éteint pendant HDMA restent ouverts. Aucune machine physique ni ROM publique externe testée.

## Mot OAM DMA pendant le fetch OBJ (phase 2)

[Pan Docs OAM DMA](https://gbdev.io/pandocs/OAM_DMA_Transfer.html#oam-dma-bus-conflicts) décrit la lecture par le PPU du mot 16 bits en cours de transfert pendant le mode 3. Le [port OAM de RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/ppu/oam_port.hpp), sous AGPL v3, utilise la paire alignée du dernier octet copié. CorvusCore dérive ce mot de l'index DMA et des octets OAM existants, sans importer de code ni ajouter de champ persistant.

Au premier dot de fetch OBJ après l'alignement, le mot DMA remplace la tuile et les attributs mémorisés. La ligne sélectionnée est retrouvée avant d'appliquer le nouveau flip Y ; la banque VRAM, les flips, la palette et la priorité BG/OBJ suivent les attributs capturés. X, priorité OAM et pénalité restent ceux de la sélection. Les deux plans utilisent le même mot capturé, même après libération du port. Les états v1 du fetcher et v2 du bus restent inchangés.

Le choix du premier dot et de la paire alignée tient à la granularité M-cycle du bus. Il suppose LCDC.2 stable entre sélection et fetch DMA : l'offset v1 ne conserve pas la taille sélectionnée ni Y brut. Hors DMA, le comportement antérieur est conservé, y compris si le port est libéré avant le fetch. La relecture normale de la tuile et des attributs après modification OAM et les changements de taille en plein fetch restent ouverts. Aucune machine physique ni ROM publique externe testée.

Les régressions synthétiques vérifient le mot d'une entrée différente du sprite sélectionné, y compris l'attribut voisin non encore copié, aux deux vitesses, puis le retour du rendu normal. Les cas 8x8/8x16 vérifient banque, flips, palette, libération du port après capture et restauration à mi-fetch ; la durée du dessin reste couverte. Le test d'intégration échoue sur le moteur précédent. Les 50 suites C++, le SDK C17 et le CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation des trois unités modifiées et liaison aux objets inchangés. Le test sprite passe aussi en O0 avec une pile de 1 Mio ; les 14 sorties CLI sont identiques à la base dans chaque configuration. Revue indépendante : limitation LCDC.2 isolée et documentée. CMake indisponible localement, CI de cette tranche à confirmer. La CI OAM mode 2 53236467528 a réussi sur Linux, Windows et Android (compilation), macOS reste à confirmer.

## Interruptions CPU pendant OAM DMA (phase 2)

[Pan Docs OAM DMA](https://gbdev.io/pandocs/OAM_DMA_Transfer.html#oam-dma-bus-conflicts) décrit la séparation des bus cartouche et WRAM sur CGB et les risques des interruptions pendant un transfert : les écritures de pile et le fetch du handler sont soumis aux conflits de bus. Les [Cycle-Accurate Game Boy Docs](https://www.hacktheplanet.be/philez/game-boy-emulator/The%20Cycle-Accurate%20Game%20Boy%20Docs.pdf#page=46) précisent que les interruptions restent possibles durant OAM DMA.

Le dispatch existant utilise les accès cyclés du bus et ne suspend pas le CPU pour OAM DMA. Les 56 nouveaux scénarios synthétiques, aux deux vitesses, vérifient les sources ROM, WRAM et VRAM, les piles WRAM et HRAM, les écritures haute et basse du PC autour de la dernière copie, le fetch du handler, l'annulation du fetch par IRQ timer et le redémarrage du DMA lorsque le PC haut est écrit dans FF46. Le dernier M-cycle de copie reste bloqué pour la pile WRAM ; les écritures après libération reprennent normalement. La copie continue pendant le dispatch et la requête IRQ est acquittée sans attente supplémentaire.

Les tests passent sans correction du moteur : aucune génération de code de production, aucun changement de format ni d'ABI. Une mutation locale supprimant le contrôle du blocage OAM avant le M-cycle d'écriture échoue sur la frontière de pile, ce qui vérifie la sensibilité de la régression. La suite IRQ recompilée passe en GCC 14.2 C++26 strict, ASan/UBSan (detect_leaks=0) et O0 avec pile de 1 Mio. Les 52 vérifications sont réexécutées avec succès dans les deux configurations, en réutilisant les binaires inchangés. Revue indépendante sans blocage. CMake indisponible localement ; CI de cette tranche à confirmer.

Le test de fetch en conflit vérifie l'absence du handler ROM attendu sans imposer la valeur électrique lue. Le modèle existant renvoie FF en cas de conflit ; la restitution de l'octet réellement présent sur le bus, les courses sous-cycle et la validation matérielle restent ouvertes. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : extinction LCD pendant HDMA et comportement du bus DMA en conflit.

## Extinction LCD pendant HDMA (phase 2)

Les [Cycle-Accurate Game Boy Docs, §9.6.2](https://hacktheplanet.be/philez/game-boy-emulator/The%20Cycle-Accurate%20Game%20Boy%20Docs.pdf#page=48) décrivent un bloc de 16 octets lors de l'extinction du LCD pendant un HDMA, suivi d'une attente jusqu'au retour du balayage. [Pan Docs VDMA](https://gbdev.io/pandocs/VDMA.html) distingue les blocs HDMA de la copie continue GDMA. CorvusCore retient le comportement par bloc, cohérent avec le lancement LCD éteint déjà implémenté, plutôt que la conversion en GDMA de RavenCore signalée plus haut.

Le bus arme un bloc HDMA actif et en attente uniquement sur le front descendant de LCDC.7, en réutilisant la notification existante du contrôleur VDMA. Le registre est validé à la fin du cycle CPU ; aucun octet n'est copié avant cette validation, aucun front STAT fictif n'est créé. Le bloc dure 32 dots aux deux vitesses, puis les blocs restants attendent le prochain HBlank réel après allumage. Les écritures répétées LCD éteint, les transferts terminés ou annulés ne déclenchent rien. Aucun changement de codec ou d'ABI.

Les 14 scénarios PPU couvrent les modes 0 à 3, la frontière exacte de HBlank, les longueurs de un ou quatre blocs, le contenu VRAM, les compteurs FF55, STAT, les extinctions répétées, la reprise et l'annulation aux deux vitesses. Deux scénarios CPU/DMA supplémentaires exécutent une écriture LCDC réelle et restaurent mémoire, horloges, DMA et CPU pendant la copie ; ils contrôlent la suspension de l'instruction suivante, le dernier octet et le retour à l'attente. La régression échoue sur le moteur précédent.

La CI du renommage [53279547220](https://github.com/CorvusSoftware/CorvusCore/actions/runs/53279547220) a réussi sur Linux, Windows, macOS et Android (compilation), confirmant le build CMake et la liaison Rust. Le dépôt a été transféré dans l'organisation CorvusSoftware ; la phase 2 reprend sur ce dépôt.

Si le M-cycle d'écriture LCDC franchit HBlank, le bus termine le bloc HBlank avant de valider l'écriture puis arme le bloc d'extinction si un transfert subsiste. Cet ordre et le déclenchement dans chacun des modes sont des choix du modèle aux frontières M-cycle, pas des mesures matérielles des courses sous-cycle. Aucune machine physique ni ROM publique externe testée. Les valeurs réellement lues lors des conflits OAM DMA restent ouvertes.

Les 50 suites C++, le SDK C17 et le CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du bus et liaison des autres objets inchangés. Les suites PPU et DMA state passent aussi en O0 avec une pile de 1 Mio ; les 14 sorties CLI sont identiques à la base dans chaque configuration. Revue indépendante sans blocage. CMake indisponible localement, CI de cette tranche à confirmer.
