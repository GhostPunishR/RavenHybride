# CGB - Interpréteur de référence

Le CPU SM83 de RavenHybride est un interpréteur en cours de développement. La première tranche exécute un programme original en ROM synthétique de 32 Kio, sans boot ROM ni jeu commercial. Cette tranche ne constitue pas un émulateur CGB complet.

- CPU : les 245 opcodes principaux valides (préfixe CB inclus) et les 256 opcodes CB sont décodés. HALT et STOP ordinaire sont implémentés. Les variantes atypiques de STOP et les onze opcodes invalides sont refusés explicitement plutôt que de simuler un comportement non validé.
- Bus : ROM fixe, WRAM avec miroir et banques 0/1 fixes, HRAM, IE, IF, JOYP et KEY1. Les autres régions et écritures de cartouche sont explicitement refusées.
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
ctest --test-dir build -R cgb_cpu --output-on-failure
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

Tests locaux : 245 opcodes principaux acceptés dans les scénarios retenus, onze invalides refusés, HALT avec et sans IME, IRQ masquée, HALT bug sur immédiat et RST, EI/HALT/RETI, sélection des rangées JOYP, réveil STOP, refus des variantes non modélisées et deux transitions KEY1 de 2050 périodes. Les tests précédents, avertissements stricts GCC 14.2.0 et ASan/UBSan (detect_leaks=0) passent. La CI de cette tranche reste à confirmer.

Limites : DIV et le timer ne sont pas encore présents ; le reset de DIV lors de STOP et les interactions précises de DIV, PPU, APU, DMA et IRQ pendant une transition restent à intégrer. Le comportement des interruptions pendant la pause est limité à la prochaine frontière d'instruction et demande validation matérielle. Aucun test sur ROM externe ni matériel réel à ce stade.
