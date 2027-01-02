# CGB - États instantanés et persistance de la machine

Ces notes conservent les preuves et limites relevées au moment des différentes tranches. Pour l'état actuel de la validation, consulter la [roadmap](../../ROADMAP.md).

[Sommaire CGB](README.md)

## État instantané CPU SM83 v1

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

## États instantanés des interruptions et de la mémoire du bus v1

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

## État instantané de la cartouche v1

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

## État instantané des horloges et du timer v1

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

## État instantané des DMA v1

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

## État instantané JOYP v1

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

## État instantané LCD/STAT et palettes CGB v1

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

## État instantané fetcher BG/fenêtre et FIFO v1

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

## État instantané fetcher OBJ et FIFO v1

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

## État instantané du moteur de rendu v1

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

## Composition atomique de l'état PPU v1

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

## États instantanés Pulse 1 et 2 v1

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

## État instantané Wave v1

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

## État instantané Noise v1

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

## État instantané APU numérique v1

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

## État instantané du filtre passe-haut stéréo v1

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

## État instantané de l'échantillonneur stéréo v1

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

## État instantané de l'APU complète v1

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

## État instantané du bus CGB v1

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

## Validation de la fin de ligne PPU

La [CI 52376708345](https://github.com/CorvusSoftware/CorvusCore/actions/runs/52376708345) du bloc bus a réussi sous Linux, Windows et Android (compilation) ; le job macOS a été annulé.

Le cas identifié lors de la composition du bus est corrigé : le contrôle ancien comparait uniquement le nombre de pixels restants et les dots disponibles, sans prendre en compte le pipeline. Une FIFO BG vide au début de la lecture de tuile pouvait ainsi être acceptée à X=158 et dot 454, puis empêcher la fin de ligne avant VBlank.

`ScanlineRenderer::matches_lcd` conserve ses contrôles structurels et, en mode 3, vérifie que le rendu peut effectivement terminer ses 160 pixels avant dot 456. Il applique `tick_pixel` à une copie du rendu, avec les registres courants figés, sur au plus 376 dots. La VRAM et les palettes neutres suffisent : les phases, compteurs, disponibilités FIFO et arbitrages du modèle ne dépendent pas des valeurs de couleur ni des bits de motifs. Les latences BG, la préparation, les rejets, le démarrage de fenêtre et les fetchs OBJ sont donc contrôlés par la logique existante, sans dupliquer sa sémantique. L'état réel, les horloges, la mémoire et les IRQ restent inchangés.

Le contrôle s'applique à l'export et à l'import du PPU et du bus complet, sans changement du format v1. Il ne prouve pas l'atteignabilité de chaque combinaison d'octets depuis le reset, ni la réussite de tout scénario avec des écritures CPU futures modifiant les registres d'un état synthétique déjà proche de sa limite ; il prouve la possibilité de terminer la ligne avec les registres restaurés. Le rendu matériel de référence n'est pas modifié.

Preuves : cgb_ppu_state échoue sur le code précédent, puis passe avec le refus atomique PPU et bus de quatre pipelines impossibles (BG, préparation, OBJ, fenêtre). La frontière exacte avec deux pixels et deux dots disponibles est acceptée et la reprise atteint VBlank avec un état exportable. Une ligne réelle avec dix OBJ, fenêtre et écritures SCX/WX vérifie la validité des états intermédiaires.

Les 47 suites passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Les tests PPU et bus passent avec une pile limitée à 1 Mio. Les 14 scénarios de sonde ROM locale restent identiques à la référence et entre builds strict et instrumenté. La revue indépendante ne signale pas de blocage. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée.

Prochaine tranche : composition atomique CPU/bus, puis validation du cœur complet.

## État de la machine CGB

La classe `Machine` dans `cores/cgb/src/machine/` possède le contrôleur d'interruptions, le bus et le CPU dans cet ordre. Les références restent stables : la machine n'est ni copiable ni déplaçable. Les périphériques sont toujours ceux du bus CGB ; aucune couche de runtime commune n'est introduite. Le profil de démarrage par défaut est CGB post-boot, le profil de tests reste sélectionnable.

L'enveloppe v1 contient un octet de version, le bloc CPU v1 de 14 octets, puis le bloc bus v1 inchangé. Sa taille fixe est de 112414 octets plus le bloc cartouche. La ROM doit déjà être chargée avec le même profil et la même empreinte. La machine n'alloue pas de mémoire pour importer un état et ne recopie pas la ROM.

À une frontière de step(), l'import valide le CPU dans une copie légère, puis appelle le codec atomique du bus. Le bus contrôle la cohérence de KEY1 avec les indicateurs CPU : la transition est incompatible avec HALT, HALT bug, STOP et EI différé. Cette vérification a lieu avant la première mutation. Le CPU validé est restauré en dernier, sans cycle supplémentaire. Les formats unitaires restent indépendants et inchangés.

Le bus accessible à la machine sert aux entrées, sorties et observations du cœur, ainsi qu'aux tests. Les accès matériels directs doivent respecter les frontières d'exécution. La validation est structurelle et compositionnelle, pas une preuve d'atteignabilité de chaque état depuis le reset.

La sonde ROM utilise désormais la machine, avec les mêmes arguments, sorties et profils. Le test cgb_machine_state couvre les versions, les tailles, les refus atomiques CPU/bus/cartouche, la ROM et le profil, STOP et le réveil JOYP, les 2050 périodes de KEY1, les incohérences CPU/KEY1 à l'import et à l'export, EI différé, HALT, la prise d'IRQ et RETI. Deux trames en vitesse normale et double sont rejouées avec CPU actif en HRAM, dessin, OAM DMA et HDMA, en comparant les cycles CPU, les états intermédiaires, le framebuffer et les échantillons audio.

Les 48 suites passent en C++26 strict (GCC 14.2.0, O2, -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror) et sous ASan/UBSan (detect_leaks=0). Le test machine final passe aussi avec une pile limitée à 1 Mio. Les 14 scénarios locaux de sonde ROM sont identiques à la référence et entre builds strict et instrumenté. La revue indépendante de la composition ne signale pas de blocage. CMake indisponible localement, compilation directe avec g++ ; CI à confirmer. Aucune ROM publique externe ni machine physique testée : précision et compatibilité matérielles restent ouvertes.

Prochaine tranche : validation du cœur complet à l'aide de scénarios ROM et suites publiques pertinentes, puis adaptation minimale.
