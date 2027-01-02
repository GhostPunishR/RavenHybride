# CGB - CPU SM83, interruptions et modes de veille

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## Extension du décodage SM83

Les champs d'opcode sélectionnent les registres et [HL] sans tables générées. Les opérations ALU et CB partagent les mêmes accès cadencés. BIT [HL] effectue uniquement une lecture ; les rotations et RES/SET sur [HL] réalisent une lecture puis une écriture. Les rotations de A sans préfixe CB effacent Z. Les mécanismes de lecture/écriture r8, les opérations avec retenues et les rotations ont été examinés dans le fichier CPU de RavenCore identifié dans la [provenance](reference.md#provenance), puis adaptés aux types et au bus de CorvusCore. Aucun fichier externe importé.

Tests synthétiques ajoutés : 1024 scénarios CB (256 opcodes sur quatre vecteurs), 72 formes ALU (registres, [HL], immédiat), 9 cas de limites ALU, les 63 transferts de la matrice LD, les 16 formes INC/DEC, et les rotations de A ainsi que CPL, SCF et CCF. Les attentes vérifient les résultats, les drapeaux et les M-cycles. La régression originale de 33 M-cycles reste inchangée.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs ; les tests passent également avec ASan et UBSan (detect_leaks=0 pour la même restriction que précédemment). La [CI 52098697072](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52098697072) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé. Aucune validation sur ROM externe ni sur matériel CGB réel à ce stade.

## Extension des instructions ordinaires

Le décodage des deux blocs restants utilise les champs d'opcode pour LD/INC/DEC r16, ADD HL, transferts indirects via BC/DE/HL et conditions NZ/Z/NC/C. Les accès de pile PUSH/POP, CALL/RET, RST et les interruptions partagent les mêmes primitives de lecture et écriture cadencées. Les transferts LDH utilisent le bus existant : seules les adresses déjà gérées par le bus sont accessibles. DAA, ADD SP,e8 et LD HL,SP+e8 calculent leurs drapeaux à partir des opérandes d'origine. Les méthodes correspondantes de RavenCore (même commit que dans la [provenance](reference.md#provenance)) ont été examinées et adaptées sans importer son moteur.

La couverture synthétique parcourt les 256 opcodes principaux, dont 243 acceptés, deux différés (HALT et STOP) et onze invalides. Elle ne constitue pas un test exhaustif de chaque état et chaque cycle. Les tests ciblés couvrent les paires 16 bits, les débordements SP signés, les transferts indirects, la pile (ordre des octets et masque POP AF), 32 formes conditionnelles prises/non prises, les huit RST, CALL/RET et JP, ainsi que 40000 scénarios DAA sur des opérandes BCD valides avec et sans retenue. Les états DAA arbitraires hors BCD valide et les interactions fines des interruptions avec les accès restent à vérifier.

Vérification locale : GCC 14.2.0, C++26, avertissements stricts traités comme erreurs, tests réussis ; ASan et UBSan réussis avec detect_leaks=0. La revue indépendante n'a relevé aucun défaut majeur. La [CI 52099406402](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52099406402) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

## Veille, entrées et changement de vitesse

HALT attend une requête activée par IE et IF ; le réveil ne déclenche un handler que si IME est actif. Le HALT bug supprime uniquement l'incrément du prochain fetch opcode, avec traitement spécifique du retour d'interruption pour EI suivi de HALT. STOP ordinaire ignore l'octet suivant et suspend l'horloge CPU jusqu'à une transition descendante d'une ligne de la matrice JOYP. Une requête déjà en attente ou une ligne JOYP déjà basse à l'entrée de STOP est explicitement refusée à ce stade. Le contrôleur d'entrée dans input/joypad.hpp modélise les deux rangées, la lecture active à zéro et la demande d'interruption sur front descendant.

KEY1 (FF4D) expose la vitesse courante en lecture seule et l'armement via bit 0. STOP armé déclenche une pause de 2050 périodes de M-cycle à la vitesse de départ, soit 8200 dots depuis la vitesse normale ou 4100 depuis la double vitesse. La transition efface l'armement et inverse la vitesse à la fin de la pause. Cpu::step() retourne le nombre de M-cycles CPU réellement écoulés : zéro pendant chaque étape de transition, alors que Bus::dots() avance ; zéro sans avance de dots pendant STOP en veille normale. Une future boucle de machine doit utiliser les dots pour observer la progression périphérique et injecter les entrées pendant STOP, sans attendre uniquement un retour CPU non nul.

Provenance : les mécanismes de HALT/STOP et de transition ont été examinés dans [cpu.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/cpu/cpu.hpp), [speed_controller.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/speed/speed_controller.hpp) et [joypad.hpp](https://github.com/GhostPunishR/RavenCore/blob/473eeb0ef51946d11748a98ff34d12a4b456575f/cores/gbc/src/input/joypad.hpp), puis adaptés à l'architecture actuelle. Références publiques : [HALT](https://gbdev.io/pandocs/halt.html), [KEY1/SPD](https://gbdev.io/pandocs/CGB_Registers.html), [JOYP](https://gbdev.io/pandocs/Joypad_Input.html) et [STOP](https://gbdev.io/pandocs/Reducing_Power_Consumption.html).

Tests locaux : 245 opcodes principaux acceptés dans les scénarios retenus, onze invalides refusés, HALT avec et sans IME, IRQ masquée, HALT bug sur immédiat et RST, EI/HALT/RETI, sélection des rangées JOYP, réveil STOP, refus des variantes non modélisées et deux transitions KEY1 de 2050 périodes. Les tests précédents, avertissements stricts GCC 14.2.0 et ASan/UBSan (detect_leaks=0) passent. La [CI 52100164961](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52100164961) confirme Linux, Windows et Android (compilation uniquement) ; macOS reste en attente au moment de ce relevé.

Limites : le reset DIV lié à STOP est intégré dans la [tranche mémoire et timers](memory-and-timing.md#banques-mémoire-et-timers). Les interactions précises de DIV, PPU, APU, DMA et IRQ pendant une transition restent à intégrer. Le comportement des interruptions pendant la pause est limité à la prochaine frontière d'instruction et demande validation matérielle. Aucun test sur ROM externe ni matériel réel à ce stade.

## Arbitrage des interruptions SM83

La [CI du SDK 53195850507](https://github.com/CorvusSoftware/CorvusCore/actions/runs/53195850507) est verte sur Linux, Windows, macOS et Android (compilation). La CI série 53194508059 avait réussi sur Linux, Windows et Android (compilation), avec macOS annulé ; la CI du SDK couvre également le port série.

L'entrée IRQ conserve cinq M-cycles CPU hors blocages DMA. Après deux attentes et l'écriture de l'octet haut du PC sur la pile, le CPU échantillonne IE & IF. L'octet bas est écrit puis le dernier cycle est consommé ; le bit sélectionné est alors acquitté et le PC reçoit son vecteur. Si aucun bit n'est sélectionné, le PC reçoit zéro sans acquittement. Les nouvelles requêtes non sélectionnées sont conservées. Aucun format d'état ne change.

Cette adaptation reprend l'ordre des opérations du [CPU RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/cpu/cpu.hpp), sous AGPL v3, sans importer son architecture ni les opérations spécifiques DMG. Le test autonome couvre les écritures de pile sur IE et IF, l'arrivée d'une IRQ timer pendant l'entrée, la réassertion du bit sélectionné, l'annulation, la redirection, les deux vitesses CGB et un programme synthétique exécuté depuis la ROM.

La nouvelle régression échoue sur l'ancien moteur et passe après correction. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python sont vérifiés en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0). Les 14 sorties de la sonde ROM synthétique sont identiques à celles de la tranche précédente dans les deux configurations. Le test IRQ passe aussi en O0 avec une pile de 1 Mio. Revue indépendante sans blocage. CMake indisponible localement, compilation directe ; CI de cette tranche à confirmer.

Le modèle déclenche toujours l'entrée à la frontière d'instruction ; le comportement des requêtes apparaissant pendant le fetch et les courses au T-cycle reste à vérifier. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : étudier le fetch IRQ et les cas atypiques STOP, puis poursuivre la validation externe dès que possible.

## Requête IRQ durant le fetch SM83

Le modèle CGB vérifie à nouveau IME et IE & IF après le fetch principal, avant d'exécuter l'opcode. Si une requête apparaît pendant ce M-cycle, le PC retrouve l'adresse du fetch et l'entrée IRQ de cinq M-cycles suit le cycle déjà consommé. L'opcode annulé n'est pas signalé comme exécuté ; RETI revient sur son adresse. Les requêtes déjà présentes à la frontière restent traitées en cinq M-cycles. Les blocages DMA peuvent allonger ces durées.

Le [manuel de programmation Game Boy](https://files.nekoblog.org/uploads/pdf/39999184-GameBoy-Programming-Manual.pdf#page=27) situe l'acceptation d'IRQ pendant le fetch. La fenêtre exacte choisie ici, y compris l'annulation de DI sur matériel CGB, provient du [CPU RavenCore](https://github.com/GhostPunishR/RavenCore/blob/48cfb55eedbce6b526abcabc5c5d5d7e13e96ca2/cores/gbc/src/cpu/cpu.hpp), sous AGPL v3 ; elle est adaptée au bus M-cycle de CorvusCore. Les variantes DMG et la précision au T-cycle ne sont pas établies. Aucun changement de format d'état ni d'ABI.

Une régression synthétique fait déborder TIMA avant le fetch, puis monter IF pendant celui-ci. Elle couvre NOP, INC A, DI, CB, HALT et STOP, l'adresse de retour et RETI, les deux vitesses, IE masqué, IME désactivé, EI différé et une requête pendant l'opérande qui n'annule pas l'instruction. La régression échoue sur le moteur précédent et passe après correction ; revue indépendante sans blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du CPU et liaison avec les objets inchangés. Les 14 sorties de la sonde ROM synthétique sont identiques à la base dans les deux configurations. Le test IRQ passe en O0 avec une pile de 1 Mio. CMake indisponible localement ; CI de cette tranche à confirmer.

La CI de l'arbitrage précédent (53197042537) est verte sur Linux, Windows et Android (compilation) ; macOS reste à confirmer. Prochaine tranche : cas atypiques STOP, interactions DMA et vérification ROM externe autorisée. Aucune validation sur machine physique ni ROM publique externe à ce stade.

## STOP atypique, JOYP et IRQ

Le [diagramme STOP de Lior Halphon dans Pan Docs](https://github.com/gbdev/pandocs/blob/master/src/imgs/stop_diagram.svg) distingue les états selon les lignes JOYP, KEY1 et IE & IF. L'interpréteur applique les branches déterministes suivantes, après le fetch principal, en un M-cycle hors blocages DMA :

- JOYP sélectionné bas, aucune IRQ activée : deux octets, entrée en HALT, pas de reset DIV.
- JOYP sélectionné bas, IRQ activée en attente : un octet, CPU actif, pas de reset DIV.
- Dans les deux cas JOYP bas, KEY1 reste armé s'il l'était, aucune transition de vitesse.
- JOYP haut, KEY1 non armé : STOP réel et reset DIV ; deux octets si aucune IRQ activée, un octet sinon. Le réveil reste contrôlé par JOYP.

Une IRQ masquée ne change pas la longueur de STOP. L'arbitrage IME du fetch précédent reste prioritaire ; le padding ignoré ne consomme aucun M-cycle supplémentaire. KEY1 armé sans IRQ et sans JOYP actif conserve la transition ordinaire. Dans cette tranche, KEY1 armé avec IRQ et JOYP haut était encore explicitement refusé ; la transition sans attente est traitée dans la tranche suivante. Aucun nouveau format d'état ni interface publique.

Les douze combinaisons testées dans les deux vitesses vérifient le mode, PC, DIV, KEY1, IF, le traceur d'opcode et la reprise sur l'octet correct. L'ancien CPU refuse ces cas ; le nouveau passe. La revue indépendante ne relève aucun blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation du CPU et liaison avec les objets inchangés. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. La suite CPU passe aussi en O0 avec une pile de 1 Mio. CMake indisponible localement, CI de cette tranche à confirmer. La CI du fetch IRQ (53197689588) est verte sur Linux, Windows, macOS et Android (compilation).

Les timings précis au T-cycle, la transition atypique KEY1, le délai de réveil physique et les effets LCD pendant STOP ne sont pas validés. Aucune ROM publique externe ni machine physique testée. Prochaine tranche : évaluer la transition KEY1 avec IRQ à partir de mesures, puis interactions CPU/DMA et validation ROM externe.

## Transition KEY1 avec IRQ et IME désactivé

Le [diagramme STOP de Lior Halphon](https://github.com/gbdev/pandocs/blob/master/src/imgs/stop_diagram.svg) (blob d1a7ccaf52c7046914fcbdebbbc5a16226d2e628) indique qu'avec JOYP haut, KEY1 armé, IE & IF non nul et IME désactivé, STOP est un opcode d'un octet et change la vitesse sans entrer en mode d'attente. Le modèle applique cette bascule à la fin du M-cycle de fetch à la vitesse initiale. DIV est réinitialisé avec la sélection timer/APU initiale, KEY1 désarmé et la vitesse inversée. Les accès suivants utilisent la nouvelle vitesse, sans pause de 2050 périodes et sans acquitter IF.

La transition ordinaire, les cas JOYP bas et STOP réel restent inchangés. Le paramètre interne de Bus::begin_stop distingue la présence d'une IRQ ; les appels existants conservent leur comportement par défaut. Aucun changement de format d'état ni d'ABI SDK. L'IRQ avec IME déjà actif est arbitrée avant l'exécution de STOP par le mécanisme de fetch existant. EI différé suivi de STOP avec KEY1 armé et IRQ en attente reste refusé explicitement : le diagramme mentionne un glitch non déterministe lié à IME et ne fixe pas le moment de sa prise d'effet dans cette course.

Les tests synthétiques vérifient les deux sens de bascule, PC et trace d'opcode, absence de pause, vitesse des accès, reset DIV et front TIMA, conservation de IF puis dispatch après EI, ainsi que le refus EI/STOP. La régression échoue sur le moteur précédent et passe après correction ; revue indépendante sans blocage. Les 50 suites C++, le consommateur SDK C17 et le test CLI Python passent en GCC 14.2 C++26 strict et ASan/UBSan (detect_leaks=0), après recompilation CPU et bus et liaison aux objets inchangés. Les 14 sorties de la sonde ROM sont identiques à la base dans les deux configurations. La suite CPU passe en O0 avec une pile de 1 Mio. CMake indisponible localement ; CI de cette tranche à confirmer. La CI STOP/JOYP 53234501408 est verte sur Linux, Windows, macOS et Android (compilation).

La granularité M-cycle est un choix de modèle, pas une mesure du timing sous-cycle ; le glitch, les effets physiques LCD/APU et le délai précis de reprise restent à vérifier. Aucune machine physique ni ROM publique externe testée. Prochaine tranche : interactions temporelles CPU/DMA, puis validation ROM externe autorisée.
